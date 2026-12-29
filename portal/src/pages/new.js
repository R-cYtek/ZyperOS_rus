// Post a bug or an idea: the kind first, then its form.
import { findSimilar } from "../meaning.js";
import { translateRequest } from "../translate.js";
import { setStatus, addEvent } from "../db.js";
import { html, redirect } from "../http.js";
import { tr, tk, en, fw } from "../i18n.js";
import { currentPerson } from "../auth/session.js";
import { postRequest, byInstaller, versions, handhelds, TITLE_MAX, BODY_MAX, BOARD_HANDHELDS, BOARD_GROUPS, INSTALLS, INSTALL_WORDS, TEST_VERSION, cleanRestart } from "../requests.js";
import { HANDHELD_IDS } from "../gen/devices.js";
import { TICKET, ticketState } from "../tickets.js";
import { BOARD_IDS, BOARD_BY_CLONE, BOARD_BY_PANEL } from "../gen/boards.js";
import { appsOn, appById, reportApp, APP_ID } from "../apps.js";

// What a handheld's "Report a bug" QR code carries: which it is (hh), its
// version (v), its board as the Installer wrote it on the card (b: the board's
// id; c: a clone's; p: a panel's, which several boards share) and its Last
// Restart code (rs). Each is checked; anything else is left out.
const HH_KEYS = ["from", "hh", "v", "b", "c", "p", "rs", "t", "app"];
// /board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W: the form's link with one-letter keys
// a: the app a report is about, by its id (src/apps.js)
const SHORT = { h: "hh", v: "v", b: "b", c: "c", p: "p", r: "rs", t: "t", a: "app" };
// from=installer: the link is ZyperOS Installer's Report a Bug (or Suggest an
// Idea); title, body: words to start the form with, which the person can change
const FROM = ["hh", "installer"];
// Words out of an address: text only, no longer than the form takes
const linkTitle = v => [...cleanText(v).replace(/\s+/g, " ").trimStart()].slice(0, TITLE_MAX).join("");
const linkBody = v => cleanText(v).slice(0, BODY_MAX);
const cleanText = v => String(v || "").replace(/\r\n?/g, "\n").replace(/[\u0000-\u0008\u000b-\u001f\u007f-\u009f\u200e\u200f\u202a-\u202e\u2066-\u2069\ufffd]/g, "").toWellFormed();
export function shortReport(url) {
  // k=i: Suggest an Idea (the handheld and its version only; no logs, no restart code)
  const idea = url.searchParams.get("k") === "i";
  const out = new URLSearchParams({ kind: idea ? "idea" : "bug", from: url.searchParams.get("from") === "installer" ? "installer" : "hh" });
  for (const [k, to] of Object.entries(SHORT)) {
    if (idea && !["h", "v", "b", "c", "p"].includes(k)) continue;
    const v = url.searchParams.get(k); if (v && /^[\w.-]{1,32}$/.test(v)) out.set(to, v);
  }
  const title = linkTitle(url.searchParams.get("title")), body = linkBody(url.searchParams.get("body"));
  if (title) out.set("title", title);
  if (body) out.set("body", body);
  return new Response(null, { status: 302, headers: { location: "/board/new?" + out.toString() } });
}
// The page's own address, as Sign in and the language switch come back to it
export function pathOf(url) {
  if (url.pathname !== "/board/new" || !(url.searchParams.has("title") || url.searchParams.has("body"))) return url.pathname + url.search;
  const q = new URLSearchParams(url.search); q.delete("title"); q.delete("body");
  return `${url.pathname}?${q}`;
}
function fromLink(url) {
  const q = url.searchParams;
  if (!FROM.includes(q.get("from"))) return null;
  const hh = HANDHELD_IDS[q.get("hh")] || "";
  const v = String(q.get("v") || "");
  const panel = String(q.get("p") || "");
  const exact = BOARD_IDS[q.get("b")] || BOARD_BY_CLONE[q.get("c")] || (BOARD_BY_PANEL[panel] && BOARD_BY_PANEL[panel].length === 1 ? BOARD_BY_PANEL[panel][0] : "");
  const fits = !exact && BOARD_BY_PANEL[panel] ? { label: tr("Boards with panel {panel}", { panel }), names: BOARD_BY_PANEL[panel] } : null;
  // The link itself, its checked keys only, to come back to after signing in.
  // Its words stay out, as in pathOf: a sign-in keeps the address in a cookie,
  // which holds 4 KB, and the browser has them as the person left them (board.js)
  const keep = new URLSearchParams(); for (const k of HH_KEYS) if (q.get(k)) keep.set(k, String(q.get(k)).slice(0, 40));
  return { handheld: hh, found_on: TEST_VERSION.test(v) ? v : "", board: BOARD_HANDHELDS.includes(hh) ? exact : "", fits: BOARD_HANDHELDS.includes(hh) ? fits : null,
    restart: cleanRestart(q.get("rs")) || "", t: TICKET.test(String(q.get("t") || "")) ? String(q.get("t")) : "", title: linkTitle(q.get("title")), body: linkBody(q.get("body")), hhq: keep.toString() };
}
import { page } from "./layout.js";
import { STATUS, hhName } from "./parts.js";
import { px } from "./pixel.js";
import { zyper } from "./zyper.js";
import { formatBar, previewBox } from "../richtext.js";
import { PICK_ACCEPT } from "../media.js";

