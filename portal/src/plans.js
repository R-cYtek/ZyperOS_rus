// "Planned for": the version a maintainer plans a request for. Everyone sees
// it on the request, on the board's rows and on the version's own page, which
// lists what is planned for that version and how much of it is done.
import { html, done } from "./http.js";
import { now, addEvent, VOTES } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { versions } from "./requests.js";
import { page, notFound } from "./pages/layout.js";
import { row } from "./pages/parts.js";
import { zyper } from "./pages/zyper.js";

// A version as people type it ("1.1.3", "v1.2.0"); test builds are not plans
const VERSION = /^v?(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
export const planVersion = s => { const m = String(s || "").trim().match(VERSION); return m ? m.slice(1).map(Number).join(".") : null; };
const parts = v => v.split(/[.-]/).slice(0, 3).map(Number);
export const cmpVersion = (a, b) => { const x = parts(a), y = parts(b); for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] - y[i]; return 0; };

// The newest final release, from the versions the release webhook keeps
async function newestFinal(env) {
  return (await versions(env)).filter(v => !v.includes("-")).sort(cmpVersion).at(-1) || null;
}

// What the maintainer's field offers: the next two patches and the next minor
// after the newest release, then every version already planned
export async function planChoices(env) {
  const vs = await versions(env), fin = vs.filter(v => !v.includes("-")).sort(cmpVersion).at(-1);
  const out = [];
  if (fin) { const [a, b, c] = parts(fin); out.push(`${a}.${b}.${c + 1}`, `${a}.${b}.${c + 2}`, `${a}.${b + 1}.0`); }
  else { const rc = vs.find(v => v.includes("-")); if (rc) { const [a, b, c] = parts(rc); out.push(`${a}.${b}.${c}`, `${a}.${b}.${c + 1}`, `${a}.${b + 1}.0`); } }
  const used = (await env.DB.prepare("SELECT DISTINCT planned_for AS v FROM requests WHERE planned_for IS NOT NULL").all()).results.map(r => r.v);
  for (const v of used) if (!out.includes(v)) out.push(v);
  return out.sort(cmpVersion);
}

export async function setPlan(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const r = await env.DB.prepare("SELECT planned_for FROM requests WHERE id = ?").bind(id).first();
  if (!r) return notFound();
  const typed = String((await req.formData()).get("planned_for") || "").trim();
  const v = typed ? planVersion(typed) : null;
  if (typed && !v) return done(`/board/${id}`, "not-version");
  if (v === r.planned_for) return done(`/board/${id}`, "saved");
  await env.DB.prepare("UPDATE requests SET planned_for = ?, updated_at = ? WHERE id = ?").bind(v, now(), id).run();
  await addEvent(env.DB, id, !v ? `No longer planned for ${r.planned_for}` : r.planned_for ? `Moved from ${r.planned_for} to ${v}` : `Planned for ${v}`);
  return done(`/board/${id}`, "saved");
}

// Shown while the request is still on its way; a release says its own version
export function planChip(r) {
  if (!r.planned_for || !["new", "accepted", "progress", "ready"].includes(r.status)) return "";
  return html`<p><a class="chip plan" href="${`/board/v/${r.planned_for}`}">Planned for ${r.planned_for}</a></p>`;
}

// The maintainer's field: type a version or pick one; empty takes it off
export function planField(r, choices) {
  return html`<form method="post" action="${`/board/${r.id}/plan`}" class="row2"><label for="plan">Planned for</label>
<input id="plan" name="planned_for" list="plans" value="${r.planned_for || ""}" placeholder="None" inputmode="decimal" autocomplete="off" maxlength="12">
<datalist id="plans">${choices.map(v => html`<option value="${v}"></option>`)}</datalist><button class="btn">Set</button></form>`;
}

// The versions the board's filter offers: those with something planned
export async function plannedVersions(db) {
  return (await db.prepare("SELECT DISTINCT planned_for AS v FROM requests WHERE planned_for IS NOT NULL AND status IN ('accepted', 'progress', 'ready', 'released')").all())
    .results.map(r => r.v).sort(cmpVersion);
}

const GROUPS = [["ready", "Ready to test"], ["progress", "In progress"], ["accepted", "Accepted"], ["new", "New"]];
const COUNTS = `${VOTES} AS votes`;
const MERGED = `(EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND rel = 'fixes') AND NOT EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND rel = 'fixes' AND state != 'merged')) AS merged`;

export async function versionPage(req, env, ver) {
  const v = planVersion(ver);
  if (!v || v !== ver) return notFound();
  const p = await currentPerson(req, env);
  // As on the board: New only to signed-in people; never closed, merged or hidden
  const shown = p ? "('new', 'accepted', 'progress', 'ready', 'released')" : "('accepted', 'progress', 'ready', 'released')";
  const rows = (await env.DB.prepare(`SELECT r.id, r.kind, r.title, r.status, r.handheld, r.asked, r.ready_in, r.released_in, r.needs_design, r.planned_for, ${COUNTS}, ${MERGED},
      COALESCE((SELECT name FROM people WHERE id = r.person_id), CASE WHEN r.origin_provider IN ('discord', 'github') THEN NULLIF(r.origin_name, '') END) AS author,
      EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?) AS voted,
      (SELECT COUNT(*) FROM comments c WHERE c.request_id = r.id AND c.hidden = 0) AS comments
    FROM requests r WHERE (r.planned_for = ? OR r.released_in = ?) AND r.status IN ${shown} ORDER BY votes DESC, r.id DESC`).bind(p ? p.id : 0, v, v).all()).results;
  const fin = await newestFinal(env);
  const out = !!fin && cmpVersion(fin, v) >= 0;
  const doneRows = rows.filter(r => r.status === "released"), left = rows.filter(r => r.status !== "released");
  const list = (title, rs) => rs.length ? html`<section class="vgroup"><h2>${title} <span class="n">${rs.length}</span></h2><ol class="rows">${rs.map(row)}</ol></section>` : "";
  const body = !rows.length
    ? html`<ol class="rows"><li class="empty">${zyper("", "small")}<span>Nothing is planned for ${v} yet.</span></li></ol>`
    : out
      ? html`${list(`In ${v}`, doneRows)}${list(`Not in ${v}`, left)}`
      : html`${GROUPS.map(([k, t]) => list(t, left.filter(r => r.status === k)))}${list("Released", doneRows)}`;
  const pct = rows.length ? Math.round(doneRows.length * 100 / rows.length) : 0;
  return page({ title: `Planned for ${v}`, person: p || null, crumb: v, description: `What is planned for ZyperOS ${v}, and how much of it is done.`, body: html`<a class="back" href="/board">‹ Bugs and ideas</a>
<div class="vhead"><h1>${v}</h1><p class="sub">${out ? `Released. What was planned for ${v}, and what came in it.` : `What is planned for ${v}. Plans can change before the release.`}</p>
${rows.length ? html`<p class="vdone"><span class="bar" role="img" aria-label="${`${doneRows.length} of ${rows.length} done`}"><i style="${`width:${pct}%`}"></i></span><b>${doneRows.length} of ${rows.length} done</b></p>` : ""}</div>
${body}` });
}
