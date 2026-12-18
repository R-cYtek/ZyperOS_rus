// "From your sessions": a maintainer's tools' public changes, waiting for
// that maintainer. Approve runs the stored call with every check, as if it
// were made now; a call the item no longer allows is refused and stays.
import { html, done, redirect } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "../pages/layout.js";
import { runCall, DEFS, clean } from "./writes.js";

const TEXT = { comment: ["body"], ask_reporter: ["note"], post: ["title", "body"], done_item: ["add"] };
const LIMIT = { body: 3000, note: 300, title: 120, add: 200 };

// A tool's name on one line, short: it comes from the tool itself
export const toolName = s => String(s || "a tool").replace(/[\u0000-\u001f\u007f\u2028\u2029]+/g, " ").trim().slice(0, 60) || "a tool";

// The whole change, every word that will run (a summary can be cut short)
// Invisible line, paragraph and direction marks: shown as \\uXXXX, never acted on
const VISIBLE = s => s.replace(/[\u0085\u2028\u2029\u200e\u200f\u202a-\u202e\u2066-\u2069\ufeff]/g, c => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0"));
export function exactChange(tool, raw) {
  const a = clean(tool, raw);
  const lines = [];
  // Numbers as numbers; every text value quoted, so a line break inside it shows as \n
  if (Number.isInteger(a.id)) lines.push(`Item: #${a.id}`);
  if (Number.isInteger(a.into)) lines.push(`Into: #${a.into}`);
  for (const [k, label] of [["kind", "Kind"], ["handheld", "Handheld"], ["title", "Title"], ["body", "Text"], ["reason", "Reason"], ["note", "Note"], ["version", "Version"]])
    if (typeof a[k] === "string" && a[k] !== "") lines.push(`${label}: ${VISIBLE(JSON.stringify(a[k]))}`);
  if (a.add) lines.push(`Done means line: ${VISIBLE(JSON.stringify(a.add))}`);
  if (Array.isArray(a.needs) && a.needs.length) lines.push(`Asks for: ${JSON.stringify(a.needs.join(", "))}`);
  return `${(DEFS[tool] && DEFS[tool].title) || "Post"}\n${lines.join("\n")}`;
}

// Run one waiting draft of this person; edited: new text for its text fields;
// shown: the args the person confirmed (refused if the draft changed since)
export async function runDraft(env, ctx, person, draftId, edited = {}, shown = null) {
  // Claimed first (marked done), so two approvals at once run it once
  const d = await env.DB.prepare("UPDATE mcp_drafts SET status = 'done', result = 'running' WHERE id = ? AND person_id = ? AND status = 'waiting' RETURNING *").bind(draftId, person.id).first();
  if (!d) return { ok: false, error: "No such waiting draft." };
  const back = async error => { await env.DB.prepare("UPDATE mcp_drafts SET status = 'waiting', result = ? WHERE id = ?").bind(error, d.id).run(); return { ok: false, error }; };
  if (shown !== null && d.args !== shown) return back("The draft changed after the confirmation was shown.");
  const args = clean(d.tool, JSON.parse(d.args));
  for (const k of TEXT[d.tool] || []) if (typeof edited[k] === "string" && edited[k].trim()) args[k] = edited[k].slice(0, LIMIT[k] || 3000);
  let out;
  try { out = await runCall(env, ctx, person, d.client, d.tool, args); } catch { return back("That did not work."); }
  if (out.error) return back(out.error);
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
${(TEXT[d.tool] || []).filter(k => a[k] !== undefined).map(k => html`<label for="${k + d.id}">${k === "body" ? "Text" : k === "note" ? "Note" : k === "add" ? "Done means line" : "Title"}</label><textarea id="${k + d.id}" name="${k}" class="short" maxlength="${LIMIT[k]}">${a[k] || ""}</textarea>`)}
${d.result ? html`<p class="small warn">Last try: ${d.result}</p>` : ""}
<div class="btns"><button class="btn pri" name="action" value="approve">Approve</button><button class="btn quiet" name="action" value="drop">Drop</button></div></form>`; })}</div>` });
}

// One draft's page, opened from the tool's link: every word, then Approve
export async function approvePage(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/inbox/sessions/${id}/approve`));
  const d = await env.DB.prepare("SELECT * FROM mcp_drafts WHERE id = ? AND person_id = ?").bind(id, p.id).first();
  if (!d) return notFound();
  if (d.status !== "waiting") return page({ title: "Draft", person: p, body: html`<h1>${d.status === "done" ? "It already ran" : "It was dropped"}</h1><p><a href="/board/inbox/sessions">Your drafts</a></p>` });
  return page({ title: "Approve a change", person: p, crumb: "Approve", body: html`<a class="back" href="/board/inbox/sessions">‹ Your drafts</a><h1>Approve this change?</h1>
<p class="sub">Drafted by the tool "${toolName(d.client)}". Every word that will run:</p><pre class="welcome">${exactChange(d.tool, JSON.parse(d.args))}</pre>
<form method="post" action="${`/board/inbox/sessions/${d.id}`}"><div class="btns"><button class="btn pri" name="action" value="approve">Approve</button><button class="btn quiet" name="action" value="drop">Drop</button></div></form>` });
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
  const edited = Object.fromEntries(["body", "note", "title", "add"].map(k => [k, f.get(k)]).filter(([, v]) => typeof v === "string"));
  const r = await runDraft(env, ctx, p, id, edited);
  return done("/board/inbox/sessions", r.ok ? "saved" : "not-done");
}
