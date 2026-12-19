// One request: where it is, what happened so far, votes and follows.
import { html, redirect } from "../http.js";
import { langName } from "../translate.js";
import { requestById, events } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { canSee, readyBlock } from "../requests.js";
import { commentsBlock } from "../comments.js";
import { doneBlock, maintBlock } from "../maint.js";
import { claimBlock } from "../claims.js";
import { mediaBlock, logsBlock } from "../media.js";
import { askBlock } from "../asks.js";
import { takeBlock } from "../takedown.js";
import { originLine } from "../imports.js";
import { planChip, planChoices } from "../plans.js";
import { heardBy } from "../notify.js";
import { zyper } from "./zyper.js";
import { page, notFound } from "./layout.js";
import { chip, voteButton, KIND, STATUS } from "./parts.js";
import { PUBLIC, cardUrl } from "../card.js";

const STEPS = ["new", "accepted", "progress", "ready", "released"];
const fmt = t => new Date(t).toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });

// Where a request is, in words: the step, what it means, what comes next,
// and five segments filled up to it (the current one in the accent)
function says(r) {
  switch (r.status) {
    case "new": return "Waiting for a maintainer to accept it.";
    case "accepted": return r.needs_design ? "On the board. Its design needs agreeing before work starts." : "On the board. Waiting for someone to work on it.";
    case "progress": return r.merged ? "The fix is merged. It comes in the next test build." : "Someone is working on it.";
    case "ready": return `Try it in ${r.ready_in}, then say if it works.`;
    case "released": return r.released_in ? `Released in ${r.released_in}. Get it with System Update.` : "Released: it is live now.";
    default: return "";
  }
}
// What each step means, for a step not reached yet
const MEANS = {
  new: "A maintainer reads it, then puts it on the board or closes it with the reason.",
  accepted: "It is on the board, waiting for a developer to work on it.",
  progress: "A developer works on it. A merged fix goes into the next test build.",
  ready: "A test build has the fix. You try it and say if it works.",
  released: "The fix is in a release. You get it with System Update.",
};
const SHOWN = 6;
// Each event under the step it happened in. An event while closed or merged
// goes to the step before it.
function bySteps(r, ev) {
  const at = Object.fromEntries(STEPS.map(k => [k, []]));
  let cur = "new";
  for (const e of ev) { if (STEPS.includes(e.step)) cur = e.step; at[cur].push(e); }
  return at;
}
export function track(r, ev = []) {
  const cur = STEPS.indexOf(r.status);
  // A reporter's take-down says so itself; any other close is "Closed: why"
  if (cur < 0) return html`<p class="closed">${r.close_reason && r.close_reason.startsWith("The reporter took it down") ? r.close_reason : html`${STATUS[r.status]}${r.close_reason ? html`: ${r.close_reason}` : ""}`}</p>`;
  const ver = { ready: r.ready_in, released: r.released_in };
  const at = bySteps(r, ev);
  const tip = (k, i) => {
    if (i > cur) return html`<p class="tiphead"><b>${STATUS[k]}</b><span>Not yet</span></p><p>${MEANS[k]}</p>`;
    const list = at[k], from = list.length ? list[0].created_at : i === 0 ? r.created_at : null;
    const more = list.length - SHOWN;
    return html`<p class="tiphead"><b>${STATUS[k]}${ver[k] ? html` ${ver[k]}` : ""}</b>${from ? html`<span>${fmt(from)}</span>` : ""}</p>
${list.length ? html`<ul>${more > 0 ? html`<li class="more">${more === 1 ? "1 earlier" : `${more} earlier`}</li>` : ""}${list.slice(-SHOWN).map(e => html`<li>${e.text}${e.via ? html` <span class="via">via ${e.via}</span>` : ""}<small>${fmt(e.created_at)}</small></li>`)}</ul>` : html`<p>${i === cur ? says(r) : "No news in this step."}</p>`}`;
  };
  return html`<div class="status${r.status === "progress" && !r.merged ? " working" : ""}">
<p class="stephead"><b>${STATUS[r.status]}</b><span>Step ${cur + 1} of 5</span></p>
<p class="stepsay">${says(r)}</p>
<ol class="segs" aria-label="Where it is">${STEPS.map((k, i) => html`<li class="${i < cur ? "seg past" : i === cur ? "seg now" : "seg"}"${i === cur ? html` aria-current="step"` : ""}><button type="button" class="segb" aria-describedby="tip-${k}"><i></i><span class="lbl">${STATUS[k]}${ver[k] && i <= cur ? html` ${ver[k]}` : ""}</span></button><div class="tip" role="tooltip" id="tip-${k}">${tip(k, i)}</div></li>`)}</ol>
${cur < 4 ? html`<p class="next">Next: ${STATUS[STEPS[cur + 1]]}</p>` : ""}</div>`;
}

