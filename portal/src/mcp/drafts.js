// "From your sessions": a maintainer's tools' public changes, waiting for
// that maintainer. Approve runs the stored call with every check, as if it
// were made now; a call the item no longer allows is refused and stays.
import { html, done, redirect } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "../pages/layout.js";
import { runCall, DEFS, clean } from "./writes.js";
import { px } from "../pages/pixel.js";
import { STATUS } from "../pages/parts.js";
import { now } from "../db.js";
import { tr, tk } from "../i18n.js";

const TEXT = { comment: ["body"], ask_reporter: ["note"], post: ["title", "body"], done_item: ["add"] };
const LIMIT = { body: 3000, note: 300, title: 120, add: 200 };

// A tool's name on one line, short: it comes from the tool itself
export const toolName = s => String(s || "a tool").replace(/[\u0000-\u001f\u007f\u2028\u2029]+/g, " ").trim().slice(0, 60) || "a tool";

// The whole change, every word that will run (a summary can be cut short)
// Anything that shows as nothing (controls, format and direction marks,
// zero-width and tag characters, soft hyphens, variation selectors, blank
// fillers) is shown as its code, never acted on; line breaks and tabs stay
const HIDDEN = /(?![\n\t])[\p{Cc}\p{Cf}\p{Zl}\p{Zp}\u034f\u115f\u1160\u3164\uffa0\ufe00-\ufe0f\u{e0000}-\u{e007f}\u{e0100}-\u{e01ef}]/gu;
const VISIBLE = s => s.replace(HIDDEN, c => { const n = c.codePointAt(0); return n > 0xffff ? `\\u{${n.toString(16)}}` : "\\u" + n.toString(16).padStart(4, "0"); });
// Each value that will run: [label, text, long]. Long ones show as a quoted block
function changeFields(tool, raw) {
  const a = clean(tool, raw);
  const f = [];
  if (Number.isInteger(a.id)) f.push([tk("Item"), `#${a.id}`]);
  if (Number.isInteger(a.into)) f.push([tk("Into"), `#${a.into}`]);
  for (const [k, label, long] of [["kind", tk("Kind")], ["handheld", tk("Handheld")], ["title", tk("Title"), 1], ["body", tk("Text"), 1], ["reason", tk("Reason"), 1], ["note", tk("Note"), 1], ["version", tk("Version")]])
    if (typeof a[k] === "string" && a[k] !== "") f.push([label, a[k], long]);
  if (a.add) f.push([tk("Done means line"), a.add, 1]);
  if (Number.isInteger(a.tick)) f.push([tk("Ticks line"), String(a.tick)]);
  if (Array.isArray(a.needs) && a.needs.length) f.push([tk("Asks for"), a.needs.join(", ")]);
  return { a, f };
}
export function exactChange(tool, raw) {
  // Numbers as numbers; every text value quoted, so a line break inside it shows as \n
  const { f } = changeFields(tool, raw);
  const lines = f.map(([label, v]) => label === "Item" || label === "Into" || label === "Ticks line" ? `${label}: ${v}` : `${label}: ${VISIBLE(JSON.stringify(v))}`);
  return `${(DEFS[tool] && DEFS[tool].title) || "Post"}\n${lines.join("\n")}`;
}

// The change card: what it does as the title, the item (or both, for a
// merge) with its status, then every word that will run, marks made visible
const ACT = { comment: a => tr("Comment on #{id}", { id: a.id }), merge: a => tr("Merge #{id} into #{into}", { id: a.id, into: a.into }), close: a => tr("Close #{id}", { id: a.id }), ask_reporter: a => tr("Ask the reporter of #{id}", { id: a.id }),
  accept: a => tr("Accept #{id}", { id: a.id }), works: a => tr("Works for me on #{id}", { id: a.id }), still_broken: a => tr("Still broken on #{id}", { id: a.id }), done_item: a => tr("Add a Done means line to #{id}", { id: a.id }),
  post: a => {
    const bug = a.kind === "bug", site = a.for && (a.for.provider === "github" ? "GitHub" : "Discord");
    return !a.for ? (bug ? tr("Post a bug") : tr("Post an idea")) : bug ? tr("Post a bug for {name} ({site} {id})", { name: a.for.name, site, id: a.for.id }) : tr("Post an idea for {name} ({site} {id})", { name: a.for.name, site, id: a.for.id });
  } };
