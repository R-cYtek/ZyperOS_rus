// Requests: posting, the similar ones, votes and follows, who may see what.
import { award } from "./bones.js";
import { html, redirect, done, cookies } from "./http.js";
import { now, createRequest, firstStatus, requestById, countSince, freesAt, addEvent, getSetting, setStatus } from "./db.js";
import { notify } from "./notify.js";
import { page } from "./pages/layout.js";
import { zyper } from "./pages/zyper.js";
import { currentPerson } from "./auth/session.js";
import { HANDHELDS } from "./gen/devices.js";
import { claimTicket, TICKET } from "./tickets.js";
import { BOARD_HANDHELDS, BOARD_GROUPS } from "./gen/boards.js";
import { tr, en, tk } from "./i18n.js";
import { canSame, TAKES } from "./vote-rule.js";
import { waitWords, over, unlimited } from "./limits.js";
import { hhName } from "./pages/parts.js";

export { BOARD_HANDHELDS, BOARD_GROUPS };
const BOARD_NAMES = new Set(BOARD_GROUPS.flatMap(g => g.names));
// The handheld as written: a listed one, or the name typed for Another handheld
export function pickHandheld(f, kind) {
  const picked = String(f.get("handheld") || "");
  if (picked === "Another handheld") {
    const other = [...String(f.get("handheld_other") || "").replace(/\s+/g, " ").trim()].slice(0, 40).join("");
    return other ? { hh: other } : { error: kind === "bug" ? tr("Write which handheld you have.") : null, hh: "Every handheld" };
  }
  if (handhelds().includes(picked)) return { hh: picked };
  return kind === "bug" ? { error: tr("Pick your handheld.") } : { hh: "Every handheld" };
}
// A board only for a handheld that has boards, and only one of the Installer's names
// How a bug's version got onto the card: the Installer's three ways, or System Update
// (stored as these say it; INSTALL_WORDS has the Installer's words now, which are shown)
export const INSTALLS = ["Installer: Erase and install", "Installer: Update card", "Installer: Update over Flash Drive", "System Update on the handheld"];
export const INSTALL_WORDS = { "Installer: Erase and install": tk("Installer: Install ZyperOS"), "Installer: Update card": tk("Installer: Update ZyperOS"),
  "Installer: Update over Flash Drive": tk("Installer: Update over Flash Drive"), "System Update on the handheld": tk("System Update on the handheld") };
// A test build's version as a handheld names it (1.1.2-r36sfeat.1), and the
// Last Restart code ("K1W · 0.6 s"): checked, so a link cannot put anything else on a request
export const TEST_VERSION = /^\d{1,3}\.\d{1,3}\.\d{1,3}(-[0-9a-z]{1,16}(\.[0-9a-z]{1,8}){0,3})?$/i;
export const cleanRestart = s => { const v = String(s || "").replace(/\u00a0/g, " ").trim(); return /^[A-Z][A-Z0-9]{1,3}( · \d{1,6}(\.\d{1,2})? s)?$/.test(v) ? v : null; };
export const pickBoard = (f, hh) => BOARD_HANDHELDS.includes(hh) && BOARD_NAMES.has(String(f.get("board") || "")) ? String(f.get("board")) : null;

export const TITLE_MAX = 120, BODY_MAX = 5000;
const DAY = 86400000;
export const ON_BOARD = ["accepted", "progress", "ready", "released"];

// At most 120 characters, cut at a word, never through an emoji
export function cutTitle(t) {
  const s = [...String(t || "").replace(/\s+/g, " ").trim()];
  if (s.length <= TITLE_MAX) return s.join("");
  const cut = s.slice(0, TITLE_MAX + 1);
  const sp = cut.lastIndexOf(" ");
  return (sp > 60 ? cut.slice(0, sp) : s.slice(0, TITLE_MAX)).join("").trim();
}

// The versions a bug can be found on: the newest stable and rc (kept by the
// release webhook), else the VERSIONS var
export async function versions(env) {
  const v = (await getSetting(env.DB, "versions")) || env.VERSIONS || "";
  return v.split(",").map(s => s.trim()).filter(Boolean);
}
// The site's handhelds, then "Another handheld" and "Every handheld"
export const handhelds = () => [...HANDHELDS.filter(h => h !== "Every handheld"), "Another handheld", "Every handheld"];
export const votesLabel = n => tr("{n} votes", { n });
const capital = s => s ? s.charAt(0).toUpperCase() + s.slice(1) : s;

