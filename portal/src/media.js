// Pictures on a request: JPEG, PNG or WebP (told by their first bytes, not
// their names), 3 a request, 5 MB each, kept in R2.
import { html, redirect } from "./http.js";
import { now, requestById } from "./db.js";
import { currentPerson, randomToken } from "./auth/session.js";
import { canSee } from "./requests.js";
import { page, notFound } from "./pages/layout.js";

const MAX = 5 * 1024 * 1024, PER = 3;
// Served for an hour at a time (see serve)
function kindOf(b) {
  if (b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) return ["image/jpeg", "jpg"];
  if (b[0] === 0x89 && b[1] === 0x50 && b[2] === 0x4e && b[3] === 0x47 && b[4] === 0x0d && b[5] === 0x0a && b[6] === 0x1a && b[7] === 0x0a) return ["image/png", "png"];
  if (String.fromCharCode(...b.slice(0, 4)) === "RIFF" && String.fromCharCode(...b.slice(8, 12)) === "WEBP") return ["image/webp", "webp"];
  return null;
}

export async function upload(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  const r = await requestById(env.DB, id, p.id);
  if (!r || r.person_id !== p.id || p.blocked || ["closed", "merged", "hidden", "draft"].includes(r.status)) return page({ title: "Pictures", status: 403, body: html`<h1>Only the person who posted it can add pictures</h1><p><a href="${`/board/${id}`}">Back</a></p>` });
  const no = msg => page({ title: "Pictures", status: 400, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}`}">Back to the request</a></p>` });
  let f;
  try { f = (await req.formData()).get("file"); } catch { return no("That file did not arrive. Try again."); }
  if (!f || typeof f === "string") return no("Pick a picture first.");
  if (f.size > MAX) return no("Pictures can be 5 MB at most.");
  const bytes = new Uint8Array(await f.arrayBuffer());
  const k = kindOf(bytes);
  if (!k) return no("Pictures can be JPEG, PNG or WebP.");
  const key = `r/${id}/${randomToken(12)}.${k[1]}`;
  // Take one of the 3 places in one statement, so uploads at once cannot pass the limit
  let took;
  try {
    took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, created_at)
      SELECT ?, ?, ?, ?, ?, (SELECT COUNT(*) FROM media WHERE request_id = ?), ? WHERE (SELECT COUNT(*) FROM media WHERE request_id = ?) < ?`)
      .bind(key, id, p.id, k[0], bytes.length, id, now(), id, PER).run();
  } catch { took = { meta: { changes: 0 } }; }
  if (!took.meta.changes) return no("A request can have 3 pictures.");
  try { await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: k[0] } }); }
  catch { await env.DB.prepare("DELETE FROM media WHERE key = ?").bind(key).run(); return no("That picture did not save. Try again."); }
  return redirect(`/board/${id}`);
}

export async function serve(req, env, key) {
  const m = await env.DB.prepare("SELECT request_id, type FROM media WHERE key = ?").bind(key).first();
  if (!m) return notFound();
  const p = await currentPerson(req, env);
  const r = await requestById(env.DB, m.request_id);
  if (!canSee(r, p)) return notFound();
  const o = await env.MEDIA.get(key);
  if (!o) return notFound();
  const open = r.status !== "hidden" && r.status !== "draft" && r.status !== "new";
  return new Response(o.body, { headers: { "content-type": m.type, "x-board": "1", "x-content-type-options": "nosniff",
    // An hour at most, so a picture a maintainer hides goes away soon
    "cache-control": open ? "public, max-age=3600, must-revalidate" : "private, no-store" } });
}

export async function mediaBlock(env, r, p) {
  const rows = (await env.DB.prepare("SELECT key FROM media WHERE request_id = ? ORDER BY created_at").bind(r.id).all()).results;
  const mine = p && r.person_id === p.id && rows.length < PER && !["closed", "merged", "hidden"].includes(r.status);
  if (!rows.length && !mine) return "";
  return html`<div class="pics">${rows.map(x => html`<a href="${"/board/media/" + x.key}"><img src="${"/board/media/" + x.key}" alt="A picture from the reporter" loading="lazy"></a>`)}</div>
${mine ? html`<form method="post" action="${`/board/${r.id}/media`}" enctype="multipart/form-data" class="row2"><label class="filebtn" for="pic">Add a picture (up to 3)</label><input id="pic" class="sr" type="file" name="file" accept="image/jpeg,image/png,image/webp" required><button class="btn">Upload</button></form>` : ""}`;
}
