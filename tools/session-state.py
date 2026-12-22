#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Keep one small state file for each Claude Code session that works on ZyperOS.

Claude Code runs this as a hook (portal/README.md, "Sessions", says how). Each run reads
the hook's JSON on stdin, updates ~/Library/Caches/ZyperOS/sessions/<id>.json and
ends. It prints nothing and always exits 0, so it can never change or stop a
session. The machine's reporter (tools/board-report.py) sends these files to the
Board, where the Control Room shows what every session does and which ones wait
for a person.

Only sessions inside the folders named in ~/.config/zyperos/session-state.json
({"roots": ["/path/to/a/checkout", ...]}) get a file. With no config, nothing is
written. The prompt a person types is never stored. "transcript" and "_seen_s"
are for this machine only: the reporter does not send them.

    python3 tools/session-state.py --self-test   check the script itself

States:
  working  a turn runs
  waits    the session asked a person something (a question, a permission, or
           the question at the end of a turn)
  idle     the turn ended and nothing is asked
  ended    the session closed
"""
import fcntl
import json
import os
import re
import sys
import time

VERSION = 1
HEARTBEAT_S = 60          # a working session rewrites its file at most this often
MAX_STDIN = 4 * 1024 * 1024

# Tools whose call is a question to a person. The value says where the text is.
WRAP_UP = re.compile(r"(^|__)wrap_up$")
ASK = "AskUserQuestion"

WAIT_NOTES = {
    "permission_prompt": "permission",
    "elicitation_dialog": "form",
    "elicitation_url_dialog": "form",
    "agent_needs_input": "question",
}


def now():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def clip(v, n):
    if not isinstance(v, str):
        return ""
    v = " ".join(v.split())
    return v if len(v) <= n else v[: n - 1].rstrip() + "\u2026"


def home_path(*parts):
    return os.path.join(os.path.expanduser("~"), *parts)


def sessions_dir():
    return os.environ.get("ZYPEROS_SESSIONS_DIR") or home_path(
        "Library", "Caches", "ZyperOS", "sessions"
    )


def load_roots():
    path = os.environ.get("ZYPEROS_SESSION_STATE_CONFIG") or home_path(
        ".config", "zyperos", "session-state.json"
    )
    try:
        with open(path, encoding="utf-8") as f:
            roots = json.load(f).get("roots")
    except (OSError, ValueError, AttributeError):
        return []
    out = []
    for r in roots if isinstance(roots, list) else []:
        if isinstance(r, str) and r.startswith(("/", "~")):
            out.append(os.path.realpath(os.path.expanduser(r)))
    return out


def root_of(cwd, roots):
    """The configured folder that holds cwd, or None."""
    try:
        real = os.path.realpath(cwd)
    except (OSError, ValueError):
        return None
    for r in roots:
        if real == r or real.startswith(r.rstrip("/") + "/"):
            return r
    return None


def git_branch(cwd):
    """The branch of the checkout that holds cwd, read from its files (no git run)."""
    d = cwd
    for _ in range(40):
        dot = os.path.join(d, ".git")
        try:
            if os.path.isdir(dot):
                head = os.path.join(dot, "HEAD")
            elif os.path.isfile(dot):
                with open(dot, encoding="utf-8") as f:
                    line = f.readline().strip()
                if not line.startswith("gitdir:"):
                    return ""
                gd = line[len("gitdir:"):].strip()
                head = os.path.join(gd if os.path.isabs(gd) else os.path.join(d, gd), "HEAD")
            else:
                up = os.path.dirname(d)
                if up == d:
                    return ""
                d = up
                continue
            with open(head, encoding="utf-8") as f:
                ref = f.readline().strip()
        except OSError:
            return ""
        if ref.startswith("ref: refs/heads/"):
            return ref[len("ref: refs/heads/"):][:120]
        return ""  # a detached HEAD has no branch
    return ""


def question_of(tool_input):
    """The first question of an AskUserQuestion call, and its answers."""
    qs = tool_input.get("questions") if isinstance(tool_input, dict) else None
    q = qs[0] if isinstance(qs, list) and qs and isinstance(qs[0], dict) else {}
    labels = [
        clip(o.get("label"), 40)
        for o in (q.get("options") if isinstance(q.get("options"), list) else [])
        if isinstance(o, dict)
    ]
    return clip(q.get("question"), 200), [x for x in labels if x][:4]


def wrap_of(tool_input):
    """What a turn's closing call says: the recap, and the question if it has one."""
    if not isinstance(tool_input, dict):
        return {}
    labels = [
        clip(a.get("label") or a.get("action"), 40)
        for a in (tool_input.get("actions") if isinstance(tool_input.get("actions"), list) else [])
        if isinstance(a, dict)
    ]
    return {
        "recap": clip(tool_input.get("recap"), 400),
        "ask": clip(tool_input.get("ask"), 200),
        "answers": [x for x in labels if x][:4],
        "blocked": tool_input.get("blocked") is True,
    }


