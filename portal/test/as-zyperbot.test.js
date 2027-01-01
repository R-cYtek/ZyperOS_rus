// A maintainer's tool writes in ZyperBot's name: post and comment with
// as: "zyperbot" (src/mcp/writes.js). A draft first; ZyperBot is its author in
// public, and the maintainers read who wrote it (src/history.js).
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person, request, vote } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { reviewPost, botPerson, MODEL } from "../src/zyperbot.js";
import { reviewStates } from "../src/zyperbot-queue.js";
import { onShipped, giveToy, award } from "../src/bones.js";
import { mergeItem, acceptItem } from "../src/maint.js";
import { askReporter } from "../src/asks.js";
import { tellPending } from "../src/discord.js";
import { runCall } from "../src/mcp/writes.js";
import { mergePeople } from "../src/auth/oauth.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const ctx = { waitUntil() {} };
async function maintTool(name = "tarik", github = "tarikbc", o = {}) {
  const [m, mid] = await signedIn(name, { github, maint: true });
  const tok = await toolToken(m, o);
  return { m, mid, tok, sid: (await session(tok)).id };
}
const ok = (t, r, form = {}) => call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: t.m, form: { action: "approve", ...form } });
const POST = { kind: "bug", title: "The clock is an hour late", body: "Seen after a restart.", handheld: "R36S", version: "1.1.2", as: "zyperbot", confirm: true };
async function posted(t, o = {}) {
  await ok(t, await tool(t.tok, t.sid, "post", { ...POST, ...o }));
  return (await one("SELECT MAX(id) AS id FROM requests")).id;
}
const bot = async () => Number((await one("SELECT value FROM settings WHERE key = 'zyperbot_person'") || {}).value);
const page = async (path, cookie) => (await call(path, { cookie })).text();

