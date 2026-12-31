#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""With no zycast on the card there is nothing of a TV in Share Screen, and one
line of the source decides whether any image has it.

That line is DEV_SHARE_TV (src/device/build.h). On, each handheld with
zystream has zycast too; off, none has. It is on for test versions; a release
has it only once a real TV has shown the picture (SEEN, and --release, which
tools/release.sh asks). A handheld without its program, zycast, has no row, no word and no
page of a TV, sends no question for one to the network, and opens no file and
no port for one. One function says whether a TV can be shared to here
(screenshare_tv_here, src/shareview_screen.c), and everything of a TV goes by
it. This reads the source, builds nothing, and fails on:

  - a call of the TV's functions (sharetv_*, tvfind_*, plat_speaker_quiet), of
    a function that is the TV's alone (THEIRS), or a TV's words (the string ids
    screenshare.tv_*, .where_*, .news_tv_* and any other whose English says
    TV), in a place that the answer does not guard
  - any of it in another file: a row of MENU, of the in-game menu, a pop-up
  - a search for TVs begun anywhere but in the list of places (tvfind_start),
    or a share to one anywhere but from that list (sharetv_start)
  - a look at the TV's file where there can be none: by the pill's two askers
    (src/sharesign.h), the hour (src/shareidle.h) or the quiet speaker
    (src/speakerquiet.h), in the launcher, Diatom or portkeys
  - a handheld that has zycast past the switch, or whose written list
    (config/device/<id>.mk) says something else than the switch, and a script
    that puts zycast on a card without asking the helpers

A place is guarded where the answer is asked on the line itself, before it;
where the function has left already, by `if (!screenshare_tv_here()) return`;
or where the block it is in was entered by it.

Usage: screenshare-tv-check.py [ROOT]
       screenshare-tv-check.py --release   red while the switch is on and SEEN
                                            is empty: no final release with it
       screenshare-tv-check.py --prove     each fault it must catch, planted in
                                            a copy of the source: each red
