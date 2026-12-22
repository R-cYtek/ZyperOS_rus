#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""This machine's queues, sent to the ZyperOS Board's Control Room.

The Control Room (zyperos.com/board/control-room, for maintainers) shows the
whole line from a player's report to a release. The Board knows its own items
and asks GitHub for the pull requests. What runs on a maintainer's machine
(build slots, merge trains, a handheld in use) only that machine knows, so
this script reads it and sends it, once a minute.

    python3 tools/board-report.py --print       show the report, send nothing
    python3 tools/board-report.py               send it once
    python3 tools/board-report.py --install     run it each minute (launchd)
    python3 tools/board-report.py --uninstall   stop that
    python3 tools/board-report.py --self-test   check the script itself

Standard library only. It reads; it changes nothing on the machine but its
own small cache, and with --install its own launchd agent.

Setup, once:
  1. On the Control Room page: Add a machine. Copy its token into a file only
     you can read (chmod 600), for example ~/.config/zyperos/board-machine.token.
  2. Write ~/.config/zyperos/board-report.json (--config names another):

    {
      "board": "https://zyperos.com",
      "token_file": "~/.config/zyperos/board-machine.token",
      "unnamed": ["~/src/ZyperOS"],
      "slots": {
        "name": "Build slots",
        "locks": ["~/locks/heavy.lock", "~/locks/heavy.lock.2"],
        "queue": "~/locks/heavy.lock.queue",
        "wrapper": "heavy-lock\\\\.sh"
      },
      "trains": {
        "name": "Merge trains",
        "match": "merge-train\\\\.py|train-[\\\\w-]+\\\\.sh",
        "scripts": ["~/trains"]
      },
      "locks": [{"name": "GKD Pixel 2", "path": "~/locks/px2-device.lock"}],
      "gauges": {"disk": "/", "repo": "~/src/ZyperOS"},
      "gates": {"records": "~/Library/Caches/ZyperOS/merge-train",
                "failures": "~/Library/Caches/ZyperOS/merge-train/failures.tsv",
                "days": 7}
    }

Every part is optional: a part left out, or whose folder is not there, is not
reported. What each part reads:

  slots    A slot is a folder that exists while a job holds it, with the files
           "pid" and "what" (the command). A job that waits has a ticket in
           the queue folder, named <time>.<pid>, with a file "n" (the slots it
           wants). Only a live pid counts: a slot or a ticket left by a job
           that ended is not reported.
  trains   The jobs above whose command matches "match" are merge trains.
           Their pull requests are the numbers right after --merge in the
           command, else the train's own list (train-<name>.prs in a
           "scripts" folder), else the numbers in the train's name
           (train-1009-1005.sh).
  locks    A folder that exists while something is in use (a handheld).
  gauges   Free disk space, and the repository's work folders (git worktree
           list) with how many hold changes not committed.
  gates    The merge train's records (<name>.json with "verdict" and
           "heads") and its failure register (check, time, train, ...).

A job's name is the work folder it runs in (a folder listed in "unnamed", the
main checkout, gives none). Its command is cut to its own words: no wrapper,
no folder paths, and no secret: a value that a variable, an option, a header
or an address names as a token, key or password is masked, and so is any long
key. Nothing else about the machine is sent.
"""
import argparse
import json
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

CONFIG = "~/.config/zyperos/board-report.json"
CACHE = "~/Library/Caches/ZyperOS/board-report.json"
LABEL = "com.zyperos.board-report"
HOME_COPY = "~/Library/Application Support/ZyperOS/board-report.py"
# The Board's limits for a report (portal/src/machines.js)
MAX_ROWS, MAX_PRS, MAX_TEXT, MAX_GATES, MAX_FLAKY = 100, 30, 200, 20, 5
# Work folders are counted for changes this often: it reads every folder
FOLDERS_EVERY = 1800
PASSED = ("pass", "passed", "ok", "green", "true")

path = lambda p: os.path.abspath(os.path.expanduser(p))


def sh(args, timeout=20):
    try:
        return subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout
    except (OSError, subprocess.SubprocessError):
        return ""


def alive(pid):
    try:
        os.kill(int(pid), 0)
        return True
    except PermissionError:
        return True
    except (OSError, ValueError):
        return False


def read(p):
    try:
        with open(p, encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except OSError:
        return ""


def commands(pids):
    """Each live pid's whole command line"""
    out = {}
    if pids:
        for line in sh(["ps", "-ww", "-o", "pid=,command=", "-p", ",".join(pids)]).splitlines():
            m = re.match(r"\s*(\d+)\s+(.*)$", line)
            if m:
                out[m.group(1)] = m.group(2)
    return out


