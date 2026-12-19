// One request: where it is, what happened so far, votes and follows.
import { html, redirect } from "../http.js";
import { langName } from "../translate.js";
import { requestById } from "../db.js";
import { stream, viaLabel, wordDiff } from "../history.js";
import { currentPerson } from "../auth/session.js";
import { canSee, readyBlock } from "../requests.js";
import { commentCard, commentForm, topComment } from "../comments.js";
import { doneBlock, manageItems } from "../maint.js";
import { workParts } from "../claims.js";
import { mediaBlock, logsBlock } from "../media.js";
import { askBlock, askForm } from "../asks.js";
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
  const show = url && url.searchParams.get("show") === "comments" ? "comments" : "all";
  // The page's parts read the database at once, not one after another
  const [entries, done, ready, pics, logs, asked, ask, take, takeEnd, also, choices] = await Promise.all([
    stream(env, r, p, { show }), doneBlock(env, r, p), readyBlock(env, r, p), mediaBlock(env, r, p),
    logsBlock(env, r, p), askBlock(env, r, p), askForm(env, r, p), takeBlock(env, r, p, "top"), takeBlock(env, r, p, "end"), mergedHere(env.DB, id),
    p && p.roles.has("maint") ? planChoices(env) : []]);
  const work = await workParts(env, r, p, done);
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
  const menu = html`${ask}${manageItems(r, p, choices)}`;
  const comments = entries.filter(e => e.kind === "comment").map(e => e.comment);
  const top = topComment(comments), last = comments.length ? comments[comments.length - 1].id : 0;
  return page({ title: r.title, person: p || null, description: r.body || undefined, crumb: `#${r.id}`, ...card, body: html`${sent}
<article class="rq1">
${take}
${asked}
<p class="meta">${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.board ? html` · ${r.board}` : ""}${r.found_on ? html` · found on ${r.found_on}` : ""}${r.installed ? html` · ${r.installed}` : ""}${r.restart ? html` · Last Restart ${r.restart}` : ""} · #${r.id}</p>
<h1 class="title">${r.title}</h1>
${originLine(r)}
<div class="head">${statusPill(r)}<div class="acts">${voteButton(r)}<form method="post" action="${`/board/${r.id}/follow`}"><button class="btn${follows ? " pri" : ""}" type="submit">${follows ? "Following" : "Follow"}</button></form>${work.interest}${String(menu).trim() ? html`<details class="manage"><summary class="btn">Manage</summary><div class="pop">${menu}</div></details>` : ""}</div></div>
${STEPS.includes(r.status) ? html`<p class="stepsay">${says(r)}</p>` : ""}
${planChip(r)}${r.status === "progress" && r.merged ? html`<p>${chip(r)}</p>` : ""}${r.needs_design && r.status !== "released" ? html`<p><span class="chip design">Needs design</span></p>` : ""}
${r.status === "new" ? html`<p class="small">Only you and signed-in people see it until a maintainer accepts it.</p>` : ""}
${work.card ? html`<section class="work work-full">${work.card}</section><details class="work work-fold"><summary>${work.summary}</summary>${work.card}</details>` : ""}
${ready}
${extra.top || ""}
${r.body ? html`<p class="body">${r.body}</p>` : ""}
${r.orig_title ? html`<details class="orig"><summary>${`Translated from ${langName(r.lang)}`}</summary><p class="body"><b>${r.orig_title}</b>
${r.orig_body || ""}</p></details>` : ""}
${pics}
${extra.main || ""}
${logs}
${also.length ? html`<section class="also"><h2>Also reported</h2>${also.map(a => html`<div class="box"><p class="meta">#${a.id} · ${a.handheld || "Every handheld"}${a.found_on ? html` · ${a.found_on}` : ""}</p><h3>${a.title}</h3>${a.body ? html`<p class="body">${a.body}</p>` : ""}</div>`)}</section>` : ""}
${extra.side || ""}
<section class="activity" aria-label="Activity"><div class="acthead"><h2>Activity</h2><nav class="showsw" aria-label="Show"><a href="?show=all"${show === "all" ? html` aria-current="page"` : ""}>Everything</a><a href="?show=comments"${show === "comments" ? html` aria-current="page"` : ""}>Comments · ${comments.length}</a></nav></div>
<ol class="stream">${entries.map(e => entry(e, r, p, { top, last }))}</ol>
${commentForm(r, p)}</section>
${takeEnd}
</article>` });
}

// One line of the Activity: a step, an edit, files, Interested, or a comment
function entry(e, r, p, o) {
  if (e.kind === "comment") return commentCard(e.comment, r, p, { top: o.top && o.top.id === e.comment.id, last: o.last === e.comment.id });
  const team = p && p.roles.has("mod");
  const v = viaLabel(e.via);
  const via = v === "MCP" ? html` <span class="via"${team ? html` title="${e.via}"` : ""}>via MCP</span>` : "";
  const when = html`<time datetime="${new Date(e.at).toISOString()}">${when_(e.at)}</time>`;
  const said = e.kind === "edit" || e.kind === "files" || e.kind === "interest" ? html`${e.who ? html`<b>${e.who}</b> ` : ""}${e.text}` : html`${e.text}`;
  const change = e.kind === "edit" && e.old !== undefined
    ? e.edit === "translate" ? html`<details><summary>Show the original</summary><p class="old">${e.old}</p></details>`
    : html`<details><summary>Show the change</summary><p class="old">${wordDiff(e.old, e.neu).map(d => d.op === "-" ? html`<del>${d.text}</del> ` : d.op === "+" ? html`<ins>${d.text}</ins> ` : html`${d.text} `)}</p></details>` : "";
  return html`<li class="${"ev k-" + e.kind}"${e.title ? html` title="${e.title}"` : ""}><span>${said}${via} · ${when}</span>${change}</li>`;
}
const when_ = t => new Date(t).toLocaleString("en-GB", { day: "numeric", month: "short", hour: "2-digit", minute: "2-digit", timeZone: "UTC" });

// Where it is: five small marks up to the current step, its name and what
// comes next; a closed item says why
function statusPill(r) {
  const cur = STEPS.indexOf(r.status);
  if (cur < 0) return track(r);
  return html`<p class="statpill" title="${says(r)}"><span class="marks" aria-hidden="true">${STEPS.map((k, i) => html`<i${i <= cur ? html` class="on"` : ""}></i>`)}</span><b>${STATUS[r.status]}${r.status === "ready" && r.ready_in ? ` ${r.ready_in}` : r.status === "released" && r.released_in ? ` ${r.released_in}` : ""}</b><span class="small">step ${cur + 1} of 5${cur < 4 ? html`<span class="nx"> · next: ${STATUS[STEPS[cur + 1]]}</span>` : ""}</span></p>`;
}
