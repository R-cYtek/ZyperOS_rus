// Apps on the Board's pages (src/apps.js): the Apps area's list, an app's
// panel on its item, the maintainers' rows in the Control Room, and the buttons'
// routes. Every word of a maker's shown here (a name, a line, a reason) is
// text, escaped; a link is made only from an address held to its form.
import { html, done } from "../http.js";
import { tr, tk } from "../i18n.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "./layout.js";
import { zyper } from "./zyper.js";
import { timeTag } from "../when.js";
import { repoOf, publishOn } from "../apps-github.js";
import { appsOn, appOfItem, pullOf, reportOf, decisionsOf, appOwner, ownerPost, approvalReady, approvalRevision, undoable, listApps, flaggedApps, reasonWords, STATES, STOP_CHARS, OWNED, compareLink, sourceLink,
  approveApp, asideApp, refuseApp, stopApp, leaveApp, undoDecision, storeBuild, twinPulls } from "../apps.js";

const list = s => String(s || "").split(",").filter(Boolean);
const size = n => n >= 100000 ? `${(n / 1e6).toFixed(1)} MB` : `${(n / 1e3).toFixed(1)} KB`;

// An app's state, without a publication date.
const LAMP = { review: "new", waiting: "progress", flagged: "asked", approved: "accepted", published: "released", stopped: "design flag", left: "merged", refused: "design", withdrawn: "design" };
export function lamp(app) {
  return html`<span class="${`chip ${LAMP[app.state] || "new"}`}">${tr(STATES[app.state] || app.state)}</span>`;
}
// Where it is, in a sentence
function says(app) {
  switch (app.state) {
    case "review": return tr("The catalog's checks and ZyperBot look at it first.");
    case "waiting": return tr("The store owner must approve each app and each update.");
    case "flagged": return html`${tr("The store owner must approve each app and each update.")} ${list(app.flags).map(k => tr(reasonWords(k))).join(" · ")}`;
    case "approved": return tr("Approved. The catalog builds it again, signs it and puts it in the store.");
    case "published": return app.published_version ? tr("In the store: {v}, build {n}.", { v: app.published_version, n: app.published_build }) : tr("In the store.");
    case "stopped": return tr("Stopped: {reason} Build {n} and older do not start on a handheld that has read the new list.", { reason: app.stop_reason, n: app.stop_build });
    case "left": return tr("It left the store. Copies on handhelds keep working.");
    case "refused": return tr("A maintainer said no to this version. A new one is looked at again.");
    default: return tr("Its maker took it back before it was in the store.");
  }
}

