// rc test runs: the release's "Please test" list, a tester's report for each
// handheld, logs last, problems that become bugs, the grid and the quests.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person, releaseTicks } from "./helpers.js";
import { parseTests, createRun } from "../src/runs.js";
import { toolToken, session, tool, rpc } from "./oauth-helpers.js";

const NOTES = `## What's new
Stuff.

## Please test

For each number, write "ok" or what went wrong.

1. **Install and start.** MENU > About says **1.1.3-rc.1**. Your games are still there.
2. **R36S Plus:** write a card with **R36S Plus-V20**. Does every screen fit?
3. **Brick and Smart Pro, nothing should change:** in an NES game, does each key work?
4. **Battery almost empty:** play down to 5%.

## Thanks
`;
const V = "1.1.3-rc.1";
const ctx = { waitUntil() {} };
let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
afterEach(() => vi.restoreAllMocks());
const all = (sql, ...b) => env.DB.prepare(sql).bind(...b).all().then(r => r.results);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const testId = async n => (await one("SELECT id FROM tests WHERE version = ? AND n = ?", V, n)).id;
async function logsTicket(id, text) {
  const gz = await new Response(new Blob([new TextEncoder().encode(text)]).stream().pipeThrough(new CompressionStream("gzip"))).arrayBuffer();
  await env.MEDIA.put("tk/" + id, gz);
  await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES (?, ?, ?, 'x', ?)").bind(id, "tk/" + id, gz.byteLength, Date.now()).run();
}
const answer = (c, n, a, o = {}) => testId(n).then(id => call(`/board/t/${V}/answer`, { method: "POST", cookie: c, form: { hh: o.hh || "R36S", board: o.board || "R36S Plus-V20", test: String(id), answer: a, note: o.note || "" } }));

describe("the list from the release text", () => {
  it("reads each numbered test, its bold title and its text, and guesses the handhelds", () => {
    const t = parseTests(NOTES);
    expect(t.map(x => [x.n, x.title])).toEqual([[1, "Install and start"], [2, "R36S Plus"], [3, "Brick and Smart Pro, nothing should change"], [4, "Battery almost empty"]]);
    expect(t[0].body).toBe("MENU > About says 1.1.3-rc.1. Your games are still there.");
    expect(t.map(x => x.handhelds)).toEqual(["all", "R36S Plus", "TrimUI Brick, TrimUI Smart Pro", "all"]);
  });
  it("an rc with no list takes the last run's tests", async () => {
    await createRun(env, V, NOTES);
    await createRun(env, "1.1.3-rc.2", "Fixes only.");
    expect((await all("SELECT n FROM tests WHERE version = '1.1.3-rc.2' ORDER BY n")).map(x => x.n)).toEqual([1, 2, 3, 4]);
  });
});