// Who may see a request
export function canSee(r, viewer) {
  if (!r) return false;
  if (r.status === "hidden" || r.status === "draft") return !!viewer && viewer.roles.has("maint");
  if (r.status === "new") return !!viewer;
  return true;
}

// A New item's link shows its title and its text to anyone (waitingPage in
// src/pages/request.js), and the post form says so before it is sent, as Zyper's
// does on Discord. Each post from a form that said it has a mark (tellLink).
// With no mark an item stays for signed-in people: one from before, from a form
// that was open since before, from a test report, or posted in someone's name.
// So does a blocked person's.
const LINK_TOLD = "waiting_link:";
export const tellLink = (env, id) => env.DB.prepare("INSERT OR IGNORE INTO settings (key, value) VALUES (?, '1')").bind(LINK_TOLD + id).run();
export const linkOpen = async (env, r) => !!(await env.DB.prepare(`SELECT 1 FROM settings WHERE key = ?
  AND NOT EXISTS (SELECT 1 FROM people WHERE id = ? AND blocked = 1)`).bind(LINK_TOLD + r.id, r.person_id ?? null).first());

// How many requests a person may post in a day
export function dayLimit(p) {
  // Maintainers post imports and drafts. (A GitHub sign-in alone is anyone's, so it gets no more.)
  if (p.roles && p.roles.has("maint")) return Infinity;
  const young = now() - p.created_at < DAY || (p.discord_created_at && now() - p.discord_created_at < 7 * DAY);
  return young ? YOUNG_DAY : DAY_POSTS;
}
// New posts in 24 hours: a new account (a day on the Board, or a Discord
// account under 7 days) gets a few, enough for a tester's first bugs
export const YOUNG_DAY = 3, DAY_POSTS = 10, BROKEN_DAY = 5;
// The words when the day's posts are used, with the real time to wait
export async function dayFullWords(db, p, lim) {
  return tr("You posted {n} in the last 24 hours. Try again {when}.", { n: lim, when: waitWords(await freesAt(db, "requests", p.id, lim, DAY) - now()) });
}

// One row, also for someone who follows it already
export const follow = (db, requestId, personId) => db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(requestId, personId);
// A vote, with a follow, so its person hears each step. The database itself asks
// the rule (src/vote-rule.js): an item that moved on a moment ago takes none, and
// the follow stays, as the line then says; one that is out has no more steps to hear of.
// handheld: the one of a person who has the bug too
export async function addVote(db, requestId, personId, handheld = null) {
  const [r] = await db.batch([
    db.prepare(`INSERT INTO votes (request_id, person_id, handheld) SELECT r.id, ?, CASE r.kind WHEN 'bug' THEN ? END FROM requests r WHERE r.id = ? AND ${TAKES}
      ON CONFLICT DO UPDATE SET handheld = COALESCE(excluded.handheld, handheld)`).bind(personId, handheld, requestId),
    db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) SELECT id, ? FROM requests WHERE id = ? AND status <> 'released'").bind(personId, requestId),
  ]);
  return r.meta.changes > 0;
}
// A press on Vote or Follow without an account: what it was for is kept half an
// hour in a cookie, so it is done right after the sign-in, with no second press.
// Only the Board's own form can set it (sameOrigin in src/index.js)
const WISH = "zb_want", KEEP = 30 * 60;
function signFirst(id, f, wish) {
  const to = f.get("return") === "board" ? "/board" : `/board/${id}`;
  return redirect(`/board/signin?return=${encodeURIComponent(to)}&for=${wish}.${id}`, { "set-cookie": `${WISH}=${wish}.${id}.${encodeURIComponent(haveHandheld(String(f.get("handheld") || "")) || "")}; Path=/board; Max-Age=${KEEP}; HttpOnly; Secure; SameSite=Lax` });
}
export const keptWish = req => wishOf(cookies(req)[WISH]);
// The kept press, when this address names it
export const namesWish = (req, url) => { const w = keptWish(req); return w && url.searchParams.get("for") === `${w.kind}.${w.id}` ? w : null; };
export const dropWish = `${WISH}=; Path=/board; Max-Age=0; HttpOnly; Secure; SameSite=Lax`;
export const wishOf = value => { const m = String(value || "").match(/^(vote|follow)\.(\d{1,9})(?:\.(.*))?$/); return m && { kind: m[1], id: Number(m[2]), handheld: m[3] || "" }; };
export async function giveWish(req, env, p) {
  const w = keptWish(req), r = w && !p.blocked ? await requestById(env.DB, w.id, p.id) : null, u = new URL(req.url);
  const out = r && canSee(r, p) ? done(u.pathname + u.search, w.kind === "follow" ? (await follow(env.DB, w.id, p.id).run(), "followed") : await addVote(env.DB, w.id, p.id, haveHandheld(w.handheld)) ? (r.kind === "bug" ? "same" : "voted") : closedWord(r)) : redirect(u.pathname + u.search);
  out.headers.append("set-cookie", dropWish);
  return out;
}
// A handheld that a person can have: one of the list
export const haveHandheld = h => (h !== "Every handheld" && handhelds().includes(h) ? h : null);
// The line for a vote that an item no longer takes, from a page that was open
const closedWord = r => (r.status === "released" ? "vote-out" : "vote-closed");

