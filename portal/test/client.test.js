import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import "../public/board/board.js";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";

const ZB = globalThis.ZB;
function memory() { const m = new Map(); return { getItem: k => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: k => m.delete(k) }; }

describe("the page script's helpers", () => {
  it("keeps a draft per kind and gives it back", () => {
    const s = memory();
    ZB.saveDraft(s, "bug", { title: "Black screen", body: "after sleep" });
    expect(ZB.loadDraft(s, "bug")).toEqual({ title: "Black screen", body: "after sleep" });
    expect(ZB.loadDraft(s, "idea")).toBeNull();
    ZB.clearDraft(s);
    expect(ZB.loadDraft(s, "bug")).toBeNull();
  });
  it("the form's address loses the words a link brought, and nothing else", () => {
    expect(ZB.formAddress("https://zyperos.com/board/new?kind=bug&from=installer&hh=r36s&title=Installer%3A+&body=What%0A")).toBe("/board/new?kind=bug&from=installer&hh=r36s");
    expect(ZB.formAddress("https://zyperos.com/board/new?kind=bug")).toBe("/board/new?kind=bug");
  });
  it("gives a text box the height of its words, and none to a box that is not drawn", () => {
    // Drawn: what scrolls, plus the border that offsetHeight has and clientHeight has not
    expect(ZB.boxHeight({ getClientRects: () => [{}], scrollHeight: 72, offsetHeight: 50, clientHeight: 48 })).toBe("74px");
    // In a closed row every size is 0: no height is said, so the box keeps its rows
    expect(ZB.boxHeight({ getClientRects: () => [], scrollHeight: 0, offsetHeight: 0, clientHeight: 0 })).toBeNull();
  });
  it("draws similar requests as text, never as HTML", () => {
    const h = ZB.similarHtml([{ id: 3, title: "<img src=x onerror=alert(1)>", votes: 2, status: "accepted" }]);
    expect(h).toContain("&lt;img src=x onerror=alert(1)&gt;");
    expect(h).not.toContain("<img");
    expect(h).toContain('href="/board/3"');
    expect(h).toContain('rel="noopener"><b>');
    expect(h).toMatch(/ · #3<\/small>/);
    expect(h.split("#3")).toHaveLength(2);
    expect(ZB.similarHtml([])).toBe("");
  });
});

describe("a sheet that scrolls", () => {
  it("is where it was after its content was put in place again", () => {
    let el = { scrollTop: 420 };
    ZB.keepScroll(() => el, () => { el = { scrollTop: 0 }; });
    expect(el.scrollTop).toBe(420);
    // The same one moved in the page, which puts it at its top
    ZB.keepScroll(() => el, () => { el.scrollTop = 0; });
    expect(el.scrollTop).toBe(420);
    // None open before or after
    let none = null;
    ZB.keepScroll(() => none, () => { none = { scrollTop: 7 }; });
    expect(none.scrollTop).toBe(7);
    ZB.keepScroll(() => el, () => { el = null; });
    expect(el).toBeNull();
  });
  it("takes the keyboard's focus only when it overflows", () => {
    const has = {}, el = { scrollHeight: 900, clientHeight: 400, setAttribute: (k, v) => { has[k] = v; }, removeAttribute: k => { delete has[k]; } };
    ZB.scrollStop(el, "Work");
    expect(has).toEqual({ tabindex: "0", role: "region", "aria-label": "Work" });
    el.scrollHeight = 400;
    ZB.scrollStop(el, "Work");
    expect(has).toEqual({});
  });
  it("has its head beside what scrolls, not in it", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const t = (await (await call("/board/control-room?open=work", { cookie: c })).text()).split('data-sheet="work"')[1].split("</section>")[0];
    const [head, body] = t.split('<div class="xpg">');
    expect(head).toContain('<div class="xph">');
    expect(head).toContain("data-close");
    expect(body).not.toContain("data-close");
  });
});