describe("a tester's report", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("the handheld's code opens the run with its handheld picked", async () => {
    const r = await call(`/board/t?h=r36s&v=${V}&b=plus-v20`);
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`);
  });
  it("shows only that handheld's tests, how it works, and asks to sign in to answer", async () => {
    const h = await (await call(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`)).text();
    expect(h).toContain("Install and start");
    expect(h).toContain("R36S Plus");
    expect(h).not.toContain("nothing should change");
    expect(h).toContain("How it works");
    expect(h).toContain("Sign in to answer");
  });
  it("saves each answer as it goes, and a problem's words", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await answer(c, 2, "bad", { note: "The keyboard is cut off." });
    const rows = await all("SELECT a.answer, a.note FROM answers a JOIN reports r ON r.id = a.report_id WHERE r.person_id = ? ORDER BY a.test_id", p);
    expect(rows).toEqual([{ answer: "ok", note: "" }, { answer: "bad", note: "The keyboard is cut off." }]);
    const h = await (await call(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`, { cookie: c })).text();
    expect(h).toContain("2 of 3 answered");
  });
  it("refuses an answer for a test that is not for that handheld", async () => {
    const [c] = await signedIn("joshua");
    expect((await answer(c, 3, "ok")).status).toBe(400);
  });
  it("send: each problem becomes a New bug the tester follows; bones wait for the logs", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok"); await answer(c, 2, "bad", { note: "The keyboard is cut off." }); await answer(c, 4, "skip");
    const r = await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(r.status).toBe(303);
    const bug = await one("SELECT id, kind, status, title, body, found_on, handheld, person_id FROM requests");
    expect(bug).toMatchObject({ kind: "bug", status: "new", found_on: V, handheld: "R36S", person_id: p });
    expect(bug.title).toBe("Test 2 on the R36S Plus-V20: R36S Plus");
    expect(bug.body).toContain("The keyboard is cut off.");
    expect(await one("SELECT 1 AS f FROM follows WHERE request_id = ? AND person_id = ?", bug.id, p)).toEqual({ f: 1 });
    expect(await all("SELECT amount, status FROM bones WHERE person_id = ? AND kind = 'answer' ORDER BY id", p)).toEqual([{ amount: 2, status: "held" }, { amount: 2, status: "held" }]);
    expect(await (await call(`/board/t/${V}?hh=R36S`, { cookie: c })).text()).toContain("Sent");
  });
  it("a problem can join a bug that is already there instead", async () => {
    const [c, p] = await signedIn("joshua");
    const known = (await env.DB.prepare("INSERT INTO requests (kind, title, status, created_at, updated_at) VALUES ('bug', 'Keyboard cut off on the Plus', 'accepted', 1, 1) RETURNING id").first()).id;
    const id = await testId(2);
    await call(`/board/t/${V}/answer`, { method: "POST", cookie: c, form: { hh: "R36S", board: "R36S Plus-V20", test: String(id), answer: "bad", note: "Cut off", same: String(known) } });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
    expect(await one("SELECT 1 AS f FROM follows WHERE request_id = ? AND person_id = ?", known, p)).toEqual({ f: 1 });
    expect((await all("SELECT text FROM events WHERE request_id = ?", known)).map(e => e.text)).toContain(`Also found in the ${V} tests, on the R36S Plus-V20`);
  });
  it("logs from the handheld's code, after testing: the report has them, and its bones count", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", `Version: ${V}\nHandheld: R36S`);
    const r = await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect(r.headers.get("location")).toBe(`/board/t/${V}/review?hh=R36S`);
    const rep = await one("SELECT logs_key, logs_size FROM reports WHERE person_id = ?", p);
    expect(rep.logs_size).toBeGreaterThan(10);
    expect(await env.MEDIA.get(rep.logs_key)).not.toBe(null);
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "ok" }]);
  });
  it("logs that do not name this rc join the report, but its bones wait for a maintainer", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", "Version: 1.1.1\n");
    await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "held" }]);
    expect(await (await call("/board/control-room", { cookie: m })).text()).toContain("/report/");
  });
  it("one person attaches logs to 10 reports a day at most", async () => {
    const [c, p] = await signedIn("joshua");
    for (let i = 0; i < 10; i++) await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, logs_key, logs_at) VALUES (?, ?, ?, 1, 'k', ?)").bind(V, p, "H" + i, Date.now()).run();
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", `Version: ${V}`);
    await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect((await one("SELECT logs_key FROM reports WHERE person_id = ? AND handheld = 'R36S'", p)).logs_key).toBe(null);
  });
  it("a board that is not one of the handheld's is not kept", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok", { board: "My own words" });
    expect((await one("SELECT board FROM reports WHERE person_id = ?", p)).board).toBe(null);
  });
  it("logs for another rc do not join this report", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES ('abcdefghjk', 'tk/x', 3, 'x', ?)").bind(Date.now()).run();
    await call(`/board/t?h=r36s&v=1.1.2&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect((await one("SELECT logs_key FROM reports WHERE person_id = ?", p)).logs_key).toBe(null);
  });
  it("a report without logs waits for a maintainer, who counts its bones", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const rep = await one("SELECT id FROM reports WHERE person_id = ?", p);
    expect(await (await call("/board/control-room", { cookie: m })).text()).toContain(`/board/t/${V}/report/${rep.id}`);
    await call(`/board/t/${V}/report/${rep.id}/count`, { method: "POST", cookie: m });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "ok" }]);
  });
  it("a test a sent report left open on that handheld earns double for whoever fills it (a fetch quest)", async () => {
    const [a, pa] = await signedIn("first"); const [b, pb] = await signedIn("second");
    await answer(a, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: a, form: { hh: "R36S" } });
    await answer(b, 1, "ok"); await answer(b, 4, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: b, form: { hh: "R36S" } });
    expect((await all("SELECT amount FROM bones WHERE person_id = ? ORDER BY ref", pa)).map(x => x.amount)).toEqual([2]);
    expect((await all("SELECT amount FROM bones WHERE person_id = ? ORDER BY ref", pb)).map(x => x.amount)).toEqual([2, 4]);
  });
  it("a problem that a maintainer accepts as a bug pays 15 more", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 2, "bad", { note: "Cut off" });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const bug = (await one("SELECT id FROM requests")).id;
    await call(`/board/inbox/${bug}/accept`, { method: "POST", cookie: m });
    expect((await all("SELECT kind, amount FROM bones WHERE person_id = ? AND kind IN ('problem_bug', 'bug_ok')", p)).map(x => [x.kind, x.amount])).toEqual([["bug_ok", 10], ["problem_bug", 15]]);
  });
});