describe("as: zyperbot, who may", () => {
  it("only a maintainer: anyone else is refused, and nothing is kept", async () => {
    const [c] = await signedIn("joshua", { github: "joshua" });
    const tok = await toolToken(c), sid = (await session(tok)).id, id = await request({ status: "accepted" });
    for (const [name, args] of [["post", POST], ["comment", { id, body: "Hi", as: "zyperbot" }]]) {
      const r = await tool(tok, sid, name, args);
      expect(r.isError).toBe(true);
      expect(r.content[0].text).toBe("Only a maintainer writes as ZyperBot.");
    }
    expect([(await one("SELECT COUNT(*) AS n FROM requests")).n, (await one("SELECT COUNT(*) AS n FROM comments")).n, (await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n]).toEqual([1, 0, 0]);
  });
  it("one who is no maintainer any more when the draft is approved is refused, and the draft waits", async () => {
    const t = await maintTool(), r = await tool(t.tok, t.sid, "post", POST);
    await env.DB.prepare("UPDATE role_cache SET role = 'dev'").run();
    await ok(t, r);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(0);
    expect(await one("SELECT status, result FROM mcp_drafts")).toEqual({ status: "waiting", result: "Only a maintainer writes as ZyperBot." });
    // Nor by the call itself
    expect(await runCall(env, ctx, { id: t.mid, name: "tarik", roles: new Set(["dev"]) }, "x", "comment", { id: await request({ status: "accepted" }), body: "Hi", as: "zyperbot" })).toEqual({ error: "Only a maintainer writes as ZyperBot." });
  });
  it("a name that only looks like it, or another's, is refused, never posted as the maintainer", async () => {
    const t = await maintTool(), id = await request({ status: "accepted" });
    for (const as of ["ZyperBot", "zyperbοt", "zyperbot ", "", "tarik", null, true]) for (const [name, args] of [["post", { ...POST, as }], ["comment", { id, body: "Hi", as }]]) {
      const r = await tool(t.tok, t.sid, name, args);
      expect([as, name, r.isError || !!r.error]).toEqual([as, name, true]);
    }
    // And no other tool takes it
    expect((await tool(t.tok, t.sid, "accept", { id, as: "zyperbot" })).isError ?? true).toBe(true);
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
    // Nobody signs up under it either
    expect((await one("SELECT name FROM people WHERE id = ?", await person("ZyperBοt"))).name).toBe("New member");
  });
  it("for and as together are refused", async () => {
    const t = await maintTool();
    const r = await tool(t.tok, t.sid, "post", { ...POST, for: { provider: "github", id: "96000", name: "ben", url: "https://github.com/x" } });
    expect(r.isError).toBe(true);
    expect(r.content[0].text).toBe("for and as do not go together: a post is that person's, or ZyperBot's.");
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
  });
});

describe("as: zyperbot, the draft", () => {
  it("a draft first, whose line says that it goes out as ZyperBot", async () => {
    const t = await maintTool(), id = await request({ status: "accepted" });
    const p = await tool(t.tok, t.sid, "post", POST), c = await tool(t.tok, t.sid, "comment", { id, body: "The next test build has it.", as: "zyperbot" });
    expect([p.data.summary, c.data.summary]).toEqual(["Post a bug as ZyperBot: The clock is an hour late", `Comment on #${id} as ZyperBot: The next test build has it.`]);
    expect([(await one("SELECT COUNT(*) AS n FROM requests")).n, (await one("SELECT COUNT(*) AS n FROM comments")).n]).toEqual([1, 0]);
    const list = await page("/board/inbox/sessions", t.m);
    expect(list.split('<p class="small">Goes out as: ZyperBot</p>')).toHaveLength(3);
    expect(await page(`/board/inbox/sessions/${p.data.draft}/approve`, t.m)).toContain("Goes out as: ZyperBot");
    expect(await page("/board/control-room", t.m)).toContain("Goes out as: ZyperBot");
    expect((await tool(t.tok, t.sid, "drafts", { id: c.data.draft })).content[0].text).toContain("zyperbot");
    // One without it says nothing
    await env.DB.prepare("DELETE FROM mcp_drafts").run();
    await tool(t.tok, t.sid, "comment", { id, body: "Mine." });
    expect(await page("/board/inbox/sessions", t.m)).not.toContain("Goes out as");
  });
});

describe("as: zyperbot, a post", () => {
  it("is Accepted, with ZyperBot as its author, with no vote and nobody following", async () => {
    const t = await maintTool(), id = await posted(t), b = await bot();
    expect(await one("SELECT kind, title, body, status, handheld, found_on, person_id, origin_name FROM requests WHERE id = ?", id))
      .toEqual({ kind: "bug", title: "The clock is an hour late", body: "Seen after a restart.", status: "accepted", handheld: "R36S", found_on: "1.1.2", person_id: b, origin_name: null });
    expect(b).not.toBe(t.mid);
    expect([(await one("SELECT COUNT(*) AS n FROM votes")).n, (await one("SELECT COUNT(*) AS n FROM follows")).n]).toEqual([0, 0]);
    expect(await one("SELECT status, request_id, result FROM mcp_drafts")).toEqual({ status: "done", request_id: id, result: `https://zyperos.com/board/${id}` });
  });
  it("needs a title, as every post", async () => {
    const t = await maintTool(), r = await tool(t.tok, t.sid, "post", { ...POST, title: "   " });
    await ok(t, r);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(0);
  });
  const api = a => { const calls = []; return { calls, beta: { messages: { create: async q => { calls.push(q); return { id: "m", type: "message", role: "assistant", model: MODEL, stop_reason: "end_turn", usage: { input_tokens: 1, output_tokens: 1 },
    content: [{ type: "text", text: JSON.stringify({ into: null, close_reason: null, related: [], comment: null, needs: [], note: null, why: "Because.", confidence: "high", ...a }) }] }; } } } }; };
  const E = { ...env, ANTHROPIC_API_KEY: "sk-test" };
  it("is no new post for ZyperBot's review, which looks only for the same thing", async () => {
    const t = await maintTool(), id = await posted(t);
    await env.DB.prepare("UPDATE requests SET lang = 'en'").run();
    expect((await reviewStates(E)).size).toBe(0);
    const c = api({ action: "close", close_reason: "not_enough" });
    await reviewPost(E, ctx, id, { client: c });
    expect(c.calls).toHaveLength(1);
    expect(JSON.parse(c.calls[0].messages[0].content).post.by_maintainer).toBe(true);
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("accepted");
  });
  it("maybe the same as another: the bell of the maintainer who wrote it says so, once", async () => {
    const t = await maintTool(), into = await request({ status: "accepted", title: "The clock is wrong" }), id = await posted(t);
    await env.DB.prepare("UPDATE requests SET lang = 'en'").run();
    await reviewPost(E, ctx, id, { client: api({ action: "merge", into, confidence: "medium" }) });
    await tellPending(E); await tellPending(E);
    expect(await all("SELECT person_id, request_id FROM updates")).toEqual([{ person_id: t.mid, request_id: id }]);
  });
  it("merged when ZyperBot is sure, and Undo puts it back on the board, not to New", async () => {
    const t = await maintTool(), into = await request({ status: "accepted", title: "The clock is wrong" }), id = await posted(t);
    await env.DB.prepare("UPDATE requests SET lang = 'en'").run();
    await reviewPost(E, ctx, id, { client: api({ action: "merge", into }) });
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("merged");
    await call(`/board/inbox/${id}/zyperbot/undo`, { method: "POST", cookie: t.m, form: {} });
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("accepted");
  });
});

describe("as: zyperbot, a comment", () => {
  it("is ZyperBot's, as its own are; the reporter, the followers and who works on it hear it, not who wrote it", async () => {
    const t = await maintTool(), ben = await person("ben"), ana = await person("ana"), id = await request({ status: "accepted", person_id: ben });
    await env.DB.batch([ana, t.mid].map(p => env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p)));
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "The next test build has it.", as: "zyperbot" }), { body: "The next test build has the repair." });
    const c = await one("SELECT id, person_id, body, is_dev FROM comments"), b = await bot();
    expect(c).toMatchObject({ person_id: b, body: "The next test build has the repair.", is_dev: 0 });
    expect(await all("SELECT person_id, text FROM updates ORDER BY person_id")).toEqual([ben, ana].map(p => ({ person_id: p, text: `ZyperBot commented on #${id}.` })));
    expect(await one("SELECT result FROM mcp_drafts")).toEqual({ result: `https://zyperos.com/board/${id}#c${c.id}` });
    expect(await page(`/board/${id}`)).toContain("<b>ZyperBot</b>");
  });
  it("answers no ask, and a closed item takes none", async () => {
    const t = await maintTool(), id = await request({ status: "accepted" });
    await env.DB.prepare("UPDATE requests SET asked = 'logs', asked_by = ?, asked_at = ? WHERE id = ?").bind(t.mid, Date.now(), id).run();
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "Hi", as: "zyperbot" }));
    expect((await one("SELECT asked FROM requests")).asked).toBe("logs");
    const r = await tool(t.tok, t.sid, "comment", { id, body: "Again", as: "zyperbot" });
    await env.DB.prepare("UPDATE requests SET status = 'closed'").run();
    await ok(t, r);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(1);
    expect((await one("SELECT status FROM mcp_drafts WHERE id = ?", r.data.draft)).status).toBe("waiting");
  });
  it("keeps the claim of the maintainer who wrote it", async () => {
    const t = await maintTool(), id = await request({ status: "progress" }), old = Date.now() - 5 * 86400000;
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, created_at, last_activity) VALUES (?, 1, ?, ?)").bind(id, old, old), env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, t.mid)]);
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "It works in the simulator.", as: "zyperbot" }));
    expect((await one("SELECT last_activity AS at FROM claims")).at).toBeGreaterThan(old);
  });
});