const back = id => "/board/signin?return=" + encodeURIComponent(`/board/${id}`);

export async function toggleVote(req, env, id) {
  const p = await currentPerson(req, env);
  const f = await req.formData().catch(() => new FormData());
  if (!p) return signFirst(id, f, "vote");
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  const to = f.get("return") === "board" ? "/board" : `/board/${id}`, bug = r.kind === "bug", hh = haveHandheld(String(f.get("handheld") || ""));
  // Pressed again: the vote is taken back while the item takes votes. After that it stays
  if (r.voted && f.get("same") !== "1" && !hh) {
    const gone = await env.DB.prepare(`DELETE FROM votes WHERE request_id = ? AND person_id = ? AND EXISTS (SELECT 1 FROM requests r WHERE r.id = request_id AND ${TAKES})`).bind(id, p.id).run();
    return gone.meta.changes ? done(to, "unvoted") : tooLate(req, r, to, "vote-stays");
  }
  return await addVote(env.DB, id, p.id, hh) ? done(to, bug ? "same" : "voted") : tooLate(req, r, to);
}
// A page from before this rule sends a vote in the background and does not read the
// answer. Its script sends the form again as a page when it hears 503, and the person reads the line there
const tooLate = (req, r, to, code = closedWord(r)) => (req.headers.get("sec-fetch-dest") === "empty" && req.headers.get("x-zb-async") !== "1" ? new Response(null, { status: 503 }) : done(to, code));

export async function toggleFollow(req, env, id) {
  const p = await currentPerson(req, env);
  const f = await req.formData().catch(() => new FormData());
  if (!p) return signFirst(id, f, "follow");
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  await (r.followed ? env.DB.prepare("DELETE FROM follows WHERE request_id = ? AND person_id = ?").bind(id, p.id) : follow(env.DB, id, p.id)).run();
  return done(f.get("return") === "board" ? "/board" : `/board/${id}`, r.followed ? "unfollowed" : "followed");
}

// A report that came by the Installer's link (src/pages/new.js): its form carries the link's keys
export const byInstaller = hhq => new URLSearchParams(String(hhq || "")).get("from") === "installer";