// What was merged here, except posts later hidden or by someone blocked
const mergedHere = async (db, id) => (await db.prepare(`SELECT r.id, r.title, r.body, r.handheld, r.found_on FROM requests r LEFT JOIN people pe ON pe.id = r.person_id
    WHERE r.merged_into = ? AND r.status = 'merged' AND COALESCE(pe.blocked, 0) = 0 ORDER BY r.id`).bind(id).all()).results;
export async function requestPage(req, env, id, extra = {}, url = null) {
  const p = await currentPerson(req, env);
  const r = await requestById(env.DB, id, p ? p.id : 0);
  if (r && r.status === "merged" && r.merged_into) return redirect(`/board/${r.merged_into}?merged=${r.id}`);
  if (!canSee(r, p)) return notFound();
  // The page's parts read the database at once, not one after another
  const [ev, comments, done, claim, ready, pics, logs, asked, take, takeEnd, also] = await Promise.all([
    events(env.DB, id), commentsBlock(env, r, p), doneBlock(env, r, p), claimBlock(env, r, p), readyBlock(env, r, p), mediaBlock(env, r, p),
    logsBlock(env, r, p), askBlock(env, r, p), takeBlock(env, r, p, "top"), takeBlock(env, r, p, "end"), mergedHere(env.DB, id)]);
  const follows = r.followed || (p && r.person_id === p.id);
  let sent = "";
  const joined = url && Number(url.searchParams.get("joined"));
  const from = url && Number(url.searchParams.get("merged"));
  if (from) sent = html`<p class="sentnote" role="status"><b>#${from} joined this request.</b> Its votes and followers are here now.</p>`;
  if (joined) sent = html`<p class="sentnote" role="status"><b>Added.</b> You vote for it and follow it. Your logs reach its developers now; your words show here once a maintainer looks at them.</p>`;
  if (url && url.searchParams.get("sent") === "1" && p && r.person_id === p.id) {
    const way = await heardBy(env.DB, p.id);
    sent = html`<div class="sentnote" role="status">${zyper("hop", "small")}<p><b>Sent.</b> It shows as New until a maintainer accepts it. You hear at each step${way ? html` by ${way}` : ""}, and on the board's Updates.</p></div>`;
  }
  // A public item's link picture is its own card (src/card.js)
  const card = PUBLIC.includes(r.status) ? { image: cardUrl(env, r), imageAlt: `${r.kind === "bug" ? "Bug" : "Idea"} #${r.id} on the ZyperOS Board: ${r.title}` } : {};
  return page({ title: r.title, person: p || null, description: r.body || undefined, crumb: `#${r.id}`, ...card, body: html`${sent}
<div class="rq"><article>
<p class="meta">${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.board ? html` · ${r.board}` : ""}${r.found_on ? html` · found on ${r.found_on}` : ""}${r.installed ? html` · ${r.installed}` : ""}${r.restart ? html` · Last Restart ${r.restart}` : ""} · #${r.id}</p>
<h1 class="title">${r.title}</h1>
${originLine(r)}
${track(r, ev)}
${planChip(r)}
${r.status === "progress" && r.merged ? html`<p>${chip(r)}</p>` : ""}
${r.needs_design && r.status !== "released" ? html`<p><span class="chip design">Needs design</span></p>` : ""}
${r.status === "new" ? html`<p class="small">Only you and signed-in people see it until a maintainer accepts it.</p>` : ""}
${asked}
${take}
${STEPS.includes(r.status) ? "" : html`<section class="happened" aria-label="What happened"><h2>What happened</h2><ul class="tl">${ev.map(e => html`<li>${e.text}${e.via ? html` <span class="via">via ${e.via}</span>` : ""}<small>${fmt(e.created_at)}</small></li>`)}</ul></section>`}
${ready}
${extra.top || ""}
<div class="act">${voteButton(r)}<form method="post" action="${`/board/${r.id}/follow`}"><button class="btn${follows ? " pri" : ""}" type="submit">${follows ? "Following" : "Follow"}</button></form></div>
${r.body ? html`<p class="body">${r.body}</p>` : ""}
${r.orig_title ? html`<details class="orig"><summary>${`Translated from ${langName(r.lang)}`}</summary><p class="body"><b>${r.orig_title}</b>
${r.orig_body || ""}</p></details>` : ""}
${pics}
${extra.main || ""}
${also.length ? html`<section class="also"><h2>Also reported</h2>${also.map(a => html`<div class="box"><p class="meta">#${a.id} · ${a.handheld || "Every handheld"}${a.found_on ? html` · ${a.found_on}` : ""}</p><h3>${a.title}</h3>${a.body ? html`<p class="body">${a.body}</p>` : ""}</div>`)}</section>` : ""}
${logs}
${comments}
${takeEnd}
</article><aside>${extra.side || ""}${claim}${done}${maintBlock(r, p, p && p.roles.has("maint") ? await planChoices(env) : [])}</aside></div>` });
}