describe("clock times", () => {
  const at = "2026-01-05T01:07:00.000Z", today = new Date("2026-12-22T12:00:00Z");
  const tag = (o = {}) => ({ textContent: "5 Jan, 01:07 UTC", title: "", getAttribute: () => at, ...o });
  it("are the reader's own, in the page's language, with the zone's short name", () => {
    expect(ZB.localTime(at, "en", "America/Sao_Paulo", today)).toBe("4 Jan, 22:07 GMT-3");
    expect(ZB.localTime(at, "de", "America/Sao_Paulo", today)).toMatch(/^4\. Jan.*22:07 GMT-3$/);
    expect(ZB.localTime(at, "ja", "Asia/Tokyo", today)).toMatch(/1月5日 10:07/);
    // Another year is said, by the reader's own calendar
    expect(ZB.localTime(at, "en", "UTC", new Date("2027-01-01T00:00:00Z"))).toBe("5 Jan 2026, 01:07 UTC");
    expect(ZB.localTime("2026-01-01T01:00:00Z", "en", "America/Sao_Paulo", new Date("2026-06-01T00:00:00Z"))).toMatch(/^31 Dec 2025, 22:00/);
    expect(ZB.localTime("soon")).toBe("");
    expect(ZB.localTime(at, "en", "Nowhere/Here")).toBe("");
  });
  it("are written over the server's, which stays on the title, once, and only where a clock time is", () => {
    const a = tag(), asked = [], root = { querySelectorAll: q => { asked.push(q); return q === "time[data-clock]" ? [a] : []; } };
    ZB.clocks(root, "en", "America/Sao_Paulo");
    expect(a.title).toBe("5 Jan, 01:07 UTC");
    expect(a.textContent).toMatch(/^4 Jan.*22:07 GMT-3$/);
    ZB.clocks(root, "en", "Asia/Tokyo");
    expect(a.title).toBe("5 Jan, 01:07 UTC");
    expect(a.textContent).toMatch(/GMT-3$/);
    // An age has no mark, so it is never asked for
    expect(asked[0]).toBe("time[data-clock]");
    const bad = tag({ getAttribute: () => "?" });
    ZB.clocks({ querySelectorAll: () => [bad] });
    expect(bad).toMatchObject({ textContent: "5 Jan, 01:07 UTC", title: "" });
  });
  it("carry the mark on a page, and an age does not", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted" });
    expect(await (await call(`/board/${id}`)).text()).toMatch(/<time datetime="[^"]+Z" data-clock>[^<]+ UTC<\/time>/);
    const log = (await (await call("/board/control-room", { cookie: c })).text()).split('<ol class="log">')[1].split("</ol>")[0];
    expect(log).toMatch(/<time datetime="[^"]+">/);
    expect(log).not.toContain("data-clock");
  });
});

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("Works for me and Still broken", () => {
  async function ready() {
    const [c, p] = await signedIn("sami");
    const id = await request({ title: "Sync saves", status: "ready", person_id: p });
    await env.DB.prepare("UPDATE requests SET ready_in = '1.1.2-rc.4' WHERE id = ?").bind(id).run();
    await vote(id, p);
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
    return [c, p, id];
  }
  it("the reporter sees the test build and both buttons", async () => {
    const [c, , id] = await ready();
    const t = await (await call(`/board/${id}`, { cookie: c })).text();
    expect(t).toContain('Ready to test in <span class="nb">1.1.2-rc.4</span>');
    expect(t).toContain('href="https://github.com/tarikbc/ZyperOS/releases/tag/v1.1.2-rc.4"');
    expect(t).toContain(`action="/board/${id}/works"`);
    expect(t).toContain(`action="/board/${id}/broken"`);
  });
  it("works counts once per person", async () => {
    const [c, , id] = await ready();
    await call(`/board/${id}/works`, { method: "POST", cookie: c });
    await call(`/board/${id}/works`, { method: "POST", cookie: c });
    expect(await one("SELECT COUNT(*) AS n FROM works WHERE request_id = ?", id)).toEqual({ n: 1 });
    expect(await (await call(`/board/${id}`, { cookie: c })).text()).toContain("1 person says it works");
  });
  it("still broken before the release opens it again and tells the claim", async () => {
    const [c, , id] = await ready();
    const kai = await person("kai");
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, kai)]);
    await call(`/board/${id}/broken`, { method: "POST", cookie: c });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect((await one("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC", id)).text).toBe("Still broken on 1.1.2-rc.4 (sami)");
    expect((await one("SELECT text FROM updates WHERE person_id = ?", kai)).text).toBe(`Still broken on 1.1.2-rc.4, says sami.`);
  });
  it("still broken after the release opens a new request linked to the old one", async () => {
    const [c, , id] = await ready();
    await env.DB.prepare("UPDATE requests SET status = 'released', released_in = '1.1.2' WHERE id = ?").bind(id).run();
    await env.DB.prepare("UPDATE people SET created_at = ?").bind(Date.now() - 30 * 86400000).run();
    const r = await call(`/board/${id}/broken`, { method: "POST", cookie: c });
    const nid = Number(r.headers.get("location").split("/").pop());
    expect(await one("SELECT status, kind, title, found_on FROM requests WHERE id = ?", nid)).toEqual({ status: "new", kind: "bug", title: "Still broken in 1.1.2: Sync saves", found_on: "1.1.2" });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "released" });
  });
  it("anyone whose votes count can say it after a try, and follows it then; it brings them no bones", async () => {
    const [, , id] = await ready(), [s, p] = await signedIn("lena");
    expect(await (await call(`/board/${id}`)).text()).toContain(`action="/board/${id}/broken"`);
    expect((await call(`/board/${id}/broken`, { method: "POST", cookie: s })).status).toBe(303);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await one("SELECT 1 AS y FROM follows WHERE request_id = ? AND person_id = ?", id, p)).toEqual({ y: 1 });
    expect(await one("SELECT COUNT(*) AS n FROM bones WHERE person_id = ?", p)).toEqual({ n: 0 });
  });
  it("a stranger with a new account cannot say still broken", async () => {
    const [, , id] = await ready();
    const [s] = await signedIn("stranger", { young: true });
    expect((await call(`/board/${id}/broken`, { method: "POST", cookie: s })).status).toBe(403);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "ready" });
  });
});