const COPY = {
  bug: { title: tk("What does not work?"), body: tk("What happened? What did you do just before? What did you expect?") },
  idea: { title: tk("What do you want ZyperOS to do?"), body: tk("Say more: when would you use it?") },
};
// An option keeps its English value when its label is in another language
const val = (v, label) => label !== v ? html` value="${v}"` : "";

// Where the form is after a sign-in, with the handheld's or the Installer's link if it came from one
function formUrl(kind, hhq, app) {
  const q = kind === "bug" || kind === "idea" ? new URLSearchParams(String(hhq || "")) : new URLSearchParams();
  const back = FROM.includes(q.get("from")) ? `&${new URLSearchParams([...q].filter(([k]) => HH_KEYS.includes(k))).toString()}` : "";
  return `/board/new?kind=${kind}${back}${app && !back.includes("app=") ? `&app=${app}` : ""}`;
}

// The files that go with the post, picked as a comment's are. The page's script
// shows the field and sends each file once the post is kept, to the item's own
// addresses (src/media.js), so they have its limits, its checks and its private
// logs. A file does not live through a sign-in, so that comes first; the words do
// (board.js keeps them). With no script the note beside Send says where to add them.
// The logs a ticket brings, listed where files are (state: tickets.js, ticketState)
const ticketLogs = (state, installer) => state === "here"
  ? html`<p class="tlog">${px("check")}<span><b>${installer ? tr("ZyperOS Installer logs") : tr("The handheld's logs")}</b><span>${tr("Attached. Sent with your report.")}</span></span></p>`
  : state === "gone" ? html`<p class="tlog gone">${px("warn")}<span><b>${tr("The logs are no longer attached")}</b><span>${installer
    ? tr("They are kept for one hour. Click Report a Bug in the Installer again, or add the logs below.") : tr("They are kept for one hour. Open {report} on the handheld again, or add the logs below.", { report: fw("report.row") })}</span></span></p>` : "";
