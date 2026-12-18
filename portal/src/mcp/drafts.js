// "From your sessions": a maintainer's tools' public changes, waiting for
// that maintainer. Approve runs the stored call with every check, as if it
// were made now; a call the item no longer allows is refused and stays.
import { html, done, redirect } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "../pages/layout.js";
import { runCall, DEFS } from "./writes.js";

const TEXT = { comment: ["body"], ask_reporter: ["note"], post: ["title", "body"] };
const LIMIT = { body: 3000, note: 300, title: 120 };

// Run one waiting draft of this person; edited: new text for its text fields
export async function runDraft(env, ctx, person, draftId, edited = {}) {
  const d = await env.DB.prepare("SELECT * FROM mcp_drafts WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(draftId, person.id).first();
  if (!d) return { ok: false, error: "No such draft." };
  const args = JSON.parse(d.args);
  for (const k of TEXT[d.tool] || []) if (typeof edited[k] === "string" && edited[k].trim()) args[k] = edited[k].slice(0, LIMIT[k] || 3000);
  const out = await runCall(env, ctx, person, d.client, d.tool, args);
  if (out.error) {
    await env.DB.prepare("UPDATE mcp_drafts SET result = ? WHERE id = ?").bind(out.error, d.id).run();
    return { ok: false, error: out.error };
  }
  await env.DB.prepare("UPDATE mcp_drafts SET status = 'done', result = ?, args = ? WHERE id = ?").bind(out.url || "", JSON.stringify(args), d.id).run();
  return { ok: true, url: out.url };
}

export async function draftsPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Finbox%2Fsessions");
  const rows = (await env.DB.prepare("SELECT * FROM mcp_drafts WHERE person_id = ? AND status = 'waiting' ORDER BY id").bind(p.id).all()).results;
  return page({ title: "From your sessions", person: p, crumb: "From your sessions", body: html`<a class="back" href="/board/inbox">‹ To review</a><h1>From your sessions</h1>
<p class="sub">${rows.length === 1 ? "1 change waits" : `${rows.length} changes wait`} for your OK. Approve runs it now, with every check; you can edit the words first.</p>
<div class="stack">${rows.map(d => { const a = JSON.parse(d.args); return html`<form method="post" action="${`/board/inbox/sessions/${d.id}`}" class="box stack">
<p class="meta">${d.client} · ${d.request_id ? html`<a href="${`/board/${d.request_id}`}">#${d.request_id}</a> · ` : ""}${DEFS[d.tool] ? DEFS[d.tool].title : "Post"}</p>
<p><b>${d.summary}</b></p>
${(TEXT[d.tool] || []).map(k => html`<label for="${k + d.id}">${k === "body" ? "Text" : k === "note" ? "Note" : "Title"}</label><textarea id="${k + d.id}" name="${k}" class="short" maxlength="${LIMIT[k]}">${a[k] || ""}</textarea>`)}
${d.result ? html`<p class="small warn">Last try: ${d.result}</p>` : ""}
<div class="btns"><button class="btn pri" name="action" value="approve">Approve</button><button class="btn quiet" name="action" value="drop">Drop</button></div></form>`; })}</div>` });
}

export async function draftAnswer(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return notFound();
  const d = await env.DB.prepare("SELECT id FROM mcp_drafts WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(id, p.id).first();
  if (!d) return notFound();
  const f = await req.formData();
  if (f.get("action") === "drop") {
    await env.DB.prepare("UPDATE mcp_drafts SET status = 'dropped' WHERE id = ?").bind(id).run();
    return done("/board/inbox/sessions", "saved");
  }
  const edited = Object.fromEntries(["body", "note", "title"].map(k => [k, f.get(k)]).filter(([, v]) => typeof v === "string"));
  const r = await runDraft(env, ctx, p, id, edited);
  return done("/board/inbox/sessions", r.ok ? "saved" : "not-done");
}
