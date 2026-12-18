// The launch import: requests moved here from Discord and GitHub arrive as
// drafts only maintainers see; a maintainer edits each, then publishes or
// discards it. Their authors own them when they sign in with that account.
import { html, json, redirect, done } from "./http.js";
import { now, addEvent, setStatus } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { cutTitle, BODY_MAX, handhelds, versions } from "./requests.js";
import { planVersion } from "./plans.js";
import { page, notFound } from "./pages/layout.js";

const FROM = { discord: "Discord", github: "GitHub" };
// The tracker's own items: no link, never shown as a source
const TRACKER = "tracker";

export function tokenOk(req, env) {
  const want = env.IMPORT_TOKEN || "";
  const got = (req.headers.get("Authorization") || "").replace(/^Bearer /, "");
  if (!want || got.length !== want.length) return false;
  let d = 0;
  for (let i = 0; i < want.length; i++) d |= want.charCodeAt(i) ^ got.charCodeAt(i);
  return d === 0;
}

export async function importDrafts(req, env) {
  if (!tokenOk(req, env)) return json({ error: "no" }, 401);
  let items;
  try { items = await req.json(); } catch { return json({ error: "not JSON" }, 400); }
  if (!Array.isArray(items)) return json({ error: "an array, please" }, 400);
  for (const x of items) {
    if (x.origin_provider === TRACKER) {
      if (!["bug", "idea"].includes(x.kind) || !cutTitle(x.title) || !/^[\w-]{1,20}$/.test(String(x.origin_id || ""))) return json({ error: "a tracker item needs kind, title and origin_id", item: x.title || null }, 400);
      continue;
    }
    if (!["bug", "idea"].includes(x.kind) || !cutTitle(x.title) || !FROM[x.origin_provider] || !x.origin_id || !/^https:\/\//.test(x.origin_url || ""))
      return json({ error: "each item needs kind, title, origin_provider, origin_id and an https origin_url", item: x.title || null }, 400);
    // GitHub logins change hands; only the account's number is kept
    if (x.origin_provider === "github" && !/^\d+$/.test(String(x.origin_id))) return json({ error: "a GitHub origin_id is the account's number", item: x.title }, 400);
  }
  let created = 0, skipped = 0;
  for (const x of items) {
    const t = now();
    if (x.origin_provider === TRACKER && await env.DB.prepare("SELECT 1 FROM requests WHERE origin_provider = 'tracker' AND origin_id = ?").bind(String(x.origin_id)).first()) { skipped++; continue; }
    const r = await env.DB.prepare(`INSERT OR IGNORE INTO requests (kind, title, body, status, area, handheld, origin_provider, origin_id, origin_name, origin_url, created_at, updated_at)
      VALUES (?, ?, ?, 'draft', ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id`).bind(x.kind, cutTitle(x.title), String(x.body || "").slice(0, BODY_MAX),
      ["firmware", "site", "discord"].includes(x.area) ? x.area : "firmware", handhelds().includes(x.handheld) ? x.handheld : "Every handheld",
      x.origin_provider, String(x.origin_id), String(x.origin_name || "").slice(0, 60), x.origin_provider === TRACKER ? null : x.origin_url, t, t).first();
    if (r) { created++; if (FROM[x.origin_provider]) await addEvent(env.DB, r.id, `Moved here from ${FROM[x.origin_provider]}`); } else skipped++;
  }
  return json({ created, skipped });
}

export async function draftsPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const rows = (await env.DB.prepare("SELECT id, kind, title, body, origin_provider, origin_name, origin_url FROM requests WHERE status = 'draft' ORDER BY id").all()).results;
  // Most of what is waiting shipped in the newest release
  const fin = (await versions(env)).filter(v => !v.includes("-"))[0] || "";
  return page({ title: "Drafts", person: p, body: html`<a class="back" href="/board/inbox">‹ To review</a><h1>Drafts</h1>
<p class="sub">${rows.length} moved here from Discord and GitHub. Edit each one, then publish it or discard it. Nobody else sees them.</p>
${rows.map(r => html`<form method="post" action="${`/board/inbox/${r.id}/draft`}" class="ibx stack">
<p class="meta">${r.kind === "bug" ? "Bug" : "Idea"} · ${FROM[r.origin_provider] ? html`from ${r.origin_name || "someone"} on ${FROM[r.origin_provider]} · <a href="${r.origin_url}">source</a>` : "from the tracker"}</p>
<label for="${"t" + r.id}">Title</label><input id="${"t" + r.id}" name="title" value="${r.title}" maxlength="120">
<label for="${"b" + r.id}">Text</label><textarea id="${"b" + r.id}" name="body" class="short">${r.body}</textarea>
<div class="ibtn"><button class="btn pri" name="action" value="publish">Publish</button>
<span class="relas"><button class="btn" name="action" value="released">Publish as released in</button><label class="sr" for="${"v" + r.id}">Version</label><input id="${"v" + r.id}" name="version" value="${fin}" size="7" maxlength="12"></span>
<button class="btn" name="action" value="save">Save</button>
<button class="btn quiet" name="action" value="discard">Discard</button></div></form>`)}` });
}

export async function saveDraft(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const r = await env.DB.prepare("SELECT id FROM requests WHERE id = ? AND status = 'draft'").bind(id).first();
  if (!r) return notFound();
  const f = await req.formData();
  const title = cutTitle(f.get("title")), body = f.get("body");
  if (title) await env.DB.prepare("UPDATE requests SET title = ?, updated_at = ? WHERE id = ?").bind(title, now(), id).run();
  if (body != null) await env.DB.prepare("UPDATE requests SET body = ? WHERE id = ?").bind(String(body).trim().slice(0, BODY_MAX), id).run();
  const action = f.get("action");
  if (action === "publish") await setStatus(env.DB, id, "accepted", "Accepted");
  if (action === "released") {
    const v = planVersion(f.get("version"));
    if (!v) return done(`/board/inbox?drafts=1`, "not-version");
    await setStatus(env.DB, id, "released", `Released in ${v}`, { released_in: v });
  }
  if (action === "discard") await setStatus(env.DB, id, "hidden", "Discarded");
  return done("/board/inbox?drafts=1", "saved");
}

export function originLine(r) {
  if (!r.origin_provider || !FROM[r.origin_provider]) return "";
  return html`<p class="small">from ${r.origin_name || "someone"} on ${FROM[r.origin_provider]}${r.origin_url ? html` · <a href="${r.origin_url}">where it started</a>` : ""}</p>`;
}