const filesField = (p, signin, logs) => html`<div class="field" data-files hidden><p class="fl"><span>${tr("Pictures, video, logs or a .dtb file")}</span><span class="opt">${tr("optional")}</span></p>
${p ? html`<div class="addbox">${logs}<div class="thumbs" data-thumbs hidden></div><div class="ctools"><input id="npics" class="sr" type="file" accept="${PICK_ACCEPT}" multiple><label class="addf" for="npics">${px("pic")}${tr("Add files")}</label><span class="pcount" data-pcount>${tr("Up to 3 pictures, 1 video, and logs")}</span><button type="button" class="btn quiet small" data-vcancel hidden>${tr("Cancel")}</button></div></div>
<p class="hint bad" data-fnote role="status" hidden></p><p class="hint">${tr("Logs are private: only you, the developers working on it and maintainers can open them.")}</p>`
  : html`<div class="addbox">${logs}<div class="ctools"><a class="addf" href="${"/board/signin?return=" + encodeURIComponent(signin)}">${px("pic")}${tr("Sign in to add your files")}</a></div></div><p class="hint">${tr("What you wrote stays in this browser.")}</p>`}</div>`;

// One item the post may be: a card with how close it is, its status, votes
// and handheld, and This is mine too (the form) with what joining adds
const meter = m => html`<span class="meter" title="${tr("How close it is to your post")}"><i aria-hidden="true">${[1, 2, 3, 4, 5].map(n => html`<b class="${Math.round(m / 20) >= n ? "on" : ""}"></b>`)}</i>${tr("{percent}% like yours", { percent: m })}</span>`;
export const simCard = (x, form, logs) => html`<li><div class="hd"><a class="t" href="${`/board/${x.id}`}" target="_blank" rel="noopener" title="${tr("Opens in a new tab")}">${x.title}</a>${x.match ? meter(x.match) : ""}</div>
<p class="m2"><span class="${`chip ${x.status}`}">${STATUS[x.status]}</span><span>#${x.id}</span><span>${tr("{n} votes", { n: x.votes })}</span>${x.handheld ? html`<span>${hhName(x.handheld)}</span>` : ""}</p>
${form}<p class="what">${logs ? tr("Adds your vote, your details and your logs") : tr("Adds your vote and your details")}</p></li>`;

