// Comments: one thread per request. Developers' comments carry a tag. A bare
// "+1" becomes the offer to vote, which counts and follows.
import { html, redirect, done } from "./http.js";
import { now, requestById, countSince } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { canSee } from "./requests.js";
import { touch } from "./claims.js";
import { answered } from "./asks.js";
import { page } from "./pages/layout.js";

export const COMMENT_MAX = 2000;
const PLUS_ONE = /^\s*(\+\s*1|me\s*too|same(\s+here)?|this)\s*[!.]*\s*$/i;
const CLOSED = ["closed", "merged", "hidden"];
const fmt = t => new Date(t).toLocaleDateString("en-GB", { day: "numeric", month: "short", timeZone: "UTC" });

export async function postComment(req, env, id, ctx = { waitUntil() {} }) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  const f = await req.formData();
  const body = String(f.get("body") || "").trim().slice(0, COMMENT_MAX);
  const no = (status, msg) => page({ title: "Comment", status, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}`}">Back to the request</a></p>` });
  if (CLOSED.includes(r.status)) return no(400, "This request takes no more comments.");
  if (p.blocked) return no(403, "You cannot comment here.");
  if (!body) return redirect(`/board/${id}`);
  if (PLUS_ONE.test(body)) {
    return page({ title: "Vote instead", body: html`<h1>Vote instead: it counts, and you follow it</h1>
<p class="sub">A vote moves "${r.title}" up the board, and you hear when it is ready to test.</p>
<form method="post" action="${`/board/${id}/vote`}"><input type="hidden" name="same" value="1"><button class="btn pri" type="submit">Vote</button></form>` });
  }
  if (await countSince(env.DB, "comments", p.id, now() - 86400000) >= 30) return no(429, "You wrote 30 comments today. Try again tomorrow.");
  const isDev = p.roles.has("dev") || p.roles.has("maint") ? 1 : 0;
  await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, ?, ?, ?)").bind(id, p.id, body, isDev, now()).run();
  if (isDev) await touch(env.DB, id, p.id);
  await answered(env, ctx, r, p);
  return done(`/board/${id}#c-last`, "commented");
}

export async function commentsBlock(env, r, p) {
  const rows = (await env.DB.prepare(`SELECT c.id, c.body, c.is_dev, c.created_at, pe.name FROM comments c JOIN people pe ON pe.id = c.person_id
    WHERE c.request_id = ? AND pe.blocked = 0 AND c.hidden = 0 ORDER BY c.created_at, c.id`).bind(r.id).all()).results;
  const open = !CLOSED.includes(r.status);
  return html`<section class="comments" aria-label="Comments"><h2>Comments · ${rows.length}</h2>
<ol class="cms">${rows.map((c, i) => html`<li class="cm"${i === rows.length - 1 ? html` id="c-last"` : ""}><i aria-hidden="true">${[...(c.name || "?")][0].toUpperCase()}</i><div><div class="who"><b>${c.name}</b>${c.is_dev ? html`<span class="tag">Developer</span>` : ""}<small>${fmt(c.created_at)}</small>${p && p.roles.has("maint") ? html`<form method="post" action="${`/board/comment/${c.id}/hide`}" class="rm"><button class="x" aria-label="Hide this comment" title="Hide this comment">Hide</button></form>` : ""}</div><p>${c.body}</p></div></li>`)}</ol>
${!open ? "" : p ? html`<form method="post" action="${`/board/${r.id}/comment`}" class="stack"><label for="cmt">Add a comment</label><textarea id="cmt" name="body" maxlength="${COMMENT_MAX}" class="short"></textarea><button class="btn" type="submit">Comment</button></form>`
  : html`<a class="btn full" href="${"/board/signin?return=" + encodeURIComponent(`/board/${r.id}`)}">Sign in to comment</a>`}</section>`;
}