def folders(pids):
    """Each pid's working folder"""
    out = {}
    if not pids:
        return out
    if sys.platform.startswith("linux"):
        for p in pids:
            try:
                out[p] = os.readlink("/proc/%s/cwd" % p)
            except OSError:
                pass
        return out
    pid = None
    for line in sh(["lsof", "-a", "-d", "cwd", "-Fpn", "-p", ",".join(pids)]).splitlines():
        if line.startswith("p"):
            pid = line[1:]
        elif line.startswith("n") and pid:
            out[pid] = line[1:]
    return out


def job_name(cwd, unnamed):
    """The work folder a job runs in: the checkout that holds its folder"""
    if not cwd:
        return ""
    d = cwd.rstrip("/")
    while d and d != "/":
        if os.path.exists(os.path.join(d, ".git")):
            break
        d = os.path.dirname(d)
    else:
        d = cwd.rstrip("/")
    if d in unnamed or d == "/":
        return ""
    return os.path.basename(d)[:MAX_TEXT]


SECRET = r"token|secret|passw(?:or)?d|pass|key|auth|credential|cookie|bearer|signature"


def no_secrets(c):
    """A command with no secret in it. A command line can carry one (a token
    in a variable, an option or an address), and this text leaves the
    machine, so each such value is masked whatever it is."""
    # NAME=value where the name says it is a secret, as a variable or an option
    c = re.sub(r"(?i)((?:^|[\s;&|(\"'])-{0,2}[\w.-]*(?:%s)[\w.-]*=)(\"[^\"]*\"|'[^']*'|\S+)" % SECRET, r"\1***", c)
    # --token value, -H "Authorization: ...", an option named for a secret
    c = re.sub(r"(?i)((?:^|\s)-{1,2}[\w-]*(?:%s)[\w-]*\s+)(\"[^\"]*\"|'[^']*'|\S+)" % SECRET, r"\1***", c)
    c = re.sub(r"(?i)(-H|--header)(\s+)(\"[^\"]*\"|'[^']*'|\S+)", r"\1\2***", c)
    c = re.sub(r"(?i)\b(bearer|basic)\s+[\w.~+/=-]{8,}", r"\1 ***", c)
    # user:password@ in an address
    c = re.sub(r"(\b[a-z][a-z0-9+.-]*://)[^/\s@]+@", r"\1***@", c)
    # what looks like a key whatever holds it: a long run of letters and digits
    c = re.sub(r"\b(?=[A-Za-z0-9_-]*\d)(?=[A-Za-z0-9_-]*[A-Za-z])[A-Za-z0-9_-]{32,}\b", "***", c)
    return c


def short_command(cmd, wrapper=None):
    """A command in its own words: no wrapper and its options, no shell
    around it, no start note, no folder paths, no secret"""
    c = no_secrets(cmd.strip())
    if wrapper:
        c = re.sub(r"^(\S+\s+)?\S*(?:%s)\s+((--say|--all|--slots[= ]\d+|--give-up \d+)\s+)*" % wrapper, "", c)
    c = re.sub(r"^(/bin/|/usr/bin/)?(ba|z)?sh\s+-c\s+", "", c)
    if len(c) > 1 and c[0] == c[-1] and c[0] in "'\"":
        c = c[1:-1]
    c = re.sub(r"^echo\s+\"started[^;]*;\s*", "", c)
    # a folder path goes, the file's own name stays; an address is no path
    c = re.sub(r"(?<![\w.~:/-])~?(?:/[\w.@+~-]+)+/(?=[\w.@+~-])", "", c)
    c = re.sub(r"\s+", " ", c).strip()
    return (c or "job")[:90]