"""
import concurrent.futures
import glob
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile

# The real TVs that showed the picture: the TV's or the Chromecast's model, and
# from which handheld and when. The first line here lets a release have it
SEEN = {}

HERE = "screenshare_tv_here()"
VIEW = "shareview_screen.c"
# The functions of shareview_screen.c that are the TV's alone. None asks the
# answer: whoever calls one does, or is one of them.
THEIRS = {
    "tv_notice": "a TV's news, as pop-ups",
    "sound_tv_only": "the kept choice of where the sound plays",
    "sound_quiet_here": "whether the speaker can be quiet for a TV",
    "sound_choice_here": "whether the Sound row has a choice",
    "sound_tv_word": "the Sound row's word",
    "screenshare_sound_apply": "the choice, kept",
    "sound_on_headset": "a headset has the sound, so the TV has none",
    "tv_no_sound_line": "a TV that plays no sound",
    "tv_show": "a TV's page, drawn",
    "tv_page": "a TV's page",
    "where_show": "the list of places, drawn",
    "where_page": "the list of places, and the search",
    "tv_start": "a share to a TV",
}
# The TV's own files, which only the above reach
OWN = ("sharetv.c", "sharetv.h", "tvfind.c", "tvfind.h", "zycast/", "i18n_ids.h", "i18n_tables.c")
# What plat_speaker_quiet is made of: the platform's half, asked by sound_follow alone
QUIET = ("platform.h", "platform_default.c", "device/", "speakerquiet.h")
# Said to Diatom at every start and return of a game, whatever was asked for:
# with no TV "off", which opens nothing
SAID = {("resident.c", "plat_speaker_quiet_on"), ("ingame_screen.c", "plat_speaker_quiet_on")}
# English words with a TV in them that are no share's
OTHER_WORDS = {"a shader's picture": r"\btube TV\b"}
ENGINE = r"\b(?:sharetv_\w+|tvfind_\w+|plat_speaker_quiet\w*)\s*\("
# A line of a script that names zycast: as these have it and no other way
SCRIPTS = {
    "mk/payload.sh": (r"^if has_helper zycast && \[ ! -f ", r"^\s*echo \"payload: no zycast for ", r"^has_helper zycast && cp ",
                      r"^\[ -f \"\$P/zycast\" \] && chmod "),
    "mk/px2-sdk-build.sh": (r"^ZYCAST=$", r"^case .*ZYDEV_HELPERS.*\*\" zycast \"\*\) ZYCAST=zycast ;; esac$", r"^\s*for f in [^;]*\$ZYCAST[^;]*; do$",
                            r"ZYCAST_ELF=\$\{ZYCAST:\+\$B/zycast\}"),
    # The switch put on in a copy of the repository, where release.sh has to stop
    "tools/release-offline-check.sh": (r"^tv DEV_HELPER_ZYCAST$",),
    # The list of the programs that are built for each handheld, whose bytes
    # may differ when a candidate's parts are joined: it builds and sends nothing
    "tools/release.sh": (r'^OWN = set\("""zyperos\.elf [a-z0-9 -]* zycast zystream$',),
    # What restarts for a file that a deploy sent: it sends what the payload has
    "tools/px2-deploy.sh": (r"^\s*eq-port\.sh \|.*\| zycast \|.*\) later=",),
    "plastron/buildroot/package/zyperos/zyperos.mk": (r"^ZYPEROS_DEPENDENCIES \+= \$\(if \$\(filter zystream zycast,\$\(ZYDEV_HELPERS\)\),opus\)$",
                                                      r"^ZYPEROS_HELPER_ENV_zycast = "),
    "mk/cross.mk": (r"src/zycast/castfind\.c", r"^ZYCAST_SRC := ", r"^\$\(BUILD\)/zycast: \$\(ZYCAST_SRC\)", r"-o \$@ \$\(ZYCAST_SRC\)", r"^HELPER_ELF_zycast := "),
}
# Who looks at the sender's files, and what each has to say before it does
LOOKERS = {
    "src/recsign.c": HERE, "src/sysrec_screen.c": HERE, "src/shareview_screen.c": HERE,
    "diatom/src/main.c": "sharesign_tv_beside()", "tools/portkeys.c": "sharesign_tv_beside()",
}


def bare(text):
    """The source with its comments gone and its lines where they were"""
    return re.sub(r"/\*.*?\*/|(?<!:)//[^\n]*", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)


def functions(lines):
    """(name, first line, last line) of each function, one on a single line too"""
    start = None
    for i, line in enumerate(lines):
        one = re.match(r"(?:[\w*]+\s+)+\**(\w+)\s*\([^{;]*\)\s*\{.*\}\s*$", line)
        if start is None and one:
            yield one.group(1), i, i
        elif line.rstrip() == "{" and start is None:
            k = i - 1
            while k > 0 and lines[k][:1].isspace():
                k -= 1
            name = re.findall(r"(\w+)\s*\(", lines[k])
            start = (name[0] if name else "?", k)
        elif line.startswith("}") and start:
            yield start[0], start[1], i
            start = None


def depth(line):
    return len(line) - len(line.lstrip("\t"))


def by_line(before, after):
    """`before` a use on its line asks the answer, and `after` it is on its side"""
    for m in re.finditer(r"(!?)(screenshare_tv_here\(\)|tv_now\(\) != TV_OFF|tv_now\(\) == TV_ASKING \|\| tv_now\(\) == TV_ON)", before):
        rest = before[m.end():]
        if m.group(1):
            # `!here || use`, `!here ? other : use`
            if re.match(r"\s*\|\|", rest) or (re.match(r"\s*\?", rest) and " : " in rest):
                return True
        elif re.match(r"\s*(&&|\))", rest) or (re.match(r"\s*\?", rest) and " : " not in rest):
            return True
    return False


