// The board. First what a person can vote on: the ideas that nobody has chosen yet.
// Then, each in its own list, the bugs that nobody works on, what is on its way, what
// is ready to test and what is released. Words typed look in all that is open, whatever
// list the person is in, so people find theirs before posting; or in what is released.
import { html, redirect } from "../http.js";
import { listRequests, now } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { handhelds } from "../requests.js";
import { page } from "./layout.js";
import { row } from "./parts.js";
import { px } from "./pixel.js";
import { zyper } from "./zyper.js";
import { plannedVersions, nextVersion } from "../plans.js";
import { latestRun } from "../runs.js";
import { packCard } from "../pack.js";
import { tr, tk } from "../i18n.js";
import { appsOn } from "../apps.js";
import { roadNow } from "../road.js";
import { roadCard } from "./road.js";

const TABS = [["ideas", tk("Ideas")], ["bugs", tk("Bugs")], ["way", tk("On its way")], ["ready", tk("Ready to test")], ["released", tk("Released")]];
// What each list is, and the one thing to do in it
const HEAD = {
  ideas: [tk("Vote for what comes next"), tk("Not started yet. Your vote helps us choose.")],
  bugs: [tk("Do you have one of these too?"), tk("Not started yet. Tell us if your handheld has one too.")],
  way: [tk("On its way"), tk("We work on these, or a version has them. Follow one to hear when you can test it.")],
  ready: [tk("Ready to test"), tk("Try one in the test version, then tell us if it works.")],
  released: [tk("Released"), tk("These are out. Get them with System Update.")],
  new: [tk("New"), tk("New requests wait for a maintainer. Only signed-in people see this list.")],
  picked: [tk("Picked"), tk("What you saved. Others see you are interested in these; claim one when you start.")],
};
// The two lists that people order have a switch; the others have the order that is of use there
const SORTS = { ideas: [["top", tk("Most votes")], ["newest", tk("Newest")]], bugs: [["top", tk("Most people")], ["newest", tk("Newest")]] };
// Most votes alone would keep the old ideas on top for ever: the newest few come first.
// New: on the board for a week at most, and not an old idea that came back to it
const DAY = 24 * 3600e3, NEW = 3, SHOW = 12;
const fresh = (r, t) => (r.step_at || r.created_at) >= t - 7 * DAY && r.created_at >= t - 30 * DAY;