describe("as: zyperbot, when the database fails after the words are out", () => {
  // Every statement that matches fails, alone or in a batch; the rest runs
  const broken = re => {
    const no = async () => { throw new Error("D1_ERROR: Network connection lost."); }, bad = { bind: () => bad, first: no, all: no, run: no };
    return { prepare: sql => (re.test(sql) ? bad : env.DB.prepare(sql)), batch: list => (list.includes(bad) ? no() : env.DB.batch(list)) };
  };
  // The router's own write after an answer (index.js) can fail too: the person sees that, and the draft is what counts here
  const approve = (t, id, DB) => call(`/board/inbox/sessions/${id}`, { method: "POST", cookie: t.m, form: { action: "approve" }, envOver: DB ? { DB, PAGE_CACHE_SECONDS: "300" } : {} }).catch(e => { if (!DB) throw e; });
  let log;
  beforeEach(() => { log = vi.spyOn(console, "error").mockImplementation(() => {}); });
  afterEach(() => vi.restoreAllMocks());
  it("a post stays one post, approved, and the maintainers read who wrote it", async () => {
    const t = await maintTool("Tarik C"), { data } = await tool(t.tok, t.sid, "post", POST);
    await approve(t, data.draft, broken(/INSERT INTO events|'page_v'|SELECT id, title, body FROM requests WHERE id = \?/));
    const { id } = await one("SELECT id FROM requests");
    expect(await one("SELECT status, request_id, result FROM mcp_drafts")).toEqual({ status: "done", request_id: id, result: `https://zyperos.com/board/${id}` });
    // Each step that failed is in the log
    expect(log.mock.calls.filter(c => String(c[0]).startsWith("as ZyperBot"))).toHaveLength(3);
    await approve(t, data.draft);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
    expect(await page(`/board/${id}`, t.m)).toContain("<b>Tarik C</b> wrote this as ZyperBot");
  });
  it("a comment stays one comment, approved, and the maintainers read who wrote it", async () => {
    const t = await maintTool("Tarik C"), id = await request({ status: "progress", person_id: await person("ben") }), { data } = await tool(t.tok, t.sid, "comment", { id, body: "It is in the next build.", as: "zyperbot" });
    await approve(t, data.draft, broken(/FROM claim_people|INTO updates|'page_v'/));
    const c = await one("SELECT id FROM comments");
    expect(await one("SELECT status, result FROM mcp_drafts")).toEqual({ status: "done", result: `https://zyperos.com/board/${id}#c${c.id}` });
    expect(log.mock.calls.filter(x => String(x[0]).startsWith("as ZyperBot"))).toHaveLength(3);
    await approve(t, data.draft);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(1);
    expect(await page(`/board/${id}`, t.m)).toContain("<b>Tarik C</b> wrote this as ZyperBot");
  });
  it("words that are not out leave the draft as it was", async () => {
    const t = await maintTool(), { data } = await tool(t.tok, t.sid, "post", POST);
    await approve(t, data.draft, broken(/INSERT INTO requests/));
    expect(await one("SELECT status, result FROM mcp_drafts")).toEqual({ status: "waiting", result: "That did not work." });
    await approve(t, data.draft);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
  });
});