describe("for maintainers", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("the grid counts answers by test and handheld; everyone sees counts", async () => {
    const [c] = await signedIn("joshua");
    await answer(c, 1, "ok"); await answer(c, 2, "bad");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const g = await (await call(`/board/t/${V}/grid`)).text();
    expect(g).toMatch(/<td class="ok"[^>]*>1<\/td>/);
    expect(g).toMatch(/<td class="bad"[^>]*>1<\/td>/);
  });
  it("edits a test's handhelds, and nobody else may", async () => {
    const id = await testId(4);
    const [c] = await signedIn("joshua");
    expect((await call(`/board/t/${V}/edit`, { cookie: c })).status).toBe(404);
    await call(`/board/t/${V}/edit`, { method: "POST", cookie: m, form: { id: String(id), title: "Battery almost empty", body: "Play down to 5%.", handhelds: "GKD Pixel 2" } });
    expect((await one("SELECT handhelds FROM tests WHERE id = ?", id)).handhelds).toBe("GKD Pixel 2");
  });
  it("an rc's release makes its run", async () => {
    await wipe();
    const SECRET = "s";
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => String(url).includes("/releases") ? Response.json([]) : new Response("{}"));
    const body = JSON.stringify({ action: "published", release: { tag_name: "v1.1.4-rc.1", prerelease: true, draft: false, published_at: new Date().toISOString(), body: NOTES } });
    const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
    const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
    const worker = (await import("../src/index.js")).default;
    await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "release", "X-GitHub-Delivery": "r1", "X-Hub-Signature-256": sig } }),
      { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t" }, ctx);
    await releaseTicks({ ...env, GITHUB_TOKEN: "t" });
    expect((await one("SELECT COUNT(*) AS n FROM tests WHERE version = '1.1.4-rc.1'")).n).toBe(4);
    expect(await one("SELECT COUNT(*) AS n FROM settings WHERE key LIKE 'release_notes:%'")).toEqual({ n: 0 });
  });
});