export async function newPage(req, env, url, draft = {}, error = "") {
  const kind = draft.kind || url.searchParams.get("kind");
  const hhd = (kind === "bug" || kind === "idea") && !draft.kind ? fromLink(url) : null;
  if (hhd) draft = { ...hhd, ...Object.fromEntries(Object.entries(draft).filter(([, v]) => v)) };
  const p = await currentPerson(req, env);
  // "Report this app" (src/apps.js): a bug named for an app, which a maintainer then looks at
  const named = kind === "bug" && appsOn(env) ? String(draft.app || url.searchParams.get("app") || "") : "";
  const about = APP_ID.test(named) ? await appById(env.DB, named) : null;
  if (kind !== "bug" && kind !== "idea") {
    return page({ title: tr("Post a bug or idea"), person: p || null, body: html`<h1>${tr("Post a bug or idea")}</h1>
<p class="sub">${tr("What is it?")}</p>
<div class="tiles"><a class="tile" href="/board/new?kind=bug">${px("bug", "big")}<b>${tr("A bug")}</b><span>${tr("Something does not work as it should.")}</span></a>
<a class="tile" href="/board/new?kind=idea">${px("idea", "big")}<b>${tr("An idea")}</b><span>${tr("Something you want ZyperOS to do.")}</span></a></div>` });
  }
  const vs = await versions(env);
  const installer = byInstaller(draft.hhq);
  const logs = kind === "bug" && draft.t ? await ticketState(env, draft.t) : "";
  const c = COPY[kind];
  const other = kind === "bug" ? "idea" : "bug";
  const sel = (id, name, prompt, opts, value, required) => html`<select id="${id}" name="${name}"${required ? " required" : ""}>
<option value=""${value ? "" : " selected"} disabled>${prompt}</option>${opts.map(o => html`<option${val(o, o === "I don't know" ? tr("I don't know") : o)}${o === value ? " selected" : ""}>${o === "I don't know" ? tr("I don't know") : o}</option>`)}</select>`;
  return page({ title: kind === "bug" ? tr("Post a bug") : tr("Post an idea"), person: p || null, status: error ? 400 : 200, crumb: kind === "bug" ? tr("New bug") : tr("New idea"), body: html`<div class="formhead">${px(kind, "mid")}<div><h1>${kind === "bug" ? tr("Post a bug") : tr("Post an idea")}</h1>
<p class="small">${kind === "bug" ? tr("Not a bug?") : tr("Not an idea?")} <a href="${`/board/new?kind=${other}`}">${kind === "bug" ? tr("Post an idea") : tr("Post a bug")}</a></p>
<p class="small">${tr("Write in any language: the Board shows it in English for everyone, with your words below.")}</p></div></div>
<div class="formgrid">
<form method="post" action="/board/new" class="form" data-draft>
<input type="hidden" name="kind" value="${kind}"><input type="hidden" name="told" value="1">
${about ? html`<input type="hidden" name="app" value="${about.id}">` : ""}${draft.restart ? html`<input type="hidden" name="restart" value="${draft.restart}">` : ""}${draft.t ? html`<input type="hidden" name="t" value="${draft.t}">` : ""}${draft.hhq ? html`<input type="hidden" name="hhq" value="${draft.hhq}">` : ""}
${draft.hhq ? html`<div class="fromhh">${zyper("hop", "small")}<p><b>${installer ? tr("Filled in from the Installer.") : tr("Filled in from your handheld.")}</b> <span>${[draft.handheld ? hhName(draft.handheld) : "", draft.board, draft.found_on === "I don't know" ? tr("I don't know") : draft.found_on, draft.restart ? tr("Last Restart {code}", { code: draft.restart }) : ""].filter(Boolean).join(" · ")}</span><br><span class="small">${draft.t && (logs === "here" || logs === null) ? tr("Your logs come with it.") + " " : logs === "gone" ? "" : kind === "bug" && installer ? tr("{menu} in the Installer makes a .zip of its logs. Add it below.", { menu: html`<b>Help &gt; Save Logs…</b>` }) : kind === "bug" ? html`${tr("If the handheld saved its logs on its card, add {file} below.", { file: html`<code>zyperos-logs.tar.gz</code>` })} ` : ""}${kind === "idea" && installer ? tr("Check it, then say what you want.") : tr("Check it, then say what happened.")}</span></p></div>` : ""}
${about ? html`<div class="fromhh">${zyper("", "small")}<p><b>${tr("A report about the app {name}.", { name: about.name || about.id })}</b> <span>${tr("A maintainer looks at it. A version on its way to the store waits until then.")}</span></p></div>` : ""}
<div class="field"><label for="title"><span>${tr(c.title)}</span><span class="count" data-count aria-hidden="true">${(draft.title || "").length}/${TITLE_MAX}</span></label>
<input id="title" name="title" maxlength="${TITLE_MAX}" required value="${draft.title || ""}" autocomplete="off" placeholder="${kind === "bug" ? tr("The screen stays black after sleep") : tr("Hide games I finished")}">
<div class="similar" data-similar aria-live="polite"></div></div>
<div class="field"><label for="body"><span>${kind === "bug" ? tr("What happened") : tr("Say more")}</span><span class="opt">${tr("optional")}</span></label>
${formatBar("body")}<textarea id="body" name="body" maxlength="${BODY_MAX}" placeholder="${tr(c.body)}">${draft.body || ""}</textarea>${previewBox("body")}</div>
${filesField(p, formUrl(kind, draft.hhq, about ? about.id : ""), ticketLogs(logs, installer))}
<div class="pair"><div class="field cell-hh"><label for="handheld"><span>${tr("Handheld")}</span>${kind === "bug" ? "" : html`<span class="opt">${tr("optional")}</span>`}</label>
<select id="handheld" name="handheld"${kind === "bug" ? " required" : ""}>
<option value=""${draft.handheld ? "" : " selected"} disabled>${tr("Pick your handheld")}</option>${handhelds().map(h => html`<option${val(h, hhName(h))}${BOARD_HANDHELDS.includes(h) ? " data-boards" : ""}${h === "Another handheld" ? " data-other" : ""}${h === draft.handheld ? " selected" : ""}>${hhName(h)}</option>`)}</select></div>
${kind === "bug" ? html`<div class="field cell-ver"><label for="found_on"><span>${tr("ZyperOS version")}</span></label>
${sel("found_on", "found_on", tr("Pick the version"), [...(draft.found_on && !vs.includes(draft.found_on) && draft.found_on !== "I don't know" ? [draft.found_on] : []), ...vs, "I don't know"], draft.found_on, true)}<p class="hint">${tr("MENU > System > About ZyperOS shows it. 1.1.2: MENU > About ZyperOS.")}</p></div>` : ""}
<div class="field cell-other"><label for="handheld_other"><span>${tr("Which handheld?")}</span></label><input id="handheld_other" name="handheld_other" maxlength="40" value="${draft.handheld_other || ""}" placeholder="Anbernic RG35XX SP" autocomplete="off"></div>
${kind === "bug" ? html`<div class="field cell-board"><label for="board"><span>${tr("Board")}</span><span class="opt">${tr("optional")}</span></label>
<select id="board" name="board"><option value=""${draft.board ? "" : " selected"}>${tr("Not sure")}</option>${draft.fits ? html`<optgroup label="${draft.fits.label}">${draft.fits.names.map(n => html`<option>${n}</option>`)}</optgroup>` : ""}${BOARD_GROUPS.map(g => html`<optgroup label="${g.label}">${g.names.map(n => html`<option${n === draft.board ? " selected" : ""}>${n}</option>`)}</optgroup>`)}</select>
<p class="hint">${tr("Printed on the board under the back cover, as ZyperOS Installer's Board step lists it. Not sure? Add a picture of it.")}</p></div>
<div class="field cell-inst"><label for="installed"><span>${tr("How you installed it")}</span><span class="opt">${tr("optional")}</span></label>
<select id="installed" name="installed"><option value=""${draft.installed ? "" : " selected"}>${tr("Not sure")}</option>${INSTALLS.map(o => html`<option${val(o, tr(INSTALL_WORDS[o] || o))}${o === draft.installed ? " selected" : ""}>${tr(INSTALL_WORDS[o] || o)}</option>`)}</select></div>` : ""}
</div><!-- /pair -->
${error ? html`<p class="err" role="alert">${error}</p>` : ""}
<div class="formfoot"><div><p class="filesnote" data-nofiles>${kind === "bug" ? tr("You add pictures, videos and logs on the next page, after you send.") : tr("You add pictures, videos and files on the next page, after you send.")}</p><p class="small">${p ? tr("Posting as {name}", { name: html`<b>${p.name}</b>` }) : tr("You sign in when you send. No password.")}<br>${tr("As soon as you send it, anyone with the link can read its title and text.")}</p></div><button class="btn pri" type="submit">${tr("Send")}</button></div>
<p class="hint" data-sending role="status" hidden></p>
</form>
<aside class="box helps">${zyper("", "small")}<h3>${tr("What helps")}</h3><ul class="checks">${(kind === "bug"
  ? [tk("One problem per post"), tk("The steps, one by one"), tk("What you expected instead"), tk("Your handheld and version"), tk("Your logs and pictures")]
  : [tk("One idea per post"), tk("When you would use it"), tk("Which handheld, if only one"), tk("Pictures, videos and files")]).map(t => html`<li>${px("check")}<span>${tr(t)}</span></li>`)}</ul>
${kind === "bug" ? html`<h3>${tr("If it is about")}</h3><dl class="topics">${[[tk("A game or port"), tk("Its system, and its file name with the type: .gba, .zip.")],
  [tk("A restart or freeze"), tk("The Last Restart code: MENU > System > About ZyperOS. 1.1.2: MENU > About ZyperOS.")], [tk("The card or the Installer"), tk("The card's brand and size.")],
  [tk("Wi-Fi"), tk("Built in, or a USB adapter: its name.")]].map(([t, d]) => html`<dt>${tr(t)}</dt><dd>${tr(d)}</dd>`)}</dl>` : ""}</aside>
</div>` });
}

