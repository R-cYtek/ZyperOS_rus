// Approving a draft: the tool opens a link; only the person's signed-in
// browser approves on the Board. The token alone can never approve.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, rpc, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function setup({ url = true } = {}) {
  const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
  const tok = await toolToken(m, { approve: true });
  const s = await session(tok, url ? { elicitation: { form: {}, url: {} } } : { elicitation: {} });
  const id = await request({ status: "accepted" });
  await tool(tok, s.id, "comment", { id, body: "Fixed in rc.4." });
  const draft = (await one("SELECT id FROM mcp_drafts")).id;
  return { m, tok, sid: s.id, draft, id };
}
async function events(res) {
  const reader = res.body.getReader(), dec = new TextDecoder();
  let buf = "";
  return { async next() {
    for (;;) {
      const i = buf.indexOf("\n\n");
      if (i >= 0) { const ev = buf.slice(0, i); buf = buf.slice(i + 2); const d = ev.split("\n").find(l => l.startsWith("data: ")); return d ? JSON.parse(d.slice(6)) : null; }
      const { done, value } = await reader.read();
      if (done) return null;
      buf += dec.decode(value, { stream: true });
    } } };
}

describe("the approval page", () => {
  it("shows the change as a card: the action, the item and its status, every word, who drafted it", async () => {
    const { m, draft, id } = await setup();
    await env.DB.prepare("UPDATE requests SET title = 'Screen stays black after sleep' WHERE id = ?").bind(id).run();
    const page = await (await call(`/board/inbox/sessions/${draft}/approve`, { cookie: m })).text();
    expect(page).toContain('<article class="chg">');
    expect(page).toContain(`<p class="act">Comment on #${id}</p>`);
    expect(page).toContain(`<a href="/board/${id}">Screen stays black after sleep</a><span class="chip accepted">Accepted</span>`);
    expect(page).toContain('<p class="lbl">Text: every word that will run</p><blockquote class="exact">Fixed in rc.4.</blockquote>');
    expect(page).toContain("Drafted by the tool Claude Code");
    expect(page).toMatch(/<div class="apart"><button class="btn textonly" name="action" value="drop">Drop it<\/button><button class="btn pri big" name="action" value="approve">Approve<\/button><\/div>/);
  });
  it("shows hidden line and direction marks as codes, never acts on them", async () => {
    const { m, draft } = await setup();
    await env.DB.prepare("UPDATE mcp_drafts SET args = json_set(args, '$.body', ?) WHERE id = ?").bind("a\u202eb\u2028c", draft).run();
    const page = await (await call(`/board/inbox/sessions/${draft}/approve`, { cookie: m })).text();
    expect(page).not.toMatch(/[\u202e\u2028]/);
    expect(page).toContain("a\\u202eb\\u2028c");
  });
  it("a merge shows both items", async () => {
    const { m, tok, sid } = await setup();
    const a = await request({ status: "new", title: "Black screen when I wake my Brick" });
    const b = await request({ status: "progress", title: "Screen stays black after sleep" });
    await tool(tok, sid, "merge", { id: a, into: b });
    const d = (await one("SELECT id FROM mcp_drafts WHERE tool = 'merge'")).id;
    const page = await (await call(`/board/inbox/sessions/${d}/approve`, { cookie: m })).text();
    expect(page).toContain(`<p class="act">Merge #${a} into #${b}</p>`);
    expect(page).toContain(`<a href="/board/${a}">Black screen when I wake my Brick</a>`);
    expect(page).toContain(`<a href="/board/${b}">Screen stays black after sleep</a>`);
    expect(page).toContain("Its votes and followers move");
  });
});

describe("approve", () => {
  it("opens the draft's page on the Board; approving there in the browser runs it, and the tool hears", async () => {
    const { m, tok, sid, draft } = await setup();
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid }));
    const ask = await ev.next();
    expect(ask.method).toBe("elicitation/create");
    expect(ask.params.mode).toBe("url");
    expect(ask.params.url).toBe(`https://zyperos.com/board/inbox/sessions/${draft}/approve`);
    const page = await (await call(`/board/inbox/sessions/${draft}/approve`, { cookie: m })).text();
    expect(page).toContain('<blockquote class="exact">Fixed in rc.4.</blockquote>');
    await call(`/board/inbox/sessions/${draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    const complete = await ev.next();
    expect(complete.method).toBe("notifications/elicitation/complete");
    const done = await ev.next();
    expect(JSON.stringify(done.result)).toContain("Done");
    expect((await one("SELECT body FROM comments")).body).toBe("Fixed in rc.4.");
  });
  it("the token alone cannot approve on the Board", async () => {
    const { tok, draft } = await setup();
    const r = await call(`/board/inbox/sessions/${draft}`, { method: "POST", headers: { authorization: "Bearer " + tok }, form: { action: "approve" } });
    expect(r.status).toBe(404);
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("waiting");
  });
  it("a tool without links gets the link to open", async () => {
    const { tok, sid, draft } = await setup({ url: false });
    const r = await tool(tok, sid, "approve", { draft });
    expect(r.isError).toBeFalsy();
    expect(r.data.open).toBe(`https://zyperos.com/board/inbox/sessions/${draft}/approve`);
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("waiting");
  });
  it("declining in the tool ends the wait, and the draft still waits", async () => {
    const { tok, sid, draft } = await setup();
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid }));
    const ask = await ev.next();
    await rpc(tok, null, null, { session: sid, raw: JSON.stringify({ jsonrpc: "2.0", id: ask.id, result: { action: "decline" } }) });
    expect(JSON.stringify(await ev.next())).toContain("still waits");
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("waiting");
  });
  it("no approval in time ends the wait; the draft still waits", async () => {
    const { tok, sid, draft } = await setup();
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid, envOver: { MCP_WAIT_MS: "900" } }));
    await ev.next();
    expect(JSON.stringify(await ev.next())).toContain("still waits");
  });
});
