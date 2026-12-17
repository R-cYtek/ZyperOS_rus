// One request: where it is, what happened so far, votes and follows.
import { html, redirect } from "../http.js";
import { requestById, events } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { canSee, readyBlock } from "../requests.js";
import { commentsBlock } from "../comments.js";
import { doneBlock, maintBlock } from "../maint.js";
import { claimBlock } from "../claims.js";
import { mediaBlock, logsBlock } from "../media.js";
import { originLine } from "../imports.js";
import { heardBy } from "../notify.js";
import { page, notFound } from "./layout.js";
import { chip, voteButton, KIND, STATUS } from "./parts.js";

const STEPS = ["new", "accepted", "progress", "ready", "released"];
const fmt = t => new Date(t).toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });

export function track(r) {
  const cur = STEPS.indexOf(r.status);
  if (cur < 0) return html`<p class="closed">${STATUS[r.status]}${r.close_reason ? html`: ${r.close_reason}` : ""}</p>`;
  const ver = { ready: r.ready_in, released: r.released_in };
  return html`<ol class="track" aria-label="Where it is">${STEPS.map((k, i) => html`<li class="${i < cur ? "done" : i === cur ? "now" : ""}"${i === cur ? html` aria-current="step"` : ""}><i></i><span>${STATUS[k]}${ver[k] && i <= cur ? html`<small>${ver[k]}</small>` : ""}</span></li>`)}</ol>`;
}

export async function requestPage(req, env, id, extra = {}, url = null) {
  const p = await currentPerson(req, env);
  const r = await requestById(env.DB, id, p ? p.id : 0);
  if (r && r.status === "merged" && r.merged_into) return redirect(`/board/${r.merged_into}?merged=${r.id}`);
  if (!canSee(r, p)) return notFound();
  const ev = await events(env.DB, id);
  const comments = await commentsBlock(env, r, p);
  const done = await doneBlock(env, r, p);
  const claim = await claimBlock(env, r, p);
  const ready = await readyBlock(env, r, p);
  const pics = await mediaBlock(env, r, p);
  const logs = await logsBlock(env, r, p);
  const follows = r.followed || (p && r.person_id === p.id);
  let sent = "";
  const from = url && Number(url.searchParams.get("merged"));
  if (from) sent = html`<p class="sentnote" role="status"><b>#${from} joined this request.</b> Its votes and followers are here now.</p>`;
  // What was merged here, except posts later hidden or by someone blocked
  const also = (await env.DB.prepare(`SELECT r.id, r.title, r.body, r.handheld, r.found_on FROM requests r LEFT JOIN people pe ON pe.id = r.person_id
    WHERE r.merged_into = ? AND r.status = 'merged' AND COALESCE(pe.blocked, 0) = 0 ORDER BY r.id`).bind(id).all()).results;
  if (url && url.searchParams.get("sent") === "1" && p && r.person_id === p.id) {
    const way = await heardBy(env.DB, p.id);
    sent = html`<p class="sentnote" role="status"><b>Sent.</b> It shows as New until a maintainer accepts it. You hear at each step${way ? html` by ${way}` : ""}, and on the board's Updates.</p>`;
  }
  return page({ title: r.title, person: p || null, body: html`<a class="back" href="/board">‹ Board</a>${sent}
<div class="rq"><article>
<p class="meta">${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.found_on ? html` · found on ${r.found_on}` : ""} · #${r.id}</p>
<h1 class="title">${r.title}</h1>
${originLine(r)}
${track(r)}
${r.status === "progress" && r.merged ? html`<p>${chip(r)}</p>` : ""}
${r.needs_design && r.status !== "released" ? html`<p><span class="chip design">Needs design</span></p>` : ""}
${r.status === "new" ? html`<p class="small">Only you and signed-in people see it until a maintainer accepts it.</p>` : ""}
<details class="history"><summary>What happened so far</summary><ul class="tl">${ev.map(e => html`<li>${e.text}<small>${fmt(e.created_at)}</small></li>`)}</ul></details>
${ready}
${extra.top || ""}
<div class="act">${voteButton(r)}<form method="post" action="${`/board/${r.id}/follow`}"><button class="btn${follows ? " pri" : ""}" type="submit">${follows ? "Following" : "Follow"}</button></form></div>
${r.body ? html`<p class="body">${r.body}</p>` : ""}
${pics}
${extra.main || ""}
${also.length ? html`<section class="also"><h2>Also reported</h2>${also.map(a => html`<div class="box"><p class="meta">#${a.id} · ${a.handheld || "Every handheld"}${a.found_on ? html` · ${a.found_on}` : ""}</p><h3>${a.title}</h3>${a.body ? html`<p class="body">${a.body}</p>` : ""}</div>`)}</section>` : ""}
${logs}
${comments}
</article><aside>${extra.side || ""}${claim}${done}${maintBlock(r, p)}</aside></div>` });
}