describe("who may read a report", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("its tester, moderators and maintainers; its logs are not a moderator's, and the tool is a maintainer's only", async () => {
    const [c, p] = await signedIn("joshua"), [other] = await signedIn("pip"), [mod, mid] = await signedIn("mira");
    await env.DB.prepare("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?").bind(Date.now(), mid).run();
    await answer(c, 2, "bad", { note: "The keyboard is cut off." });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const id = (await one("SELECT id FROM reports WHERE person_id = ?", p)).id, at = `/board/t/${V}/report/${id}`;
    await env.MEDIA.put("tk/own", "logs");
    await env.DB.prepare("UPDATE reports SET logs_key = 'tk/own' WHERE id = ?").bind(id).run();
    for (const cookie of [undefined, other]) {
      const r = await call(at, { cookie }), t = await r.text();
      expect(r.status).toBe(404);
      for (const word of ["joshua", "cut off", "R36S Plus-V20"]) expect(t).not.toContain(word);
      for (const what of ["count", "reject"]) expect((await call(`${at}/${what}`, { method: "POST", cookie })).status).toBe(404);
      expect((await call(`/board/t/logs/${id}`, { cookie })).status).toBe(404);
    }
    for (const cookie of [c, mod, m]) expect(await (await call(at, { cookie })).text()).toContain("The keyboard is cut off.");
    expect((await call(`/board/t/logs/${id}`, { cookie: mod })).status).toBe(404);
    for (const cookie of [c, m]) expect((await call(`/board/t/logs/${id}`, { cookie })).status).toBe(200);
    expect((await one("SELECT checked FROM reports WHERE id = ?", id)).checked).toBe(0);
    for (const cookie of [other, mod, c]) {
      const t = await toolToken(cookie), sid = (await session(t)).id, r = await tool(t, sid, "test_reports", { id });
      expect(r.data).toBeUndefined();
      expect(JSON.stringify(r)).not.toContain("cut off");
    }
  });
});