def set_state(st, state, why, t):
    if st.get("state") != state or st.get("why") != why:
        st["state"], st["why"], st["since"] = state, why, t


def clear_ask(st):
    st["ask"], st["answers"], st["blocked"] = "", [], False


def apply(st, ev, t):
    """Change st for one hook event. Returns False when the file needs no write."""
    name = ev.get("hook_event_name")
    title = clip(ev.get("session_title"), 120)
    if title:
        st["title"] = title

    if name == "SessionStart":
        # After a compaction the turn goes on; any other start waits for a prompt.
        if ev.get("source") != "compact" or not st.get("state"):
            clear_ask(st)
            set_state(st, "idle", "start", t)
        return True

    if name == "UserPromptSubmit":
        st["turns"] = int(st.get("turns") or 0) + 1
        st.pop("wrap", None)
        clear_ask(st)
        set_state(st, "working", "turn", t)
        return True

    if name == "PreToolUse":
        tool = ev.get("tool_name") or ""
        if tool == ASK:
            st["ask"], st["answers"] = question_of(ev.get("tool_input"))
            st["blocked"] = True
            set_state(st, "waits", "question", t)
            return True
        if WRAP_UP.search(tool):
            st["wrap"] = wrap_of(ev.get("tool_input"))  # used when the turn ends
            return True
        return False

    if name == "PostToolBatch":
        # Tools ran, so the session works: a question was answered, a permission
        # was given, or a turn that the app started goes on.
        fresh = st.get("state") == "working" and st.get("_seen_s", 0) > time.time() - HEARTBEAT_S
        if fresh:
            return False
        if st.get("state") != "working":
            clear_ask(st)
        set_state(st, "working", "turn", t)
        return True

    if name == "Notification":
        why = WAIT_NOTES.get(ev.get("notification_type"))
        if not why or st.get("state") == "waits":
            return False
        st["ask"], st["answers"], st["blocked"] = clip(ev.get("message"), 200), [], True
        set_state(st, "waits", why, t)
        return True

    if name == "Stop":
        wrap = st.pop("wrap", None) or {}
        recap = wrap.get("recap") or clip(ev.get("last_assistant_message"), 400)
        if recap:
            st["recap"] = recap
        bg = ev.get("background_tasks")
        st["background"] = len(bg) if isinstance(bg, list) else 0
        if wrap.get("ask"):
            st["ask"], st["answers"], st["blocked"] = wrap["ask"], wrap["answers"], wrap["blocked"]
            set_state(st, "waits", "answer", t)
        else:
            clear_ask(st)
            set_state(st, "idle", "turn_end", t)
        return True

    if name == "StopFailure":
        clear_ask(st)
        st["recap"] = clip("The turn stopped on an error: %s" % (ev.get("error") or "unknown"), 400)
        set_state(st, "idle", "error", t)
        return True

    if name == "SessionEnd":
        st.pop("wrap", None)
        set_state(st, "ended", clip(ev.get("reason"), 40) or "end", t)
        return True

    return False


