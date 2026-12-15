#!/usr/bin/env python3
"""A stand-in for Syncthing, for tools/syncd-check.c: the launcher starts it
as it starts Syncthing (src/syncd.c: "$0 serve --home=... > log"), and it
answers the REST calls Sync makes on STGUIADDRESS with STGUIAPIKEY, as
Syncthing 2.2.0 answers them, and writes each call it was given, a line
each, to $ZYPEROS_SYNC_FAKE_LOG, so the check can say what the launcher
asked. It knows one other device, which it says is connected and which
nobody confirmed (the check holds the folders away from it).

As Syncthing does, a change of its config is answered only once the config
is saved: ZYPEROS_SYNC_FAKE_SAVE_MS long (Syncthing writes config.xml to
the card and syncs it at every change; tens to hundreds of ms on a
handheld's card). What it hears on the Wi-Fi and the devices asking to
connect come from the JSON file $ZYPEROS_SYNC_FAKE_WORLD, read at each
request ({"discovery": {...}, "pending": {...}, "connected": [...]}, as
Syncthing's /rest/system/discovery and /rest/cluster/pending/devices answer,
and the devices it says are connected). With
ZYPEROS_SYNC_FAKE_FAIL=1 it ends at once, as a Syncthing that cannot start.

The Bios folder's files on the other devices are the world's "bios_global"
({"name": {"size": ..., "modTime": ..., "blocksHash": ...}}), as
/rest/db/browse and /rest/db/file answer for it; as the folder is sent, the
.stignore Sync wrote in it is noted ("STIGNORE <its lines>"), what
Syncthing would read at its first scan.

The world's "case_clash" is one game's folder spelled in two cases
({"folder", "root", "local", "remote", "file", "local_time",
"remote_time"}): while the card has it as "local" (its own spelling), the
folder needs two files it cannot take (its summary "syncing", 2 files, 99%)
and a FolderErrors event names the other spelling's file, as Syncthing
2.2.0 reports it; once the card has it as "remote", nothing is needed.
/rest/db/file gives each spelling's global time.

The card's free space is the world's "free_mb" of "total_mb" (720 of 118000,
a full game card, by default): as Syncthing does, every folder is in error
("insufficient space on disk for database") while the free space is under
minHomeDiskFree, which is 1 % until it is set (in % of the card, or in MB),
told by a StateChanged event as it goes in and out. The world's
"seed_folders" are the folders a config made before already has.

Standard library only.
"""
import json
import os
import sys
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

KEY = os.environ.get("STGUIAPIKEY", "")
ADDR = urllib.parse.urlparse(os.environ.get("STGUIADDRESS", "http://127.0.0.1:8384"))
LOG = os.environ.get("ZYPEROS_SYNC_FAKE_LOG", "/dev/null")
WORLD = os.environ.get("ZYPEROS_SYNC_FAKE_WORLD", "")
SAVE_S = int(os.environ.get("ZYPEROS_SYNC_FAKE_SAVE_MS", "0") or 0) / 1000.0
SELF = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
OTHER = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"

devices = {SELF: {"deviceID": SELF, "name": ""},
           OTHER: {"deviceID": OTHER, "name": "Not Confirmed"}}
folders = {}
gone_pending = set()
options = {"minHomeDiskFree": {"value": 1, "unit": "%"}}
events = []
state = {}


def note(line):
    with open(LOG, "a") as f:
        f.write(line + "\n")


def world(part):
    try:
        with open(WORLD) as f:
            return json.load(f).get(part, {})
    except (OSError, ValueError):
        return {}


def saved():
    """A config change: answered once it is on the card"""
    if SAVE_S:
        time.sleep(SAVE_S)
    health()


