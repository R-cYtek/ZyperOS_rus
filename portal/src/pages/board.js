// The board: what people asked for, by votes, with filters.
import { html } from "../http.js";
import { listRequests } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { page } from "./layout.js";
import { row } from "./parts.js";
import { zyper } from "./zyper.js";

const FILTERS = [["top", "Top"], ["newest", "Newest"], ["ready", "Ready to test"], ["released", "Released"]];

export async function boardPage(req, env, url) {
  const p = await currentPerson(req, env);
  let f = url.searchParams.get("f") || "top";
  if (!FILTERS.some(x => x[0] === f) && !(f === "new" && p)) f = "top";
  const rows = await listRequests(env.DB, { filter: f, viewerId: p ? p.id : 0 });
  const tabs = p ? [...FILTERS, ["new", "New"]] : FILTERS;
  return page({ title: "Bugs and ideas", person: p || null, body: html`<h1>Bugs and ideas</h1>
<p class="sub">Tell us what broke or what you want. Vote for what should come next, and follow it to the release.</p>
<a class="btn pri full" href="/board/new">Post a bug or idea</a>
<nav class="chips" aria-label="Show">${tabs.map(([k, t]) => html`<a href="${k === "top" ? "/board" : "/board?f=" + k}"${k === f ? html` aria-current="page"` : ""}>${t}</a>`)}</nav>
${f === "new" ? html`<p class="small">New requests wait for a maintainer. Only signed-in people see them.</p>` : ""}
<ol class="rows">${rows.length ? rows.map(row) : html`<li class="empty">${zyper("", "small")}${f === "top" || f === "newest" ? html`No requests here yet. Be the first: <a href="/board/new">post a bug or an idea</a>.` : "Nothing here right now."}</li>`}</ol>` });
}