def guarded(lines, a, i, at):
    """Whether the use at column `at` of line i, in the function from line a, is
    reached only where the answer is yes"""
    if by_line(lines[i][:at], lines[i][at:]):
        return True
    deep = depth(lines[i])
    for k in range(i - 1, a, -1):
        x = lines[k]
        if not x.strip():
            continue
        # The function left already, at its own level
        if depth(x) == 1 and re.match(r"\tif \(!screenshare_tv_here\(\)(?: \|\| [^{]*)?\) return\b[^;]*;", x):
            return True
        if depth(x) < deep:
            deep = depth(x)
            if re.match(r"\s*(?:\} else )?if \(screenshare_tv_here\(\)(?: &&.*)?\)(?: \{)?$", x):
                return True
            # A state that tv_now gave, which is TV_OFF where the answer is no
            if re.search(r"\btv == TV_(ASKING|ON)\b", x) and any("tv_state tv = tv_now();" in y for y in lines[a:k]):
                return True
    return False


def words(root):
    """The string ids of a TV's words"""
    ids = {}
    for path in sorted(glob.glob(os.path.join(root, "res/strings/*.txt"))):
        for part in re.split(r"^\[", open(path, encoding="utf-8").read(), flags=re.M)[1:]:
            key = part.split("]", 1)[0]
            en = " ".join(re.findall(r"^en(?:\.\w+)? = (.*)$", part, flags=re.M))
            if re.match(r"screenshare\.(tv_|where_|news_tv_)", key):
                ids["S_" + key.upper().replace(".", "_")] = key
            elif re.search(r"\bTVs?\b", en) and not any(re.search(o, en, re.I) for o in OTHER_WORDS.values()):
                ids["S_" + key.upper().replace(".", "_")] = key
    return ids