export async function sendNew(req, env, url, ctx = { waitUntil() {} }) {
  const f = await req.formData();
  const p = await currentPerson(req, env);
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  const named = kind === "bug" && appsOn(env) && APP_ID.test(String(f.get("app") || "")) ? String(f.get("app")) : "";
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(formUrl(kind, f.get("hhq"), named)));
  const out = await postRequest(env, p, f);
  // A report named for an app flags its record, which stops its 48 hours
  const about = out.id && named ? await appById(env.DB, named) : null;
  if (about) await reportApp(env, ctx, about, out.id, p);
  // In English for everyone, after the answer (src/translate.js)
  if (out.id) ctx.waitUntil(translateRequest(env, out.id).catch(() => {}));
  // "This is mine too": the post joins an open item at once (its details and
  // logs show there under Also reported), with a vote and a follow
  const join = Number(f.get("join")) || 0;
  if (out.id && join && join !== out.id) {
    const t = await env.DB.prepare("SELECT id, kind FROM requests WHERE id = ? AND status IN ('new', 'accepted', 'progress', 'ready')").bind(join).first();
    // Only an item the Board offered for this post: same kind, similar
    const offered = t && t.kind === kind && (await findSimilar(env, `${String(f.get("title") || "")} ${String(f.get("body") || "")}`, String(f.get("handheld") || ""))).some(x => x.id === t.id);
    if (offered) {
      // It waits in New, marked to join, until a maintainer or moderator merges it
      await env.DB.prepare("UPDATE requests SET merged_into = ? WHERE id = ?").bind(t.id, out.id).run();
      await addEvent(env.DB, out.id, en("Wants to join #{id}", { id: t.id }));
      await env.DB.batch([
        env.DB.prepare("INSERT OR IGNORE INTO votes (request_id, person_id) VALUES (?, ?)").bind(t.id, p.id),
        env.DB.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(t.id, p.id),
      ]);
      return redirect(`/board/${t.id}?joined=${out.id}`);
    }
  }
  if (out.id) return redirect(`/board/${out.id}?sent=1`);
  if (out.similar) {
    const d = out.draft;
    return page({ title: tr("Is it one of these?"), body: html`<h1>${tr("Is it one of these?")}</h1>
<p class="sub">${tr("Your vote on one of these counts more than a second post, and you follow it to the release.")}</p>
<p class="yours">${tr("Your post: {title}", { title: html`<b>${d.title}</b>` })}</p>
<ul class="simc">${out.similar.map(x => simCard(x, html`<form method="post" action="/board/new">${Object.entries(d).map(([k, v]) => html`<input type="hidden" name="${k}" value="${v}">`)}<input type="hidden" name="confirm" value="new"><input type="hidden" name="join" value="${x.id}"><button class="btn pri full" type="submit">${tr("This is mine too")}</button></form>`, !!d.t))}</ul>
<div class="orline">${tr("or")}</div>
<form method="post" action="/board/new">${Object.entries(d).map(([k, v]) => html`<input type="hidden" name="${k}" value="${v}">`)}
<input type="hidden" name="confirm" value="new"><button class="btn full" type="submit">${tr("No, mine is new")}</button></form>
<p><a class="back" href="${`/board/new?kind=${d.kind}`}">‹ ${tr("Back to edit")}</a></p>` });
  }
  if (out.status === 400) return newPage(req, env, url, { kind, ...Object.fromEntries(["title", "body", "handheld", "handheld_other", "board", "found_on", "installed", "restart", "hhq", "t", "app"].map(k => [k, String(f.get(k) || "")])) }, out.error);
  return page({ title: tr("Not now"), status: out.status, body: html`<h1>${tr("Not now")}</h1><p class="sub">${out.error}</p><p><a href="/board">${tr("Back to the board")}</a></p>` });
}
