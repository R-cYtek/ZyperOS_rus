// Pieces several pages share: a request's status chip and its board row.
import { html, raw } from "../http.js";
import { px } from "./pixel.js";
import { tr, tk } from "../i18n.js";
import { canVote, canSame, chosen } from "../vote-rule.js";

// The names of the steps and kinds; shown with tr(STATUS[s])
export const STATUS = { new: tk("New"), accepted: tk("Accepted"), progress: tk("In progress"), ready: tk("Ready to test"), released: tk("Released"), closed: tk("Closed"), merged: tk("Merged"), hidden: tk("Hidden"), draft: tk("Draft") };
// The five steps an open post goes through, and the build it is in, when it is in one
export const STEPS = ["new", "accepted", "progress", "ready", "released"];
export const versionOf = r => (r.status === "ready" && r.ready_in) || (r.status === "released" && r.released_in) || "";
export const KIND = { bug: tk("Bug"), idea: tk("Idea") };

// noAccepted: the list leaves out the plain Accepted, every open item's state
export function chip(r, { noAccepted = false, noVersion = false } = {}) {
  if (r.status === "ready") return html`<span class="chip ready">${tr("Ready to test")} · ${r.ready_in}</span>`;
  if (r.status === "released") return html`<span class="chip released">${tr("Released")}${r.released_in && !noVersion ? html` · ${r.released_in}` : ""}</span>`;
  if (r.status === "progress" && r.merged) return html`<span class="chip progress">${tr("Merged · in the next build")}</span>`;
  if (r.status === "merged" && r.merged_into) return html`<span class="chip merged">${tr("Joined #{id}", { id: r.merged_into })}</span>`;
  return html`${noAccepted && r.status === "accepted" ? "" : html`<span class="chip ${r.status}">${tr(STATUS[r.status])}</span>`}${r.needs_design ? html` <span class="chip design">${tr("Needs design")}</span>` : ""}${r.asked ? html` <span class="chip asked">${tr("Waiting for an answer")}</span>` : ""}`;
}

// An item's one useful action, by its state. Each button has both of its words,
// before and after the press, and the style sheet shows the one that is true
const UP = px("up"), BELL = px("bell"), CHECK = px("check"), BUG = px("bug");
const word = (a, b) => html`<span class="w"><span>${a}</span><span>${b}</span></span>`;
const back = from => (from ? html`<input type="hidden" name="return" value="${from}">` : "");
export function voteButton(r, { from = "" } = {}) {
  return html`<form method="post" action="${`/board/${r.id}/vote`}" class="voteform">${back(from)}
<button class="do vote${r.voted ? " on" : ""}" type="submit" aria-pressed="${r.voted ? "true" : "false"}"><span class="n">${UP}<b>${r.votes}</b></span>${word(tr("Vote"), tr("Voted"))}</button></form>`;
}
// first: following is the one thing to do there
export function followButton(r, { from = "", on = !!r.followed, first = false } = {}) {
  return html`<form method="post" action="${`/board/${r.id}/follow`}" class="followform">${back(from)}
<button class="do follow${first ? " go" : ""}${on ? " on" : ""}" type="submit" aria-pressed="${on ? "true" : "false"}">${BELL}${CHECK}${word(tr("Follow"), tr("Following"))}</button></form>`;
}
// On the list. "Same here" and "Test this" need a word more from the person, so they open the item there
export function action(r, { from = "board" } = {}) {
  if (canVote(r)) return voteButton(r, { from });
  if (r.status === "ready") return html`<a class="do go" href="${`/board/${r.id}#test`}">${CHECK}${tr("Test this")}</a>`;
  if (r.status === "released") return html`<span class="do out">${r.released_in || CHECK}</span>`;
  if (canSame(r) && !chosen(r)) return html`<a class="do go${r.voted ? " on" : ""}" href="${`/board/${r.id}#same`}"><span class="n">${BUG}<b>${r.votes}</b></span>${tr("Same here")}</a>`;
  return followButton(r, { from });
}
// The votes that people gave, in words, where the button no longer has them
const said = r => (!r.votes || canVote(r) || (canSame(r) && !chosen(r)) ? "" : r.kind === "bug" ? tr("{n} reports", { n: r.votes }) : tr("{n} votes", { n: r.votes }));