const GLYPH = { merge: "merge", close: "x", ask_reporter: "bug", post: "idea" };
async function changeCard(env, d) {
  const { a, f } = changeFields(d.tool, JSON.parse(d.args));
  const ids = [a.id, a.into].filter(Number.isInteger);
  const items = ids.length ? (await env.DB.prepare(`SELECT id, title, status FROM requests WHERE id IN (${ids.map(() => "?").join(",")})`).bind(...ids).all()).results : [];
  const item = id => { const r = items.find(x => x.id === id); return r ? html`<a href="${`/board/${r.id}`}">${r.title}</a><span class="${`chip ${r.status}`}">${tr(STATUS[r.status] || r.status)}</span>` : html`#${id}`; };
  const merge = d.tool === "merge" && Number.isInteger(a.into);
  const act = (ACT[d.tool] || (() => (DEFS[d.tool] && DEFS[d.tool].title) || "Post"))(a);
  const long = f.filter(x => x[2]), short = f.filter(x => !x[2] && x[0] !== "Item" && x[0] !== "Into");
  const body = merge ? html`<div class="twoitems"><p><b>#${a.id}</b> ${item(a.id)}</p><p class="arrow">${px("merge")} ${tr("goes into")}</p><p><b>#${a.into}</b> ${item(a.into)}</p></div><p class="small" style="margin:0">${tr("Its votes and followers move to #{into}.", { into: a.into })}</p>`
    : html`${long.map(([label, v]) => html`<p class="lbl">${tr("{label}: every word that will run", { label: tr(label) })}</p><blockquote class="exact">${VISIBLE(v)}</blockquote>`)}`;
  return html`<article class="chg"><div class="hd"><span class="tooltile sm">${px(GLYPH[d.tool] || "term")}</span><div><p class="act">${act}</p><p class="item">${merge ? tr("Two items") : Number.isInteger(a.id) ? item(a.id) : tr("A new post")}</p></div></div>
<div class="bd">${body}${short.map(([label, v]) => html`<p class="small" style="margin:0">${tr(label)}: ${VISIBLE(v)}</p>`)}<p class="by">${px("term")} ${tr("Drafted by the tool {name}", { name: toolName(d.client) })}</p></div></article>`;
}

// Run one waiting draft of this person; edited: new text for its text fields;
// shown: the args the person confirmed (refused if the draft changed since)
export async function runDraft(env, ctx, person, draftId, edited = {}, shown = null, via = "browser") {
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
  await env.DB.prepare("UPDATE mcp_drafts SET status = 'done', result = ?, args = ?, approved_via = ?, approved_at = ? WHERE id = ?").bind(out.url || "", JSON.stringify(args), via, now(), d.id).run();
  return { ok: true, url: out.url };
}

export async function draftsPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Finbox%2Fsessions");
  const rows = (await env.DB.prepare("SELECT * FROM mcp_drafts WHERE person_id = ? AND status = 'waiting' ORDER BY id").bind(p.id).all()).results;
  return page({ title: tr("From your sessions"), person: p, crumb: tr("From your sessions"), body: html`<a class="back" href="/board/inbox">${tr("‹ To review")}</a><h1>${tr("From your sessions")}</h1>
<p class="sub">${tr("{n} changes wait for your OK. Approve runs it now, with every check; you can edit the words first.", { n: rows.length })}</p>
<div class="stack">${rows.map(d => { const a = JSON.parse(d.args); return html`<form method="post" action="${`/board/inbox/sessions/${d.id}`}" class="box stack">
<p class="meta">${d.client} · ${d.request_id ? html`<a href="${`/board/${d.request_id}`}">#${d.request_id}</a> · ` : ""}${DEFS[d.tool] ? DEFS[d.tool].title : "Post"}</p>
<p><b>${d.summary}</b></p>
${changeFields(d.tool, a).f.filter(x => !x[2] && x[0] !== "Item").map(([label, v]) => html`<p class="small">${tr(label)}: ${VISIBLE(v)}</p>`)}
${(TEXT[d.tool] || []).filter(k => a[k] !== undefined).map(k => html`<label for="${k + d.id}">${k === "body" ? tr("Text") : k === "note" ? tr("Note") : k === "add" ? tr("Done means line") : tr("Title")}</label><textarea id="${k + d.id}" name="${k}" class="short" maxlength="${LIMIT[k]}">${a[k] || ""}</textarea>`)}
${d.result ? html`<p class="small warn">${tr("Last try: {result}", { result: d.result })}</p>` : ""}
<div class="btns"><button class="btn pri" name="action" value="approve">${tr("Approve")}</button><button class="btn quiet" name="action" value="drop">${tr("Drop")}</button></div></form>`; })}</div>` });
}

// One draft's page, opened from the tool's link: every word, then Approve
export async function approvePage(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/inbox/sessions/${id}/approve`));
  const d = await env.DB.prepare("SELECT * FROM mcp_drafts WHERE id = ? AND person_id = ?").bind(id, p.id).first();
  if (!d) return notFound();
  if (d.status !== "waiting") return page({ title: tr("Draft"), person: p, body: html`<h1>${d.status === "done" ? tr("It already ran") : tr("It was dropped")}</h1><p><a href="/board/inbox/sessions">${tr("Your drafts")}</a></p>` });
  return page({ title: tr("Approve a change"), person: p, crumb: tr("Approve"), body: html`<a class="back" href="/board/inbox/sessions">${tr("‹ Your drafts")}</a><h1>${tr("Approve this change?")}</h1>
${await changeCard(env, d)}
<form method="post" action="${`/board/inbox/sessions/${d.id}`}"><div class="apart"><button class="btn textonly" name="action" value="drop">${tr("Drop it")}</button><button class="btn pri big" name="action" value="approve">${tr("Approve")}</button></div></form>` });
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