describe("an answer in For you goes in the background", () => {
  const answer = () => { let end; const sent = new Promise(r => { end = r; }); return { end, send: () => sent }; };
  const json = (body, o = {}) => new Response(JSON.stringify(body), { headers: { "content-type": "application/json" }, ...o });
  it("starts at once, and those on two rows run at the same time", async () => {
    const s = ZB.sends(), a = answer(), b = answer(), began = [];
    s.run("one", () => { began.push("one"); return a.send(); });
    s.run("two", () => { began.push("two"); return b.send(); });
    expect(began).toEqual(["one", "two"]);
    expect(s.busy()).toBe(true);
    a.end(); b.end(); await s.idle(); await null;
    expect(s.busy()).toBe(false);
  });
  it("an Undo goes after the answer that it takes back, and an answer after that Undo", async () => {
    const s = ZB.sends(), a = answer(), b = answer(), began = [];
    const sent = s.run("one", () => { began.push("answer"); return a.send(); });
    const undone = s.run("one", () => { began.push("undo"); return b.send(); }), last = s.run("one", async () => { began.push("again"); return "sent"; });
    expect(began).toEqual(["answer"]);
    a.end(); await sent; await null;
    expect(began).toEqual(["answer", "undo"]);
    b.end("back");
    expect([await undone, await last]).toEqual(["back", "sent"]);
    expect(began).toEqual(["answer", "undo", "again"]);
  });
  it("a page that was asked for before an answer ended is not shown", async () => {
    const s = ZB.sends(), a = answer(), quiet = s.mark();
    expect(quiet()).toBe(true);
    const sent = s.run("one", a.send), during = s.mark();
    expect([quiet(), during()]).toEqual([false, false]);
    a.end(); await sent; await null;
    expect([quiet(), during(), s.mark()()]).toEqual([false, false, true]);
  });
  it("the row leaves, but for the step that only asks ZyperBot again", () => {
    for (const to of ["/board/control-room/decisions/4", "/board/control-room/pulls/955/hold", "/board/inbox/7/accept", "/board/inbox/7/close", "/board/7/close-ask", "/board/7/claim/approve", "/board/inbox/pr/955/link", "/board/inbox/sessions"]) expect(ZB.leaves(to), to).toBe(true);
    expect(ZB.leaves("/board/inbox/7/zyperbot")).toBe(false);
  });
  it("says what became of it: done, refused and why, signed out, or no answer that reads", async () => {
    expect(await ZB.heard(json({ ok: "answered", to: "/board/control-room?row=decision-4" }))).toEqual({ ok: true, code: "answered", to: "/board/control-room?row=decision-4" });
    expect(await ZB.heard(json({ ok: "not-same", to: "/board/control-room?row=decision-4" }))).toMatchObject({ ok: false, code: "not-same" });
    expect(await ZB.heard(json({ ok: null, to: "/board/signin?return=%2Fboard%2Fcontrol-room" }))).toEqual({ ok: false, code: "signed-out", to: "/board/signin?return=%2Fboard%2Fcontrol-room" });
    expect(await ZB.heard(new Response("<p>Paused", { status: 503 }))).toEqual({ ok: false, code: null, to: "" });
    expect(await ZB.heard(new Response("<p>Not found", { headers: { "content-type": "text/html" } }))).toMatchObject({ ok: false });
  });
  it("the weight of a form is never under what it is sent as, and a file has no limit", () => {
    const f = new FormData();
    f.append("text", "\u4e2d".repeat(1000)); f.append("version", "1");
    expect(ZB.weight(f)).toBeGreaterThan(3000 + 1);
    f.append("logs", new Blob(["x"]), "a.log");
    expect(ZB.weight(f)).toBe(Infinity);
  });
  it("a notification's time stands still while the pointer or the focus is on it", () => {
    let t = 0, due = null, ended = 0;
    const c = ZB.clock(10000, () => { ended++; }, { now: () => t, set: (f, wait) => { due = { f, at: t + wait }; return 7; }, clear: () => { due = null; } });
    const to = at => { t = at; if (due && due.at <= t) { const { f } = due; due = null; f(); } };
    c.go(); c.go(); to(4000);
    c.stop(); c.stop(); to(60000);
    expect([ended, due]).toEqual([0, null]);
    c.go(); to(65999); expect(ended).toBe(0);
    to(66000); expect(ended).toBe(1);
    // Over is over
    c.go(); to(99000); expect(ended).toBe(1);
  });
  it("one that is taken away ends no second time", () => {
    let ended = 0, due = null;
    const c = ZB.clock(10, () => { ended++; }, { now: () => 0, set: f => { due = f; return 1; }, clear: () => { due = null; } });
    c.go(); c.done(); c.go();
    expect([ended, due]).toEqual([0, null]);
  });
});

