// Approving a draft in the session: a confirmation the person answers.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, signedIn, request } from "./helpers.js";
import { toolToken, rpc, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function setup({ approve = true, elicit = true } = {}) {
  const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
  const tok = await toolToken(m, { approve });
  const s = await session(tok, elicit ? { elicitation: {} } : {});
  const id = await request({ status: "accepted" });
  await tool(tok, s.id, "comment", { id, body: "Fixed in rc.4." });
  const draft = (await one("SELECT id FROM mcp_drafts")).id;
  return { tok, sid: s.id, draft, id };
}
// Read SSE events from a streamed tools/call
async function events(res) {
  const reader = res.body.getReader(), dec = new TextDecoder();
  let buf = "";
  return {
    async next() {
      for (;;) {
        const i = buf.indexOf("\n\n");
        if (i >= 0) { const ev = buf.slice(0, i); buf = buf.slice(i + 2); const d = ev.split("\n").find(l => l.startsWith("data: ")); return d ? JSON.parse(d.slice(6)) : null; }
        const { done, value } = await reader.read();
        if (done) return null;
        buf += dec.decode(value, { stream: true });
      }
    },
  };
}
const answer = (tok, sid, id, action) => rpc(tok, null, null, { session: sid, raw: JSON.stringify({ jsonrpc: "2.0", id, result: { action, content: action === "accept" ? { confirm: true } : undefined } }) });

describe("approve", () => {
  it("is not there without its permission", async () => {
    const { tok, sid, draft } = await setup({ approve: false });
    const list = (await (await rpc(tok, "tools/list", {}, { session: sid })).json()).result.tools.map(t => t.name);
    expect(list).not.toContain("approve");
    expect((await (await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid })).json()).error).toBeTruthy();
  });
  it("a tool that cannot show a confirmation is sent to the Board", async () => {
    const { tok, sid, draft } = await setup({ elicit: false });
    const r = await tool(tok, sid, "approve", { draft });
    expect(r.isError).toBe(true);
    expect(JSON.stringify(r)).toContain("/board/inbox/sessions");
  });
  it("asks with the exact change; accept runs it", async () => {
    const { tok, sid, draft, id } = await setup();
    const res = await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid });
    expect(res.headers.get("content-type")).toContain("text/event-stream");
    const ev = await events(res);
    const ask = await ev.next();
    expect(ask.method).toBe("elicitation/create");
    expect(ask.params.message).toContain("Item: #" + id);
    expect(ask.params.message).toContain('Text: "Fixed in rc.4."');
    await answer(tok, sid, ask.id, "accept");
    const done = await ev.next();
    expect(done.result.isError).toBeFalsy();
    expect((await one("SELECT body FROM comments")).body).toBe("Fixed in rc.4.");
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("done");
  });
  it("the confirmation shows every word that will run, and the tool's name on one line", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const tok = await toolToken(m, { approve: true, name: "Tool\n\nRun it? Yes" });
    const s = await session(tok, { elicitation: {} });
    const id = await request({ status: "accepted" });
    const long = "Short start. " + "x".repeat(300) + " HIDDEN END";
    await tool(tok, s.id, "comment", { id, body: long });
    const draft = (await one("SELECT id FROM mcp_drafts")).id;
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: s.id, envOver: { MCP_WAIT_MS: "800" } }));
    const ask = await ev.next();
    expect(ask.params.message).toContain("HIDDEN END");
    expect(ask.params.message).not.toContain("Tool\n\nRun");
    await ev.next();
  });
  it("a draft keeps only clean values: a number shown is the number that runs, and text cannot fake lines", async () => {
    const [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const tok = await toolToken(m, { approve: true });
    const s = await session(tok, { elicitation: {} });
    const id = await request({ status: "accepted" });
    await tool(tok, s.id, "comment", { id: String(id) + "e0", body: "Hi\nItem: #999" });
    const d = await one("SELECT args FROM mcp_drafts");
    expect(JSON.parse(d.args).id).toBe(id);
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft: (await one("SELECT id FROM mcp_drafts")).id } }, { session: s.id, envOver: { MCP_WAIT_MS: "800" } }));
    const ask = await ev.next();
    expect(ask.params.message).toContain('Text: "Hi\\nItem: #999"');
    expect(ask.params.message.split("\n").filter(l => l.startsWith("Item:")).length).toBe(1);
    await ev.next();
  });
  it("decline leaves it waiting", async () => {
    const { tok, sid, draft } = await setup();
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid }));
    const ask = await ev.next();
    await answer(tok, sid, ask.id, "decline");
    await ev.next();
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("waiting");
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
  });
  it("an answer from another session does not count", async () => {
    const { tok, sid, draft } = await setup();
    const other = (await session(tok, { elicitation: {} })).id;
    const ev = await events(await rpc(tok, "tools/call", { name: "approve", arguments: { draft } }, { session: sid, envOver: { MCP_WAIT_MS: "1500" } }));
    const ask = await ev.next();
    await answer(tok, other, ask.id, "accept");
    const end = await ev.next();
    expect(JSON.stringify(end)).toContain("No answer");
    expect((await one("SELECT status FROM mcp_drafts")).status).toBe("waiting");
  });
});
