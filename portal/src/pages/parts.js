// Pieces several pages share: a request's status chip and its board row.
import { html } from "../http.js";
import { px } from "./pixel.js";

export const STATUS = { new: "New", accepted: "Accepted", progress: "In progress", ready: "Ready to test", released: "Released", closed: "Closed", merged: "Merged", hidden: "Hidden", draft: "Draft" };
export const KIND = { bug: "Bug", idea: "Idea" };

export function chip(r) {
  if (r.status === "ready") return html`<span class="chip ready">Ready to test · ${r.ready_in}</span>`;
  if (r.status === "released") return html`<span class="chip released">Released${r.released_in ? html` · ${r.released_in}` : ""}</span>`;
  if (r.status === "progress" && r.merged) return html`<span class="chip progress">Merged · in the next build</span>`;
  if (r.status === "merged" && r.merged_into) return html`<span class="chip merged">Joined #${r.merged_into}</span>`;
  return html`<span class="chip ${r.status}">${STATUS[r.status]}</span>${r.needs_design ? html` <span class="chip design">Needs design</span>` : ""}${r.asked ? html` <span class="chip asked">Waiting for an answer</span>` : ""}`;
}

const UP = px("up");
export function voteButton(r, { from = "" } = {}) {
  return html`<form method="post" action="${`/board/${r.id}/vote`}" class="voteform">${from ? html`<input type="hidden" name="return" value="${from}">` : ""}
<button class="vote${r.voted ? " on" : ""}" type="submit" aria-pressed="${r.voted ? "true" : "false"}" aria-label="${r.voted ? "Remove your vote" : "Vote"}">${UP}<span>${r.votes}</span></button></form>`;
}

export function row(r) {
  return html`<li class="row">${voteButton(r, { from: "board" })}
<a class="rt" href="${`/board/${r.id}`}"><span class="ti">${r.title}</span>
<span class="meta">${px(r.kind)}${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.author ? html` · by ${r.author}` : ""}${r.planned_for && ["new", "accepted", "progress", "ready"].includes(r.status) ? html` · for ${r.planned_for}` : ""}${r.comments ? html` · ${r.comments === 1 ? "1 comment" : `${r.comments} comments`}` : ""}${r.looking ? html` · ${r.looking} looking` : ""}</span>${chip(r)}</a></li>`;
}