export async function boardPage(req, env, url) {
  const p = await currentPerson(req, env);
  const sp = url.searchParams;
  const q = String(sp.get("q") || "").trim().slice(0, 80);
  let kind = ["bug", "idea"].includes(sp.get("kind")) ? sp.get("kind") : "";
  let tab = sp.get("f") || "", sort = sp.get("sort") || "";
  // The old links: ?f=top and ?f=newest were sorts, ?f=open and a kind alone were the first list
  if (tab === "newest") { tab = ""; sort = "newest"; }
  const dev = p && !p.blocked && (p.roles.has("dev") || p.roles.has("maint"));
  if (!TABS.some(x => x[0] === tab) && !(tab === "new" && p) && !(tab === "picked" && dev)) tab = kind === "bug" ? "bugs" : "ideas";
  if (tab === "ideas" || tab === "bugs") kind = q ? kind : "";
  // Not voted yet is for a person with votes of their own
  const sorts = SORTS[tab] ? [...SORTS[tab], ...(p && tab === "ideas" ? [["todo", tk("Not voted yet")]] : [])] : [];
  if (!sorts.some(x => x[0] === sort)) sort = "top";
  const hhs = handhelds().filter(h => h !== "Every handheld" && h !== "Another handheld");
  const hh = hhs.includes(sp.get("hh")) ? sp.get("hh") : "";
  // Reads that do not wait for each other run at once
  const [[plans, road, next], run, pc] = await Promise.all([Promise.all([plannedVersions(env.DB), roadNow(env)]).then(async ([vs, r]) => [vs, r, r ? null : await nextVersion(env, vs)]), latestRun(env.DB), packCard(env, p)]);
  const v = plans.includes(sp.get("v")) ? sp.get("v") : "";
  // A version has a page of its own; an old link with one and nothing else goes there
  if (v && !q) return redirect(`/board/v/${v}`);
  const all = await listRequests(env.DB, { tab: q && tab !== "released" ? "search" : tab, sort: q ? "top" : tab === "ready" ? "last" : sort === "todo" ? "top" : sort, q, hh, kind, planned: v, viewerId: p ? p.id : 0, apps: appsOn(env) });
  const rows = sort === "todo" && !q ? all.filter(r => !r.voted) : all;
  const tabs = [...TABS, ...(p && p.roles.has("maint") ? [["new", tk("New")]] : []), ...(dev ? [["picked", tk("Picked")]] : [])];
  // A list keeps the handheld; the switch keeps the list too
  const to = (f, s = "") => { const u = new URLSearchParams(); if (f !== "ideas") u.set("f", f); if (s === "q") u.set("q", q); if (hh) u.set("hh", hh); if (kind) u.set("kind", kind); if (s && s !== "top" && s !== "q") u.set("sort", s); const x = u.toString(); return "/board" + (x ? "?" + x : ""); };
  const clear = "/board" + (tab !== "ideas" ? "?f=" + tab : "");
  const opt = (v, t, cur) => html`<option value="${v}"${v === cur ? " selected" : ""}>${t}</option>`;
  const line = r => row(r, { dev });
  // Twelve, then the rest behind one press, so what is under the list is not far
  const list = (l, name = "") => (l.length ? html`${name ? html`<h3 class="grp">${name}</h3>` : ""}<ol class="rows">${l.slice(0, SHOW).map(line)}</ol>${l.length > SHOW ? html`<details class="vmore"><summary>${tr("{n} more", { n: l.length - SHOW })}</summary><ol class="rows">${l.slice(SHOW).map(line)}</ol></details>` : ""}` : "");
  const t = now(), news = tab === "ideas" && sort === "top" && !q ? rows.filter(r => fresh(r, t)).sort((a, b) => b.step_at - a.step_at || b.id - a.id).slice(0, NEW) : [];
  const rest = rows.filter(r => !news.includes(r));
  const none = html`<ol class="rows"><li class="empty">${zyper("", "small")}<span>${q || hh || kind ? tr("Nothing matches. Is it new? {post}.", { post: html`<a href="/board/new">${tr("Post it")}</a>` }) : sort === "todo" ? tr("You voted for all of them. Thank you.") : tab === "ideas" ? tr("No requests here yet. Be the first: {post}.", { post: html`<a href="/board/new">${tr("post a bug or an idea")}</a>` }) : tr("Nothing here right now.")}</span></li></ol>`;
  const [name, says] = HEAD[tab];
  return page({ title: tr("Bugs and ideas"), person: p || null, road: true, body: html`<div class="boardhead"><h1>${tr("Bugs and ideas")}</h1>
<a class="btn pri" href="/board/new"><span class="lg">${tr("Post a bug or idea")}</span><span class="sh">${tr("Post")}</span></a></div>
<div class="bhome">${road ? html`<div class="bhroad">${roadCard(road)}</div>` : ""}
<div class="bhlist"><form class="finder" method="get" action="/board" role="search">${tab !== "ideas" ? html`<input type="hidden" name="f" value="${tab}">` : ""}${v ? html`<input type="hidden" name="v" value="${v}">` : ""}
<label class="searchin"><span class="sr">${tr("Search bugs and ideas")}</span>${px("find")}<input type="search" name="q" value="${q}" placeholder="${tr("Search")}" autocomplete="off"></label>
<label><span class="sr">${tr("Handheld")}</span><select name="hh">${opt("", tr("Every handheld"), hh)}${hhs.map(h => opt(h, h, hh))}</select></label>
${q || !SORTS[tab] ? html`<label><span class="sr">${tr("Kind")}</span><select name="kind">${opt("", tr("Bugs and ideas"), kind)}${opt("bug", tr("Bugs"), kind)}${opt("idea", tr("Ideas"), kind)}</select></label>` : ""}
<button class="btn" type="submit">${tr("Find")}</button></form>
<nav class="chips" aria-label="${tr("Show")}">${tabs.map(([k, n]) => html`<a href="${to(k)}"${k === tab && !q ? html` aria-current="page"` : ""}>${tr(n)}</a>`)}</nav>
${q ? html`<div class="lhead"><p class="found">${tr("{n} requests for \"{q}\"", { n: rows.length, q })} · <a href="${clear}">${tr("Clear")}</a></p><nav class="showsw" aria-label="${tr("Show")}">${[["ideas", tr("Open")], ["released", tr("Released")]].map(([k, n]) => html`<a href="${to(k, "q")}"${(k === "released") === (tab === "released") ? html` aria-current="page"` : ""}>${n}</a>`)}</nav></div>`
    : html`<div class="lhead"><h2>${tr(name)}</h2>${sorts.length ? html`<nav class="showsw" aria-label="${tr("Sort")}">${sorts.map(([k, n]) => html`<a href="${to(tab, k)}"${k === sort ? html` aria-current="page"` : ""}>${tr(n)}</a>`)}</nav>` : ""}<p>${tr(says)}</p></div>
${hh || kind ? html`<p class="found small">${tr("{n} requests", { n: rows.length })} · <a href="${clear}">${tr("Clear")}</a></p>` : ""}`}
${rows.length ? html`${list(news, tr("New this week"))}${list(rest, news.length ? tr("Most votes") : "")}` : none}</div>
<aside class="bhside">${pc}
${next || run || appsOn(env) ? html`<p class="boardlinks">${next ? html`<a href="${`/board/v/${next}`}">${tr("Coming in {v}", { v: next })}</a>` : ""}${run ? html`<a href="${`/board/t/${run.version}`}">${tr("Testing {v}? Your tests", { v: run.version })}</a>` : ""}${appsOn(env) ? html`<a href="/board/apps">${tr("Apps: what is in the store, and what is on its way")}</a>` : ""}</p>` : ""}</aside></div>` });
}
