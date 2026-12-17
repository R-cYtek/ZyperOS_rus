// Your profile: your name, how you sign in, messages, sign out.
import { html, redirect } from "../http.js";
import { identitiesOf } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { page } from "./layout.js";

const NAMES = { discord: "Discord", github: "GitHub", email: "Email link" };

export async function mePage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const ids = await identitiesOf(env.DB, p.id);
  const have = new Set(ids.map(i => i.provider));
  const role = p.roles.has("maint") ? "Maintainer" : p.roles.has("dev") ? "Developer" : "";
  return page({ title: "You", person: p, body: html`<h1>${p.name}</h1>
${role ? html`<p class="small">${role}</p>` : ""}
<h2>How you sign in</h2>
<ul class="list">${ids.map(i => html`<li>${NAMES[i.provider]}${i.login ? html` · ${i.login}` : ""}</li>`)}</ul>
<div class="stack">${["discord", "github"].filter(x => !have.has(x)).map(x => html`<a class="btn" href="${`/board/signin/${x}?link=1&return=%2Fboard%2Fme`}">Add ${NAMES[x]}</a>`)}</div>
<h2>Messages</h2>
<form method="post" action="/board/me/notify" class="stack"><input type="hidden" name="on" value="${p.notify ? "0" : "1"}">
<p class="sub">${p.notify ? "You get a message when something you follow moves." : "Messages are off. The bell on the board still lists every change."}</p>
<button class="btn" type="submit">${p.notify ? "Turn messages off" : "Turn messages on"}</button></form>
<form method="post" action="/board/signout" class="stack"><button class="btn" type="submit">Sign out</button></form>
<p class="small"><a href="/board/privacy">What the board keeps</a> · <a href="/board/me/delete">Delete my account</a></p>` });
}

export async function setNotify(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const f = await req.formData();
  await env.DB.prepare("UPDATE people SET notify = ? WHERE id = ?").bind(f.get("on") === "1" ? 1 : 0, p.id).run();
  return redirect("/board/me");
}