describe("a report's check", () => {
  beforeEach(() => createRun(env, V, NOTES));
  const bones = p => all("SELECT status, reason FROM bones WHERE person_id = ? AND kind = 'answer' ORDER BY id", p);
  const says = async r => [r.status, ((await r.text()).match(/<h1>([^<]*)<\/h1>/) || [])[1]];
  async function sent(name = "joshua") {
    const [c, p] = await signedIn(name);
    await answer(c, 1, "ok"); await answer(c, 2, "bad", { note: "The keyboard is cut off." });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const id = (await one("SELECT id FROM reports WHERE person_id = ?", p)).id;
    return { c, p, id, at: `/board/t/${V}/report/${id}`, press: (what, cookie = m) => call(`/board/t/${V}/report/${id}/${what}`, { method: "POST", cookie }) };
  }
  it("keeps who decided and when; Undo puts the report and its bones back to waiting, and it can be decided again", async () => {
    const r = await sent(), mid = (await one("SELECT id FROM people WHERE name = 'tarik'")).id;
    const held = [{ status: "held", reason: "proof" }, { status: "held", reason: "proof" }], ok = [{ status: "ok", reason: null }, { status: "ok", reason: null }];
    expect(await bones(r.p)).toEqual(held);
    const t0 = Date.now();
    await r.press("count");
    const kept = await one("SELECT checked, checked_by, checked_via, checked_at FROM reports WHERE id = ?", r.id);
    expect(kept).toMatchObject({ checked: 1, checked_by: mid, checked_via: null });
    expect(kept.checked_at).toBeGreaterThanOrEqual(t0);
    expect(await bones(r.p)).toEqual(ok);
    let t = await (await call(r.at, { cookie: m })).text();
    expect(t).toContain("tarik counted its bones");
    expect(t).toContain(`action="${r.at}/undo"`);
    expect(t).not.toContain(`action="${r.at}/count"`);
    const back = await r.press("undo");
    expect([back.status, back.headers.get("location")]).toEqual([303, r.at]);
    expect(await one("SELECT checked, checked_by FROM reports WHERE id = ?", r.id)).toEqual({ checked: 0, checked_by: mid });
    expect(await bones(r.p)).toEqual(held);
    t = await (await call(r.at, { cookie: m })).text();
    expect(t).toContain("tarik took the check back");
    expect(t).toContain(`action="${r.at}/count"`);
    expect(await (await call("/board/control-room", { cookie: m })).text()).toContain(r.at);
    // Not a real test, taken back, and counted after all: each bone once
    await r.press("reject");
    expect(await bones(r.p)).toEqual([{ status: "revoked", reason: "Not a real test" }, { status: "revoked", reason: "Not a real test" }]);
    expect(await (await call(r.at, { cookie: m })).text()).toContain("tarik said it is not a real test");
    await r.press("undo");
    expect(await bones(r.p)).toEqual(held);
    await r.press("count");
    expect(await bones(r.p)).toEqual(ok);
  });
  it("Undo gives back nothing that something else took, and leaves alone what the logs prove", async () => {
    const r = await sent();
    await env.DB.prepare("UPDATE bones SET status = 'revoked', reason = 'By hand' WHERE ref LIKE ? AND ref NOT LIKE ?").bind(`report:${r.id}:%`, `%:${await testId(1)}`).run();
    await r.press("reject"); await r.press("undo");
    expect(await bones(r.p)).toEqual([{ status: "held", reason: "proof" }, { status: "revoked", reason: "By hand" }]);
    // Logs of this build came after somebody said it is no real test: Undo makes them count
    await r.press("reject");
    await env.DB.prepare("UPDATE reports SET logs_ok = 1 WHERE id = ?").bind(r.id).run();
    await r.press("undo");
    expect(await bones(r.p)).toEqual([{ status: "ok", reason: null }, { status: "revoked", reason: "By hand" }]);
    expect((await r.press("undo")).status).toBe(409);
  });
  it("a second answer says why nothing changed; nobody decides on their own report, or takes that back", async () => {
    const r = await sent(), why = "This report waits for no check: somebody checked it, or its logs prove it.";
    await r.press("count");
    expect(await says(await r.press("count"))).toEqual([409, why]);
    expect(await says(await r.press("reject"))).toEqual([409, why]);
    expect((await one("SELECT checked FROM reports WHERE id = ?", r.id)).checked).toBe(1);
    await r.press("undo");
    expect(await says(await r.press("undo"))).toEqual([409, "There is no check to take back on this report."]);
    for (const what of ["count", "reject", "undo"]) expect((await r.press(what, r.c)).status).toBe(404);
    // A maintainer's own
    await answer(m, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: m, form: { hh: "R36S" } });
    const own = (await one("SELECT r.id FROM reports r JOIN people p ON p.id = r.person_id WHERE p.name = 'tarik'")).id;
    expect((await call(`/board/t/${V}/report/${own}/count`, { method: "POST", cookie: m })).status).toBe(404);
    expect((await one("SELECT checked FROM reports WHERE id = ?", own)).checked).toBe(0);
  });
  it("a maintainer's tool counts it, turns it down and takes that back, at once and with its name; no draft", async () => {
    const r = await sent(), mc = await toolToken(m), sid = (await session(mc)).id;
    const check = async (o) => { const x = await tool(mc, sid, "check_report", { id: r.id, ...o }); return x.isError ? x.content[0].text : x.data; };
    expect(await check({ answer: "count" })).toMatchObject({ done: true, report: r.id, tester: "joshua", bones: "counted", undo: "check_report with answer undo", url: `https://zyperos.com${r.at}` });
    expect(await one("SELECT checked, checked_via FROM reports WHERE id = ?", r.id)).toEqual({ checked: 1, checked_via: "Claude Code" });
    expect((await bones(r.p)).map(b => b.status)).toEqual(["ok", "ok"]);
    const rep = (await tool(mc, sid, "test_reports", { id: r.id })).data.reports[0];
    expect(rep).toMatchObject({ bones: "counted", checked: { by: "tarik", via: "Claude Code", answer: "counted" } });
    expect(Date.parse(rep.checked.at)).toBeGreaterThan(Date.now() - 60000);
    expect(await check({ answer: "not_a_test" })).toBe(`Nothing changed: tarik counted report ${r.id} already. Take that back first, with answer undo.`);
    expect(await check({ answer: "undo" })).toMatchObject({ done: true, bones: "waiting for a check" });
    expect((await bones(r.p)).map(b => b.status)).toEqual(["held", "held"]);
    expect(await check({ answer: "undo" })).toBe(`Nothing changed: nobody checked report ${r.id}, or somebody took that back already.`);
    expect(await check({ answer: "not_a_test" })).toMatchObject({ done: true, bones: "not a real test" });
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
  });
  it("the tool says what holds it: no such report, not sent, its logs prove it, the maintainer's own", async () => {
    const mc = await toolToken(m), sid = (await session(mc)).id, check = async id => (await tool(mc, sid, "check_report", { id, answer: "count" })).content[0].text;
    expect(await check(999)).toBe("There is no test report 999.");
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    const id = (await one("SELECT id FROM reports WHERE person_id = ?", p)).id;
    expect(await check(id)).toBe(`Report ${id} is not sent yet.`);
    await env.DB.prepare("UPDATE reports SET logs_ok = 1").run();
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(await check(id)).toBe(`Report ${id} needs no check: its logs name the build, so its bones count.`);
    await answer(m, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: m, form: { hh: "R36S" } });
    const own = (await one("SELECT r.id FROM reports r JOIN people p ON p.id = r.person_id WHERE p.name = 'tarik'")).id;
    expect(await check(own)).toBe(`Report ${own} is this maintainer's own: another one checks it.`);
    const list = async cookie => { const t = await toolToken(cookie), s = (await session(t)).id; return (await (await rpc(t, "tools/list", {}, { session: s })).json()).result.tools.map(x => x.name); };
    expect(await list(m)).toContain("check_report");
    expect(await list(c)).not.toContain("check_report");
  });
});