class Look:
    def __init__(self, root):
        self.root, self.bad, self.n = root, [], 0

    def ok(self, good, text):
        self.n += 1
        if not good:
            self.bad.append(text)

    def read(self, path):
        with open(os.path.join(self.root, path), encoding="utf-8") as f:
            return f.read()

    def sources(self):
        src = os.path.join(self.root, "src")
        for folder, _, names in os.walk(src):
            for n in names:
                p = os.path.relpath(os.path.join(folder, n), src).replace(os.sep, "/")
                if n.endswith((".c", ".h")) and not p.startswith("third_party/"):
                    yield p, bare(self.read("src/" + p)).split("\n")

    def body(self, path, fn):
        lines = bare(self.read(path)).split("\n")
        return next(("\n".join(lines[a:b + 1]) for f, a, b in functions(lines) if f == fn), "")

    def everything(self):
        ids = words(self.root)
        self.ok(len(ids) > 20, "a TV's words are found in res/strings (%d)" % len(ids))
        use = re.compile("|".join([ENGINE, r"\b(?:%s)\s*\(" % "|".join(THEIRS), r"\b(?:%s)\b" % "|".join(sorted(ids, key=len, reverse=True))]))
        found, places = set(), []
        for p, lines in sorted(self.sources()):
            if p.startswith(OWN):
                continue
            spans = list(functions(lines))
            for i, x in enumerate(lines):
                for m in use.finditer(x):
                    what = m.group(0).rstrip("( \t")
                    fn, a = next(((f, a) for f, a, b in spans if a <= i <= b), ("(no function)", 0))
                    if p.startswith(QUIET) and what.startswith(("plat_speaker_quiet", "sharetv_")):
                        continue
                    if (p, what) in SAID:
                        continue
                    if p == VIEW and what == fn:
                        found.add(fn)              # the function's own first line
                        continue
                    if p == VIEW and re.match(r"static [^;{]*\b%s\([^;{]*\);" % what, x):
                        continue
                    if p == VIEW and fn in THEIRS:
                        continue
                    good = p == VIEW and guarded(lines, a, i, m.start())
                    places.append((p, fn, what))
                    self.ok(good, "src/%s, line %d, %s: %s, and nothing there asks %s first" % (p, i + 1, fn, what, HERE))
                # The word itself, written into a menu
                if p in ("sys_menu.c", "game_menu.c", "sharepanel.c", "sysmenu_screen.c", "ingame_screen.c") and \
                        re.search(r'"[^"]*\bTVs?\b[^"]*"', x):
                    self.ok(False, "src/%s, line %d: a TV named in a menu's own text" % (p, i + 1))
        self.places = places
        for fn in sorted(set(THEIRS) - found):
            self.ok(False, "src/%s: %s is listed here and no longer there" % (VIEW, fn))
        self.answer()
        self.starts()
        self.looks()
        self.helpers()
        self.scripts()

    def answer(self):
        one = self.body("src/" + VIEW, "screenshare_tv_here")
        self.ok("has = sharesign_tv_in(P_ROOT);" in one and "return has > 0;" in one and "return true" not in one,
                "src/%s: the one answer is no longer whether zycast is among ZyperOS's programs" % VIEW)
        there = self.body("src/sharesign.h", "sharesign_tv_in")
        self.ok('"%s/zycast"' in there and "access(path, X_OK) == 0" in there, "src/sharesign.h: sharesign_tv_in no longer looks for zycast")
        n = self.body("src/" + VIEW, "tv_now")
        self.ok("screenshare_tv_here() ? sharetv_state() : TV_OFF" in n, "src/%s: tv_now gives a state where there can be no TV" % VIEW)

    def starts(self):
        """Who begins a search, and a share to a TV"""
        for call, who in (("tvfind_start", {(VIEW, "where_page"), ("tvfind.c", "tvfind_poll"), ("tvfind.c", "tvfind_start")}),
                          ("sharetv_start", {(VIEW, "tv_start"), ("sharetv.c", "sharetv_start")})):
            got = {(p, next((f for f, a, b in functions(lines) if a <= i <= b), "?")) for p, lines in self.sources() if p.endswith(".c")
                   for i, x in enumerate(lines) if re.search(r"\b%s\(" % call, x)}
            self.ok(got == who, "%s is called by %s, and not by %s alone" % (call, sorted(got), sorted(who)))

    def looks(self):
        """The TV's file, which three programs could open again and again"""
        for path, says in LOOKERS.items():
            t = bare(self.read(path))
            got = re.findall(r"#define SHARESIGN_TV_HERE (.*)", t)
            self.ok([g.strip() for g in got] == [says], "%s: whether there can be a TV is %s, not %s" % (path, got, says))
        all_c = [("src/" + p, "\n".join(l)) for p, l in self.sources()]
        for path in sorted(glob.glob(os.path.join(self.root, "diatom/src/*.c")) + glob.glob(os.path.join(self.root, "diatom/port/*.c")) +
                           [os.path.join(self.root, "tools/portkeys.c")]):
            p = os.path.relpath(path, self.root).replace(os.sep, "/")
            all_c.append((p, bare(self.read(p))))
        for p, t in all_c:
            if re.search(r'#include "(?:\.\./port/)?sharesign\.h"', t):
                self.ok(p in LOOKERS, "%s looks at who watches, and is not in this check's LOOKERS" % p)
            if p not in ("src/sharetv.c", "src/sharetv.h", "src/sharesign.h", "src/speakerquiet.h", "src/shareidle.h") and not p.startswith("src/zycast/"):
                self.ok(not re.search(r"\bSHARETV_STATE\b|\bSHARESIGN_TV\b|zyperos-sharetv", t), "%s names the TV's file itself" % p)
            for m in re.finditer(r"^.*\b(screenshare_runs_now|screenshare_programs_end|spkquiet_kept)\(.*$", t, flags=re.M):
                if p in ("src/speakerquiet.h", "src/shareidle.h"):
                    continue
                self.ok("sharesign_tv_beside()" in m.group(0) or "!screenshare_tv_here() ||" in m.group(0),
                        "%s: %s where there can be no TV" % (p, m.group(0).strip()))
        for p in ("src/sharesign.h", "diatom/port/sharesign.h"):
            t = bare(self.read(p))
            uses = [x.strip() for x in t.split("\n") if re.search(r"\bSHARESIGN_TV\b", x) and not x.startswith("#")]
            self.ok(uses == ['return SHARESIGN_TV_HERE ? sharesign_file(SHARESIGN_TV, "zycast") : (sharesign_said){ 0 };'],
                    "%s: the TV's file is opened past SHARESIGN_TV_HERE" % p)
        t = bare(self.read("src/shareidle.h"))
        for x in t.split("\n"):
            if "SHARETV_STATE" in x:
                self.ok(re.search(r"\btv (&&|\?) screenshare_pid_in\(SHARETV_STATE", x), "src/shareidle.h: the TV's file is opened whatever `tv` says")
        for p in ("src/speakerquiet.h", "diatom/port/speakerquiet.h"):
            holds = self.body(p, "spkquiet_holds")
            self.ok(-1 < holds.find("if (!q->asked) return false;") < holds.find("sharetv_look_in("), "%s: a share is looked at with no quiet asked for" % p)

    def switch(self):
        """DEV_SHARE_TV: True for on, False for off, None for anything else"""
        got = re.findall(r"^#define DEV_SHARE_TV (\S+)\s*$", bare(self.read("src/device/build.h")), flags=re.M)
        return {"DEV_HELPER_ZYCAST": True, "0": False}.get(got[0]) if len(got) == 1 else None

    def helpers(self):
        on, names = self.switch(), set()
        self.ok(on is not None, "src/device/build.h: DEV_SHARE_TV is neither DEV_HELPER_ZYCAST nor 0")
        for path in sorted(glob.glob(os.path.join(self.root, "src/device/*_build.c"))):
            one = os.path.basename(path)[:-len("_build.c")]
            names.add(one)
            with open(path, encoding="utf-8") as f:
                t = bare(f.read())
            self.ok("DEV_HELPER_ZYCAST" not in t, "src/device/%s_build.c: zycast past the switch (DEV_SHARE_TV)" % one)
            self.ok(("DEV_HELPER_ZYSTREAM" in t) == ("DEV_SHARE_TV" in t), "src/device/%s_build.c: DEV_SHARE_TV stands beside zystream, and only there" % one)
            with open(os.path.join(self.root, "config/device/%s.mk" % one), encoding="utf-8") as f:
                has = "zycast" in f.read().split()
            self.ok(has == bool(on and "DEV_SHARE_TV" in t), "config/device/%s.mk: %s zycast, and the switch says otherwise (make device-files)" % (one, "has" if has else "has no"))
        self.ok(len(names) > 3, "the handhelds' helpers are found")

    def scripts(self):
        """What builds an image or a kit, or sends files to a card"""
        paths = []
        for g in ("mk/*.sh", "mk/cross.mk", "tools/*.sh", "sd/**/*.sh", "plastron/buildroot/**/*.mk", "plastron/buildroot/**/*.sh", "plastron/scripts/*"):
            paths += [p for p in glob.glob(os.path.join(self.root, g), recursive=True) if os.path.isfile(p)]
        for path in sorted(set(paths)):
            p = os.path.relpath(path, self.root).replace(os.sep, "/")
            try:
                lines = open(path, encoding="utf-8").read().split("\n")
            except UnicodeDecodeError:
                continue
            for i, x in enumerate(lines):
                if re.search(r"zycast", x, re.I) and not x.lstrip().startswith("#"):
                    self.ok(any(re.search(r, x) for r in SCRIPTS.get(p, ())), "%s, line %d: names zycast in a way this check does not know: %s" % (p, i + 1, x.strip()[:90]))
        pay = self.read("mk/payload.sh")
        self.ok(re.search(r"^has_helper zycast && cp ", pay, re.M), "mk/payload.sh: zycast goes into a payload by the helpers alone")