describe("the waiting page's check", () => {
  it("says whether this browser is signed in", async () => {
    expect(await (await call("/board/api/me")).json()).toEqual({ signedIn: false });
    const [c] = await signedIn();
    expect(await (await call("/board/api/me", { cookie: c })).json()).toEqual({ signedIn: true });
  });
});

describe("Still broken after a release keeps the limits", () => {
  it("one follow-up per person per request, and the daily limit", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ title: "Sync saves", status: "released", person_id: p });
    await env.DB.prepare("UPDATE requests SET released_in = '1.1.2' WHERE id = ?").bind(id).run();
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 30 * 86400000, p).run();
    const a = await call(`/board/${id}/broken`, { method: "POST", cookie: c });
    const b = await call(`/board/${id}/broken`, { method: "POST", cookie: c });
    expect(b.headers.get("location")).toBe(a.headers.get("location"));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM requests").first()).n).toBe(2);
    for (let i = 0; i < 7; i++) await request({ person_id: p });
    const other = await request({ title: "Other", status: "released", person_id: p });
    await env.DB.prepare("UPDATE requests SET released_in = '1.1.2' WHERE id = ?").bind(other).run();
    expect((await call(`/board/${other}/broken`, { method: "POST", cookie: c })).status).toBe(429);
  });
});