def train_of(cmd, conf):
    """A merge train's name and pull requests from a job's command, or None.
    Its pull requests are only what is certain: the numbers right after
    --merge, else the train's .prs file, else the numbers in the train's own
    name (train-1009-1005.sh). A script's other numbers are not guessed at."""
    if not conf or not conf.get("match") or not re.search(conf["match"], cmd):
        return None
    m = re.search(r"train-([\w-]+?)(?:-run)?\.(?:sh|prs)\b", cmd)
    name = m.group(1) if m else ""
    after = re.search(r"--merge((?:\s+\d+)+)(?!\S)", cmd)
    prs = [int(x) for x in after.group(1).split()] if after else []
    if not prs and name:
        for d in conf.get("scripts", []):
            listed = read(os.path.join(path(d), "train-%s.prs" % name))
            if listed:
                prs = [int(x) for x in re.findall(r"\d+", listed)]
                break
    if not prs and name:
        prs = [int(x) for x in name.split("-") if re.match(r"\d{2,6}$", x)]
    seen = []
    for n in prs:
        if n not in seen:
            seen.append(n)
    return {"name": name, "prs": seen[:MAX_PRS]}


def collect_slots(conf, trains_conf, unnamed, now):
    """The build slots' lane and, from the same jobs, the trains' lane"""
    wrapper = conf.get("wrapper")
    held = {}
    locks = [path(p) for p in conf.get("locks", [])]
    for d in locks:
        pid = read(os.path.join(d, "pid"))
        if not pid.isdigit() or not alive(pid):
            continue
        j = held.setdefault(pid, {"what": read(os.path.join(d, "what")), "slots": 0, "since": now})
        j["slots"] += 1
        try:
            j["since"] = min(j["since"], os.path.getmtime(os.path.join(d, "pid")))
        except OSError:
            pass
    tickets = []
    q = path(conf["queue"]) if conf.get("queue") else ""
    if q and os.path.isdir(q):
        for t in os.listdir(q):
            m = re.match(r"(\d+)\.(\d+)$", t)
            if not m or not alive(m.group(2)) or m.group(2) in held:
                continue
            n = read(os.path.join(q, t, "n"))
            try:
                since = os.path.getmtime(os.path.join(q, t))
            except OSError:
                since = now
            tickets.append({"pid": m.group(2), "order": (int(m.group(1)), int(m.group(2))), "slots": int(n) if n.isdigit() and int(n) > 0 else 1, "since": since})
    tickets.sort(key=lambda t: t["order"])
    pids = list(held) + [t["pid"] for t in tickets]
    cmds = commands(pids)
    if wrapper:
        # A slot or a ticket is its wrapper's own process. A pid that is some
        # other program now (the number was given again after the job ended)
        # is not that job, and its command is nobody's to report
        mine = {p for p in pids if re.search(wrapper, cmds.get(p, ""))}
        held = {p: j for p, j in held.items() if p in mine}
        tickets = [t for t in tickets if t["pid"] in mine]
        pids = [p for p in pids if p in mine]
    cwds = folders(pids)
    running, waiting, rails_run, rails_wait = [], [], [], []

    def row(pid, what, slots, since, into, rails):
        full = cmds.get(pid, what)
        who = job_name(cwds.get(pid, ""), unnamed)
        tr = train_of(full, trains_conf) or train_of(what, trains_conf)
        r = {"what": short_command(what, wrapper), "who": who, "since": int(since * 1000), "slots": min(64, slots)}
        if tr:
            r["what"] = ("merge train " + tr["name"]).strip()
            rails.append({"what": ("Train " + tr["name"]).strip(), "who": who, "since": r["since"], "prs": tr["prs"]})
        into.append(r)

    for pid, j in held.items():
        row(pid, j["what"] or cmds.get(pid, ""), j["slots"], j["since"], running, rails_run)
    for t in tickets:
        row(t["pid"], cmds.get(t["pid"], ""), t["slots"], t["since"], waiting, rails_wait)
    busy = sum(r["slots"] for r in running)
    lane = {"name": conf.get("name", "Build slots"), "kind": "build", "slots": len(locks), "free": max(0, len(locks) - busy), "running": running, "waiting": waiting}
    lanes = [cut(lane)]
    if trains_conf:
        lanes.append(cut({"name": trains_conf.get("name", "Merge trains"), "kind": "train", "running": rails_run, "waiting": rails_wait}))
    return lanes