// The Apps area: every app, the ones being decided first
export async function appsPage(req, env) {
  if (!appsOn(env)) return notFound();
  const p = await currentPerson(req, env);
  const rows = await listApps(env.DB, { all: !!(p && p.roles.has("maint")) });
  return page({ title: tr("Apps"), person: p || null, crumb: tr("Apps"), description: tr("Apps and games made for ZyperOS: what is in the store, and what is on its way."), body: html`<h1>${tr("Apps")}</h1>
<p class="sub">${tr("The store owner must approve each app and each update.")}</p>
${rows.length ? html`<ul class="minis">${rows.map(a => html`<li><a class="mini" href="${a.request_id ? `/board/${a.request_id}` : `https://github.com/${repoOf(env)}/pull/${Number(a.pr) || ""}`}"><span class="ti">${a.name || a.id}</span>
<span class="minimeta">${lamp(a)}${a.published_version ? html`<span>${a.published_version}</span>` : ""}${a.comments ? html`<span>${tr("{n} comments", { n: a.comments })}</span>` : ""}</span></a></li>`)}</ul>`
  : html`<div class="lone">${zyper("", "small")}<p class="sub">${tr("No app yet. The store opens with the first one.")}</p></div>`}` });
}

const BY = { robot: tk("The Board"), zyperbot: "ZyperBot", maker: tk("Its maker"), reporter: tk("A report") };
const WHAT = { version: tk("A new commit"), checks: tk("The checks"), hold: tk("Held for a maintainer"), clear: tk("Nothing to flag"), flag: tk("Flagged"), approve: tk("Approved"), aside: tk("Set the flag aside"), refuse: tk("Refused"),
  stop: tk("Stopped"), leave: tk("Left the store"), report: tk("Reported"), publish: tk("On its way to the store"), withdraw: tk("Taken back") };
// Who made a decision, what it was and when; a person's own reason beside
// it. The Board's own notes on each (in English, as kept) show to maintainers
function decisionRow(d, maint) {
  const who = d.by === "maintainer" ? d.person || tr("A maintainer") : tr(BY[d.by] || d.by);
  const reasons = list(d.reasons).map(k => tr(reasonWords(k))).join("; ");
  const own = ["refuse", "stop"].includes(d.what) || (maint && d.why);
  return html`<li class="ev"><span><b>${who}</b> · ${tr(WHAT[d.what] || d.what)}${reasons ? html` (${reasons})` : ""}${own && d.why ? html`: ${d.why}` : ""} · ${timeTag(d.created_at)}${d.undone_at ? html` · ${tr("undone by {name}", { name: d.undoer || tr("A maintainer") })}` : ""}</span></li>`;
}

// What an app asks for, with its maker's reason for each
function asksList(r) {
  if (!r.asks.length && !r.folder) return tr("Nothing beyond its own folder.");
  const mark = x => x.new ? html` <span class="chip asked">${tr("new")}</span>` : "";
  return html`${r.asks.map(a => html`<span><code>${a.what}</code>${a.reason ? html`: ${a.reason}` : ""}${mark(a)}</span><br>`)}${r.folder ? html`<span>${tr("the card folder {name}", { name: html`<code>${r.folder.name}</code>` })}${mark(r.folder)}</span>` : ""}`;
}
// The report's facts: what it is, its size, what it asks for and why, the
// pictures, the source and its changes
function facts(env, app, r) {
  const src = sourceLink(r.source.repository), cmp = compareLink(r.source.repository, r.published && r.published.commit, r.source.commit);
  const run = app.report_run ? `https://github.com/${repoOf(env)}/actions/runs/${Number(app.report_run)}` : null;
  const shots = r.pictures.filter(x => x.there && !x.flat).map(x => x.shape).join(", ");
  return html`<dl class="topics">
<dt>${tr("What it is")}</dt><dd>${r.what} · ${tr("by {name}", { name: r.by })}<br>${r.line}</dd>
<dt>${tr("Version")}</dt><dd>${r.version} · ${tr("build {n}", { n: r.build })} · ${r.license}</dd>
<dt>${tr("Size")}</dt><dd>${size(r.pack.size)} · ${tr("{size} on the card", { size: size(r.pack.on_card) })}</dd>
<dt>${tr("What it asks for")}</dt><dd>${asksList(r)}</dd>
<dt>${tr("Pictures of it")}</dt><dd>${run ? html`<a href="${run}">${tr("In the run of its checks")}</a>` : ""}${shots ? html` · ${shots}` : ""}</dd>
<dt>${tr("Source")}</dt><dd>${src ? html`<a href="${src}" rel="nofollow noopener">${src}</a>` : r.source.repository} · <code>${r.source.tag}</code>${cmp ? html` · <a href="${cmp}" rel="nofollow noopener">${tr("What changed since the version in the store")}</a>` : ""}</dd>
${r.tested.length ? html`<dt>${tr("Tested on")}</dt><dd>${r.tested.join(", ")}</dd>` : ""}</dl>`;
}

// Only the owner has Approve. All maintainers keep the moderation controls.
// store: the build a stop is measured against (apps.js storeBuild): the one in the store, or a higher one that is merged and on its way
async function controls(app, pull, decisions, { back = "", store = 0, owner = false, publish = false } = {}) {
  // What this page shows goes with every step: the commit, and the newest decision on it. A yes, a no or a
  // set-aside for another commit, or with a report on the app that this page did not show, is refused (apps.js sameAsSeen, marksSeen)
  const a = path => `/board/${app.request_id}/app/${path}`, hid = html`${back ? html`<input type="hidden" name="back" value="${back}">` : ""}<input type="hidden" name="sha" value="${app.head_sha || ""}"><input type="hidden" name="upto" value="${decisions.length ? decisions[0].id : 0}">`;
  const yes = owner && decisions.length > 0 && approvalReady(app, pull);
  const revision = yes ? await approvalRevision(app, pull, decisions[0].id) : null;
  const report = yes ? reportOf(app) : null;
  const aside = app.state === "flagged" && (!(pull && pull.state === "open") || list(app.flags).every(k => OWNED.includes(k)));
  const canRefuse = pull && pull.state === "open" && pull.kind === "app" && app.head_sha === pull.head_sha && ["flagged", "waiting", "review", "approved"].includes(app.state);
  const newest = decisions.find(d => !d.undone_at && ["clear", "approve", "refuse", "stop", "leave"].includes(d.what));
  const undo = undoable(app, pull, newest) && (publish || !["stop", "leave"].includes(newest.what)) ? newest : null;
  const why = html`<input name="reason" maxlength="${STOP_CHARS}" required aria-label="${tr("Reason")}" placeholder="${tr("One line, as its maker and players read it")}">`;
  return html`<div class="ibtn">${yes ? html`<form method="post" action="${a("approve")}">${hid}
<input type="hidden" name="revision" value="${revision}">
<p class="small">${tr("build {n}", { n: report.build })} · ${tr("Source")} <code>${report.source.commit}</code><br>
${tr("pull request #{n}", { n: app.pr })} · <code>${app.head_sha}</code></p>
<button class="btn pri full">${tr("Approve this version")}</button></form>` : ""}
${aside ? html`<form method="post" action="${a("aside")}">${hid}<button class="${yes ? "btn full" : "btn pri full"}">${tr("Set the flag aside")}</button></form>` : ""}
${undo ? html`<form method="post" action="${a("undo")}">${hid}<input type="hidden" name="d" value="${undo.id}"><button class="btn full">${undo.what === "clear" ? tr("Hold it") : tr("Undo: {step}", { step: tr(WHAT[undo.what]) })}</button></form>` : ""}
${canRefuse ? html`<details class="closepick"><summary class="btn">${tr("Refuse…")}</summary><form method="post" action="${a("refuse")}" class="row2">${hid}${why}<button class="btn">${tr("Refuse")}</button></form></details>` : ""}
${publish && app.state !== "left" && (store || app.stop_build) ? html`<details class="closepick"><summary class="btn warn">${tr("Stop…")}</summary><form method="post" action="${a("stop")}" class="stack">${hid}${why}
<input type="hidden" name="store" value="${store || ""}"><div class="row2"><input name="build" inputmode="numeric" pattern="[0-9]+" aria-label="${tr("Build number")}" placeholder="${tr("Build {n} and older", { n: store || app.stop_build })}"><button class="btn warn">${tr("Stop")}</button></div>
${store > (app.published_build || 0) ? html`<p class="small flag">${tr("Build {n} is merged and on its way to the store", { n: store })}</p>` : ""}
<label class="small"><input type="checkbox" name="older" value="1"> ${tr("Only older builds: the build in the store keeps running")}</label>
<p class="small">${tr("That build and every older one do not start on a handheld that has read the new list. With no build: the one in the store.")}</p></form></details>` : ""}
${publish && !["left", "withdrawn", "refused"].includes(app.state) && app.published_build ? html`<form method="post" action="${a("leave")}">${hid}<button class="btn quiet full">${tr("Take it out of the store")}</button></form>` : ""}</div>`;
}

// The app's panel on its item's page, above the item's text
export async function appPanel(env, r, p) {
  if (!appsOn(env)) return {};
  const app = await appOfItem(env.DB, r.id);
  if (!app) return {};
  const [pull, decisions] = await Promise.all([pullOf(env.DB, app.pr), decisionsOf(env.DB, app.id)]);
  const rep = reportOf(app), maint = !!(p && p.roles.has("maint"));
  const mine = !!(p && !p.blocked && p.github_id && String(p.github_id) === String(app.maker_github));
  const open = !["left", "withdrawn", "refused"].includes(app.state);
  return { top: html`<section class="box" aria-label="${tr("App")}"><p class="meta">${tr("App")} · <code>${app.id}</code> · ${lamp(app)}${app.pr ? html` · <a href="${`https://github.com/${repoOf(env)}/pull/${Number(app.pr)}`}">${tr("pull request #{n}", { n: app.pr })}</a>` : ""}</p>
<p class="stepsay">${says(app)}</p>
${rep ? facts(env, app, rep) : ""}
<div class="btns">${open ? html`<a class="btn" href="${`/board/new?kind=bug&app=${app.id}`}">${tr("Report this app")}</a>` : ""}
${publishOn(env) && mine && !maint && app.published_build && open ? html`<form method="post" action="${`/board/${r.id}/app/leave`}"><button class="btn quiet">${tr("Take it out of the store")}</button></form>` : ""}</div>
${maint ? await controls(app, pull, decisions, { owner: appOwner(env, p), publish: publishOn(env), store: await storeBuild(env.DB, app) }) : ""}
<details class="how"><summary>${tr("Decisions")} · ${decisions.length}</summary><ol class="stream">${decisions.map(d => decisionRow(d, maint))}</ol></details></section>` };
}

// Clear and flagged versions share the review queue. Merged versions wait for the catalog.
export async function appQueue(env, p) {
  if (!appsOn(env) || !p.roles.has("maint")) return "";
  const db = env.DB, flagged = await flaggedApps(db);
  const moving = (await db.prepare("SELECT * FROM apps WHERE state = 'approved' AND pr IS NOT NULL AND request_id IS NOT NULL ORDER BY updated_at LIMIT 50").all()).results;
  // Pull requests held as twins of each other, beside an app that carries no mark for them
  const alone = await twinPulls(db);
  if (!flagged.length && !moving.length && !alone.length) return "";
  const cards = await Promise.all(flagged.map(async app => {
    const [pull, decisions] = await Promise.all([pullOf(db, app.pr), decisionsOf(db, app.id, 12)]);
    const rep = reportOf(app), bot = decisions.find(d => d.by === "zyperbot" && d.sha === app.head_sha && !d.undone_at);
    const hold = decisions.find(d => d.what === "hold" && d.sha === app.head_sha && d.reasons !== "same_commit");
    // Two pull requests at one commit: each is a row of its own here, with who sent it
    const twin = list(app.flags).includes("same_commit") ? decisions.find(d => d.by === "robot" && d.reasons === "same_commit" && !d.closed_at) : null;
    let numbers = [];
    try { numbers = twin ? JSON.parse(twin.detail).pulls.map(Number).filter(Number.isInteger).slice(0, 10) : []; } catch { numbers = []; }
    const twins = numbers.length ? (await db.prepare(`SELECT number, author_login FROM app_pulls WHERE number IN (${numbers.map(() => "?").join(",")}) ORDER BY number`).bind(...numbers).all()).results : [];
    const cmp = rep && compareLink(rep.source.repository, rep.published && rep.published.commit, rep.source.commit);
    return html`<article class="ibx"><p class="meta">${tr("App")} · <code>${app.id}</code>${app.request_id ? html` · <a href="${`/board/${app.request_id}`}">#${app.request_id}</a>` : ""}${app.pr ? html` · <a href="${`https://github.com/${repoOf(env)}/pull/${Number(app.pr)}`}">${tr("pull request #{n}", { n: app.pr })}</a>` : ""}</p>
<h2>${app.name || app.id}${rep ? html` ${rep.version}` : ""}</h2>
${rep ? html`<p class="from"><span>${rep.what} · ${tr("by {name}", { name: rep.by })}</span><span>${size(rep.pack.size)}</span><span>${rep.asks.length || rep.folder ? [...rep.asks.map(x => x.what), ...(rep.folder ? [rep.folder.name] : [])].join(", ") : tr("Nothing beyond its own folder.")}</span>${cmp ? html`<span><a href="${cmp}" rel="nofollow noopener">${tr("What changed since the version in the store")}</a></span>` : ""}</p>` : ""}
<p class="looks">${app.state === "waiting" ? says(app) : list(app.flags).map(k => tr(reasonWords(k))).join(" · ")}${hold && hold.why ? html` ${hold.why}` : ""}</p>
${twins.length ? html`<ul class="minis">${twins.map(x => html`<li><a class="mini" href="${`https://github.com/${repoOf(env)}/pull/${Number(x.number)}`}"><span class="ti">${tr("pull request #{n}", { n: x.number })}</span><span class="minimeta">${tr("by {name}", { name: x.author_login || "?" })}</span></a></li>`)}</ul>` : ""}
${bot ? html`<div class="looks bot"><p><b>${tr("{name}: {step}.", { name: "ZyperBot", step: tr(WHAT[bot.what]) })}</b> ${bot.why || ""}</p></div>` : ""}
${app.request_id ? await controls(app, pull, decisions, { owner: appOwner(env, p), publish: publishOn(env), back: "inbox", store: await storeBuild(db, app) }) : ""}</article>`;
  }));
  const rows = await Promise.all(moving.map(async app => {
    const [pull, decisions] = await Promise.all([pullOf(db, app.pr), decisionsOf(db, app.id, 12)]);
    const newest = decisions.find(d => !d.undone_at && ["clear", "approve", "refuse", "stop", "leave"].includes(d.what));
    return html`<li class="zbrow"><div><a href="${`/board/${app.request_id}`}"><b>#${app.request_id}</b> ${app.name || app.id}</a><p class="small">${lamp(app)} ${says(app)}</p></div>
${undoable(app, pull, newest) ? html`<form method="post" action="${`/board/${app.request_id}/app/undo`}"><input type="hidden" name="back" value="inbox"><input type="hidden" name="d" value="${newest.id}"><button class="btn">${newest.what === "clear" ? tr("Hold it") : tr("Undo")}</button></form>` : ""}</li>`;
  }));
  return html`${flagged.length ? html`<section class="mesec"><h2>${tr("Apps to decide")} <span class="cnt">${flagged.length}</span></h2><div class="stack">${cards}</div></section>` : ""}
${alone.length ? html`<section class="mesec"><h2>${tr("Another pull request ends at the same commit")} <span class="cnt">${alone.length}</span></h2><ul class="minis">${alone.map(x => html`<li><a class="mini" href="${`https://github.com/${repoOf(env)}/pull/${Number(x.number)}`}"><span class="ti">${tr("pull request #{n}", { n: x.number })}${x.app_id ? html` · <code>${x.app_id}</code>` : ""}</span><span class="minimeta">${tr("by {name}", { name: x.author_login || "?" })}</span></a></li>`)}</ul></section>` : ""}
${moving.length ? html`<section class="mesec zbdid"><h2>${tr("Apps on their way to the store")} <span class="cnt">${moving.length}</span></h2><ul class="zbrows">${rows}</ul></section>` : ""}`;
}

// ---- the buttons ----------------------------------------------------------------

// The app of an item, for a maintainer (or, for leaving, its maker)
async function who(req, env, id, { maker = false } = {}) {
  if (!appsOn(env)) return {};
  const p = await currentPerson(req, env);
  const app = p && !p.blocked ? await appOfItem(env.DB, id) : null;
  if (!app) return {};
  const maint = p.roles.has("maint"), mine = maker && !!p.github_id && String(p.github_id) === String(app.maker_github);
  return maint || mine ? { p, app, maint } : {};
}
const answer = async (req, id, f, r, ok) => done(f.get("back") === "inbox" ? "/board/control-room" : `/board/${id}`, r.ok ? ok : r.error);

export async function approveRoute(req, env, ctx, id) {
  const { p, app } = await who(req, env, id);
  if (!app || !ownerPost(env, req, p, id)) return notFound();
  const f = await req.formData();
  return answer(req, id, f, await approveApp(env, ctx, app, req, f), "app-approved");
}
export async function asideRoute(req, env, ctx, id) {
  const { p, app } = await who(req, env, id);
  if (!app) return notFound();
  const f = await req.formData();
  return answer(req, id, f, await asideApp(env, ctx, app, p, f.get("sha"), f.get("upto")), "saved");
}
export async function refuseRoute(req, env, ctx, id) {
  const { p, app } = await who(req, env, id);
  if (!app) return notFound();
  const f = await req.formData();
  return answer(req, id, f, await refuseApp(env, ctx, app, p, f.get("reason"), f.get("sha"), f.get("upto")), "app-refused");
}
export async function stopRoute(req, env, ctx, id) {
  if (!publishOn(env)) return notFound();
  const { p, app } = await who(req, env, id);
  if (!app) return notFound();
  const f = await req.formData();
  // The build typed, or the one in the store as the page showed it: never one read at this moment (apps.js stopApp)
  const r = await stopApp(env, ctx, app, p, f.get("reason"), { build: f.get("build"), store: f.get("store"), older: f.get("older") === "1", upto: f.get("upto") });
  return answer(req, id, f, r, r.older ? "app-stopped-older" : "app-stopped");
}
// A maintainer's, or its maker's own: an app that is in the store
export async function leaveRoute(req, env, ctx, id) {
  if (!publishOn(env)) return notFound();
  const { p, app, maint } = await who(req, env, id, { maker: true });
  if (!app) return notFound();
  const f = await req.formData();
  if (!app.published_build) return answer(req, id, f, { ok: false, error: "not-app" });
  return answer(req, id, f, await leaveApp(env, ctx, app, p, { by: maint ? "maintainer" : "maker" }), "app-left");
}
export async function undoRoute(req, env, ctx, id) {
  const { p, app } = await who(req, env, id);
  if (!app) return notFound();
  const f = await req.formData();
  return answer(req, id, f, await undoDecision(env, ctx, app, Number(f.get("d")) || 0, p), "app-undone");
}