PLANTS = [
    # (file, what is there or None to add at its end, what to put, the fault)
    ("src/shareview_screen.c", "	if (screenshare_tv_here()) sharetv_tick(now);", "	sharetv_tick(now);", "the share to a TV looked at in every pass"),
    ("src/shareview_screen.c", "	if (!screenshare_tv_here()) return;     /* never asked for, so no look at a share either */\n", "", "the speaker's quiet asked for with no TV"),
    ("src/shareview_screen.c", "	if (!screenshare_tv_here() || !spkquiet_kept(&all)) return;", "	if (!spkquiet_kept(&all)) return;", "the quiet's file read with no TV"),
    ("src/shareview_screen.c", "	if (!screenshare_tv_here()) return;\n	snprintf(g_tv_bin", "	snprintf(g_tv_bin", "the TV's engine set up with no TV"),
    ("src/shareview_screen.c", "	if (!screenshare_tv_here()) return;\n	if (sharetv_state()", "	if (sharetv_state()", "a share to a TV ended with no TV"),
    ("src/shareview_screen.c", "		if (screenshare_tv_here() && sharetv_state() != TV_FAILED)", "		if (sharetv_state() != TV_FAILED)", "the same as the launcher leaves"),
    ("src/shareview_screen.c", "	if (screenshare_tv_here()) sharetv_settle();", "	sharetv_settle();", "the same, waited for"),
    ("src/shareview_screen.c", "		if (screenshare_tv_here()) tv_notice(", "		tv_notice(", "a TV's pop-up past the answer"),
    ("src/shareview_screen.c", "screenshare_on() || !screenshare_tv_here() ? S_", "screenshare_on() ? S_", "\"Sharing to the TV stopped\" past the answer"),
    ("src/shareview_screen.c", "	if (way == WATCH_WIFI && screenshare_tv_here()) return where_page(a, &o, show);", "	return where_page(a, &o, show);", "the list of places with no TV"),
    ("src/shareview_screen.c", "	if (way == WATCH_WIFI && screenshare_tv_here()) return where_page(a, &o, show);", "	if (!screenshare_tv_here()) return where_page(a, &o, show);", "the answer the wrong way round"),
    ("src/shareview_screen.c", "return screenshare_tv_here() ? where_page(a, &o, show) : screenshare_screen(a, &o, WATCH_WIFI, false)", "return screenshare_tv_here() ? screenshare_screen(a, &o, WATCH_WIFI, false) : where_page(a, &o, show)", "and so in a choice of two"),
    ("src/shareview_screen.c", "	if (tv_now() != TV_OFF) return tv_page(a, &o);", "	if (sharetv_state() != TV_OFF) return tv_page(a, &o);", "a TV's page past the answer"),
    ("src/shareview_screen.c", "	const tv_state tv = tv_now();\n\n	/* The TV that shows it", "	const tv_state tv = sharetv_state();\n\n	/* The TV that shows it", "the row's value past the answer"),
    ("src/shareview_screen.c", "	return tv_now() == TV_ASKING || tv_now() == TV_ON ? sharetv_name() : NULL;", "	return sharetv_state() == TV_ON ? sharetv_name() : NULL;", "the TV's name for Quick Settings past the answer"),
    ("src/shareview_screen.c", "tv_now(void) { return screenshare_tv_here() ? sharetv_state() : TV_OFF; }", "tv_now(void) { return sharetv_state(); }", "a state with no answer behind it"),
    ("src/shareview_screen.c", "has = sharesign_tv_in(P_ROOT);", "has = true;", "the answer always yes"),
    ("src/shareview_screen.c", None, "\nstatic void planted(void) { tvfind_start(\"wlan0\", 0); }\n", "a search begun elsewhere"),
    ("src/shareview_screen.c", None, "\nvoid planted(void)\n{\n	if (screenshare_tv_here()) tvfind_start(\"wlan0\", 0);\n}\n", "a search begun elsewhere, with the answer asked"),
    ("src/shareview_screen.c", None, "\nvoid planted(app *a)\n{\n	mk_say(TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), T(S_SCREENSHARE_NEWS_TV_ON));\n}\n", "a new pop-up of a TV"),
    ("src/clock_screen.c", None, "\nvoid planted(unsigned now) { sharetv_tick(now); }\n", "the TV's engine from another file"),
    ("src/clock_screen.c", None, "\nvoid planted(void) { plat_speaker_quiet(true, true); }\n", "the speaker made quiet from another file"),
    ("src/sys_menu.c", None, "\nstatic const str_id planted[] = { S_SCREENSHARE_TV_SOUND };\n", "a TV's row in MENU's table"),
    ("src/game_menu.c", None, "\nstatic const str_id planted[] = { S_SCREENSHARE_TV_PHONES };\n", "a TV's row in the in-game menu's table"),
    ("src/sharepanel.c", None, "\nconst char *planted(void) { return T(S_SCREENSHARE_TV_LOOKING); }\n", "a TV's word in the pages' drawing"),
    ("src/sys_menu.c", None, "\nstatic const char *const planted[] = { \"Share to a TV\" };\n", "a TV named in MENU with no string id"),
    ("src/recsign.c", "#define SHARESIGN_TV_HERE screenshare_tv_here()", "#define SHARESIGN_TV_HERE true", "the launcher's pill looking for a TV"),
    ("diatom/src/main.c", "#define SHARESIGN_TV_HERE sharesign_tv_beside()", "#define SHARESIGN_TV_HERE true", "Diatom's pill looking for a TV"),
    ("tools/portkeys.c", "screenshare_runs_now(sharesign_tv_beside())", "screenshare_runs_now(true)", "portkeys looking for a TV"),
    ("tools/portkeys.c", "sharesign_tv_beside() && spkquiet_kept(&all)", "spkquiet_kept(&all)", "portkeys looking for the quiet"),
    ("src/sharesign.h", "return SHARESIGN_TV_HERE ? sharesign_file(SHARESIGN_TV, \"zycast\") : (sharesign_said){ 0 };", "return sharesign_file(SHARESIGN_TV, \"zycast\");", "the TV's file opened by whoever asks"),
    ("src/speakerquiet.h", "	if (!q->asked) return false;\n", "", "a share looked at with no quiet asked for"),
    ("src/device/build.h", "#define DEV_SHARE_TV DEV_HELPER_ZYCAST", "#define DEV_SHARE_TV 0", "the switch off, and the written lists not made again"),
    ("src/device/build.h", "#define DEV_SHARE_TV DEV_HELPER_ZYCAST", "#define DEV_SHARE_TV (1u << 11)", "a switch that is neither on nor off"),
    ("src/device/pixel2_build.c", "DEV_SHARE_TV", "DEV_HELPER_ZYCAST", "zycast among the Pixel 2's helpers past the switch"),
    ("src/device/brick_build.c", "DEV_HELPER_ZYSTREAM | DEV_SHARE_TV", "DEV_SHARE_TV", "among the Brick's, with no sender to a browser"),
    ("config/device/r36s.mk", " zycast", "", "gone from the written list of the R36S family"),
    ("config/device/smartpro.mk", " zycast", "", "gone from the written list of the Smart Pro"),
    ("mk/payload.sh", "has_helper zycast && cp ", "[ -n \"${ZYCAST_ELF:-}\" ] && cp ", "a payload that takes whatever zycast it is given"),
    ("mk/px2-sdk-build.sh", "zystream $ZYCAST diatom", "zystream zycast diatom", "a kit that names zycast outright"),
    ("tools/release.sh", None, "\ncp build/zycast \"$1/zycast\"\n", "a release that copies it"),
    ("tools/release.sh", "zyrec zycap zycast zystream\n", "zyrec zycap zystream\nzycast ", "the parts' list with it in another line"),
    ("mk/card-scripts.sh", None, "\ncp build/zycast \"$1/zycast\"\n", "a script that copies it"),
]


