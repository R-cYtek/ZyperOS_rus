// Approving a draft in the session. The tool shows a confirmation that the
// person answers (MCP elicitation): the call stays open as a stream, the
// confirmation goes out on it, and the answer comes back on its own POST,
// matched by its id, this session and this person (kept in D1). Only an
// accept from that session runs the draft; anything else leaves it waiting.
import { now } from "../db.js";
import { runDraft, exactChange, toolName } from "./drafts.js";

const WAIT_MS = 120000, POLL_MS = 400;

export async function answerElicit(env, sid, personId, msg, clientId = "") {
  if (!sid || typeof msg.id !== "string") return;
  const answer = msg.result && typeof msg.result === "object" ? { action: String(msg.result.action || ""), content: msg.result.content || null } : { action: "error" };
  // The same session, person and tool (grant) that was asked
  await env.DB.prepare("UPDATE mcp_elicits SET answer = ? WHERE id = ? AND session_id = ? AND person_id = ? AND answer IS NULL AND session_id IN (SELECT id FROM mcp_sessions WHERE client_id = ?)")
    .bind(JSON.stringify(answer), msg.id, sid, personId, String(clientId)).run();
}

const sse = obj => `event: message\ndata: ${JSON.stringify(obj)}\n\n`;
const sleep = ms => new Promise(r => setTimeout(r, ms));

export const approveTool = {
  name: "approve", title: "Approve a draft", scope: "approve",
  description: "Run one of your waiting drafts after you confirm it yourself in a form your tool shows. The form shows the exact change.",
  input: { type: "object", properties: { draft: { type: "integer", minimum: 1 } }, required: ["draft"], additionalProperties: false },
  async run({ env, ctx, person, session, args, rpcId }) {
    const id = Number(args.draft);
    const d = Number.isInteger(id) && await env.DB.prepare("SELECT id, tool, args, client FROM mcp_drafts WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(id, person.id).first();
    if (!d) return { error: "No such waiting draft of yours." };
    if (!session || !session.elicitation) return { error: `This tool cannot show a confirmation. Approve it on the Board: ${env.ORIGIN}/board/inbox/sessions` };
    const ask = crypto.randomUUID();
    await env.DB.prepare("INSERT INTO mcp_elicits (id, session_id, person_id, draft_id, created_at) VALUES (?, ?, ?, ?, ?)").bind(ask, session.id, person.id, d.id, now()).run();
    const { readable, writable } = new TransformStream();
    const w = writable.getWriter(), enc = new TextEncoder();
    const send = o => w.write(enc.encode(sse(o)));
    const wait = Math.min(WAIT_MS, Number(env.MCP_WAIT_MS) || WAIT_MS);
    (async () => {
      try {
        await send({ jsonrpc: "2.0", id: ask, method: "elicitation/create", params: {
          message: `Run this change on the ZyperOS Board as ${person.name}? Drafted by the tool "${toolName(d.client)}". Every word that will run:\n\n${exactChange(d.tool, JSON.parse(d.args))}`,
          requestedSchema: { type: "object", properties: { confirm: { type: "boolean", title: "Yes, run it", default: true } } } } });
        let answer = null;
        for (const end = Date.now() + wait; Date.now() < end && !answer;) {
          await sleep(POLL_MS);
          const r = await env.DB.prepare("SELECT answer FROM mcp_elicits WHERE id = ?").bind(ask).first();
          if (r && r.answer) answer = JSON.parse(r.answer);
        }
        let text;
        if (!answer) text = "No answer: it is still waiting for your OK.";
        else if (answer.action === "accept" && !(answer.content && answer.content.confirm === false)) {
          const out = await runDraft(env, ctx, person, d.id, {}, d.args);
          text = out.ok ? `Done: ${out.url}` : `It could not run: ${out.error} It still waits.`;
          await send({ jsonrpc: "2.0", id: rpcId, result: { isError: !out.ok, content: [{ type: "text", text }] } });
          return;
        } else text = "Declined: it is still waiting.";
        await send({ jsonrpc: "2.0", id: rpcId, result: { content: [{ type: "text", text }] } });
      } catch {
        try { await send({ jsonrpc: "2.0", id: rpcId, result: { isError: true, content: [{ type: "text", text: "That did not work. The draft still waits." }] } }); } catch {}
      } finally {
        await env.DB.prepare("DELETE FROM mcp_elicits WHERE id = ?").bind(ask).run().catch(() => {});
        try { await w.close(); } catch {}
      }
    })();
    return new Response(readable, { headers: { "content-type": "text/event-stream", "cache-control": "no-store" } });
  },
};