def run(ev):
    sid = ev.get("session_id")
    cwd = ev.get("cwd")
    if not isinstance(sid, str) or not re.fullmatch(r"[A-Za-z0-9_-]{8,80}", sid):
        return
    if not isinstance(cwd, str) or not cwd.startswith("/"):
        return
    if ev.get("agent_id"):
        return  # a helper inside a session; the session itself reports
    root = root_of(cwd, load_roots())
    if not root:
        return

    d = sessions_dir()
    os.makedirs(d, mode=0o700, exist_ok=True)
    path = os.path.join(d, sid + ".json")
    with open(os.path.join(d, "." + sid + ".lock"), "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            with open(path, encoding="utf-8") as f:
                st = json.load(f)
            if not isinstance(st, dict):
                st = {}
        except (OSError, ValueError):
            st = {}

        t = now()
        if not apply(st, ev, t):
            return
        st.update({
            "v": VERSION,
            "session": sid,
            "host": os.environ.get("CLAUDE_CODE_HOST_SESSION_ID", "")[:80],
            "pid": os.getppid(),
            "cwd": cwd,
            "root": root,
            "branch": git_branch(cwd),
            "seen": t,
            "_seen_s": int(time.time()),
        })
        st.setdefault("started", t)
        if isinstance(ev.get("model"), str):
            st["model"] = ev["model"][:60]
        if isinstance(ev.get("transcript_path"), str):
            st["transcript"] = ev["transcript_path"]

        tmp = "%s.%d.tmp" % (path, os.getpid())
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(st, f, ensure_ascii=False, sort_keys=True)
        os.replace(tmp, path)


def self_test():
    import tempfile

    base = tempfile.mkdtemp(prefix="session-state-")
    repo = os.path.join(base, "repo")
    wt = os.path.join(base, "wt")
    os.makedirs(os.path.join(repo, ".git", "worktrees", "wt"))
    os.makedirs(os.path.join(repo, "src"))
    os.makedirs(wt)
    with open(os.path.join(repo, ".git", "HEAD"), "w") as f:
        f.write("ref: refs/heads/main\n")
    with open(os.path.join(repo, ".git", "worktrees", "wt", "HEAD"), "w") as f:
        f.write("ref: refs/heads/fix/a-thing\n")
    with open(os.path.join(wt, ".git"), "w") as f:
        f.write("gitdir: %s\n" % os.path.join(repo, ".git", "worktrees", "wt"))
    cfg = os.path.join(base, "config.json")
    os.environ["ZYPEROS_SESSION_STATE_CONFIG"] = cfg
    os.environ["ZYPEROS_SESSIONS_DIR"] = os.path.join(base, "sessions")
    sid = "0123abcd-test"
    fails = []

    def send(event, cwd=None, **more):
        ev = {"session_id": sid, "cwd": cwd or os.path.join(repo, "src"), "hook_event_name": event}
        ev.update(more)
        run(ev)

    def state():
        try:
            with open(os.path.join(base, "sessions", sid + ".json"), encoding="utf-8") as f:
                return json.load(f)
        except OSError:
            return None

    def check(label, ok):
        print(("ok    " if ok else "FAIL  ") + label)
        if not ok:
            fails.append(label)

    send("SessionStart", source="startup")
    check("no config: nothing is written", state() is None)
    with open(cfg, "w") as f:
        json.dump({"roots": [repo, wt]}, f)
    send("SessionStart", cwd=base, source="startup")
    check("a folder outside the roots: nothing is written", state() is None)

    send("SessionStart", source="startup", session_title="Fix the thing")
    s = state()
    check("start: idle, with title and branch",
          s and s["state"] == "idle" and s["title"] == "Fix the thing" and s["branch"] == "main")
    send("UserPromptSubmit", prompt="a private line")
    s = state()
    check("a prompt: working, turn 1", s["state"] == "working" and s["turns"] == 1)
    check("the prompt's text is not stored", "a private line" not in json.dumps(s))

    send("PreToolUse", tool_name="AskUserQuestion", tool_input={"questions": [
        {"question": "Which way?", "options": [{"label": "Left"}, {"label": "Right"}]}]})
    s = state()
    check("a question: waits, with its text and answers",
          s["state"] == "waits" and s["why"] == "question" and s["ask"] == "Which way?"
          and s["answers"] == ["Left", "Right"] and s["blocked"] is True)
    send("PostToolBatch")
    s = state()
    check("tools ran after the answer: working, question gone",
          s["state"] == "working" and s["ask"] == "" and s["answers"] == [])
    seen = s["seen"]
    s["seen"] = "x"
    with open(os.path.join(base, "sessions", sid + ".json"), "w") as f:
        json.dump(s, f)
    send("PostToolBatch")
    check("a second batch inside a minute: no write", state()["seen"] == "x" and seen != "x")

    send("Notification", notification_type="permission_prompt", message="Claude needs your permission")
    s = state()
    check("a permission prompt: waits", s["state"] == "waits" and s["why"] == "permission")
    send("Notification", notification_type="idle_prompt", message="x")
    check("other notes change nothing", state()["why"] == "permission")
    send("PostToolBatch")
    check("the permission was given: working", state()["state"] == "working")

    send("PreToolUse", tool_name="mcp__ccd_turn__wrap_up", tool_input={
        "recap": "The fix is in. Nothing is pushed.", "ask": "Push it?",
        "actions": [{"label": "Push it"}, {"label": "Not now"}], "blocked": True})
    check("the closing call alone does not end the turn", state()["state"] == "working")
    send("Stop", last_assistant_message="long text", background_tasks=[{"id": "a"}])
    s = state()
    check("turn end with a question: waits for the answer",
          s["state"] == "waits" and s["why"] == "answer" and s["ask"] == "Push it?"
          and s["answers"] == ["Push it", "Not now"] and s["blocked"] is True
          and s["recap"] == "The fix is in. Nothing is pushed." and s["background"] == 1)

    send("UserPromptSubmit", prompt="yes")
    send("PreToolUse", tool_name="Bash", tool_input={"command": "true"})
    send("Stop", last_assistant_message="  Done.\n\nAll of it. ")
    s = state()
    check("turn end with no question: idle, recap from the last message",
          s["state"] == "idle" and s["ask"] == "" and s["recap"] == "Done. All of it."
          and s["turns"] == 2 and "wrap" not in s)

    send("SessionStart", source="compact")
    check("a compaction keeps the state", state()["why"] == "turn_end")
    send("PostToolBatch", agent_id="sub-1")
    check("a helper's events are ignored", state()["state"] == "idle")
    send("UserPromptSubmit", cwd=wt)
    check("a worktree's branch is read", state()["branch"] == "fix/a-thing")
    send("StopFailure", error="rate_limit")
    s = state()
    check("a failed turn: idle, error", s["state"] == "idle" and s["why"] == "error")
    send("SessionEnd", reason="other")
    s = state()
    check("the end: ended", s["state"] == "ended" and s["why"] == "other")
    check("ids and times are there",
          s["session"] == sid and s["v"] == 1 and s["started"] <= s["seen"] and s["pid"] > 0)

    bad = sid
    sid = "../../x"
    send("SessionStart", source="startup")
    check("a bad session id writes nothing",
          sorted(n for n in os.listdir(os.path.join(base, "sessions")) if not n.startswith("."))
          == [bad + ".json"])
    print("all ok" if not fails else "%d failed" % len(fails))
    return 1 if fails else 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--self-test":
        return self_test()
    try:
        raw = sys.stdin.read(MAX_STDIN)
        ev = json.loads(raw)
        if isinstance(ev, dict):
            run(ev)
    except Exception:  # a hook must never disturb its session
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
