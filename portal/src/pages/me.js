// Your profile: your name, how you sign in, messages, sign out.
import { html, redirect, done } from "../http.js";
import { identitiesOf } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { page } from "./layout.js";
import { chip } from "./parts.js";
import { heardBy } from "../notify.js";

const list = rows => rows.length
  ? html`<ul class="mine">${rows.map(r => html`<li><a href="${`/board/${r.id}`}">${r.title}</a> ${chip(r)}</li>`)}</ul>`
  : html`<p class="small">None yet.</p>`;

const NAMES = { discord: "Discord", github: "GitHub", email: "Email link" };

export async function mePage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const ids = await identitiesOf(env.DB, p.id);
  const have = new Set(ids.map(i => i.provider));
  const role = p.roles.has("maint") ? "Maintainer" : p.roles.has("dev") ? "Developer" : "";
  const cols = "r.id, r.title, r.status, r.ready_in, r.released_in, r.needs_design";
  const mine = (await env.DB.prepare(`SELECT ${cols} FROM requests r WHERE r.person_id = ? AND r.status NOT IN ('draft') ORDER BY r.id DESC LIMIT 100`).bind(p.id).all()).results;
  const followed = (await env.DB.prepare(`SELECT ${cols} FROM follows f JOIN requests r ON r.id = f.request_id
    WHERE f.person_id = ? AND (r.person_id IS NULL OR r.person_id != ?) AND r.status NOT IN ('draft', 'hidden', 'merged') ORDER BY r.updated_at DESC LIMIT 100`).bind(p.id, p.id).all()).results;
  const way = await heardBy(env.DB, p.id);
  return page({ title: "You", person: p, body: html`<h1>${p.name}</h1>
${role ? html`<p class="small">${role}</p>` : ""}
<h2>Your requests</h2>${list(mine)}
<h2>You follow</h2>${list(followed)}
<h2>Your name</h2>
<form method="post" action="/board/me/name" class="row2"><label class="sr" for="name">Your name</label><input id="name" name="name" value="${p.name}" maxlength="32" required><button class="btn">Save</button></form>
<h2>How you sign in</h2>
<ul class="list">${ids.map(i => html`<li>${NAMES[i.provider]}${i.login ? html` · ${i.login}` : ""}</li>`)}</ul>
<div class="btns">${["discord", "github"].filter(x => !have.has(x)).map(x => html`<a class="btn" href="${`/board/signin/${x}?link=1&return=%2Fboard%2Fme`}">Add ${NAMES[x]}</a>`)}</div>
<h2>Messages</h2>
<form method="post" action="/board/me/notify" class="stack"><input type="hidden" name="on" value="${p.notify ? "0" : "1"}">
<p class="sub">${p.notify ? (way ? `When something you follow moves, you hear it as ${way}, and in Updates.` : "When something you follow moves, you see it in Updates.") : "Messages are off. Updates on the board still lists every change."}</p>
<div class="btns"><button class="btn" type="submit">${p.notify ? "Turn messages off" : "Turn messages on"}</button></div></form>
<form method="post" action="/board/signout" class="stack"><div class="btns"><button class="btn" type="submit">Sign out</button></div></form>
<p class="small"><a href="/board/privacy">What the board keeps</a> · <a href="/board/me/delete">Delete my account</a></p>` });
}

export async function setNotify(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const f = await req.formData();
  await env.DB.prepare("UPDATE people SET notify = ? WHERE id = ?").bind(f.get("on") === "1" ? 1 : 0, p.id).run();
  return done("/board/me", f.get("on") === "1" ? "messages-on" : "messages-off");
}

export async function saveName(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const name = [...String((await req.formData()).get("name") || "").replace(/\s+/g, " ").trim()].slice(0, 32).join("");
  if (name) await env.DB.prepare("UPDATE people SET name = ? WHERE id = ?").bind(name, p.id).run();
  return done("/board/me", "name");
}