// A new request. Returns {id} or {error, status} or {similar}
export async function postRequest(env, p, f) {
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  const title = capital(cutTitle(f.get("title")));
  const body = String(f.get("body") || "").trim().slice(0, BODY_MAX);
  const ph = pickHandheld(f, kind);
  if (ph.error) return { error: ph.error, status: 400 };
  const hh = ph.hh;
  const board = pickBoard(f, hh);
  const vs = await versions(env);
  const ver = String(f.get("found_on") || "");
  if (kind === "bug" && !vs.includes(ver) && !TEST_VERSION.test(ver) && ver !== "I don't know") return { error: tr("Pick the version (MENU > System > About ZyperOS shows it; 1.1.2: MENU > About ZyperOS), or I don't know."), status: 400 };
  const found = kind === "bug" && (vs.includes(ver) || TEST_VERSION.test(ver)) ? ver : null;
  const restart = kind === "bug" ? cleanRestart(f.get("restart")) : null;
  const installed = kind === "bug" && INSTALLS.includes(String(f.get("installed"))) ? String(f.get("installed")) : null;
  // "Installer:" is how the Installer's titles start, and says nothing yet
  if (!title || /^installer:$/i.test(title)) return { error: tr("Give it a title: one line that says what it is."), status: 400 };
  if (p.blocked) return { error: tr("You cannot post here."), status: 403 };
  const n = await countSince(env.DB, "requests", p.id, now() - DAY);
  const lim = dayLimit(p);
  if (n >= lim) return { error: await dayFullWords(env.DB, p, lim), status: 429 };
  if (f.get("confirm") !== "new") {
    const sim = await (await import("./meaning.js")).findSimilar(env, title + " " + body, hh);
    if (sim.length) return { similar: sim, draft: { ...(f.get("told") ? { told: "1" } : {}), kind, title, body, handheld: String(f.get("handheld") || ""), handheld_other: String(f.get("handheld_other") || ""), board: board || "", found_on: kind === "bug" ? ver : "", installed: installed || "", restart: restart || "", t: TICKET.test(String(f.get("t") || "")) ? String(f.get("t")) : "", app: /^[a-z][a-z0-9-]{2,31}$/.test(String(f.get("app") || "")) ? String(f.get("app")) : "", ...(byInstaller(f.get("hhq")) ? { hhq: "from=installer" } : {}) } };
  }
  const id = await createRequest(env.DB, { kind, title, body, handheld: hh, board, found_on: found, installed, restart, person_id: p.id, status: firstStatus(p) });
  if (f.get("told")) await tellLink(env, id);
  // The logs the handheld sent, when the report came from its code
  if (kind === "bug" && f.get("t")) await claimTicket(env, String(f.get("t")), id, p, byInstaller(f.get("hhq")));
  await addVote(env.DB, id, p.id);
  await addEvent(env.DB, id, en("Posted by {name}", { name: p.name }), p.id);
  // Its meaning, for the next person's "Is it one of these?"
  await (await import("./meaning.js")).indexRequest(env, id);
  return { id };
}

// At Ready to test: "Works for me" counts once a person; "Still broken" comes
// from the reporter, people who voted or follow, maintainers, and anyone whose votes count.
export async function works(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!r || !["ready", "released"].includes(r.status)) return redirect(`/board/${id}`);
  // Who tried it hears its next steps too
  await env.DB.batch([env.DB.prepare("INSERT OR IGNORE INTO works (request_id, person_id) VALUES (?, ?)").bind(id, p.id), follow(env.DB, id, p.id)]);
  // Testing a fix before its release, by someone who cares about it: the
  // release confirms it (src/bones.js onShipped)
  if (r.status === "ready" && (r.person_id === p.id || r.voted || r.followed)) await award(env, p.id, "verify", `req:${id}`, 5, { held: true });
  return done(`/board/${id}`, "works");
}

export async function broken(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!r || !["ready", "released"].includes(r.status)) return redirect(`/board/${id}`);
  // It sends the item back to work, so from an account whose votes do not count yet (src/trust.js) it takes a follow first.
  // Anyone else who tried it may say so at once, and hears what comes of it. The bones are for people who cared before, as at Works for me
  const cared = r.person_id === p.id || r.voted || r.followed;
  if (!(cared || p.roles.has("maint") || (p.seasoned_at !== null && p.seasoned_at <= now())) || p.blocked) {
    return page({ title: tr("Still broken"), status: 403, body: html`<h1>${tr("Only people who follow it can say that")}</h1><p class="sub">${tr("Follow it first, then try the test build.")}</p><p><a href="${`/board/${id}`}">${tr("Back")}</a></p>` });
  }
  if (r.status === "ready" && !unlimited(p) && await over(env.DB, `broken:${p.id}`, BROKEN_DAY, DAY))
    return page({ title: tr("Not now"), status: 429, body: html`<h1>${tr("Not now")}</h1><p class="sub">${tr("You can say Still broken {n} times a day. Try again {when}, or write a comment on the item.", { n: BROKEN_DAY, when: waitWords(DAY - now() % DAY) })}</p><p><a href="${`/board/${id}`}">${tr("Back")}</a></p>` });
  if (!cared) await follow(env.DB, id, p.id).run();
  if (r.status === "ready") {
    if (cared || p.roles.has("maint")) await award(env, p.id, "verify", `req:${id}`, 5, { held: true, ctx });
    await env.DB.prepare("DELETE FROM works WHERE request_id = ? AND person_id = ?").bind(id, p.id).run();
    // The fix that was tried no longer finishes it: a new Fixes PR has to, or a maintainer who looked gives these back (giveBack in src/maint.js)
    await env.DB.prepare("UPDATE prs SET rel = 'part', sent_back = ? WHERE request_id = ? AND rel = 'fixes'").bind(now(), id).run();
    await setStatus(env.DB, id, "progress", en("Still broken on {v} ({name})", { v: r.ready_in, name: p.name }), {}, p.id);
    await notify(env, ctx, id, en("Still broken on {v}, says {name}.", { v: r.ready_in, name: p.name }), { to: "claimers", actor: p.id });
    return done(`/board/${id}`, "broken");
  }
  // One follow-up per person per request, inside the daily limit
  const before = await env.DB.prepare("SELECT id FROM requests WHERE person_id = ? AND body LIKE ?").bind(p.id, `It came back after #${id} was released%`).first();
  if (before) return redirect(`/board/${before.id}`);
  const lim = dayLimit(p);
  if (await countSince(env.DB, "requests", p.id, now() - DAY) >= lim) return page({ title: tr("Not now"), status: 429, body: html`<h1>${tr("Not now")}</h1><p class="sub">${await dayFullWords(env.DB, p, lim)}</p>` });
  const nid = await createRequest(env.DB, { kind: "bug", title: cutTitle(`Still broken in ${r.released_in}: ${r.title}`), body: `It came back after #${id} was released in ${r.released_in}.`,
    handheld: r.handheld, found_on: r.released_in, person_id: p.id, status: firstStatus(p) });
  await addVote(env.DB, nid, p.id);
  await addEvent(env.DB, nid, en("Posted by {name}, after #{id}", { name: p.name, id }), p.id);
  await addEvent(env.DB, id, en("Still broken in {v}: #{id}", { v: r.released_in, id: nid }));
  return done(`/board/${nid}`, "sent");
}