describe("as: zyperbot, who wrote it", () => {
  it("the history says ZyperBot to everyone, and the maintainers read whose tool it was", async () => {
    const t = await maintTool("Tarik C"), id = await posted(t);
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "It is in the next build.", as: "zyperbot" }));
    const [ben] = await signedIn("ben", { github: "ben" });
    // To a visitor, to a developer and to their tools: no trace of the maintainer
    const tok = await toolToken(ben), sid = (await session(tok)).id;
    for (const seen of [await page(`/board/${id}`), await page(`/board/${id}`, ben), JSON.stringify((await tool(tok, sid, "get_item", { id })).data)]) {
      expect(seen).toContain("Posted by ZyperBot");
      expect(seen).not.toContain("Tarik C");
      expect(seen).not.toContain("wrote this as ZyperBot");
    }
    const mine = (await page(`/board/${id}`, t.m)).split("<b>Tarik C</b> wrote this as ZyperBot (only maintainers see this)");
    expect(mine).toHaveLength(3);
    expect(mine[1]).toContain('<span class="via" title="Claude Code">via MCP</span>');
    const h = (await tool(t.tok, t.sid, "get_item", { id })).data.item.history;
    expect(h.filter(e => e.text === "wrote this as ZyperBot").map(e => [e.by, e.via])).toEqual([["Tarik C", "mcp"], ["Tarik C", "mcp"]]);
  });
  it("of a comment that is hidden, the maintainers still read it, and nobody else", async () => {
    const t = await maintTool("Tarik C"), id = await request({ status: "accepted" }), [ben] = await signedIn("ben", { github: "ben" });
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "The wrong words.", as: "zyperbot" }));
    await env.DB.prepare("UPDATE comments SET hidden = 1").run();
    const mine = await page(`/board/${id}`, t.m);
    expect(mine).toContain("<b>Tarik C</b> wrote this as ZyperBot (only maintainers see this)");
    expect(mine).not.toContain("The wrong words.");
    for (const c of [undefined, ben]) expect(await page(`/board/${id}`, c)).not.toContain("wrote this as ZyperBot");
  });
  it("stays with the maintainer whose two accounts become one, and so does what still waits", async () => {
    const t = await maintTool("Tarik C"), id = await posted(t), [m2, keep] = await signedIn("Tarik New", { github: "tariknew", maint: true });
    const w = await tool(t.tok, t.sid, "post", { ...POST, title: "Another" });
    await mergePeople(env.DB, keep, t.mid);
    expect(await page(`/board/${id}`, m2)).toContain("<b>Tarik New</b> wrote this as ZyperBot");
    await call(`/board/inbox/sessions/${w.data.draft}`, { method: "POST", cookie: m2, form: { action: "approve" } });
    expect((await one("SELECT title FROM requests ORDER BY id DESC")).title).toBe("Another");
  });
  it("Undo of ZyperBot's close hides its own comment, not the one that a maintainer wrote as ZyperBot", async () => {
    const t = await maintTool(), id = await request({ status: "new", title: "A new one" });
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "A maintainer's words.", as: "zyperbot" }));
    await env.DB.prepare("UPDATE requests SET lang = 'en'").run();
    const client = { beta: { messages: { create: async () => ({ id: "m", type: "message", role: "assistant", model: MODEL, stop_reason: "end_turn", usage: { input_tokens: 1, output_tokens: 1 },
      content: [{ type: "text", text: JSON.stringify({ action: "close", close_reason: "not_enough", into: null, related: [], comment: "Its own words.", needs: [], note: null, why: "Because.", confidence: "high" }) }] }) } } };
    await reviewPost({ ...env, ANTHROPIC_API_KEY: "sk-test" }, ctx, id, { client });
    expect((await one("SELECT status FROM requests")).status).toBe("closed");
    await call(`/board/inbox/${id}/zyperbot/undo`, { method: "POST", cookie: t.m, form: {} });
    expect(await all("SELECT body, hidden FROM comments ORDER BY id")).toEqual([{ body: "A maintainer's words.", hidden: 0 }, { body: "Its own words.", hidden: 1 }]);
  });
  it("is kept past the 90 days that other finished drafts stay", async () => {
    const t = await maintTool(), id = await posted(t);
    await ok(t, await tool(t.tok, t.sid, "comment", { id, body: "Mine.", }));
    const dropped = await tool(t.tok, t.sid, "comment", { id, body: "Never sent.", as: "zyperbot" });
    await call(`/board/inbox/sessions/${dropped.data.draft}`, { method: "POST", cookie: t.m, form: { action: "drop" } });
    await env.DB.prepare("UPDATE mcp_drafts SET created_at = 1").run();
    const worker = (await import("../src/index.js")).default;
    await worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 31, 9, 5) }, { ...env, ORIGIN: "https://zyperos.com" }, ctx);
    expect((await all("SELECT tool FROM mcp_drafts")).map(d => d.tool)).toEqual(["post"]);
  });
});