def prove(real):
    """The check against itself: a copy of the source with one fault planted at a
    time, and each must come out red. A check that cannot fail says nothing."""
    me, bad = os.path.abspath(__file__), 0

    def run(job):
        """Its line, and whether it is wrong. The file is as it was after"""
        f, was, put, text = job
        at = copies.get()
        try:
            if f is None:
                r = subprocess.run([sys.executable, "-I", me, at], capture_output=True, text=True)
                ok = r.returncode == 0
                return "  ok   green for: the source as it is" if ok else "  FAIL red for the source as it is:\n" + r.stdout[-1500:], not ok
            p = os.path.join(at, f)
            t = open(p, encoding="utf-8").read()
            if was is not None and was not in t:
                return "  FAIL nothing to take out for: " + text, True
            open(p, "w", encoding="utf-8").write(t + put if was is None else t.replace(was, put))
            try:
                r = subprocess.run([sys.executable, "-I", me, at], capture_output=True, text=True)
            finally:
                open(p, "w", encoding="utf-8").write(t)
            # Red by its own word, and not for a check that broke
            ok = r.returncode == 1 and "  FAIL " in r.stdout and not r.stderr
            return ("  ok   " if ok else "  FAIL ") + "red for: " + text, not ok
        finally:
            copies.put(at)

    with tempfile.TemporaryDirectory() as tmp:
        # A copy of the source for each worker
        workers = min(4, os.cpu_count() or 1)
        copies = queue.Queue()
        for k in range(workers):
            at = os.path.join(tmp, str(k))
            for d in ("src", "res/strings", "config/device", "mk", "sd", "diatom/src", "diatom/port", "plastron/buildroot/package/zyperos"):
                shutil.copytree(os.path.join(real, d), os.path.join(at, d), ignore=shutil.ignore_patterns("*.o", "*.png"))
            os.makedirs(os.path.join(at, "tools"))
            for p in [os.path.join(real, "tools/portkeys.c")] + glob.glob(os.path.join(real, "tools/*.sh")):
                shutil.copy(p, os.path.join(at, "tools"))
            copies.put(at)
        with concurrent.futures.ThreadPoolExecutor(workers) as pool:
            for line, wrong in pool.map(run, [(None, None, None, "")] + PLANTS):
                print(line, flush=True)
                bad += wrong
    print("screenshare-tv-check --prove: " + ("%d not caught" % bad if bad else "ok"))
    return bad


