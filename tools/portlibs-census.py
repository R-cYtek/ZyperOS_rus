#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Which libraries PortMaster's ports load that an image does not have.

    python3 tools/portlibs-census.py [--armhf] LIBS [CACHE]
    python3 tools/portlibs-census.py --write [CACHE]

LIBS: a built root folder (plastron's target/), or a file with the names in
its /lib and /usr/lib, one a line. With --armhf use the joined image's
/usr/lib32 or a file listing just its 32-bit libraries. A separate cache
keeps a rejected ELF class in one run from hiding it in the other.
CACHE: a folder kept between runs
(build-native/portlibs-census), so a second run reads only new files.

--write instead writes what the ports ask of any system, whoever has it, into
plastron's board/zyperos/ports-asked.txt. The word beside a library there
(what is done about it) is kept, and a library that is new gets "?", which
make check-portlibs refuses until somebody has decided. Run it before each
release: that is how a port that needs a new library is found here and not
by a player.

By hand, before a library is added to plastron's
board/zyperos/ports-libs.txt: a tester's log names the first library one
port stops at, this names every one for every port. It needs the network and
is no part of make check. Nothing is run and no port is downloaded whole:
the file names come from a clone of PortMaster-New with no files in it, and
of each file that may be a program or a library only the parts that say what
it loads are read (the ELF header, PT_DYNAMIC and its strings).

Each program of the selected architecture is followed through the libraries its port carries, as
the loader does; a library neither the port nor LIBS has is counted once a
port. A program with a RUNPATH elsewhere, a library loaded by name
(dlopen), a runtime's own (Mono, Java, Westonpack), a program inside an
archive the port unpacks at its first start (Minetest's data.tar.gz) and a
port outside that repository are not seen: a list of ports at risk, and each
one's log has the last word.
"""
import collections
import concurrent.futures
import json
import os
import re
import struct
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

REPO = "https://github.com/PortsMaster/PortMaster-New"
RAW = "https://raw.githubusercontent.com/PortsMaster/PortMaster-New/%s/"
# Other systems' files, and Android's, which the so-loader ports carry
OTHER = re.compile(r"x86|armhf|arm32|i386|armeabi|\.armv7|android|arm64-v8a", re.I)
NAMED = re.compile(r"\.so(\.|$)|aarch64|arm64", re.I)
ASKED = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                     "plastron/buildroot/board/zyperos/ports-asked.txt")


def candidates(clone, armhf=False):
    """{blob: [(port, path)]} of the files that may be programs or libraries"""
    # box86 is itself an ARM program. Only skip architecture components,
    # never a substring in a game or executable name.
    other = re.compile(r"(?:^|[/._-])(?:x86(?:_64)?|aarch64|arm64|i386|armeabi|android)(?=$|[/._-])",
                       re.I) if armhf else OTHER
    named = re.compile(r"\.so(\.|$)|armhf|arm32|armv7", re.I) if armhf else NAMED
    out = collections.defaultdict(list)
    tree = subprocess.run(["git", "-C", clone, "ls-tree", "-r", "-z", "HEAD", "ports"],
                          check=True, capture_output=True).stdout.decode("utf-8", "replace")
    for entry in tree.split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t", 1)
        mode, _, blob = meta.split()
        base = path.rsplit("/", 1)[-1]
        if mode == "120000" or path.count("/") < 2 or other.search(path):
            continue
        if named.search(base) or "." not in base or ("/bin/" in path and mode == "100755"):
            out[blob].append((path.split("/")[1], path))
    return out


def part(url, start, end):
    if end <= start:
        return b""
    req = urllib.request.Request(url, headers={"Range": "bytes=%d-%d" % (start, end - 1)})
    try:
        with urllib.request.urlopen(req, timeout=60) as f:
            if f.status == 200 and start == 0:
                return f.read(end)
            span = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", f.headers.get("Content-Range", ""))
            if f.status != 206 or not span:
                raise OSError("server did not return a byte range")
            first, last, size = map(int, span.groups())
            if first != start or last + 1 != min(end, size) or (start and last + 1 != end):
                raise OSError("wrong file range: " + span.group())
            data = f.read(last + 2 - first)
            if len(data) != last + 1 - first:
                raise OSError("incomplete range: " + span.group())
            return data
    except urllib.error.HTTPError as e:
        if e.code == 416 and start == 0 and e.headers.get("Content-Range") == "bytes */0":
            return b""
        raise


def loads(url, armhf=False):
    """Read only the requested ARM ABI. Generic names such as gmloader occur in both."""
    head = part(url, 0, 4096)
    if armhf:
        if len(head) < 52 or head[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", head, 18)[0] != 40:
            return {}
        # ARM EABI5 hardware floating point. Android and soft-float objects
        # cannot satisfy dependencies of the port's hard-float loader.
        if struct.unpack_from("<I", head, 36)[0] & 0xff000600 != 0x05000400:
            return {}
        phoff, = struct.unpack_from("<I", head, 28)
        size, count = struct.unpack_from("<HH", head, 42)
        segment, dynamic_entry = struct.Struct("<IIIIII8x"), struct.Struct("<iI")
    else:
        if len(head) < 64 or head[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", head, 18)[0] != 183:
            return {}
        phoff, = struct.unpack_from("<Q", head, 32)
        size, count = struct.unpack_from("<HH", head, 54)
        segment, dynamic_entry = struct.Struct("<IIQQQQ16x"), struct.Struct("<qQ")
    if size != segment.size or not count or count == 0xffff:
        return {}
    if phoff + size * count > len(head):
        # The table is not necessarily adjacent to the file header.
        head = part(url, phoff, phoff + size * count)
        phoff = 0
    segments, dynamic, program = [], None, False
    for i in range(count):
        fields = segment.unpack_from(head, phoff + i * size)
        if armhf:
            kind, offset, vaddr, _, filesz, _ = fields
        else:
            kind, _, offset, vaddr, _, filesz = fields
        if kind == 1:
            segments.append((vaddr, offset, filesz))
        elif kind == 2:
            dynamic = (offset, filesz)
        elif kind == 3:
            program = True
    if not dynamic:
        return {"needed": [], "soname": None, "program": program}
    tags = collections.defaultdict(list)
    data = part(url, dynamic[0], sum(dynamic))
    if len(data) != dynamic[1]:
        raise ValueError("truncated dynamic table")
    for tag, value in dynamic_entry.iter_unpack(data):
        if tag == 0:
            break
        tags[tag].append(value)
    at = next((tags[5][0] - v + o for v, o, n in segments if v <= tags[5][0] < v + n), None)
    if at is None:
        return {}
    strings = part(url, at, at + tags[10][0])

    def name(offset):
        return strings[offset:strings.index(b"\0", offset)].decode("utf-8", "replace")
    return {"needed": [name(v) for v in tags[1]], "soname": name(tags[14][0]) if tags[14] else None,
            "program": program}


def image(libs, armhf=False):
    if not os.path.isdir(libs):
        with open(libs) as f:
            return set(f.read().split())
    dirs = ("usr/lib32",) if armhf else ("lib", "usr/lib")
    return {n for d in dirs if os.path.isdir(os.path.join(libs, d))
            for n in os.listdir(os.path.join(libs, d)) if ".so" in n}


def missing(files, have):
    """What a port's programs load, through what it carries, and nobody has"""
    carried, out = {}, set()
    for path, elf in files:
        carried[path.rsplit("/", 1)[-1]] = elf
        if elf["soname"]:
            carried.setdefault(elf["soname"], elf)
    for path, elf in files:
        if not elf["program"] or ".so" in path.rsplit("/", 1)[-1]:
            continue
        seen, todo = set(), list(elf["needed"])
        while todo:
            lib = todo.pop()
            if lib in seen:
                continue
            seen.add(lib)
            if lib in carried:
                todo += carried[lib]["needed"]
            elif lib not in have:
                out.add(lib)
    return out


def write_asked(ports, path=ASKED):
    """ports-asked.txt again: its words kept, the ports' libraries as they are now"""
    with open(path, encoding="utf-8") as f:
        old = f.read().splitlines()
    words = {x.split()[0]: x.split()[1] for x in old if x.strip() and not x.startswith("#")}
    asks = collections.defaultdict(set)
    for port, found in ports.items():
        for lib in missing(found, ()):
            asks[lib].add(port)
    rows = ["%-26s %-10s %4d  %s" % (lib, words.get(lib, "?"), len(who),
                                     " ".join(sorted(who)[:4]) + (" ..." if len(who) > 4 else ""))
            for lib, who in sorted(asks.items(), key=lambda x: (-len(x[1]), x[0]))]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join([x for x in old if x.startswith("#")] + rows) + "\n")
    new, gone = sorted(set(asks) - set(words)), sorted(set(words) - set(asks))
    print("%d libraries asked for by %d ports; new: %s; asked for no more: %s"
          % (len(asks), len(set().union(*asks.values())), " ".join(new) or "none", " ".join(gone) or "none"))


def main():
    args = sys.argv[1:]
    armhf = args[:1] == ["--armhf"]
    if armhf:
        args = args[1:]
    if len(args) not in (1, 2) or (armhf and args[0] == "--write"):
        sys.exit(__doc__)
    write = args[0] == "--write"
    have = set() if write else image(args[0], armhf)
    if not have and not write:
        sys.exit("portlibs-census: no library in " + args[0])
    cache = args[1] if len(args) == 2 else "build-native/portlibs-census"
    clone, known = os.path.join(cache, "PortMaster-New"), os.path.join(cache, "armhf.json" if armhf else "elf.json")
    os.makedirs(cache, exist_ok=True)
    if os.path.isdir(clone):
        subprocess.run(["git", "-C", clone, "fetch", "-q", "--depth", "1", "origin", "HEAD"], check=True)
        subprocess.run(["git", "-C", clone, "update-ref", "--no-deref", "HEAD", "FETCH_HEAD"], check=True)
    else:
        subprocess.run(["git", "clone", "-q", "--depth", "1", "--filter=blob:none", "--no-checkout",
                        REPO, clone], check=True)
    head = subprocess.run(["git", "-C", clone, "rev-parse", "HEAD"], check=True, capture_output=True,
                          text=True).stdout.strip()
    elfs = {}
    if os.path.exists(known):
        with open(known) as f:
            elfs = json.load(f)
    files = candidates(clone, armhf)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(16) as pool:
        jobs = {pool.submit(loads, RAW % head + urllib.parse.quote(places[0][1]), armhf): blob
                for blob, places in files.items() if blob not in elfs}
        for job in concurrent.futures.as_completed(jobs):
            try:
                elfs[jobs[job]] = job.result()
            except (OSError, struct.error, ValueError, IndexError) as e:
                failed += 1
                print("portlibs-census: %s: %s" % (files[jobs[job]][0][1], e), file=sys.stderr)
    with open(known, "w") as f:
        json.dump(elfs, f)
    ports = collections.defaultdict(list)
    for blob, places in files.items():
        if elfs.get(blob):
            for port, path in places:
                ports[port].append((path, elfs[blob]))
    if write:
        if failed:
            sys.exit("portlibs-census: %d files could not be read, %s left as it was" % (failed, ASKED))
        return write_asked(ports)
    lacks = collections.defaultdict(set)
    for port, found in ports.items():
        for lib in missing(found, have):
            lacks[lib].add(port)
    for lib, who in sorted(lacks.items(), key=lambda x: (-len(x[1]), x[0])):
        names = sorted(who)
        print("%-28s %3d  %s" % (lib, len(names), " ".join(names[:8]) + (" ..." if len(names) > 8 else "")))
    print("%d of %d ports with an %s program of their own lack a library (%d files could not be read)"
          % (len(set().union(*lacks.values())), sum(any(e["program"] for _, e in f) for f in ports.values()),
             "armhf" if armhf else "arm64", failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