def case_state():
    """One game's folder in two cases (the world's "case_clash")"""
    c = world("case_clash")
    if not c or c.get("folder") not in folders:
        return
    parent = os.path.join(c["root"], os.path.dirname(c["local"]))
    try:
        names = os.listdir(parent)
    except OSError:
        return
    clash = os.path.basename(c["local"]) in names
    if state.get("#case") == clash:
        return
    state["#case"] = clash
    fid = c["folder"]
    if clash and not state.get("#case_met"):
        # the other device, met: what moves is between the two
        state["#case_met"] = True
        events.append({"id": len(events) + 1, "type": "DeviceConnected", "data": {"id": OTHER}})
    if clash:
        events.append({"id": len(events) + 1, "type": "FolderErrors", "data": {"folder": fid, "errors": [
            {"path": c["remote"] + "/" + c["file"],
             "error": 'syncing: remote "%s" uses different upper or lowercase characters than local "%s"; '
                      'change the casing on either side to match the other' % (c["remote"], c["local"])}]}})
    events.append({"id": len(events) + 1, "type": "StateChanged",
                   "data": {"folder": fid, "from": "idle" if clash else "syncing", "to": "syncing" if clash else "idle"}})
    events.append({"id": len(events) + 1, "type": "FolderSummary", "data": {"folder": fid, "summary": {
        "state": "syncing" if clash else "idle", "needFiles": 2 if clash else 0, "needBytes": 12288 if clash else 0,
        "globalBytes": 1228800, "globalFiles": 100}}})


