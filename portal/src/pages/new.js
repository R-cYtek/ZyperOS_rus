// Post a bug or an idea: the kind first, then its form.
import { html, redirect } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { postRequest, versions, handhelds, votesLabel, TITLE_MAX, BODY_MAX } from "../requests.js";
import { page } from "./layout.js";
import { STATUS } from "./parts.js";
import { px } from "./pixel.js";

const COPY = {
  bug: { title: "What does not work?", body: "What happened? What did you do just before? What did you expect?" },
  idea: { title: "What do you want ZyperOS to do?", body: "Say more: when would you use it?" },
};

export async function newPage(req, env, url, draft = {}, error = "") {
  const kind = draft.kind || url.searchParams.get("kind");
  const p = await currentPerson(req, env);
  if (kind !== "bug" && kind !== "idea") {
    return page({ title: "Post a bug or idea", person: p || null, body: html`<h1>Post a bug or idea</h1>
<p class="sub">What is it?</p>
<div class="tiles"><a class="tile" href="/board/new?kind=bug">${px("bug", "big")}<b>A bug</b><span>Something does not work as it should.</span></a>
<a class="tile" href="/board/new?kind=idea">${px("idea", "big")}<b>An idea</b><span>Something you want ZyperOS to do.</span></a></div>` });
  }
  const vs = await versions(env);
  const c = COPY[kind];
  return page({ title: kind === "bug" ? "Post a bug" : "Post an idea", person: p || null, status: error ? 400 : 200, body: html`<a class="back" href="/board/new">‹ Bug or idea</a>
<h1>${kind === "bug" ? "Post a bug" : "Post an idea"}</h1>
<form method="post" action="/board/new" class="stack" data-draft>
<input type="hidden" name="kind" value="${kind}">
<label for="title">${c.title}</label><input id="title" name="title" maxlength="${TITLE_MAX}" required value="${draft.title || ""}" autocomplete="off">
<div class="similar" data-similar aria-live="polite"></div>
<label for="body">More</label><textarea id="body" name="body" maxlength="${BODY_MAX}" placeholder="${c.body}">${draft.body || ""}</textarea>
<div class="grid2"><div class="stack0"><label for="handheld">Handheld</label><select id="handheld" name="handheld"${kind === "bug" ? " required" : ""}>
<option value=""${draft.handheld ? "" : " selected"} disabled>Pick your handheld</option>${handhelds().map(h => html`<option${h === draft.handheld ? " selected" : ""}>${h}</option>`)}</select></div>
${kind === "bug" ? html`<div class="stack0"><label for="found_on">ZyperOS version</label><select id="found_on" name="found_on" required>
<option value=""${draft.found_on ? "" : " selected"} disabled>Pick the version</option>${[...vs, "I don't know"].map(v => html`<option${v === draft.found_on ? " selected" : ""}>${v}</option>`)}</select>
<p class="hint">MENU &gt; About ZyperOS shows it.</p></div>` : ""}</div>
<p class="hint">${kind === "bug" ? "After you send, you can add your logs and pictures: the page says how to get your logs." : "You can add pictures after you send."}</p>
${error ? html`<p class="err">${error}</p>` : ""}
<button class="btn pri full" type="submit">Send</button>
${p ? "" : html`<p class="small center">You sign in when you send. No password.</p>`}
</form>` });
}

export async function sendNew(req, env, url) {
  const f = await req.formData();
  const p = await currentPerson(req, env);
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/new?kind=${kind}`));
  const out = await postRequest(env, p, f);
  if (out.id) return redirect(`/board/${out.id}?sent=1`);
  if (out.similar) {
    const d = out.draft;
    return page({ title: "Is it one of these?", body: html`<h1>Is it one of these?</h1>
<p class="sub">Your vote on one of these counts more than a second post, and you follow it to the release.</p>
<ul class="simlist">${out.similar.map(s => html`<li><span><a href="${`/board/${s.id}`}" target="_blank" rel="noopener"><b>${s.title}</b></a><small>${votesLabel(s.votes)} · ${STATUS[s.status]}</small></span>
<form method="post" action="${`/board/${s.id}/vote`}"><input type="hidden" name="same" value="1"><button class="btn" type="submit">That's mine</button></form></li>`)}</ul>
<form method="post" action="/board/new" class="stack">${Object.entries(d).map(([k, v]) => html`<input type="hidden" name="${k}" value="${v}">`)}
<input type="hidden" name="confirm" value="new"><button class="btn pri full" type="submit">No, mine is new</button></form>
<p><a class="back" href="${`/board/new?kind=${d.kind}`}">‹ Back to edit</a></p>` });
  }
  if (out.status === 400) return newPage(req, env, url, { kind, title: f.get("title"), body: f.get("body"), handheld: f.get("handheld"), found_on: f.get("found_on") }, out.error);
  return page({ title: "Not now", status: out.status, body: html`<h1>Not now</h1><p class="sub">${out.error}</p><p><a href="/board">Back to the board</a></p>` });
}
