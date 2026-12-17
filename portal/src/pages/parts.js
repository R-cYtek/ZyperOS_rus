// Pieces several pages share: a request's status chip and its board row.
import { html } from "../http.js";

export const STATUS = { new: "New", accepted: "Accepted", progress: "In progress", ready: "Ready to test", released: "Released", closed: "Closed", merged: "Merged", hidden: "Hidden", draft: "Draft" };
export const KIND = { bug: "Bug", idea: "Idea" };

export function chip(r) {
  if (r.status === "ready") return html`<span class="chip ready">Ready to test · ${r.ready_in}</span>`;
  if (r.status === "released") return html`<span class="chip released">Released${r.released_in ? html` · ${r.released_in}` : ""}</span>`;
  if (r.status === "progress" && r.merged) return html`<span class="chip progress">Merged · in the next build</span>`;
  return html`<span class="chip ${r.status}">${STATUS[r.status]}</span>${r.needs_design ? html` <span class="chip design">Needs design</span>` : ""}`;
}

const UP = html`<svg viewBox="0 0 14 14" aria-hidden="true"><path d="M7 2 12.5 9h-11z" fill="currentColor"/></svg>`;
export function voteButton(r, { from = "" } = {}) {
  return html`<form method="post" action="${`/board/${r.id}/vote`}" class="voteform">${from ? html`<input type="hidden" name="return" value="${from}">` : ""}
<button class="vote${r.voted ? " on" : ""}" type="submit" aria-pressed="${r.voted ? "true" : "false"}" aria-label="${r.voted ? "Remove your vote" : "Vote"}">${UP}<span>${r.votes}</span></button></form>`;
}

export function row(r) {
  return html`<li class="row">${voteButton(r, { from: "board" })}
<a class="rt" href="${`/board/${r.id}`}"><span class="ti">${r.title}</span>
<span class="meta">${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.comments ? html` · ${r.comments} comments` : ""}</span>${chip(r)}</a></li>`;
}