def health():
    """Each folder's state, as Syncthing's health check sets it"""
    free = float(world("free_mb") or 720)
    total = float(world("total_mb") or 118000)
    need = options.get("minHomeDiskFree") or {"value": 1, "unit": "%"}
    if need.get("unit") == "%":
        pct = free / total * 100
        bad = pct < need["value"]
        why = "current %.2f %% < required %s %%" % (pct, need["value"])
    else:
        bad = free < need["value"]
        why = "current %.1f MB < required %s MB" % (free, need["value"])
    stuck = world("scan_stuck") or ""
    for fid in folders:
        to = "error" if bad else "idle"
        if state.get(fid) != to:
            state[fid] = to
            data = {"folder": fid, "from": "idle", "to": to}
            if bad:
                data["error"] = "insufficient space on disk for database (/card/sync/index-v2): " + why
            events.append({"id": len(events) + 1, "type": "StateChanged", "data": data})
            # its whole state after, as Syncthing's summary service sends it
            events.append({"id": len(events) + 1, "type": "FolderSummary",
                           "data": {"folder": fid, "summary": {"state": to, "needFiles": 0, "needBytes": 0,
                                                               "globalBytes": 0, "globalFiles": 0,
                                                               "error": data.get("error", "")}}})
        # A scan whose end the events lost (the world's "scan_stuck"): the
        # folder said scanning, then only its summary says idle
        if fid == stuck and state.get(fid + "#stuck") is None:
            state[fid + "#stuck"] = 1
            events.append({"id": len(events) + 1, "type": "StateChanged",
                           "data": {"folder": fid, "from": "idle", "to": "scanning"}})
            events.append({"id": len(events) + 1, "type": "FolderSummary",
                           "data": {"folder": fid, "summary": {"state": "idle", "needFiles": 0, "needBytes": 0,
                                                               "globalBytes": 0, "globalFiles": 0}}})


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, body=None):
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def handle_any(self, method):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n).decode() if n else ""
        if self.headers.get("X-API-Key") != KEY:
            return self.answer(403)
        u = urllib.parse.urlparse(self.path)
        p, q = u.path, urllib.parse.parse_qs(u.query)
        note(f"{method} {self.path} {body}")
        if p == "/rest/system/status":
            return self.answer(200, {"myID": SELF})
        if p == "/rest/config/devices" and method == "GET":
            return self.answer(200, list(devices.values()))
        if p.startswith("/rest/config/devices/"):
            did = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method in ("PUT", "PATCH"):
                devices.setdefault(did, {"deviceID": did}).update(json.loads(body or "{}"))
                gone_pending.add(did)
            elif method == "DELETE":
                # taken out: it may ask again
                devices.pop(did, None)
                gone_pending.discard(did)
            saved()
            return self.answer(200)
        if p == "/rest/config/options":
            if method in ("PATCH", "PUT"):
                options.update(json.loads(body or "{}"))
            saved()
            return self.answer(200, options if method == "GET" else None)
        if p == "/rest/config/folders" and method == "GET":
            return self.answer(200, list(folders.values()))
        if p == "/rest/config/folders" and method == "PUT":
            folders.clear()
            for f in json.loads(body):
                folders[f["id"]] = f
                if f["id"] == "zyperos-bios":
                    try:
                        with open(os.path.join(f["path"], ".stignore")) as ign:
                            note("STIGNORE " + ign.read().replace("\n", "|"))
                    except OSError:
                        note("STIGNORE none")
            saved()
            return self.answer(200)
        if p.startswith("/rest/config/folders/"):
            fid = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method == "PUT":
                folders[fid] = json.loads(body)
            elif method == "DELETE":
                folders.pop(fid, None)
            saved()
            return self.answer(200)
        if p == "/rest/system/connections":
            conns = {OTHER: {"connected": True}}
            for d in world("connected") or []:
                conns[d] = {"connected": True}
            return self.answer(200, {"connections": conns})
        if p == "/rest/stats/device":
            return self.answer(200, {})
        if p == "/rest/events":
            since = int((q.get("since") or ["0"])[0])
            health()
            case_state()
            return self.answer(200, [e for e in events if e["id"] > since])
        if p == "/rest/system/discovery":
            return self.answer(200, world("discovery"))
        if p == "/rest/cluster/pending/devices":
            if method == "DELETE":
                gone_pending.update(q.get("device", []))
                return self.answer(200)
            return self.answer(200, {k: v for k, v in world("pending").items()
                                     if k not in gone_pending and k not in devices})
        if p.startswith("/rest/cluster/pending/"):
            return self.answer(200, {})
        if p == "/rest/db/browse" and q.get("folder") == ["zyperos-bios"]:
            g = world("bios_global") or {}
            return self.answer(200, [{"name": k, "size": v["size"], "modTime": v.get("modTime", "2026-12-01T10:00:00Z"),
                                      "type": "FILE_INFO_TYPE_FILE"} for k, v in g.items()])
        if p == "/rest/db/file" and q.get("folder") == ["zyperos-bios"]:
            g = (world("bios_global") or {}).get((q.get("file") or [""])[0])
            if not g:
                return self.answer(404)
            return self.answer(200, {"global": dict(g, deleted=False), "local": {}, "availability": []})
        c = world("case_clash")
        if p == "/rest/db/file" and c and q.get("folder") == [c.get("folder")]:
            f = (q.get("file") or [""])[0]
            for k in ("local", "remote"):
                if f == c[k]:
                    return self.answer(200, {"global": {"name": f, "modified": c[k + "_time"], "deleted": False},
                                             "local": {}, "availability": []})
            return self.answer(404)
        if p == "/rest/db/completion":
            return self.answer(200, {"completion": 100, "needItems": 0, "needDeletes": 0,
                                     "needBytes": 0, "globalBytes": 0, "remoteState": "valid"})
        if p == "/rest/system/shutdown":
            self.answer(200)
            os._exit(0)
        return self.answer(200, {})

    def do_GET(self): self.handle_any("GET")
    def do_POST(self): self.handle_any("POST")
    def do_PUT(self): self.handle_any("PUT")
    def do_PATCH(self): self.handle_any("PATCH")
    def do_DELETE(self): self.handle_any("DELETE")


note("STARTED " + " ".join(sys.argv[1:2]))
for f in world("seed_folders") or []:
    folders[f["id"]] = f
if os.environ.get("ZYPEROS_SYNC_FAKE_FAIL") == "1":
    sys.exit(1)
HTTPServer((ADDR.hostname, ADDR.port), Handler).serve_forever()