export async function readyBlock(env, r, p) {
  if (r.status !== "ready" && r.status !== "released") return "";
  const n = (await env.DB.prepare("SELECT COUNT(*) AS n FROM works WHERE request_id = ?").bind(r.id).first()).n;
  const said = p && await env.DB.prepare("SELECT 1 FROM works WHERE request_id = ? AND person_id = ?").bind(r.id, p.id).first();
  const people = tr("{n} people say it works", { n });
  if (r.status === "released") return n ? html`<p class="small">${people}.</p>` : "";
  const tag = "v" + r.ready_in;
  return html`<section class="readybox" id="test">${zyper("hop", "small")}<h2>${tr("Ready to test in {v}", { v: html`<span class="nb">${r.ready_in}</span>` })}</h2>
<p>${tr("Install the test build, try it, then tell us.")}${n ? html` ${people}.` : ""}</p>
<div class="btns"><a class="btn dl" href="${"https://github.com/tarikbc/ZyperOS/releases/tag/" + tag}">${tr("Get {v}", { v: r.ready_in })}</a>
${said ? html`<span class="said">${tr("You said it works")}</span>` : html`<form method="post" action="${`/board/${r.id}/works`}"><button class="btn">${tr("Works for me")}</button></form>`}
<form method="post" action="${`/board/${r.id}/broken`}"><button class="btn">${tr("Still broken")}</button></form></div></section>`;
}
// A bug's page: who has it too, and on what. It stays while somebody works on the
// bug, as the same trouble on another handheld is a fact for the repair
export async function sameBlock(env, r, p) {
  if (!canSame(r)) return "";
  const own = p && r.person_id === p.id, mine = p && r.voted && !own ? await env.DB.prepare("SELECT handheld FROM votes WHERE request_id = ? AND person_id = ?").bind(r.id, p.id).first() : null;
  // The others' handhelds are kept on the item (migration 0055)
  const on = [...new Set([r.handheld, ...String(r.same_on || "").split(",")])].filter(h => haveHandheld(h) && h !== "Another handheld");
  const yes = own || (mine && mine.handheld);
  return html`<section class="samebox" id="same"><h2>${yes ? tr("You have this too") : tr("Do you have this too?")}</h2>
<p>${r.votes ? tr("{n} people reported it", { n: r.votes }) : ""}${r.votes && on.length ? " · " : ""}${on.map(hhName).join(", ")}</p>
${own ? "" : html`<form method="post" action="${`/board/${r.id}/vote`}"><label><span class="sr">${tr("Your handheld")}</span><select name="handheld" required><option value="">${tr("Your handheld")}</option>${handhelds().filter(h => h !== "Every handheld").map(h => html`<option value="${h}"${mine && h === mine.handheld ? " selected" : ""}>${hhName(h)}</option>`)}</select></label><button class="btn pri" type="submit">${mine && mine.handheld ? tr("Change it") : tr("Same here")}</button></form>`}</section>`;
}