describe("as: zyperbot, what ZyperBot never gets", () => {
  const nothing = async () => { const b = await bot(); expect(b).toBeGreaterThan(0);
    for (const t of ["bones", "toys", "updates", "follows", "shouts"]) expect([t, (await one(`SELECT COUNT(*) AS n FROM ${t} WHERE person_id = ?`, b)).n]).toEqual([t, 0]);
    expect((await one("SELECT rank_role FROM people WHERE id = ?", b)).rank_role).toBe(null); };
  it("no bones, rank, toy, notice or thanks: accepted, commented on, released, a crash", async () => {
    const t = await maintTool(), ben = await signedIn("ben", { github: "ben" });
    for (const kind of ["bug", "idea"]) {
      const id = await posted(t, { kind }), b = await botPerson(env);
      // Long on the Board, so it is not only young
      await env.DB.prepare("UPDATE people SET seasoned_at = 0 WHERE id = ?").bind(b.id).run();
      await call(`/board/${id}/comment`, { method: "POST", cookie: ben[0], form: { body: "I see it too." } });
      await acceptItem(env, ctx, { id: t.mid, name: "tarik" }, await one("SELECT * FROM requests WHERE id = ?", id));
      await onShipped(env, ctx, id, "1.1.3");
      await onShipped(env, ctx, id, "1.1.3", { again: true });
      await giveToy(env, ctx, b.id, "duck", `req:${id}`);
      expect(await award(env, b.id, "bug_fixed", "req:9", 20, { ctx })).toBe(false);
    }
    await nothing();
  });
  it("nor as the second reporter of a merged item, or as a follower of the first", async () => {
    const t = await maintTool(), id = await posted(t), into = await request({ status: "accepted", title: "The first" });
    await env.DB.prepare("UPDATE people SET seasoned_at = 0 WHERE id = ?").bind(await bot()).run();
    await mergeItem(env, ctx, { id: t.mid, name: "tarik" }, id, { id: into, title: "The first" });
    await nothing();
  });
  it("votes and follows are as on any post", async () => {
    const t = await maintTool(), id = await posted(t), [ben, bid] = await signedIn("ben");
    await call(`/board/${id}/vote`, { method: "POST", cookie: ben, form: {} });
    expect(await one("SELECT person_id FROM votes")).toEqual({ person_id: bid });
    expect((await one("SELECT votes_n AS n FROM requests WHERE id = ?", id)).n).toBe(1);
    await env.DB.prepare("UPDATE requests SET status = 'ready', ready_in = '1.1.3-rc.3' WHERE id = ?").bind(id).run();
    expect(await page(`/board/${id}`, ben)).toContain("Works for me");
    await call(`/board/${id}/works`, { method: "POST", cookie: ben, form: {} });
    expect((await one("SELECT COUNT(*) AS n FROM works")).n).toBe(1);
  });
  it("nobody blocks the Board's own account by one of its posts", async () => {
    const t = await maintTool(), id = await posted(t);
    expect((await call(`/board/inbox/${id}/block`, { method: "POST", cookie: t.m, form: {} })).status).toBe(404);
    expect(await one("SELECT blocked FROM people WHERE id = ?", await bot())).toEqual({ blocked: 0 });
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("accepted");
  });
});