def cut(lane):
    """A lane inside the Board's limit: the oldest waiting rows, with the count of all"""
    room = max(0, MAX_ROWS - len(lane["running"]))
    lane["running"] = lane["running"][:MAX_ROWS]
    if len(lane["waiting"]) > room:
        lane["waiting_total"] = len(lane["waiting"])
        lane["waiting"] = lane["waiting"][:room]
    return lane


def collect_locks(conf, now):
    lanes = []
    for l in conf:
        d = path(l.get("path", ""))
        if not os.path.isdir(os.path.dirname(d)):
            continue
        pid = read(os.path.join(d, "pid"))
        used = os.path.isdir(d) and (not pid.isdigit() or alive(pid))
        lane = {"name": str(l.get("name", os.path.basename(d)))[:MAX_TEXT], "kind": "device", "free": 0 if used else 1, "running": [], "waiting": []}
        if used:
            lane["running"].append({"what": short_command(read(os.path.join(d, "what")) or "in use"), "who": no_secrets(read(os.path.join(d, "who")))[:MAX_TEXT], "since": int(os.path.getmtime(d) * 1000)})
        lanes.append(lane)
    return lanes


def collect_gauges(conf, cache, now):
    g = {}
    if conf.get("disk"):
        try:
            g["disk_free_gb"] = round(shutil.disk_usage(path(conf["disk"])).free / 1e9)
        except OSError:
            pass
    repo = path(conf["repo"]) if conf.get("repo") else ""
    if repo and os.path.isdir(repo):
        trees = [l[9:] for l in sh(["git", "-C", repo, "worktree", "list", "--porcelain"], 30).splitlines() if l.startswith("worktree ")]
        trees = [t for t in trees if t != repo and os.path.isdir(t)]
        g["folders"] = len(trees)
        # Each folder's status is a read of its whole tree: not each minute
        old = cache.get("folders") or {}
        if now - old.get("at", 0) < FOLDERS_EVERY and old.get("n") == len(trees):
            g["folders_changed"] = old["changed"]
        else:
            g["folders_changed"] = sum(1 for t in trees if sh(["git", "-C", t, "status", "--porcelain", "-uno"], 20).strip())
            cache["folders"] = {"at": now, "n": len(trees), "changed": g["folders_changed"]}
    return g


def collect_gates(conf, now):
    gates, flaky = [], []
    d = path(conf["records"]) if conf.get("records") else ""
    if d and os.path.isdir(d):
        recs = sorted((os.path.join(d, f) for f in os.listdir(d) if f.endswith(".json")), key=os.path.getmtime)[-MAX_GATES:]
        for f in recs:
            try:
                with open(f, encoding="utf-8") as h:
                    r = json.load(h)
            except (OSError, ValueError):
                continue
            if isinstance(r, dict) and "verdict" in r:
                gates.append({"at": int(os.path.getmtime(f) * 1000), "ok": str(r["verdict"]).lower() in PASSED, "prs": len(r.get("heads") or {})})
    reg = path(conf["failures"]) if conf.get("failures") else ""
    if reg and os.path.isfile(reg):
        since = time.strftime("%Y-%m-%d", time.gmtime(now - 86400 * int(conf.get("days", 7))))
        count = {}
        with open(reg, encoding="utf-8", errors="replace") as h:
            for line in h:
                p = line.rstrip("\n").split("\t")
                if len(p) > 2 and p[1][:10] >= since and re.match(r"[\w.-]{1,80}$", p[0]):
                    count[p[0]] = count.get(p[0], 0) + 1
        flaky = [{"check": c, "n": n} for c, n in sorted(count.items(), key=lambda x: -x[1])[:MAX_FLAKY]]
    return gates, flaky