describe("a tool reads the reports", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("gives a maintainer each answer, its item, and a link for the logs", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await answer(c, 2, "bad", { note: "The keyboard is cut off." });
    await logsTicket("t1", "no build named here");
    const rep = (await one("SELECT id FROM reports WHERE person_id = ?", p)).id;
    await env.DB.prepare("UPDATE reports SET logs_key = 'tk/t1' WHERE id = ?").bind(rep).run();
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const [, mc] = [m, await toolToken(m)];
    const sid = (await session(mc)).id;
    const out = (await tool(mc, sid, "test_reports", { version: V })).data;
    expect(out.reports).toHaveLength(1);
    const r = out.reports[0];
    expect(r).toMatchObject({ id: rep, tester: "joshua", handheld: "R36S", bones: "waiting for a check", logs: "do not name the build" });
    expect(r.answers[0]).toMatchObject({ n: 1, answer: "ok" });
    expect(r.answers[1]).toMatchObject({ n: 2, answer: "bad", note: "The keyboard is cut off." });
    expect(r.answers[1].item).toBeGreaterThan(0);
    expect((await tool(mc, sid, "test_reports", { id: rep })).data.reports[0].id).toBe(rep);
    const url = new URL(r.logs_url);
    expect((await call(url.pathname + url.search)).status).toBe(200);
    expect((await call(url.pathname)).status).toBe(404);
    expect((await call(url.pathname + "?t=wrong")).status).toBe(404);
  });
  it("is not there for a tester", async () => {
    const [c] = await signedIn("joshua");
    const t = await toolToken(c), sid = (await session(t)).id;
    const list = (await (await rpc(t, "tools/list", {}, { session: sid })).json()).result.tools.map(x => x.name);
    expect(list).not.toContain("test_reports");
    expect((await tool(t, sid, "test_reports", { version: V })).data).toBeUndefined();
  });
});