describe("as: zyperbot, no reporter to ask", () => {
  it("ask_reporter says so and changes nothing, on the site too", async () => {
    const t = await maintTool(), id = await posted(t), ben = await person("ben");
    await vote(id, ben);
    const r = await tool(t.tok, t.sid, "ask_reporter", { id, needs: ["logs"] });
    expect(r.isError).toBe(true);
    expect(r.content[0].text).toBe(`ZyperBot posted #${id}, so it has no reporter to ask. Write a comment instead.`);
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts WHERE tool = 'ask_reporter'")).n).toBe(0);
    await call(`/board/${id}/ask`, { method: "POST", cookie: t.m, form: { need: "logs" } });
    expect(await askReporter(env, ctx, { id: t.mid, name: "tarik", roles: new Set(["maint"]) }, await one("SELECT * FROM requests WHERE id = ?", id), ["logs"], "")).toBe(false);
    expect(await one("SELECT asked, asked_by FROM requests WHERE id = ?", id)).toEqual({ asked: null, asked_by: null });
    expect((await one("SELECT COUNT(*) AS n FROM updates")).n).toBe(0);
    expect(await page(`/board/${id}`, t.m)).not.toContain(`action="/board/${id}/ask"`);
    // A person's post takes it as before
    const other = await request({ status: "accepted", person_id: ben });
    expect((await tool(t.tok, t.sid, "ask_reporter", { id: other, needs: ["logs"] })).data.draft).toBeTruthy();
    expect(await page(`/board/${other}`, t.m)).toContain(`action="/board/${other}/ask"`);
  });
});