def report(conf, now=None):
    now = now or time.time()
    unnamed = {path(p) for p in conf.get("unnamed", [])}
    cache_file = path(conf.get("cache", CACHE))
    try:
        with open(cache_file, encoding="utf-8") as h:
            cache = json.load(h)
    except (OSError, ValueError):
        cache = {}
    before = json.dumps(cache, sort_keys=True)
    out = {"lanes": []}
    if conf.get("slots"):
        out["lanes"] += collect_slots(conf["slots"], conf.get("trains"), unnamed, now)
    out["lanes"] += collect_locks(conf.get("locks", []), now)
    if conf.get("gauges"):
        out["gauges"] = collect_gauges(conf["gauges"], cache, now)
    if conf.get("gates"):
        out["gates"], out["flaky"] = collect_gates(conf["gates"], now)
    if json.dumps(cache, sort_keys=True) != before:
        try:
            os.makedirs(os.path.dirname(cache_file), exist_ok=True)
            with open(cache_file, "w", encoding="utf-8") as h:
                json.dump(cache, h)
        except OSError:
            pass
    return out


def send(conf, body):
    token = read(path(conf.get("token_file", "")))
    if not token:
        sys.exit("board-report: no token in %s (make one on the Control Room page: Add a machine)" % conf.get("token_file", "token_file"))
    url = conf.get("board", "https://zyperos.com").rstrip("/") + "/board/machine"
    req = urllib.request.Request(url, data=json.dumps(body).encode(), method="POST",
                                 headers={"Authorization": "Bearer " + token, "Content-Type": "application/json", "User-Agent": "zyperos-board-report"})
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            return json.load(r).get("ok") is True
    except urllib.error.HTTPError as e:
        try:
            why = json.load(e).get("error", "")
        except ValueError:
            why = ""
        sys.exit("board-report: the Board answered %d%s" % (e.code, ": " + why if why else ""))
    except (urllib.error.URLError, OSError, ValueError) as e:
        sys.exit("board-report: not sent: %s" % e)


def agent(config_file):
    copy = path(HOME_COPY)
    return os.path.expanduser("~/Library/LaunchAgents/%s.plist" % LABEL), copy, {
        # The system's Python where there is one: a path that an upgrade does not move
        "Label": LABEL, "ProgramArguments": ["/usr/bin/python3" if os.path.exists("/usr/bin/python3") else sys.executable, "-I", copy, "--config", config_file],
        "StartInterval": 60, "RunAtLoad": True, "ProcessType": "Background", "LowPriorityIO": True, "Nice": 10,
        "StandardErrorPath": os.path.expanduser("~/Library/Logs/zyperos-board-report.log")}


def install(config_file, show):
    if sys.platform != "darwin":
        sys.exit("board-report: --install is for macOS (launchd). Elsewhere, run it each minute with cron or a systemd timer.")
    plist, copy, body = agent(config_file)
    if show:
        sys.stdout.write(plistlib.dumps(body).decode())
        print("It would be written to %s, and this script copied to %s." % (plist, copy))
        return
    # A copy of its own, so a checkout that moves or changes branch does not stop it
    os.makedirs(os.path.dirname(copy), exist_ok=True)
    shutil.copyfile(os.path.abspath(__file__), copy)
    os.makedirs(os.path.dirname(plist), exist_ok=True)
    with open(plist, "wb") as h:
        plistlib.dump(body, h)
    dom = "gui/%d" % os.getuid()
    subprocess.run(["launchctl", "bootout", dom + "/" + LABEL], capture_output=True)
    r = subprocess.run(["launchctl", "bootstrap", dom, plist], capture_output=True, text=True)
    if r.returncode:
        sys.exit("board-report: launchctl: %s" % r.stderr.strip())
    print("Installed: it sends each minute. Its log: ~/Library/Logs/zyperos-board-report.log. Stop it with --uninstall.")


def uninstall():
    plist, copy, _ = agent("")
    subprocess.run(["launchctl", "bootout", "gui/%d/%s" % (os.getuid(), LABEL)], capture_output=True)
    for f in (plist, copy):
        try:
            os.remove(f)
        except OSError:
            pass
    print("Removed. The machine sends nothing now; the Control Room shows it as silent until you remove it there.")