// Interested on the list: a ribbon hanging from the card's top edge with
// the number of developers interested. A developer's is a button: faint with
// "+" while nobody is, grey with the number, lime once it is in their picks.
// Everyone else sees the grey ribbon only where someone is interested.
const OPEN = ["accepted", "progress", "ready"];
export function ribbon(r, dev) {
  if (!OPEN.includes(r.status)) return "";
  const n = r.looking || 0;
  if (dev) return html`<form method="post" action="${`/board/${r.id}/interest`}" class="ribform"><input type="hidden" name="return" value="board">
<button class="${r.mine_look ? "ribbon on" : n ? "ribbon" : "ribbon zero"}" type="submit" aria-pressed="${r.mine_look ? "true" : "false"}" aria-label="${r.mine_look ? tr("Not interested anymore") : tr("I'm interested")}" title="${r.mine_look ? tr("In your Picked. Press to remove.") : tr("Save to Picked: show others you are interested")}"><span>${n || "+"}</span></button></form>`;
  return n ? html`<span class="ribbon still" title="${tr("{n} developers are interested", { n })}"><span>${n}</span></span>` : "";
}
// The list's status tags lead the info line; the plain Accepted, every open
// item's state, is left out, and so is a release's version, which the row has already
export function rowTags(r) {
  const t = String(chip(r, { noAccepted: true, noVersion: true })).trim();
  return t ? html`<span class="tags">${raw(t)}</span>` : "";
}

// A phone's short info line (board.css shows it under 520 px, in place of
// the full one): the status tags, the handheld when it is one, the
// comments' count with a speech bubble
const TALK = px("talk");
function phoneMeta(r) {
  const votes = said(r);
  return html`<span class="pmeta">${rowTags(r)}<span class="tail">${r.handheld && r.handheld !== "Every handheld" ? html`<span class="hh">${hhName(r.handheld)}</span>` : ""}${votes ? html`<span class="vs">${votes}</span>` : ""}${r.comments ? html`<span class="cm" aria-label="${tr("{n} comments", { n: r.comments })}">${TALK}${r.comments}</span>` : ""}<span class="no">#${r.id}</span></span></span>`;
}

export function row(r, { dev = false } = {}) {
  const rib = ribbon(r, dev), votes = said(r);
  return html`<li class="${rib ? "row rib" : "row"}">${action(r)}
<a class="rt" href="${`/board/${r.id}`}"><span class="ti"><span class="kd">${px(r.kind)}</span>${r.title}</span>
<span class="meta">${rowTags(r)}${px(r.kind)}${tr(KIND[r.kind])} · ${hhName(r.handheld)}${r.author ? html` · ${tr("by {name}", { name: r.author })}` : ""}${r.planned_for && ["new", "accepted", "progress", "ready"].includes(r.status) ? html` · ${tr("for {v}", { v: r.planned_for })}` : ""}${votes ? html` · ${votes}` : ""}${r.comments ? html` · ${tr("{n} comments", { n: r.comments })}` : ""} · #${r.id}</span>${phoneMeta(r)}</a>${rib}</li>`;
}

// A comment that did not save, given back: the page it was written on may not
// have it any more
export const unsaved = words => (words ? html`<p class="sub"><b>${tr("Your comment was not saved, nor any file picked with it. This is what you wrote:")}</b></p>
<blockquote class="exact unsaved">${words}</blockquote><p><button type="button" class="btn" data-copy="${words}">${tr("Copy")}</button></p>` : "");

// A handheld's name as the list shows it: the stored "Every handheld" and
// "Another handheld" in the page's language, a model's own name as it is
export const hhName = h => (!h || h === "Every handheld" ? tr("Every handheld") : h === "Another handheld" ? tr("Another handheld") : h);

// A link of the Control Room. One that leaves it opens in a tab of its own, so
// the room stays as it was left, and says so to a screen reader; a station, a
// panel or an anchor stays in this one
const STAYS = /^(#|\/board\/control-room(?:[?#]|$))/;
export const go = (href, inner, cls = "") => { const out = !STAYS.test(href);
  return html`<a${cls ? html` class="${cls}"` : ""} href="${href}"${out ? raw(' target="_blank" rel="noopener"') : ""}>${inner}${out ? html`<span class="sr"> ${tr("Opens in a new tab")}</span>` : ""}</a>`; };