def main():
    real = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    if len(sys.argv) > 1 and sys.argv[1] == "--prove":
        return prove(real) != 0
    if len(sys.argv) > 1 and sys.argv[1] == "--release":
        on = Look(real).switch()
        ok = on is False or (on and SEEN)
        print("screenshare-tv-check --release: " + ("ok, " + ("; ".join("%s (%s)" % x for x in SEEN.items()) if on else "off") if ok else "Share Screen to a TV is on, and SEEN names no real TV"))
        return not ok
    look = Look(sys.argv[1] if len(sys.argv) > 1 else real)
    look.everything()
    for x in look.bad:
        print("  FAIL " + x)
    if not look.bad:
        by = {}
        for _, fn, what in look.places:
            by.setdefault(fn, []).append(what)
        for fn in by:
            print("  ok   %s: %s, by the one answer" % (fn, ", ".join(sorted(set(by[fn])))))
        print("  ok   %d functions that are the TV's alone, reached from those" % len(THEIRS))
        print("  ok   zycast in %s" % ("each image that has zystream, by the switch" if look.switch() else "no handheld's image: the switch is off"))
    print("screenshare-tv-check: " + ("%d failed" % len(look.bad) if look.bad else "ok"))
    return bool(look.bad)


if __name__ == "__main__":
    sys.exit(main())