def self_test():
    dead = subprocess.Popen([sys.executable, "-c", "pass"])
    dead.wait()
    me, gone = str(os.getpid()), str(dead.pid)
    with tempfile.TemporaryDirectory() as d:
        work = os.path.join(d, "work", "my-fix")
        os.makedirs(os.path.join(work, ".git"))
        os.makedirs(os.path.join(work, "sub"))
        locks = [os.path.join(d, "lock" + s) for s in ("", ".2", ".3", ".4")]
        for l, pid in zip(locks, (me, me, me, gone)):
            os.makedirs(l)
            open(os.path.join(l, "pid"), "w").write(pid)
            open(os.path.join(l, "what"), "w").write("sh -c echo \"started $(date +%T)\"; make preflight PREFLIGHT_BASE=origin/main")
        q = os.path.join(d, "lock.queue")
        for name, n in (("1797900000." + gone, "1"), ("2." + gone, "3"), ("junk", "1")):
            os.makedirs(os.path.join(q, name))
            open(os.path.join(q, name, "n"), "w").write(n)
        os.makedirs(os.path.join(d, "trains"))
        open(os.path.join(d, "trains", "train-g.prs"), "w").write("1101 1102\n")
        os.makedirs(os.path.join(d, "dev.lock"))
        rec = os.path.join(d, "records")
        os.makedirs(rec)
        json.dump({"verdict": "FAIL", "heads": {"1": "a", "2": "b"}}, open(os.path.join(rec, "a.json"), "w"))
        json.dump({"verdict": "pass", "heads": {"3": "c"}}, open(os.path.join(rec, "b.json"), "w"))
        os.utime(os.path.join(rec, "a.json"), (time.time() - 100, time.time() - 100))
        today = time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime())
        open(os.path.join(rec, "failures.tsv"), "w").write("check-a\t%s\tt\tmacOS\tx\ncheck-a\t%s\tt\tLinux\tx\ncheck-b\t%s\tt\tLinux\tx\ncheck-old\t2020-01-01T00:00Z\tt\tLinux\tx\n" % (today, today, today))
        conf = {"cache": os.path.join(d, "cache.json"), "unnamed": [os.path.join(d, "main")],
                "slots": {"locks": locks, "queue": q, "wrapper": r"heavy-lock\.sh|board-report\.py"}, "trains": {"match": r"merge-train\.py|train-[\w-]+\.sh", "scripts": [os.path.join(d, "trains")]},
                "locks": [{"name": "Handheld", "path": os.path.join(d, "dev.lock")}, {"name": "Free one", "path": os.path.join(d, "none.lock")}],
                "gauges": {"disk": d}, "gates": {"records": rec, "failures": os.path.join(rec, "failures.tsv")}}
        out = report(conf)
        build, rails, dev, free = out["lanes"]
        ok = [
            ("only the live pid's slots are reported, as one job", len(build["running"]) == 1 and build["running"][0]["slots"] == 3),
            ("the lane counts every slot folder", build["slots"] == 4 and build["free"] == 1),
            ("a job's command is cut to its own words", build["running"][0]["what"] == "make preflight PREFLIGHT_BASE=origin/main"),
            ("a ticket of a job that ended is left out", build["waiting"] == []),
            ("the trains lane is there, empty", rails["kind"] == "train" and rails["running"] == [] and rails["waiting"] == []),
            ("a lock folder that exists is in use, one that does not is free", dev["free"] == 0 and len(dev["running"]) == 1 and free["free"] == 1 and free["running"] == []),
            ("the gates are oldest first, with their verdicts", [g["ok"] for g in out["gates"]] == [False, True] and [g["prs"] for g in out["gates"]] == [2, 1]),
            ("the failure register counts the last days only", out["flaky"] == [{"check": "check-a", "n": 2}, {"check": "check-b", "n": 1}]),
            ("free disk is a number", isinstance(out["gauges"]["disk_free_gb"], int)),
            ("a job is named after its checkout, from any folder in it", job_name(os.path.join(work, "sub"), set()) == "my-fix"),
            ("a job in an unnamed folder has no name", job_name(os.path.join(d, "main"), {os.path.join(d, "main")}) == ""),
            ("the wrapper and its options are cut", short_command("/bin/sh /x/y/heavy-lock.sh --all --say sh -c 'echo \"started 10:00\"; make check-board'", r"heavy-lock\.sh") == "make check-board"),
            ("folder paths are cut", short_command("python3 /Users/me/work/tools/merge-train.py --merge 12 13") == "python3 merge-train.py --merge 12 13"),
            ("a train's pull requests come from its command", train_of("python3 tools/merge-train.py --merge 1009 1005", conf["trains"]) == {"name": "", "prs": [1009, 1005]}),
            ("not from an option's number", train_of("python3 -u tools/merge-train.py --merge --small 8 $(cat \"$1/train-g.prs\") sh /x/release-112/y", conf["trains"]) == {"name": "g", "prs": [1101, 1102]}),
            ("or from its own list", train_of("sh /x/train-g.sh", conf["trains"]) == {"name": "g", "prs": [1101, 1102]}),
            ("or from its name", train_of("bash /x/train-1009-1005-run.sh", conf["trains"]) == {"name": "1009-1005", "prs": [1009, 1005]}),
            ("and none when nothing says", train_of("sh /x/train-e.sh", conf["trains"]) == {"name": "e", "prs": []}),
            ("a job that is no train is none", train_of("make preflight", conf["trains"]) is None),
        ]
        other = dict(conf, slots=dict(conf["slots"], wrapper=r"no-such-wrapper"))
        ok.append(("a live pid that is not the wrapper's is no job", report(other)["lanes"][0]["running"] == []))
        for said, cmd, want in (
                ("a secret in a variable is masked", "GITHUB_TOKEN=ghp_abc123 make release", "GITHUB_TOKEN=*** make release"),
                ("and in an option with =", "tool --api-key=abc123 run", "tool --api-key=*** run"),
                ("and in an option's value", "tool --password hunter2 run", "tool --password *** run"),
                ("and in a header", "curl -H 'Authorization: Bearer abcdef123456' https://example.com/x", "curl -H *** https://example.com/x"),
                ("and in an address", "git fetch https://me:s3cret@example.com/r.git", "git fetch https://***@example.com/r.git"),
                ("and a long key anywhere", "run zbm_Ab3dEf6hIj9kLmNoPq2sTuVwXy5zAb3dEf6hIj9k now", "run *** now"),
                ("a plain setting stays", "make preflight PREFLIGHT_BASE=origin/main VERSION=1.1.2-rc.3", "make preflight PREFLIGHT_BASE=origin/main VERSION=1.1.2-rc.3"),
                ("a commit's name stays", "git checkout 937e975c0a1b2c3d", "git checkout 937e975c0a1b2c3d")):
            ok.append((said, short_command(cmd) == want))
        big = cut({"running": [{"what": "r"}], "waiting": [{"what": str(i)} for i in range(150)]})
        ok.append(("a long queue is cut to the oldest rows, with the count of all", len(big["waiting"]) == 99 and big["waiting_total"] == 150 and big["waiting"][0]["what"] == "0"))
        ok.append(("no path of this machine is in the report", "/Users/" not in json.dumps(out) and d not in json.dumps(out)))
    bad = [name for name, passed in ok if not passed]
    for name in bad:
        print("FAIL " + name)
    print("ok" if not bad else "%d of %d failed" % (len(bad), len(ok)))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description="This machine's queues, for the ZyperOS Board's Control Room.")
    ap.add_argument("--config", default=CONFIG, help="the config file (default %s)" % CONFIG)
    ap.add_argument("--print", action="store_true", dest="show", help="show the report and send nothing")
    ap.add_argument("--install", action="store_true", help="run it each minute with launchd (with --print: show the agent, change nothing)")
    ap.add_argument("--uninstall", action="store_true", help="remove the launchd agent")
    ap.add_argument("--self-test", action="store_true", help="check the script itself, on folders of its own")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.uninstall:
        return uninstall()
    config_file = path(a.config)
    if a.install:
        return install(config_file, a.show)
    try:
        with open(config_file, encoding="utf-8") as h:
            conf = json.load(h)
    except OSError:
        sys.exit("board-report: no config at %s. This file's first lines say what goes in it." % config_file)
    except ValueError as e:
        sys.exit("board-report: %s is not JSON: %s" % (config_file, e))
    body = report(conf)
    if a.show:
        print(json.dumps(body, indent=1))
        return 0
    return 0 if send(conf, body) else 1


if __name__ == "__main__":
    sys.exit(main())
