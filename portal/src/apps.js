// Apps: the Board's side of the app store (docs/apps.md, "The catalog").
//
// The catalog is a repository of its own, where each pull request sends one
// app. Every decision about an app is made and kept here, and the catalog
// follows: the Board sets the required status board/decision on a pull
// request's last commit, and writes the stop and left lines. All of it is
// off until the setting APPS is "on" (README.md): no route answers, the
// timer does nothing, no page shows an app.
//
// An app's life, as its record's state:
//   review     its pull request is open; the checks, then ZyperBot
//   waiting    no flags, in the same queue for an owner decision
//   flagged    one row in the maintainers' queue, with the reasons
//   approved   the status is green and the Board merged it: the catalog
//              builds it again and signs
//   published  in the store
//   stopped    a line in stops.txt; left: a line in left.txt
//   refused, withdrawn   never in the store: told no, or taken back
//
// The checks, the Board's own reasons and ZyperBot's review inform the
// decision. Every new app and every update needs the owner's approval.
//
// Nothing here trusts a pull request's own text, and nothing is a yes by
// default. Which files it changes (one apps/<id>/app.txt and nothing else,
// or the Board decides nothing), its last commit and who sent it are asked
// of GitHub. Its checks count only as the commit status `checks`, green,
// set by main's own workflow: never a check run, which a pull request can
// bring a job for. The report is read only from the run that status points
// to, and must name the commit of the source the entry names. A yes is one
// commit's: before the status goes green all of it is asked again.
import { context } from "./ctx.js";
import { cookies, sameOrigin } from "./http.js";
import { sha256 } from "./auth/session.js";
import { now, addEvent, createRequest, setStatus as setItemStatus } from "./db.js";
import { en, tk } from "./i18n.js";
import { notify } from "./notify.js";
import { addVote, cutTitle } from "./requests.js";
import * as catalog from "./apps-github.js";
import { CatalogError, repoOf } from "./apps-github.js";

export const appsOn = env => !!env && env.APPS === "on";
// A GitHub login can change hands. A role can belong to several people.
// Use the account number verified by OAuth, never a name or a form field.
export function appOwner(env, person) {
  const owner = env.APPS_OWNER_GITHUB_ID;
  return catalog.publishOn(env) && typeof owner === "string" && /^[1-9]\d{0,19}$/.test(owner)
    && person?.github_id === owner && !person.blocked && person.roles?.has("maint") === true;
}

// currentPerson also accepts delegated calls. Approval accepts only the
// Board's own form submitted through the original signed-in page request.
export function ownerPost(env, req, person, item) {
  const c = context();
  return appOwner(env, person) && c.person === person && !c.actAs && !c.via && !!req && c.req === req
    && req.method === "POST" && sameOrigin(req, env) && new URL(req.url).pathname === `/board/${item}/app/approve`
    && req.headers.get("Sec-Fetch-Mode") === "navigate" && req.headers.get("Sec-Fetch-User") === "?1"
    && !!cookies(req).zb_s;
}
export const APP_ID = /^[a-z][a-z0-9-]{2,31}$/;
const HEX = /^([0-9a-f]{40}|[0-9a-f]{64})$/;
const BUILD_MAX = 999999999;
// The catalog's STOP_CHARS (tools/lib/catalog.py), which is the list's
export const STOP_CHARS = 120;

// ZyperBot's reasons: the whole list it may answer with
export const REASONS = {
  internet_first: tk("It asks for the internet for the first time"),
  card: tk("It asks for the whole card"),
  new_permission: tk("It asks for more than the version in the store"),
  process_start: tk("It starts another program"),
  license: tk("Its license is not one ZyperBot knows"),
  lint_note: tk("The lint left a note"),
  pictures: tk("Its pictures do not match what it says it is"),
  source_moved: tk("Its source moved"),
  maker_stopped: tk("An app of its maker was stopped before"),
};
// The Board's own, which ZyperBot cannot give
export const BOARD_REASONS = {
  not_sure: tk("ZyperBot is not sure"),
  returning_id: tk("The store had an app with this id before"),
  other_author: tk("Someone other than its maker sent it"),
  report_unreadable: tk("The report of its checks could not be trusted"),
  reported: tk("Someone reported it"),
  held: tk("A maintainer held it"),
  publish_failed: tk("The catalog did not publish it"),
  checks_changed: tk("Its checks or its pull request changed after the review"),
  refused_before: tk("A maintainer refused a version of it before"),
  merge_failed: tk("GitHub did not merge its pull request"),
  not_owner: tk("Its sender is not the owner of its source"),
  same_commit: tk("Another pull request ends at the same commit"),
};
export const reasonWords = k => REASONS[k] || BOARD_REASONS[k] || k;
// Always a maintainer's, whatever ZyperBot answers
export const ALWAYS = ["internet_first", "card", "process_start"];

export const STATES = { review: tk("In review"), waiting: tk("Waiting"), flagged: tk("Flagged"), approved: tk("Approved"), published: tk("In the store"),
  stopped: tk("Stopped"), left: tk("Left the store"), refused: tk("Refused"), withdrawn: tk("Taken back") };

// ---- text from outside, held to its form ------------------------------------

// No control character, none that turns the text around (the catalog's text_ok)
const BAD = /[\u0000-\u001f\u007f-\u009f\ufeff\u2028\u2029\u202a-\u202e\u2066-\u2069]/;
const text = (v, max, empty = false) => typeof v === "string" && v.length <= max && !BAD.test(v) && (empty || v.length > 0) ? v : null;
const whole = (v, max) => Number.isInteger(v) && v >= 1 && v <= max;
const clip = (s, max = 200) => String(s ?? "").replace(/\s+/g, " ").trim().slice(0, max);
const list = s => String(s || "").split(",").filter(Boolean);

export function sameSource(a, b) {
  const norm = u => { const m = String(u || "").trim().match(/^https:\/\/([^/]+)\/?(.*)$/); return m ? m[1].toLowerCase() + "/" + m[2].replace(/\/+$/, "").replace(/\.git$/, "") : String(u); };
  return norm(a) === norm(b);
}
// A source as a link: an https address of a host and a path, nothing else
export const sourceLink = s => /^https:\/\/[a-z0-9]([a-z0-9.-]*[a-z0-9])?\/[\w.~/-]+$/i.test(String(s || "")) && !String(s).includes("..") ? String(s) : null;
// The page of a source's changes between two commits, on the hosts that have one
const COMPARE = { "github.com": "/compare/", "codeberg.org": "/compare/", "gitlab.com": "/-/compare/" };
export function compareLink(source, from, to) {
  const m = sourceLink(source) && String(source).match(/^https:\/\/([^/]+)\/(.+?)(?:\.git)?\/?$/);
  const host = m && m[1].toLowerCase();
  if (!m || !COMPARE[host] || !HEX.test(from || "") || !HEX.test(to || "") || from === to) return null;
  return `https://${host}/${m[2]}${COMPARE[host]}${from}...${to}`;
}

// An entry (apps/<id>/app.txt): its keys' values, or null for anything
// outside its grammar
const ENTRY_KEYS = ["id", "source", "tag", "commit", "subdir", "tested", "board", "allow"];
export function entryOf(raw) {
  const e = { allow: [] }, lines = String(raw).split("\n");
  if (lines.pop() !== "" || !lines.length || lines.length > 32) return null;
  for (const line of lines) {
    const i = line.indexOf(" ");
    const k = i > 0 ? line.slice(0, i) : "", v = i > 0 ? line.slice(i).trim() : "";
    if (!ENTRY_KEYS.includes(k) || !v || BAD.test(v) || v.length > 1023) return null;
    if (k === "allow") { e.allow.push(v); continue; }
    if (k in e) return null;
    e[k] = v;
  }
  return APP_ID.test(e.id || "") && e.source && e.tag && HEX.test(e.commit || "") ? e : null;
}

// The report the catalog's checks write for the Board (its tools/report:
// report.json), held to that grammar. { report } with only what the Board
// keeps, or { error } with why it is not one. `passed` is worked out here
// from the checks, and a report that says otherwise is refused: a report is
// never trusted on its own word.
const ASKS = ["rumble", "lights", "internet", "card"], CHECKS = ["entry", "build", "lint", "start", "pictures"], RESULTS = ["passed", "failed", "skipped", "missing"];
// The catalog's own words (its tools/report). `card` is on every version that asks for the whole card;
// what the Board does with one it works out from `asks` itself, never from a flag
const FLAGS = ["new-app", "first-internet", "new-permission", "process-start", "returning-id", "start-skipped", "built-for-trying", "card"];
export function readReport(raw, id) {
  const no = error => ({ error });
  let r;
  try { r = JSON.parse(raw); } catch { return no("It is not JSON."); }
  if (!r || typeof r !== "object" || Array.isArray(r) || r.report !== 1) return no("It is not a report of the format the Board reads.");
  if (r.id !== id) return no("It is the report of another app.");
  const out = { id };
  for (const [k, max] of [["name", 64], ["by", 64], ["what", 64], ["line", 160], ["version", 40], ["runtime", 40], ["license", 80]])
    if ((out[k] = text(r[k], max)) === null) return no(`Its ${k} is not plain text.`);
  if (!["games", "apps", "tools"].includes(r.kind)) return no("Its kind is none the store has.");
  out.kind = r.kind;
  if (!whole(r.build, BUILD_MAX) || !whole(r.api, 999)) return no("Its build or its API level is no number.");
  out.build = r.build; out.api = r.api;
  const s = r.source;
  if (!s || typeof s !== "object" || !sourceLink(s.repository) || s.repository.length > 200 || text(s.tag, 200) === null || !HEX.test(s.commit || "") || text(s.subdir, 200) === null) return no("Its source is not an address, a tag and a commit.");
  out.source = { repository: s.repository, tag: s.tag, commit: s.commit, subdir: s.subdir };
  const p = r.published;
  if (p !== null && !(p && typeof p === "object" && whole(p.build, BUILD_MAX) && text(p.version, 40) !== null && (p.commit === null || HEX.test(p.commit || "")))) return no("Its published version is not a build, a version and a commit.");
  out.published = p ? { build: p.build, version: p.version, commit: p.commit } : null;
  const k = r.pack;
  if (!k || typeof k !== "object" || !whole(k.size, BUILD_MAX) || !Number.isInteger(k.on_card) || k.on_card < 0 || !/^[0-9a-f]{64}$/.test(k.sha256 || "") || k.twice !== "same" || text(k.image, 300) === null) return no("Its pack is not one built twice to the same bytes.");
  out.pack = { size: k.size, on_card: k.on_card, sha256: k.sha256, image: k.image };
  if (!Array.isArray(r.asks) || r.asks.length > ASKS.length) return no("What it asks for is not a list.");
  out.asks = [];
  for (const a of r.asks) {
    if (!a || !ASKS.includes(a.what) || out.asks.some(x => x.what === a.what) || text(a.reason, 120, true) === null || typeof a.new !== "boolean") return no("It asks for something the store does not have.");
    out.asks.push({ what: a.what, reason: a.reason, new: a.new });
  }
  const f = r.folder;
  if (f !== null && !(f && typeof f === "object" && text(f.name, 64) !== null && typeof f.new === "boolean")) return no("Its card folder is not a name.");
  out.folder = f ? { name: f.name, new: f.new } : null;
  if (r.memory !== null && !whole(r.memory, 4096)) return no("Its memory line is no number.");
  out.memory = r.memory;
  if (!Array.isArray(r.tested) || r.tested.length > 16 || !r.tested.every(w => typeof w === "string" && /^[a-z0-9-]{1,32}$/.test(w))) return no("The handhelds it was tested on are not ids.");
  out.tested = r.tested;
  const c = r.checks;
  if (!c || typeof c !== "object" || Object.keys(c).sort().join() !== [...CHECKS].sort().join() || !CHECKS.every(x => RESULTS.includes(c[x]))) return no("Its checks are not the five the catalog runs.");
  out.checks = Object.fromEntries(CHECKS.map(x => [x, c[x]]));
  if (!Array.isArray(r.lint) || r.lint.length > 2000) return no("Its lint is not a list.");
  for (const l of r.lint) if (!l || !["refused", "note"].includes(l.level) || text(l.rule, 80) === null || text(l.where, 400, true) === null || text(l.what, 600, true) === null) return no("A finding of its lint is not plain text.");
  out.notes = r.lint.filter(l => l.level === "note").length;
  out.lint = r.lint.slice(0, 20).map(l => ({ level: l.level, rule: l.rule, where: l.where.slice(0, 120), what: l.what.slice(0, 200) }));
  if (!Array.isArray(r.pictures) || r.pictures.length > 12) return no("Its pictures are not a list.");
  out.pictures = [];
  for (const x of r.pictures) {
    if (!x || text(x.shape, 8) === null || text(x.handheld, 32) === null) return no("A picture of it has no shape.");
    const there = typeof x.file === "string" && x.file !== "";
    if (there && !(whole(x.width, 16384) && whole(x.height, 16384) && typeof x.flat === "boolean")) return no("A picture of it has no size.");
    out.pictures.push({ shape: x.shape, handheld: x.handheld, there, ...(there ? { width: x.width, height: x.height, flat: x.flat } : {}) });
  }
  if (!Array.isArray(r.flags) || !r.flags.every(x => FLAGS.includes(x))) return no("It carries a flag the catalog does not have.");
  out.flags = [...new Set(r.flags)];
  if (typeof r.passed !== "boolean") return no("It does not say whether the checks passed.");
  // A skipped start is the one check that may not have run
  const passed = ["entry", "build", "lint", "pictures"].every(x => c[x] === "passed") && ["passed", "skipped"].includes(c.start);
  if (r.passed !== passed) return no("It says passed, and its own checks say otherwise.");
  out.passed = passed;
  return { report: out };
}

// The reasons the Board finds by itself, in the report's facts and in what
// it knows of the app and its maker: each makes it a maintainer's
export async function boardReasons(env, app, report, pull) {
  const out = [];
  // New by the report, or by the Board's own record: an app the store never had asks for everything for the first time
  const never = !app.published_build;
  if (report.asks.some(a => a.what === "internet" && (a.new || never))) out.push("internet_first");
  // The whole card (asks card) is the most an app can ask for: every version that asks for it, new or not
  if (report.asks.some(a => a.what === "card")) out.push("card");
  if (report.published && (report.asks.some(a => !["internet", "card"].includes(a.what) && a.new) || (report.folder && report.folder.new))) out.push("new_permission");
  // allow: the entry's own lines at that commit, kept beside the report (takeReport)
  if (report.flags.includes("process-start") || ((report.allow || []).includes("process-start") && !app.published_build)) out.push("process_start");
  if (report.notes > 0) out.push("lint_note");
  // An app in the store has a source and a maker of its own (publishEnded); one that never was has neither yet
  if (!never && app.source && !sameSource(app.source, report.source.repository)) out.push("source_moved");
  const sender = pull ? pull.author_github : app.maker_github;
  if (sender && await env.DB.prepare("SELECT 1 FROM app_decisions d JOIN apps a ON a.id = d.app_id WHERE d.what = 'stop' AND d.undone_at IS NULL AND a.maker_github = ?").bind(sender).first()) out.push("maker_stopped");
  if (report.flags.includes("returning-id")) out.push("returning_id");
  if (!never && app.maker_github && pull && pull.author_github !== app.maker_github) out.push("other_author");
  // Whoever's pull request is published becomes an app's maker, so the
  // sender has to be the account the source's address names as its owner on
  // GitHub (any case, as GitHub reads a login). Any other sender (a member
  // of the organization that owns it, a source kept on another host,
  // someone else's repository) is a maintainer's, in every version, until a
  // maintainer approved a version of this app from this account and from
  // this source, and that version was merged: the approval is for the pair
  // and for the repository that went out with it, never for another one the
  // same account sends later
  if (pull && !ownsSource(report.source.repository, pull.author_login)) {
    const looked = (await env.DB.prepare(`SELECT p.merged_source FROM app_decisions d JOIN app_pulls p ON p.number = d.pr
      WHERE d.app_id = ? AND d.by = 'maintainer' AND d.what = 'approve' AND d.undone_at IS NULL AND d.closed_at IS NULL AND d.sha = p.head_sha AND d.sender = ? AND p.app_id = d.app_id AND p.state = 'merged' AND p.merged_source IS NOT NULL`).bind(app.id, pull.author_github).all()).results;
    if (!looked.some(x => sameSource(x.merged_source, report.source.repository))) out.push("not_owner");
  }
  return out;
}

export function ownsSource(source, login) {
  const m = String(source || "").match(/^https:\/\/github\.com\/([^/]+)\/[^/]/i);
  return !!m && !!login && m[1].toLowerCase() === String(login).toLowerCase();
}

// Keep a clear separate from a flag. Both wait for the owner in the same queue.
export function decide(board, verdict) {
  const reasons = [...new Set([...board, ...(verdict ? (verdict.verdict === "clear" ? [] : verdict.reasons.length ? verdict.reasons : ["not_sure"]) : ["not_sure"])])];
  return reasons.length ? { state: "flagged", reasons } : { state: "waiting", reasons: [] };
}

// ---- the record ---------------------------------------------------------------

export const appById = (db, id) => db.prepare("SELECT * FROM apps WHERE id = ?").bind(id).first();
export const appOfItem = (db, requestId) => db.prepare("SELECT * FROM apps WHERE request_id = ?").bind(requestId).first();
export const pullOf = (db, n) => n ? db.prepare("SELECT * FROM app_pulls WHERE number = ?").bind(n).first() : null;
export const reportOf = app => { try { return app && app.report ? JSON.parse(app.report) : null; } catch { return null; } };
// The version being decided has a report that passed, for its last commit
export const decidable = (app, pull) => !!(app && pull && pull.state === "open" && pull.kind === "app" && app.pr === pull.number && app.head_sha === pull.head_sha && app.report_sha === app.head_sha);

// The review on the page is one version of one pull request. Include the
// report itself: another run attempt can keep the same run number and head.
export function approvalReady(app, pull) {
  const r = reportOf(app);
  return decidable(app, pull) && ["flagged", "waiting", "stopped"].includes(app.state)
    && !list(app.flags).includes("report_unreadable") && app.reviewed_sha === app.head_sha
    && SHA40.test(app.head_sha) && pull.app_id === app.id && pull.run_sha === app.head_sha
    && pull.run_ok === 1 && pull.run_taken === 1 && pull.run_id === app.report_run && whole(app.report_run, Number.MAX_SAFE_INTEGER)
    && r?.passed === true && r.id === app.id && HEX.test(r.source?.commit || "");
}
export const approvalRevision = (app, pull, upto) => sha256(JSON.stringify([
  app.id, app.request_id, app.pr, pull.author_github, app.head_sha, app.reviewed_sha, app.report_sha,
  app.report_run, app.report_at, app.report, app.state, app.flags, app.published_build, app.stop_build, String(upto),
]));

const COLS = ["state", "back_state", "request_id", "maker_github", "maker_login", "maker_id", "name", "source", "pr", "head_sha", "report", "report_sha", "report_run", "report_at", "reviewed_sha", "bot_tries",
  "flags", "clock_until", "clock_sha", "status", "status_sha", "published_build", "published_version", "published_commit", "published_at", "stop_build", "stop_reason"];
// where: one more condition, so a step taken twice at once runs once, and a
// write that follows a question to GitHub lands only on the record it began from
export async function setApp(db, id, fields, where = "", binds = []) {
  const keys = Object.keys(fields);
  for (const k of keys) if (!COLS.includes(k)) throw new Error("not an app's field: " + k);
  const r = await db.prepare(`UPDATE apps SET ${keys.map(k => `${k} = ?`).join(", ")}, updated_at = ? WHERE id = ?${where ? ` AND ${where}` : ""} RETURNING id`)
    .bind(...keys.map(k => fields[k]), now(), id, ...binds).first();
  return !!r;
}
// One step at a time takes an app to the catalog: the merge of what was
// approved, a stop, a leave, an Undo. Each takes the record first, in one
// statement (with its own conditions for the merge), and gives it back on
// every way out; while one holds it another answers "try again" and writes
// nothing. A step that never came back (the Worker ended under it) holds it
// for LEASE at most, so a stop is never locked out for good
const LEASE = 60000;
async function claim(db, id, where = "", binds = []) {
  const t = now(), until = t + LEASE;
  return (await db.prepare(`UPDATE apps SET busy_until = ? WHERE id = ? AND (busy_until IS NULL OR busy_until < ?)${where ? ` AND ${where}` : ""} RETURNING id`).bind(until, id, t, ...binds).first()) ? until : 0;
}
const release = (db, id, until) => db.prepare("UPDATE apps SET busy_until = NULL WHERE id = ? AND busy_until = ?").bind(id, until).run();

// The record as it was when a step began: its state and its commit (NULL for none)
const AS_WAS = "state = ? AND COALESCE(head_sha, '') = ?";
const asWas = app => [app.state, app.head_sha || ""];
// One row a decision. by: robot, zyperbot, maintainer, maker, reporter
export async function decided(db, app, by, what, { person = null, why = null, reasons = null, was = null, detail = null, model = null, cost = null } = {}) {
  return (await db.prepare(`INSERT INTO app_decisions (app_id, pr, sha, sender, by, person_id, what, why, reasons, was, detail, model, cost_micro, created_at)
    VALUES (?, ?, ?, (SELECT author_github FROM app_pulls WHERE number = ?), ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id`)
    .bind(app.id, app.pr ?? null, app.head_sha ?? null, app.pr ?? null, by, person, what, why ? clip(why) : null, reasons && reasons.length ? reasons.join(",") : null, was ?? app.state, detail ? JSON.stringify(detail) : null, model, cost, now()).first()).id;
}
export const decisionsOf = async (db, id, limit = 40) => (await db.prepare(`SELECT d.*, pe.name AS person, u.name AS undoer FROM app_decisions d LEFT JOIN people pe ON pe.id = d.person_id LEFT JOIN people u ON u.id = d.undone_by
  WHERE d.app_id = ? ORDER BY d.id DESC LIMIT ?`).bind(id, limit).all()).results;

// What a person left on an app that no maintainer has answered yet: a
// report, a maintainer's hold (an Undo), a refusal. They are the app's, kept
// as rows (never as a word in a field that a later step could write over),
// so no commit, close or new pull request sheds them: while one is open,
// every version of the app is a maintainer's and none reaches the clock. A
// maintainer answers them by approving a version or setting them aside
// One more is the Board's own: two pull requests that end at the same
// commit (twinsSeen), which nothing but a maintainer tells apart
const OPEN_MARK = "d.closed_at IS NULL AND d.undone_at IS NULL AND ((d.by = 'reporter' AND d.what = 'report') OR (d.by = 'maintainer' AND d.what IN ('hold', 'refuse')) OR (d.by = 'robot' AND d.what = 'hold' AND d.reasons = 'same_commit'))";
const MARK = { report: "reported", hold: "held", refuse: "refused_before" };
const markOf = m => m.by === "robot" ? "same_commit" : MARK[m.what];
export const OWNED = [...Object.values(MARK), "same_commit"];
const openMarks = async (db, id) => (await db.prepare(`SELECT d.id, d.what, d.by FROM app_decisions d WHERE d.app_id = ? AND ${OPEN_MARK} ORDER BY d.id`).bind(id).all()).results;
export async function marksOf(db, id) {
  const had = (await openMarks(db, id)).map(markOf);
  return OWNED.filter(k => had.includes(k));
}
// The open ones a maintainer saw: those up to the newest decision their
// page (or their assistant's list) showed. later: one came since, which
// they did not see, so their answer is not for it
async function marksSeen(db, id, upto) {
  const open = await openMarks(db, id), last = Number(upto) || 0;
  return { seen: open.filter(m => m.id <= last), later: open.some(m => m.id > last) };
}
// Closed by their rows' ids, never by kind: only what was seen is answered
const closeMarks = (db, marks, person) => marks.length ? db.prepare(`UPDATE app_decisions SET closed_at = ?, closed_by = ? WHERE id IN (${marks.map(() => "?").join(",")}) AND closed_at IS NULL`).bind(now(), person, ...marks.map(m => m.id)).run() : null;
// The reasons as the record's field keeps them: a set, merged, never replaced
const flagsOf = (...sets) => [...new Set(sets.flat().filter(Boolean))].join(",") || null;
// The last word after a step that wrote the record from marks it read a
// moment before: the marks are read again, and one that came in between
// (its own step may have lost the write to this one) still makes the app a
// maintainer's row
async function showMarks(db, id) {
  const marks = await marksOf(db, id);
  if (marks.length) await onRecord(db, id, cur => ["stopped", "left"].includes(cur.state) || (cur.state === "flagged" && marks.every(k => list(cur.flags).includes(k))) ? null
    : { state: "flagged", flags: flagsOf(list(cur.flags), marks), clock_until: null, clock_sha: null, ...(cur.state === "flagged" ? {} : { back_state: ["published", "withdrawn", "refused", "approved"].includes(cur.state) ? cur.state : null }) });
}

const itemLink = (env, app) => app.request_id ? `${env.ORIGIN}/board/${app.request_id}` : `${env.ORIGIN}/board/apps`;
// board/decision on the version's last commit, and what the Board set last
async function status(env, app, state, words, guard) {
  await catalog.setStatus(env, app.head_sha, state, words, itemLink(env, app), guard);
  await setApp(env.DB, app.id, { status: state, status_sha: app.head_sha }, "pr = ? AND head_sha = ? AND report_run IS ?", [app.pr, app.head_sha, app.report_run]);
}
const quiet = (app, p) => p.catch(e => console.error("apps: the status of", app.id, e && e.message));
// A line in the item's history, and its maker (and, when said, everyone who follows it) hears
async function tell(env, ctx, app, words, { by = null, all = false } = {}) {
  if (!app.request_id) return;
  await addEvent(env.DB, app.request_id, words, by);
  await notify(env, ctx, app.request_id, words, { to: all ? ["reporter", "followers"] : "reporter", actor: by || 0 });
}
const personOf = (db, githubId) => db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(String(githubId)).first();
const size = n => n >= 100000 ? `${(n / 1e6).toFixed(1)} MB` : `${(n / 1e3).toFixed(1)} KB`;

// Whose an id is. An id is its maker's from the day a version of it is
// PUBLISHED: the maker is the account whose pull request was merged and
// published, and stays. Until then it is only lent to whoever's pull
// request is being decided, and an app that was never in the store and is
// taken back or refused gives it up (noMaker), so opening a pull request
// holds no name.
async function lent(db, pull) {
  const who = await personOf(db, pull.author_github);
  return { maker_github: pull.author_github, maker_login: pull.author_login, maker_id: who ? who.person_id : null, source: null };
}
const noMaker = { maker_github: null, maker_login: null, maker_id: null, source: null };

// ---- in from the catalog --------------------------------------------------------

// A pull request opened, pushed to, or opened again: its row, and for one
// whose app is known, a new commit is decided again from the start
export async function pullSeen(env, ctx, { number, head, author }) {
  const db = env.DB, t = now();
  const had = await pullOf(db, number);
  await db.prepare(`INSERT INTO app_pulls (number, head_sha, author_github, author_login, state, created_at, updated_at) VALUES (?, ?, ?, ?, 'open', ?, ?)
    ON CONFLICT(number) DO UPDATE SET hold = CASE WHEN app_pulls.head_sha = excluded.head_sha THEN app_pulls.hold ELSE NULL END, head_sha = excluded.head_sha, state = 'open', updated_at = excluded.updated_at`).bind(number, head, author.id, author.login, t, t).run();
  // Opened again: what its checks said is read again on the timer's next pass
  if (had && had.state !== "open") await db.prepare("UPDATE app_pulls SET run_taken = 0 WHERE number = ?").bind(number).run();
  if (had && had.app_id && had.head_sha !== head) {
    const app = await appById(db, had.app_id);
    if (app && app.pr === number) await newCommit(env, app, await pullOf(db, number));
  }
  // Another open pull request that ends at this commit: both are a maintainer's (the timer's pass looks again when GitHub does not answer now)
  try { await twinsSeen(env, ctx, head); } catch (e) { console.error("apps: the twins of #" + number, e && e.message); }
}

// Two open pull requests that end at the same commit. The catalog sets no
// `checks` for such a commit, since nothing tells which pull request it is
// for, and the Board does not stay silent about it: each one's app gets one
// open mark (same_commit), so each is a maintainer's row that names the pull
// requests, and a clock that ran for the first one stops. A maintainer's Set
// aside (or yes, or no) answers it; it is made once for the same pull
// requests at that commit, so the next delivery does not bring it back
async function twinsSeen(env, ctx, head) {
  const db = env.DB;
  const rows = (await db.prepare("SELECT * FROM app_pulls WHERE head_sha = ? AND state = 'open' ORDER BY number").bind(head).all()).results;
  if (rows.length < 2) return;
  const numbers = rows.map(r => r.number), ids = new Set();
  for (const row of rows) {
    // Which app a commit is for: the record's own word for the version being
    // decided at that commit, and GitHub's for every other pull request. The
    // app a row was for at an earlier commit says nothing of this one
    const was = row.app_id ? await appById(db, row.app_id) : null;
    let id = was && was.pr === row.number && was.head_sha === head ? was.id : null;
    if (!id) {
      const facts = await asked(() => catalog.pullFacts(env, row.number));
      if (!facts || facts.open !== true || facts.head !== head || facts.base !== true || !["app", "leave"].includes(facts.kind)) continue;
      id = facts.id;
      if (facts.kind === "app") await db.prepare("INSERT OR IGNORE INTO apps (id, state, created_at, updated_at) VALUES (?, 'withdrawn', ?, ?)").bind(id, now(), now()).run();
      if (!(await appById(db, id))) continue;
      await db.prepare("UPDATE app_pulls SET app_id = ?, kind = ?, author_login = ? WHERE number = ? AND head_sha = ? AND app_id IS NULL").bind(id, facts.kind, facts.author.login, row.number, head).run();
    }
    // The hold is the pull request's own, whatever becomes of an app's record
    await db.prepare("UPDATE app_pulls SET hold = 'same_commit' WHERE number = ? AND head_sha = ? AND state = 'open'").bind(row.number, head).run();
    ids.add(id);
  }
  for (const id of ids) {
    const app = await appById(db, id), own = app.pr ? await pullOf(db, app.pr) : null;
    // An app is marked only when one of the twins is the version being
    // decided for it, or when it has no version being decided at all.
    // Twins that only copy a commit, beside a version of the app that is
    // another pull request at another commit, do not touch that app's
    // state, its clock or its marks: they wait on their own rows
    const version = !!app.pr && numbers.includes(app.pr) && app.head_sha === head;
    if (!version && own && own.state === "open") continue;
    const had = (await db.prepare("SELECT detail FROM app_decisions WHERE app_id = ? AND sha = ? AND by = 'robot' AND what = 'hold' AND reasons = 'same_commit'").bind(id, head).all()).results;
    if (had.some(r => { try { const seen = JSON.parse(r.detail).pulls; return numbers.every(n => seen.includes(n)); } catch { return false; } })) continue;
    await decided(db, { ...app, head_sha: head }, "robot", "hold", { why: `Pull requests ${numbers.map(n => `#${n}`).join(" and ")} end at the same commit.`, reasons: ["same_commit"], detail: { pulls: numbers } });
    await showMarks(db, id);
    const cur = await appById(db, id);
    if (cur.head_sha === head && cur.status && cur.status !== "failure") await quiet(cur, status(env, cur, "pending", "Another pull request ends at the same commit: a maintainer decides."));
  }
}
// The pull requests held as twins whose app carries no mark for them: a
// maintainer sees these too (src/pages/apps.js)
export const twinPulls = async db => (await db.prepare(`SELECT p.number, p.author_login, p.app_id, p.head_sha FROM app_pulls p WHERE p.state = 'open' AND p.hold = 'same_commit'
  AND NOT EXISTS (SELECT 1 FROM app_decisions d WHERE d.app_id = p.app_id AND d.sha = p.head_sha AND d.by = 'robot' AND d.what = 'hold' AND d.reasons = 'same_commit' AND d.closed_at IS NULL)
  ORDER BY p.number LIMIT 50`).all()).results;
// A version's record at a new commit, with nothing of the old one's: no
// clock, no review, no status. A stop or a leave is the app's and stays; so
// does everything a person left on the app that no maintainer answered
// (marksOf): with one open it is a maintainer's, not ZyperBot's
const fresh = (app, marks) => {
  const keep = ["stopped", "left"].includes(app.state);
  return { report_sha: null, report_run: null, report_at: null, reviewed_sha: null, clock_until: null, clock_sha: null, flags: flagsOf(marks), status: null, status_sha: null, bot_tries: 0, ...(keep ? {} : marks.length ? { state: "flagged", back_state: null } : { state: "review", back_state: null }) };
};
// The status is a commit's, so the new commit has none; the clock and the
// review go with the old one
async function newCommit(env, app, pull) {
  const db = env.DB;
  if (await setApp(db, app.id, { head_sha: pull.head_sha, ...fresh(app, await marksOf(db, app.id)), ...(app.published_build ? {} : await lent(db, pull)) }, "pr = ? AND COALESCE(head_sha, '') = ?", [pull.number, app.head_sha || ""]))
    await decided(db, { ...app, head_sha: pull.head_sha }, "robot", "version", { why: "A new commit: it is decided again from the start.", was: app.state });
  await showMarks(db, app.id);
}

// The catalog set the status `checks` on a commit (its tools/verdict, from
// main's own workflow, once the pull request's run ended). The event only
// says to look: it is kept first, so a look GitHub does not answer is taken
// again on the timer's next pass (readWaiting), and everything that counts
// is asked of GitHub
export async function checksSeen(env, ctx, { head }) {
  const db = env.DB;
  const open = (await db.prepare("SELECT * FROM app_pulls WHERE head_sha = ? AND state = 'open' ORDER BY number").bind(head).all()).results;
  // None: the commit is no open pull request's last now. Two or more: each is a maintainer's (twinsSeen), and each is looked at, the one opened first before the others
  if (open.length > 1) try { await twinsSeen(env, ctx, head); } catch (e) { console.error("apps: the twins at " + head, e && e.message); }
  for (const p of open) {
    await db.prepare("UPDATE app_pulls SET run_sha = ?, run_id = NULL, run_ok = NULL, run_at = ?, run_taken = 0, updated_at = ? WHERE number = ? AND head_sha = ?").bind(head, now(), now(), p.number, head).run();
    try { await takeRun(env, ctx, await pullOf(db, p.number)); } catch (e) { console.error("apps: the checks of #" + p.number, e && e.message); }
  }
}

// GitHub, asked: an answer that cannot be read is no answer, and nothing is
// decided on it. One GitHub did not give (again) is asked for later
async function asked(call) {
  try { return await call(); } catch (e) {
    if (e instanceof CatalogError && !e.again) return undefined;
    throw e;
  }
}

// Right before the Board says yes, GitHub is asked again, and the yes is
// for one commit: the pull request is open, on main, and its last commit is
// still the one that was reviewed; it still changes this one entry and
// nothing else; and that commit's `checks` is a commit status, green, set
// by main's own workflow, for the run whose report was read. Why not, or
// null. Anything GitHub's answer does not say is a no
async function notGreen(env, { number, head, id, kind, run = null, sender }) {
  const facts = await asked(() => catalog.pullFacts(env, number));
  if (!facts) return "GitHub's answer about the pull request could not be read.";
  if (facts.number !== number || facts.author.id !== sender) return "The pull request or its sender changed.";
  if (facts.open !== true || facts.head !== head || facts.base !== true) return "The pull request is closed, moved to another branch, or has a newer commit than the one reviewed.";
  if (facts.kind !== kind || facts.id !== id) return "The pull request no longer changes this one entry and nothing else.";
  const checks = await asked(() => catalog.checksStatus(env, head));
  if (!catalog.checksGreen(checks)) return "The commit's checks are not a green status set by main's own workflow.";
  if (run !== null && checks.run !== run) return "The commit's checks point to another run than the one whose report was read.";
  return null;
}

// What the status `checks` says of a pull request's last commit, once: what
// the pull request is, and the status itself, come from GitHub now; then
// the report is read from the run the status points to
async function takeRun(env, ctx, pull) {
  const db = env.DB, head = pull.head_sha;
  const taken = () => db.prepare("UPDATE app_pulls SET run_taken = 1 WHERE number = ? AND run_sha = ?").bind(pull.number, head).run();
  const facts = await asked(() => catalog.pullFacts(env, pull.number));
  // Closed or pushed to since (its own event, or the new commit's checks,
  // tells); or not one entry and nothing else, which the Board never decides
  if (!facts || facts.open !== true || facts.head !== head || facts.base !== true || facts.author.id !== pull.author_github || !["app", "leave"].includes(facts.kind)) return taken();
  const checks = await asked(() => catalog.checksStatus(env, head));
  // A pending status is not a result. Keep it in readWaiting's bounded
  // queue if the final delivery is lost. Move it behind the other runs
  // without reopening a result that arrived while GitHub was answering.
  if (checks?.mainOwn === true && checks.state === "pending") {
    await db.prepare(`UPDATE app_pulls SET run_at = ? WHERE number = ? AND state = 'open'
      AND head_sha = ? AND run_sha = head_sha AND run_at = ? AND run_taken = 0`)
      .bind(now(), pull.number, head, pull.run_at).run();
    return;
  }
  // Ignore a missing status, an unknown state or another account's status.
  if (!checks || checks.mainOwn !== true || !["success", "failure", "error"].includes(checks.state)) return taken();
  const ok = checks.state === "success";
  // The entry it changes is another app's now: the first one's version is gone
  if (pull.app_id && pull.app_id !== facts.id) { await pullClosed(env, ctx, { number: pull.number, merged: false, moved: true }); pull = { ...pull, app_id: null }; }
  let app = await appById(db, facts.id);
  if (facts.kind === "leave") { if (app) await leavePull(env, ctx, app, pull, ok); return taken(); }
  const t = now();
  if (!app) {
    await db.prepare("INSERT OR IGNORE INTO apps (id, state, created_at, updated_at) VALUES (?, 'withdrawn', ?, ?)").bind(facts.id, t, t).run();
    app = await appById(db, facts.id);
  }
  // GitHub was asked since the row was read: it is written, and the record taken, only if the pull request still ends at that commit here too
  if (!(await db.prepare("UPDATE app_pulls SET app_id = ?, kind = 'app', run_id = ?, run_ok = ?, author_login = ?, updated_at = ? WHERE number = ? AND head_sha = ? AND state = 'open' RETURNING number").bind(app.id, checks.run, ok ? 1 : 0, facts.author.login, t, pull.number, head).first())) return taken();
  // The sender's login as GitHub has it now (an account can be renamed): the owner of the source is told by it
  pull = { ...pull, author_login: facts.author.login };
  // One version of an app is decided at a time. Another pull request waits
  // while the one being decided holds its place: for an app in the store,
  // unless this one is its maker's and that one is not; for an app that was
  // never in the store, only while that one has a report that passed and
  // was not refused, so a pull request that only stands there holds no id.
  // A version that is merged and not in the store yet holds it too: until
  // the publish, nobody else's pull request takes the record. What waited
  // is judged again when the place is free (pullClosed, publishEnded)
  const cur = app.pr && app.pr !== pull.number ? await pullOf(db, app.pr) : null;
  const merging = await db.prepare("SELECT 1 FROM app_pulls WHERE app_id = ? AND kind = 'app' AND state = 'merged' AND published_at IS NULL AND number != ?").bind(app.id, pull.number).first();
  const holds = !!merging || (!!cur && cur.state === "open" && (app.published_build ? !(pull.author_github === app.maker_github && cur.author_github !== app.maker_github) : app.state !== "refused" && app.report_sha === app.head_sha));
  if (holds) return taken();
  if (app.pr !== pull.number || app.head_sha !== head) {
    // Only the record as it was read: one that moved meanwhile is looked at again on the timer's next pass
    if (!(await setApp(db, app.id, { pr: pull.number, head_sha: head, ...fresh(app, await marksOf(db, app.id)), ...(app.published_build ? {} : await lent(db, pull)) },
      "state = ? AND COALESCE(pr, 0) = ? AND COALESCE(head_sha, '') = ?", [app.state, app.pr || 0, app.head_sha || ""]))) return null;
    await showMarks(db, app.id);
    app = await appById(db, app.id);
  }
  if (!ok) {
    if (!(await db.prepare("SELECT 1 FROM app_decisions WHERE app_id = ? AND what = 'checks' AND sha = ? AND why LIKE 'The checks did not pass%'").bind(app.id, head).first()))
      await decided(db, app, "robot", "checks", { why: "The checks did not pass. Its maker reads the report on the pull request." });
    return taken();
  }
  await takeReport(env, ctx, { ...pull, app_id: app.id, kind: "app", run_id: checks.run, run_ok: 1 });
  return taken();
}

// A version that cannot go on as it is: one more reason on the record,
// beside the ones it has, and it is a maintainer's
async function held(env, app, reason, why, where = "head_sha = ?", binds = [app.head_sha]) {
  const db = env.DB;
  if (list(app.flags).includes(reason)) return false;
  if (!(await setApp(db, app.id, { state: ["stopped", "left"].includes(app.state) ? app.state : "flagged", flags: flagsOf(list(app.flags), await marksOf(db, app.id), [reason]), clock_until: null, clock_sha: null }, where, binds))) return false;
  await decided(db, app, "robot", "hold", { why, reasons: [reason] });
  return true;
}

// The report of a run that ended well, read and held against what GitHub
// says of the pull request and of the entry at that commit. A report that
// cannot be trusted is a maintainer's, and can never be approved: Approve
// needs a report that passed for the commit.
async function checkedReport(env, pull) {
  const id = pull.app_id;
  const file = await catalog.readFile(env, `apps/${id}/app.txt`, pull.head_sha);
  const entry = file && entryOf(file.text);
  // Only the run the status points to, and only when GitHub says that run
  // is the pull request's checks for this commit
  let got = null, why = !pull.run_id ? "The status of its checks names no run." : null;
  if (!why && (await asked(() => catalog.runIsChecksOf(env, pull.run_id, pull.head_sha))) !== true) why = "The run its checks point to is not the checks of this commit.";
  if (!why) try { got = await catalog.runReport(env, pull.run_id, id); } catch (e) {
    // GitHub did not answer: the timer's next pass reads it (readWaiting)
    if (!(e instanceof CatalogError) || e.again) throw e;
    why = e.message;
  }
  const parsed = got ? readReport(got.text, id) : null;
  const report = parsed && parsed.report;
  why = why || (parsed && parsed.error) || (!report ? "The run left no report that reads." : null)
    || (!entry ? "The entry at this commit is not one the catalog reads." : null)
    || (entry.id !== id || !sameSource(entry.source, report.source.repository) || entry.commit !== report.source.commit || entry.tag !== report.source.tag || (entry.subdir || ".") !== report.source.subdir ? "It is not the report of the source and the commit the entry names." : null)
    || (!report.passed ? "The run of the checks ended well, and its report says they did not pass." : null)
    || (report.flags.includes("built-for-trying") ? "The pack was not built the catalog's way: it is for trying, and is not published." : null);
  if (!why) report.allow = entry.allow.filter(w => w === "process-start");
  return { why, report };
}

export async function takeReport(env, ctx, pull) {
  const db = env.DB, id = pull.app_id;
  let app = await appById(db, id);
  if (!app || app.pr !== pull.number || app.head_sha !== pull.head_sha || pull.run_sha !== pull.head_sha || !pull.run_ok) return;
  const { why, report } = await checkedReport(env, pull);
  // A delivery about a newer run, even at the same commit, wins.
  const match = `pr = ? AND head_sha = ? AND report_at IS ? AND report_run IS ? AND state = ? AND flags IS ?
    AND published_build IS ? AND EXISTS (SELECT 1 FROM app_pulls p WHERE p.number = apps.pr AND p.app_id = apps.id
      AND p.state = 'open' AND p.head_sha = apps.head_sha AND p.run_id IS ? AND p.run_ok = 1 AND p.run_at IS ?)`;
  const values = [pull.number, pull.head_sha, app.report_at, app.report_run, app.state, app.flags, app.published_build, pull.run_id, pull.run_at];
  if (why) {
    if (await held(env, app, "report_unreadable", why, match, values)) await status(env, app, "pending", "A maintainer looks at it: the report of its checks could not be trusted.");
    return;
  }
  const data = JSON.stringify(report);
  if (app.report_sha === pull.head_sha && app.report_run === pull.run_id && app.report === data && !list(app.flags).includes("report_unreadable")) return;
  const sameBuild = reportOf(app)?.build === report.build;
  // Preserve reports, holds, refusals and stops. Reconsider the facts of
  // this run even if the source and the displayed version stayed the same.
  const reset = fresh(app, await marksOf(db, id));
  if (!(await setApp(db, id, { ...reset, name: report.name, ...(app.published_build ? {} : { source: report.source.repository }),
    report: data, report_sha: pull.head_sha, report_run: pull.run_id, report_at: now() }, match, values))) return;
  app = await appById(db, id);
  if (app.pr !== pull.number || app.head_sha !== pull.head_sha || app.report_run !== pull.run_id || app.report !== data) return;
  // A hold keeps the version out of the automatic reviewer. Still show all
  // Board reasons for this report before the owner can answer the hold.
  if (["flagged", "stopped"].includes(app.state)) {
    const flags = flagsOf(list(app.flags), await boardReasons(env, app, report, pull));
    await setApp(db, id, { flags, reviewed_sha: app.head_sha },
      "pr = ? AND head_sha = ? AND report_run = ? AND report_at = ? AND state = ? AND flags IS ?",
      [app.pr, app.head_sha, app.report_run, app.report_at, app.state, app.flags]);
  }
  await decided(db, app, "robot", "checks", { why: `Every check passed: build ${report.build}, ${size(report.pack.size)}.` });
  // The item is its sender's. One made for someone else who had the id before, and gave it up, is closed
  const item = app.request_id ? await db.prepare("SELECT origin_id FROM requests WHERE id = ?").bind(app.request_id).first() : null;
  if (item && !app.published_build && String(item.origin_id) !== String(pull.author_github)) {
    const reason = en("The app was taken back before it was in the store");
    await setItemStatus(db, app.request_id, "closed", en("Closed: {reason}", { reason }), { close_reason: reason });
    await db.prepare("UPDATE apps SET request_id = NULL WHERE id = ? AND request_id = ?").bind(id, app.request_id).run();
    app = await appById(db, id);
  }
  if (!app.request_id) app = await makeItem(env, ctx, app, report, pull);
  else if (!sameBuild) await versionNote(env, ctx, app, report);
  await status(env, app, "pending", app.state === "review" ? "The checks passed. ZyperBot reads it next." : "A maintainer decides.");
}

// The timer's pass: a run GitHub did not answer about when it ended. After
// a day with no answer, an app's version is a maintainer's
export async function readWaiting(env, ctx) {
  const db = env.DB;
  const rows = (await db.prepare("SELECT * FROM app_pulls WHERE state = 'open' AND run_taken = 0 AND run_sha = head_sha ORDER BY run_at LIMIT 5").all()).results;
  for (const pull of rows) {
    try { await takeRun(env, ctx, pull); } catch (e) {
      console.error("apps: the run of #" + pull.number, e && e.message);
      if (pull.run_at > now() - 86400000) continue;
      await db.prepare("UPDATE app_pulls SET run_taken = 1 WHERE number = ?").bind(pull.number).run();
      const app = pull.app_id ? await appById(db, pull.app_id) : null;
      if (app && app.pr === pull.number && app.head_sha === pull.head_sha) await held(env, app, "report_unreadable", "GitHub gave no report of its checks in a day.");
    }
  }
}

// A GitHub success can outlive a failed merge if the connection drops
// before the pending status reaches GitHub. Never retry the approval.
// Claim only an open, still unapproved version on the same head.
async function withdrawStale(env, open) {
  const db = env.DB;
  const where = `status IN ('success','withdraw') AND status_sha = head_sha AND state IN ('waiting','flagged','review','stopped')
    AND EXISTS (SELECT 1 FROM app_pulls p WHERE p.number = apps.pr AND p.head_sha = apps.head_sha
      AND p.app_id = apps.id AND p.kind = 'app' AND p.state = 'open')`;
  const rows = (await db.prepare(`SELECT * FROM apps WHERE ${where} ORDER BY updated_at LIMIT 50`).all()).results;
  let writes = 0;
  for (const a of rows) {
    if (writes >= 5) break;
    if (!open.list.some(p => p.number === a.pr && p.head === a.head_sha)) continue;
    const lease = await claim(db, a.id, where + " AND pr = ? AND head_sha = ?", [a.pr, a.head_sha]);
    if (!lease) continue;
    writes++;
    try {
      await catalog.setStatus(env, a.head_sha, "pending", "The store owner must approve this version.", itemLink(env, a));
      await setApp(db, a.id, { status: "pending" }, where + " AND pr = ? AND head_sha = ? AND busy_until = ?", [a.pr, a.head_sha, lease]);
    } catch (e) { console.error("apps: pending status", a.id, e.message); }
    finally { await release(db, a.id, lease); }
  }
}

// A webhook delivery that never came: on the timer, the catalog's open pull
// requests are read (the 50 last changed), and one whose commit or whose
// `checks` the Board has not seen goes the way its delivery would have, with
// the same questions to GitHub. So does a close, and the publish run's end.
// Each look is bounded; none decides anything by itself
export async function sweep(env, ctx) {
  if (!appsOn(env)) return;
  const db = env.DB, began = now();
  const open = await asked(() => catalog.openPulls(env));
  if (!open) return;
  await withdrawStale(env, open);
  let looked = 0;
  for (const p of open.list) {
    let row = await pullOf(db, p.number);
    // A row a delivery wrote after GitHub was asked is newer than the list: the list is not written over it
    if (row && row.updated_at >= began) continue;
    if (!row || row.state !== "open" || row.head_sha !== p.head) { await pullSeen(env, ctx, p); row = await pullOf(db, p.number); }
    // An older reader marked a pending check taken without a result.
    // Recover only via a fresh, authoritative terminal status.
    const incomplete = row.run_taken === 1 && row.run_id == null && row.run_ok == null && row.kind !== "leave";
    if ((row.run_sha === row.head_sha && !incomplete) || looked >= 10) continue;
    looked++;
    const checks = await asked(() => catalog.checksStatus(env, row.head_sha));
    if (checks && checks.mainOwn === true && ["success", "failure", "error"].includes(checks.state)) await checksSeen(env, ctx, { head: row.head_sha });
  }
  // Two of them that end at the same commit
  for (const head of new Set(open.list.filter(p => open.list.some(q => q.number !== p.number && q.head === p.head)).map(p => p.head))) await twinsSeen(env, ctx, head);
  // A close the Board did not hear of: only when the list is whole
  if (open.whole) {
    const ours = (await db.prepare("SELECT number FROM app_pulls WHERE state = 'open' AND updated_at < ? ORDER BY updated_at LIMIT 200").bind(began).all()).results.filter(r => !open.list.some(p => p.number === r.number)).slice(0, 5);
    for (const r of ours) {
      const end = await asked(() => catalog.pullEnd(env, r.number));
      if (end && end.open === false) await pullClosed(env, ctx, { number: r.number, head: end.head, merged: end.merged, mergeSha: end.mergeSha, mergedAt: end.mergedAt });
    }
  }
  // A publish run's end the Board did not hear of, while a merged version waits for one
  if (catalog.publishOn(env) && await db.prepare("SELECT 1 FROM app_pulls WHERE state = 'merged' AND kind = 'app' AND published_at IS NULL").first()) {
    const run = await asked(() => catalog.lastPublish(env));
    if (run) await publishEnded(env, ctx, run);
  }
}

// The app's item: one an app, in its sender's name, on the board at once so
// anyone can read it and report it. Its facts are drawn from the record on
// its page (src/pages/apps.js); the text kept is the app's own line
async function makeItem(env, ctx, app, report, pull) {
  const db = env.DB, who = await personOf(db, pull.author_github);
  const rid = await createRequest(db, { kind: "idea", title: cutTitle(report.name) || app.id, body: `${report.what}, by ${report.by}. ${report.line}`, handheld: "Every handheld", status: "accepted",
    person_id: who ? who.person_id : null, origin_provider: "github", origin_id: pull.author_github, origin_name: pull.author_login || "", origin_url: `https://github.com/${repoOf(env)}/pull/${pull.number}` });
  // One item an app: two runs at once keep the first
  if (!(await setApp(db, app.id, { request_id: rid }, "request_id IS NULL"))) {
    await db.prepare("DELETE FROM requests WHERE id = ?").bind(rid).run();
    return appById(db, app.id);
  }
  // An app's name is its own, in any language: it is not put into English
  await db.prepare("UPDATE requests SET lang = 'en' WHERE id = ?").bind(rid).run();
  if (who) await addVote(db, rid, who.person_id);
  await addEvent(db, rid, en("Sent to the store as pull request #{n} of the catalog", { n: pull.number }));
  const { indexRequest } = await import("./meaning.js");
  await indexRequest(env, rid);
  return appById(db, app.id);
}
// A new version: one comment in the item, in ZyperBot's name, with the
// facts and no word of the maker's but the version
async function versionNote(env, ctx, app, report) {
  const { botPerson } = await import("./zyperbot.js");
  const bot = await botPerson(env);
  const asks = [...report.asks.map(a => a.what + (a.new ? " (new)" : "")), ...(report.folder ? [`the card folder ${report.folder.name}` + (report.folder.new ? " (new)" : "")] : [])];
  const link = compareLink(report.source.repository, report.published && report.published.commit, report.source.commit);
  const body = `A new version: ${report.version}, build ${report.build}. ${size(report.pack.size)}. It asks for: ${asks.length ? asks.join(", ") : "nothing beyond its own folder"}.${link ? ` Its source's changes: ${link}` : ""}`;
  await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, lang, created_at) VALUES (?, ?, ?, 0, 'en', ?)").bind(app.request_id, bot.id, body.slice(0, 2000), now()).run();
  await addEvent(env.DB, app.request_id, en("A new version was sent: {v}, build {n}", { v: report.version, n: report.build }));
}

// The merge: the one way anything is merged, and its one rule. Once
// board/decision is green the Board merges the pull request itself, by
// squash. `sha` is the commit that was reviewed, as the record held it when
// the yes was given: it is never read again from anywhere. The pull request
// is read again, and when it ends at another commit, or is closed, nothing
// is merged; GitHub is given the same commit and refuses a pull request
// that moved. What a person left on the app since the yes (a report, a
// hold) stops it too. The merge commit's words are the Board's, never the
// pull request's. Whatever stops it is one row for a maintainer: it is
// tried once, and again only when the owner approves again
const SHA40 = /^[0-9a-f]{40}$/;
async function mergeReviewed(env, ctx, app, { number, sha, title, guard, leave = false }) {
  const db = env.DB;
  if (!guard || !catalog.publishOn(env)) return false;
  const pull = await pullOf(db, number);
  // Two passes at once: the first one merged it
  if (pull && pull.state === "merged" && pull.head_sha === sha) return true;
  let why = !pull || pull.state !== "open" || pull.head_sha !== sha ? `Pull request #${number} is closed, or ends at another commit than the one reviewed: nothing was merged.` : null, reason = "checks_changed", merged = null, marks = [];
  if (!why && (pull.kind !== (leave ? "leave" : "app") || pull.app_id !== app.id)) why = "The pull request changed.";
  if (!why && !leave && !(await sameChecks(env, app, pull))) why = "The checks changed after review.";
  if (!why) {
    // The record is taken for the merge in one statement that says what the
    // yes was for: approved, this pull request at this commit, nothing a
    // person left unanswered, and no other step on the app (a stop, a
    // leave, an Undo) under way. A leave's pull request is not the app's
    // version: its claim is for the state the decision began with
    const lease = leave ? await claim(db, app.id, "state = ?", [app.state]) : await claim(db, app.id, `state = 'approved' AND pr = ? AND head_sha = ? AND ${NO_MARK}`, [number, sha]);
    if (!lease) {
      marks = leave ? [] : await marksOf(db, app.id);
      why = marks.length ? "A report, a hold or a refusal came on the app after the yes: nothing was merged." : "The app's record changed after the yes, or another step on it was under way: nothing was merged.";
      if (marks.length) reason = null;
    } else {
      // The claim is kept until the pull request's own row says merged, with
      // what was merged: no other step finds an app that is merged on GitHub
      // and still open here
      try {
        let sent = false;
        try { merged = await catalog.mergePull(env, number, sha, title, async () => (sent = await guard(lease))); }
        catch (e) {
          // GitHub can merge and its answer still get lost. A yes that was
          // sent is asked after before it counts as not taken: merged, and
          // at the commit that was reviewed, is this merge
          const end = sent ? await catalog.pullEnd(env, number).catch(() => null) : null;
          if (end && end.merged && end.head === sha) merged = end.mergeSha;
          else { why = `GitHub did not merge pull request #${number}: ${clip(e && e.message, 120)}`; reason = "merge_failed"; }
        }
        if (!why) {
          await keepMerged(db, app, number, sha);
          await markClosed(db, number, { merged: true, mergeSha: SHA40.test(merged || "") ? merged : null, mergedAt: now() });
        }
      } finally { await release(db, app.id, lease); }
    }
  }
  if (!why) {
    await afterClosed(env, ctx, pull, { merged: true });
    return true;
  }
  const cur = await appById(db, app.id), own = cur.pr === number;
  // A report, a stop or a new version can overtake the status request.
  // Only mark a failed merge on the record that this request still owns.
  if (leave || (own && cur.head_sha === sha && cur.report_run === app.report_run && cur.report_at === app.report_at && ["approved", "flagged"].includes(cur.state))) {
    if (await setApp(db, app.id, { state: ["stopped", "left"].includes(cur.state) ? cur.state : "flagged",
      flags: flagsOf(list(cur.flags), marks, [reason]), ...(own ? {} : { back_state: cur.state === "flagged" ? cur.back_state : cur.state }) },
      AS_WAS + " AND pr IS ? AND report_run IS ? AND report_at IS ?", [...asWas(cur), cur.pr, cur.report_run, cur.report_at]))
      await decided(db, { ...app, pr: number, head_sha: sha }, "robot", "hold", { why, reasons: [...marks, ...(reason ? [reason] : [])], was: cur.state });
  }
  if (leave) await quiet(app, catalog.setStatus(env, sha, "pending", "A maintainer decides.", itemLink(env, app)));
  return false;
}

// A pull request that takes an entry out. Its maker's own (the maker of an
// app that is in the store) goes green and is merged, at the commit whose
// checks were read; anyone else's waits for a maintainer, who takes the app
// out on its item
async function leavePull(env, ctx, app, pull, ok) {
  const db = env.DB, head = pull.head_sha;
  if (!(await db.prepare("UPDATE app_pulls SET app_id = ?, kind = 'leave', updated_at = ? WHERE number = ? AND head_sha = ? AND state = 'open' RETURNING number").bind(app.id, now(), pull.number, head).first())) return;
  if (!catalog.publishOn(env)) return;
  if (!ok || await db.prepare("SELECT 1 FROM app_decisions WHERE app_id = ? AND pr = ? AND sha = ? AND what IN ('approve', 'hold')").bind(app.id, pull.number, head).first()) return;
  const own = !!app.published_build && !!app.maker_github && pull.author_github === app.maker_github;
  const why = own ? await notGreen(env, { number: pull.number, head, id: app.id, kind: "leave", sender: app.maker_github })
    : "A pull request takes it out, and its maker did not send it.";
  // A deletion can never reuse the path for a new app or an update.
  const guard = async () => !!(own && await db.prepare(`SELECT 1 FROM app_pulls p JOIN apps a ON p.app_id = a.id
    WHERE p.number = ? AND p.state = 'open' AND p.kind = 'leave' AND p.head_sha = ? AND a.id = ?
      AND p.author_github = a.maker_github AND a.maker_github = ? AND a.state = ? AND a.published_build = ?`)
    .bind(pull.number, head, app.id, app.maker_github, app.state, app.published_build).first());
  await catalog.setStatus(env, head, why ? "pending" : "success", why ? "Only its maker or a maintainer takes an app out." : "Its maker takes it out of the store.", itemLink(env, app), guard);
  await decided(db, { ...app, pr: pull.number, head_sha: head }, "robot", why ? "hold" : "approve", { why: why || "Its maker takes it out of the store.", reasons: own ? null : ["other_author"] });
  if (!why) await mergeReviewed(env, ctx, app, { number: pull.number, sha: head, title: `${app.id}: leaves the store (#${pull.number})`, leave: true, guard });
}

// A pull request closed. Merged: an app's version is on its way out to the
// store (the catalog builds it again, signs and releases), and the entry
// gets its board line; a leaving one's id goes to left.txt. What was merged
// is kept on the pull request's own row then (its build, version, commit
// and source), so the publish goes by that, whatever the app's record holds
// by then. Not merged: the version being decided is gone, and what people
// left on the app stays: a report, a hold or a refusal is not shed by
// closing a pull request
const markClosed = (db, number, { merged, mergeSha = null, mergedAt = null }) => db.prepare("UPDATE app_pulls SET state = ?, hold = NULL, merge_sha = COALESCE(?, merge_sha), merged_at = COALESCE(merged_at, ?), updated_at = ? WHERE number = ?")
  .bind(merged ? "merged" : "closed", merged ? mergeSha : null, merged ? mergedAt || now() : null, now(), number).run();
export async function pullClosed(env, ctx, { number, head = null, merged, mergeSha = null, mergedAt = null, moved = false }) {
  const db = env.DB;
  const pull = await pullOf(db, number);
  if (!pull) return;
  // The Board's own merge wrote the row already: GitHub's delivery of it changes nothing more
  const known = merged && pull.state === "merged";
  if (!moved) await markClosed(db, number, { merged, mergeSha, mergedAt });
  if (!known) await afterClosed(env, ctx, pull, { merged, moved, head: head ?? pull.head_sha });
}
// What was merged, from the report the record holds of that very commit. It
// is kept for every merge, whoever said yes to it: the catalog publishes what
// is on its main, so a stop has to know of it (storeBuild). It grants nothing:
// the state, the maker and the notices go by the owner's decision alone
async function keepMerged(db, app, number, head) {
  const r = app.pr === number && app.head_sha === head && app.report_sha === head ? reportOf(app) : null;
  if (r) await db.prepare("UPDATE app_pulls SET merged_build = ?, merged_version = ?, merged_commit = ?, merged_source = ? WHERE number = ? AND head_sha = ? AND merged_build IS NULL").bind(r.build, r.version, r.source.commit, r.source.repository, number, head).run();
  return r;
}
// A close event reports a merge. It cannot grant an approval. Only
// recognize the version whose owner decision the Board recorded.
async function ownerDecision(env, pull, { source, repository, build, version }, builds = null) {
  if (!catalog.publishOn(env) || !source || !repository || !version || !whole(build, BUILD_MAX) || !env.APPS_OWNER_GITHUB_ID) return false;
  const d = await env.DB.prepare(`SELECT detail FROM app_decisions WHERE app_id = ? AND pr = ? AND sha = ?
    AND sender = ? AND by = 'maintainer' AND what = 'approve' AND person_id IS NOT NULL
    AND closed_at IS NULL AND undone_at IS NULL ORDER BY id DESC LIMIT 1`)
    .bind(pull.app_id, pull.number, pull.head_sha, pull.author_github).first();
  try {
    const proof = JSON.parse(d?.detail);
    if (builds && !builds.has([pull.app_id, build, source, proof.digest, proof.api].join(" "))) return false;
    return proof.github === env.APPS_OWNER_GITHUB_ID && proof.run === pull.run_id && !!proof.revision &&
      proof.source === source && proof.repository === repository && proof.build === build && proof.version === version;
  } catch { return false; }
}

// What a close means for the app, once the pull request's row says it: pull is the row as it was before, head the
// commit it ended at, which can be one the Board never saw
async function afterClosed(env, ctx, pull, { merged, moved = false, head = pull.head_sha }) {
  const db = env.DB, number = pull.number;
  const app = pull.app_id ? await appById(db, pull.app_id) : null;
  if (!app) return;
  if (pull.kind === "leave") {
    // The entry is gone from the catalog: when the id does not reach left.txt now (another step holds the app, or GitHub does not take it), a maintainer takes it out on the item
    if (merged && app.state !== "left" && !(await leaveApp(env, ctx, app, null, { by: "maker", why: `Pull request #${number} took its entry out.` })).ok)
      await held(env, app, "publish_failed", `Pull request #${number} took its entry out, and left.txt was not written: take it out on its item.`, AS_WAS, asWas(app));
    return;
  }
  if (app.pr !== number) return;
  // The record is written only while it is still this pull request's
  if (merged) {
    const r = head === pull.head_sha ? await keepMerged(db, app, number, head) : null;
    if (!r || !(await ownerDecision(env, pull, { source: r.source.commit, repository: r.source.repository, build: r.build, version: r.version }))) {
      await held(env, app, "checks_changed", "The Board has no matching owner approval for this merge.", AS_WAS, asWas(app));
      return;
    }
    if (!(await setApp(db, app.id, { clock_until: null, clock_sha: null, ...(["stopped", "left", "flagged"].includes(app.state) ? {} : { state: "approved" }) }, "pr = ?", [number]))) return;
    await decided(db, app, "robot", "publish", { why: `Pull request #${number} merged: the catalog builds it again, signs and publishes.` });
    await boardLine(env, app);
    return;
  }
  const marks = await marksOf(db, app.id), never = !app.published_build, rest = never ? "withdrawn" : "published";
  if (!(await setApp(db, app.id, { pr: null, head_sha: null, clock_until: null, clock_sha: null, flags: flagsOf(marks), status: null, status_sha: null, ...(never ? noMaker : {}),
    ...(["stopped", "left"].includes(app.state) ? {} : marks.length ? { state: "flagged", back_state: rest } : { state: rest, back_state: null }) }, "pr = ?", [number]))) return;
  await decided(db, app, "maker", "withdraw", { why: moved ? `Pull request #${number} changes another entry now.` : `Pull request #${number} was closed without a merge.` });
  await showMarks(db, app.id);
  await judgeAgain(db, app.id);
}
// The pull requests of an app that waited behind the one decided: what
// their checks said is read again on the timer's next pass
const judgeAgain = (db, id) => db.prepare("UPDATE app_pulls SET run_taken = 0 WHERE app_id = ? AND state = 'open' AND kind = 'app' AND run_sha = head_sha").bind(id).run();

// The entry's board line, which only the Board writes: the item's number,
// that the store's list carries
async function boardLine(env, app) {
  if (!app.request_id) return;
  // Written at the merge, and again when the publish ends, for a merge GitHub did not take it at
  try {
    await catalog.editFile(env, `apps/${app.id}/app.txt`, `${app.id}: its item on the ZyperOS Board is #${app.request_id}`, was => {
      const e = entryOf(was);
      return !e || e.board ? null : `${was}board     ${app.request_id}\n`;
    });
  } catch (e) {
    if (!(e instanceof CatalogError)) throw e;
    console.error("apps: the board line of", app.id, e.message);
  }
}

// A successful run prompts a comparison with the published inventory.
// Only the exact merged build can establish ownership or notify followers.
export async function publishEnded(env, ctx, { ok, at }) {
  if (!catalog.publishOn(env)) return;
  const db = env.DB;
  const pulls = (await db.prepare("SELECT * FROM app_pulls WHERE state = 'merged' AND kind = 'app' AND published_at IS NULL AND merged_at <= ? ORDER BY merged_at").bind(at).all()).results;
  // A later workflow can succeed without publishing the approved pack.
  // Use one snapshot for this pass. Absence leaves the version waiting.
  const builds = ok && pulls.length ? await catalog.publishedBuilds(env) : null;
  for (const pull of pulls) {
    const app = await appById(db, pull.app_id);
    if (!app) continue;
    // Merged, and the record held no report of it: the list that is out says which build it became, once that is
    // a newer one than the Board knows of. Only a stop goes by it (storeBuild)
    if (builds && pull.merged_build == null) {
      const known = await storeBuild(db, app);
      const [, build, commit] = [...builds].map(l => l.split(" ")).filter(l => l[0] === app.id && whole(Number(l[1]), BUILD_MAX) && Number(l[1]) > known).sort((x, y) => y[1] - x[1])[0] || [];
      if (build) await db.prepare("UPDATE app_pulls SET merged_build = ?, merged_commit = ? WHERE number = ? AND merged_build IS NULL").bind(Number(build), commit, pull.number).run();
    }
    if (!(await ownerDecision(env, pull, { source: pull.merged_commit, repository: pull.merged_source, build: pull.merged_build, version: pull.merged_version }, builds))) continue;
    if (!ok) {
      if (app.state === "approved" && await setApp(db, app.id, { state: "flagged", flags: flagsOf(list(app.flags), ["publish_failed"]), back_state: "approved" }, "state = 'approved'"))
        await decided(db, app, "robot", "hold", { why: "The catalog's publish run did not end well: the version is merged and not in the store.", reasons: ["publish_failed"] });
      continue;
    }
    // Taken once: the delivery and the timer's look at the same run do not both tell of it
    if (!(await db.prepare("UPDATE app_pulls SET published_at = ? WHERE number = ? AND published_at IS NULL RETURNING number").bind(now(), pull.number).first())) continue;
    const had = whole(pull.merged_build, BUILD_MAX) ? { build: pull.merged_build, version: pull.merged_version, commit: pull.merged_commit, source: pull.merged_source } : null;
    const who = await personOf(db, pull.author_github);
    // Written from the record as it is at the write, whatever it held when this pass began
    await onRecord(db, app.id, cur => {
      const waits = cur.state === "flagged" && list(cur.flags).some(k => !["publish_failed", "merge_failed"].includes(k));
      const out = ["stopped", "left"].includes(cur.state) ? {} : waits ? { back_state: "published" } : { state: "published", back_state: null, flags: null };
      return { ...out, ...(had ? { published_build: had.build, published_version: had.version, published_commit: had.commit, source: had.source } : {}), published_at: now(),
        // The id is its maker's from here on: whoever's pull request was merged and published first
        ...(cur.published_build ? {} : { maker_github: pull.author_github, maker_login: pull.author_login, maker_id: who ? who.person_id : null }),
        ...(cur.pr === pull.number ? { pr: null, head_sha: null, status: null, status_sha: null, clock_until: null, clock_sha: null } : {}) };
    });
    await showMarks(db, app.id);
    await decided(db, { ...app, pr: pull.number, head_sha: pull.head_sha }, "robot", "publish", { why: had ? `In the store: ${had.version}, build ${had.build}.` : "In the store." });
    await boardLine(env, app);
    if (had) await tell(env, ctx, app, en("In the store now: {v}, build {n}", { v: had.version, n: had.build }), { all: true });
    await judgeAgain(db, app.id);
  }
}

// ---- the decision ----------------------------------------------------------------

// A clear and a flag both wait for the owner. Neither starts a timer.
export async function settle(env, ctx, app, verdict, board, { model = null, cost = null } = {}) {
  const db = env.DB, own = flagsOf(board, await marksOf(db, app.id));
  const d = decide(list(own), verdict);
  const fields = { state: d.state, flags: flagsOf(d.reasons), clock_until: null, clock_sha: null, reviewed_sha: app.head_sha };
  if (!(await setApp(db, app.id, fields,
    "state = 'review' AND pr = ? AND head_sha = ? AND report_sha = head_sha AND report_run = ? AND report_at = ? AND report = ?",
    [app.pr, app.head_sha, app.report_run, app.report_at, app.report]))) return null;
  if (verdict) await decided(db, app, "zyperbot", verdict.verdict === "clear" ? "clear" : "flag", { why: verdict.why, reasons: verdict.reasons, model, cost });
  if (!verdict || own) await decided(db, app, "robot", "flag", { why: verdict ? "The Board's own rules: a maintainer decides these, whatever ZyperBot answers." : "ZyperBot gave no answer.", reasons: verdict ? list(own) : d.reasons });
  await showMarks(db, app.id);
  await tell(env, ctx, app, en("The store owner must approve each app and each update."));
  await status(env, app, "pending", "The store owner must approve this version.");
  return d;
}

// Clear deadlines left by older deployments. The waiting rows already
// appear in the owner's queue, even before the first scheduled pass.
export async function runClock(env) {
  if (!appsOn(env)) return;
  await env.DB.prepare("UPDATE apps SET clock_until = NULL, clock_sha = NULL WHERE state = 'waiting' AND (clock_until IS NOT NULL OR clock_sha IS NOT NULL)").run();
}
// The merge commit's title: the app, its version, the pull request
const mergeTitle = app => { const r = reportOf(app); return `${app.id}: ${r ? `${clip(r.version, 40)}, build ${r.build}` : "a new version"} (#${app.pr})`; };

const done = (extra = {}) => ({ ok: true, ...extra });
const no = error => ({ ok: false, error });
// GitHub did not take a step, or did not answer: nothing was done
const fail = e => { console.error("apps: the catalog", e && e.message); return no("not-catalog"); };
// What a maintainer looked at is what is there now: the commit their page
// (or their assistant's draft) showed, or none when it showed none
const sameAsSeen = (app, seen) => String(seen ?? "") === (app.head_sha || "");

const NO_MARK = `NOT EXISTS (SELECT 1 FROM app_decisions d WHERE d.app_id = apps.id AND ${OPEN_MARK})`;

// Check the PR, author, run, entry and normalized report again. A rerun
// can change the report without changing the commit or even the run ID.
async function sameChecks(env, app, pull) {
  const why = await notGreen(env, { number: app.pr, head: app.head_sha, id: app.id, kind: "app",
    run: app.report_run, sender: pull.author_github });
  if (why || pull.run_id !== app.report_run || pull.run_ok !== 1 || pull.run_sha !== app.head_sha) return false;
  const open = await catalog.openPulls(env);
  const peers = open.list.filter(p => p.head === app.head_sha);
  if (!open.whole || peers.length !== 1 || peers[0].number !== app.pr) return false;
  const current = await checkedReport(env, pull);
  return !current.why && JSON.stringify(current.report) === app.report;
}

// Re-read the actual web session, role and linked identity together with
// the review. The last read runs after obtaining the GitHub installation
// grant and immediately before each external write.
const CURRENT = `request_id = ? AND pr = ? AND head_sha = ? AND report_sha = head_sha AND reviewed_sha = head_sha
  AND report_run = ? AND report_at = ? AND report = ? AND published_build IS ? AND stop_build IS ?
  AND EXISTS (SELECT 1 FROM app_pulls p WHERE p.number = apps.pr AND p.app_id = apps.id AND p.kind = 'app'
    AND p.state = 'open' AND p.head_sha = apps.head_sha AND p.author_github = ?
    AND p.run_id = apps.report_run AND p.run_sha = apps.head_sha AND p.run_ok = 1 AND p.run_taken = 1)
  AND NOT EXISTS (SELECT 1 FROM app_pulls p WHERE p.state = 'open' AND p.head_sha = apps.head_sha AND p.number != apps.pr)
  AND EXISTS (SELECT 1 FROM sessions s JOIN people pe ON pe.id = s.person_id JOIN identities i ON i.person_id = pe.id
    JOIN role_cache rc ON rc.github_id = i.provider_id AND rc.role = 'maint'
    WHERE s.token_hash = ? AND s.person_id = ? AND s.expires_at > ? AND pe.deleted_at IS NULL AND pe.blocked = 0
    AND i.provider = 'github' AND i.provider_id = ?)
  AND (SELECT MAX(d.id) FROM app_decisions d WHERE d.app_id = apps.id) = ?`;

export async function approveApp(env, ctx, app, req, form) {
  const person = context().person;
  if (!ownerPost(env, req, person, app.request_id)) return no("not-app");
  const db = env.DB, pull = await pullOf(db, app.pr);
  const upto = Number(form.get("upto"));
  if (!sameAsSeen(app, form.get("sha")) || !whole(upto, Number.MAX_SAFE_INTEGER)) return no("not-app-same");
  if (!approvalReady(app, pull)) return no("not-app");
  const revision = await approvalRevision(app, pull, upto);
  if (form.get("revision") !== revision) return no("not-app-same");
  const marks = await marksSeen(db, app.id, upto);
  if (marks.later) return no("not-app-same");

  const tokenHash = await sha256(cookies(req).zb_s);
  const args = last => [app.request_id, app.pr, app.head_sha, app.report_run, app.report_at, app.report,
    app.published_build, app.stop_build, pull.author_github, tokenHash, person.id, now(), person.github_id, last];
  try {
    if (!(await sameChecks(env, app, pull))) return no("not-checks");
  } catch (e) { return fail(e); }

  // Take the exact record once. Do not carry a previous decision into
  // another request, even after a network failure.
  if (!(await setApp(db, app.id, { state: "approved", flags: null, clock_until: null, clock_sha: null, back_state: null },
    `state = ? AND flags IS ? AND (busy_until IS NULL OR busy_until < ?) AND ${CURRENT}`,
    [app.state, app.flags, now(), ...args(upto)]))) return no("not-app-same");

  let id, merged = false, sent = false;
  try {
    const r = reportOf(app);
    const detail = { github: person.github_id, run: app.report_run, source: r.source.commit, repository: r.source.repository, build: r.build, version: r.version,
      digest: r.pack.sha256, api: r.api, revision, upto };
    id = await decided(db, app, "maintainer", "approve", { person: person.id, reasons: list(app.flags), detail });
    const guard = async lease => {
      if (!ownerPost(env, req, person, app.request_id)) return false;
      // No intervening decision before the owner's row, and none after.
      // A hold the owner saw is answered after the status, never a new one.
      const when = lease ? `busy_until = ? AND busy_until > ? AND status = 'success' AND status_sha = head_sha AND ${NO_MARK}`
        : "(busy_until IS NULL OR busy_until < ?)";
      return !!await db.prepare(`SELECT 1 FROM apps WHERE id = ? AND state = 'approved' AND ${CURRENT}
        AND EXISTS (SELECT 1 FROM app_decisions d WHERE d.id = ? AND d.app_id = apps.id AND d.by = 'maintainer'
          AND d.what = 'approve' AND d.pr = apps.pr AND d.sha = apps.head_sha AND d.person_id = ? AND d.sender = ?
          AND d.detail = ? AND d.undone_at IS NULL AND d.closed_at IS NULL)
        AND (SELECT MAX(d.id) FROM app_decisions d WHERE d.app_id = apps.id AND d.id < ?) = ? AND ${when}`)
        .bind(app.id, ...args(id), id, person.id, pull.author_github, JSON.stringify(detail), id, upto, ...(lease ? [lease, now()] : [now()])).first();
    };
    await status(env, app, "success", "The store owner approved this version.", async () => {
      sent = await guard();
      return sent;
    });
    await closeMarks(db, marks.seen, person.id);
    merged = await mergeReviewed(env, ctx, app, { number: app.pr, sha: app.head_sha, title: mergeTitle(app), guard });
    if (!merged) return no("not-merged");
    await tell(env, ctx, app, en("Approved by a maintainer. The catalog publishes it"), { by: person.id })
      .catch(e => console.error("apps: approval notice", app.id, e.message));
    return done({ decision: id });
  } catch (e) { return fail(e); }
  finally {
    if (!merged) {
      // Even an unanswered write may have reached GitHub. Remove the
      // success on the original commit, never on its replacement.
      if (sent) {
        try { await status(env, app, "pending", "The store owner must approve this version."); }
        catch (e) {
          console.error("apps: status withdrawal", app.id, e.message);
          // A lost response can leave the Board without a recorded success.
          await setApp(db, app.id, { status: "withdraw", status_sha: app.head_sha },
            "pr = ? AND head_sha = ? AND report_run IS ? AND status IS NOT 'failure'", [app.pr, app.head_sha, app.report_run]);
        }
      }
      if (id) await db.prepare("UPDATE app_decisions SET closed_at = ? WHERE id = ? AND closed_at IS NULL").bind(now(), id).run();
      await setApp(db, app.id, { state: app.state, flags: app.flags, back_state: app.back_state },
        "state = 'approved' AND pr = ? AND head_sha = ? AND report_run = ? AND report_at = ? AND EXISTS (SELECT 1 FROM app_pulls p WHERE p.number = apps.pr AND p.state = 'open')",
        [app.pr, app.head_sha, app.report_run, app.report_at]);
      await showMarks(db, app.id);
    }
  }
}

// What people left on an app, set aside by a maintainer, with nothing
// approved: for the commit they saw, and only the rows they saw. On an app
// with no version being decided it goes back where it was. On a version
// being decided, when that is all that holds it, the version goes back to
// the start for review. A reason
// of the version itself is answered with Approve or Refuse, never set aside
export async function asideApp(env, ctx, app, person, seen, upto) {
  const db = env.DB, pull = await pullOf(db, app.pr), open = !!pull && pull.state === "open";
  if (!sameAsSeen(app, seen)) return no("not-app-same");
  const marks = await marksSeen(db, app.id, upto);
  if (marks.later) return no("not-app-same");
  if (app.state !== "flagged" || (open && !list(app.flags).every(k => OWNED.includes(k)))) return no("not-app");
  const back = open ? "review" : app.back_state || (app.published_build ? "published" : "withdrawn");
  if (!(await setApp(db, app.id, { state: back, flags: null, ...(open ? { reviewed_sha: null } : {}), back_state: null }, AS_WAS, asWas(app)))) return no("not-app");
  await closeMarks(db, marks.seen, person.id);
  return done({ decision: await decided(db, app, "maintainer", "aside", { person: person.id, why: "Set aside: nothing approved.", reasons: list(app.flags) }) });
}

// A plain line a maintainer wrote: a refusal's reason, a stop's
export const reasonLine = s => { const t = clip(s, 400); return t && t.length <= STOP_CHARS && !BAD.test(t) ? t : null; };

// A maintainer's no to the commit they saw: the status goes red with the
// reason, the item gets it as a comment, and the maker hears. The refusal
// stays on the app: its next version is a maintainer's too. An app that was
// never in the store gives its id up
export async function refuseApp(env, ctx, app, person, rawReason, seen, upto) {
  const db = env.DB, pull = await pullOf(db, app.pr), reason = reasonLine(rawReason);
  if (!reason) return no("not-reason");
  if (!sameAsSeen(app, seen)) return no("not-app-same");
  if (!pull || pull.state !== "open" || pull.kind !== "app" || app.head_sha !== pull.head_sha || !["flagged", "waiting", "review", "approved"].includes(app.state)) return no("not-app");
  const to = app.published_build ? "published" : "refused";
  if (!(await setApp(db, app.id, { state: to, flags: null, clock_until: null, clock_sha: null, back_state: null, ...(app.published_build ? {} : noMaker) }, AS_WAS, asWas(app)))) return no("not-app");
  try { await status(env, app, "failure", `Refused: ${reason}`); } catch (e) {
    await setApp(db, app.id, { state: app.state, flags: app.flags, clock_until: app.clock_until, clock_sha: app.clock_sha, back_state: app.back_state, maker_github: app.maker_github, maker_login: app.maker_login, maker_id: app.maker_id, source: app.source },
      AS_WAS, [to, app.head_sha]);
    return fail(e);
  }
  let comment = null;
  if (app.request_id) {
    comment = (await db.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, lang, created_at) VALUES (?, ?, ?, 1, 'en', ?) RETURNING id").bind(app.request_id, person.id, `Refused: ${reason}`, now()).first()).id;
    await tell(env, ctx, app, en("Refused: {reason}", { reason }), { by: person.id });
  }
  // A hold the maintainer saw is answered by it; a report is not, and the refusal itself stays open
  await closeMarks(db, (await marksSeen(db, app.id, upto)).seen.filter(m => m.what === "hold" && m.by === "maintainer"), person.id);
  return done({ decision: await decided(db, app, "maintainer", "refuse", { person: person.id, why: reason, reasons: list(app.flags), detail: { comment, flags: app.flags } }) });
}

// stops.txt and left.txt as text: one app's line put in, changed or taken
// out, every other line as it was. Returns the new text and the line it had
export function withLine(file, id, line) {
  const lines = String(file).split("\n"), tail = lines.length && lines[lines.length - 1] === "" ? lines.pop() : null;
  const at = lines.findIndex(l => !l.startsWith("#") && l.split(" ")[0] === id);
  const had = at >= 0 ? lines[at] : null;
  if (line === null) { if (at >= 0) lines.splice(at, 1); }
  else if (at >= 0) lines[at] = line;
  else lines.push(line);
  return { text: lines.join("\n") + (tail === null && !lines.length ? "" : "\n"), had };
}

// The build a stop is measured against: the one the store has, or a higher
// one that is merged and not published yet, approved here or not. A stop at
// the store's build would leave that one running the day it goes out
export async function storeBuild(db, app) {
  const row = await db.prepare("SELECT MAX(merged_build) AS n FROM app_pulls WHERE app_id = ? AND kind = 'app' AND state = 'merged' AND published_at IS NULL").bind(app.id).first();
  return Math.max(Number(app.published_build) || 0, Number(row && row.n) || 0);
}

// A write that must land, after the catalog took a change: the record is
// read, the fields are worked out from what it holds, and they are written
// only onto that same record; when something else wrote in between, it is
// read again. Returns the record the write landed on, or null
async function onRecord(db, id, fields) {
  for (let n = 0; n < 5; n++) {
    const cur = await appById(db, id), f = fields(cur);
    if (!f) return null;
    if (await setApp(db, id, f, AS_WAS, asWas(cur))) return cur;
  }
  return null;
}

// Stop: one line in the catalog's stops.txt, which publishes a new list at
// once. That build and every older one do not start on a handheld that has
// read it. Which build is never the Board's pick at that moment:
// - the page's own value (o.store) is the build in the store as the page
//   showed it, or the higher one that is merged and on its way there
//   (storeBuild); when that is another one by now, the page is old and the
//   answer is that it changed;
// - a build typed, or a tool's (o.build), below the store's build stops
//   older builds only and leaves the store's build running, so it needs
//   its own yes (o.older), and the answer says so;
// - a stop never lowers a stop: the line the file holds is read inside the
//   write, and a higher build there stays. Only Undo lowers one.
// The record is read again before anything is written, and after the
// catalog has the line only what is the app's own (never the version being
// decided) is written. It answers the reports the maintainer saw
export async function stopApp(env, ctx, app, person, rawReason, o = {}) {
  const db = env.DB, reason = reasonLine(rawReason), num = v => /^[1-9]\d{0,8}$/.test(String(v ?? "")) ? Number(v) : 0;
  const typed = num(o.build), shown = num(o.store), build = typed || shown;
  if (!reason) return no("not-reason");
  // Something typed that is no build is not the store's build by default
  if ((String(o.build ?? "") !== "" && !typed) || !whole(build, BUILD_MAX)) return no("not-build");
  const lease = await claim(db, app.id);
  if (!lease) return no("not-busy");
  try {
    // Read inside the claim: the build the store has, or the higher one that is merged and on its way to it
    const current = await storeBuild(db, await appById(db, app.id));
    if (!typed && shown !== current) return no("not-app-same");
    const older = current > 0 && build < current;
    if (older && !o.older) return no("not-older");
    let had = null, lowers = false, commit;
    try {
      commit = await catalog.editFile(env, "stops.txt", `Stop: ${app.id}, build ${build} and older`, was => {
        const w = withLine(was, app.id, `${app.id} ${build} ${reason}`);
        had = w.had;
        if (had && Number(had.split(" ")[1]) > build) { lowers = true; return null; }
        return w.text;
      });
    } catch (e) { return fail(e); }
    if (lowers) return no("not-lower");
    const cur = await onRecord(db, app.id, () => ({ state: "stopped", back_state: null, stop_build: build, stop_reason: reason, clock_until: null, clock_sha: null }));
    if (!cur) return fail(new Error("the record of " + app.id + " did not take the stop"));
    const id = await decided(db, cur, "maintainer", "stop", { person: person.id, why: reason, was: cur.state === "stopped" ? "published" : cur.state === "flagged" && cur.back_state ? cur.back_state : cur.state, detail: { build, had, commit } });
    await closeMarks(db, (await marksSeen(db, app.id, o.upto)).seen.filter(m => m.what === "report"), person.id);
    // A version on its way stops with it: a maintainer says yes to the one that fixes it
    if (decidable(cur, await pullOf(db, cur.pr)) && cur.status !== "failure") await quiet(app, status(env, cur, "pending", "The app is stopped: a maintainer decides."));
    await tell(env, ctx, app, en("Stopped: {reason}", { reason }), { by: person.id, all: true });
    return done({ decision: id, older });
  } finally { await release(db, app.id, lease); }
}

// Leaving: the id goes to left.txt. It is no longer offered, and copies on
// handhelds keep working. by: maintainer, or maker (who asked on the item,
// or whose pull request that deletes the entry merged)
export async function leaveApp(env, ctx, app, person, { by = "maintainer", why = null } = {}) {
  const db = env.DB;
  if (app.state === "left") return no("not-app");
  const lease = await claim(db, app.id);
  if (!lease) return no("not-busy");
  try {
    let commit;
    try { commit = await catalog.editFile(env, "left.txt", `Left: ${app.id}`, was => withLine(was, app.id, app.id).text); } catch (e) { return fail(e); }
    const cur = await onRecord(db, app.id, () => ({ state: "left", back_state: null, clock_until: null, clock_sha: null }));
    if (!cur) return fail(new Error("the record of " + app.id + " did not take the leave"));
    const id = await decided(db, cur, by, "leave", { person: person ? person.id : null, why, was: cur.state === "left" ? "published" : cur.state === "flagged" && cur.back_state ? cur.back_state : cur.state, detail: { commit } });
    await tell(env, ctx, app, en("It left the store. Copies on handhelds keep working"), { by: person ? person.id : null, all: true });
    return done({ decision: id });
  } finally { await release(db, app.id, lease); }
}

// "Report this app": the Board's own report (a new bug, src/pages/new.js),
// named for the app. Its row stays open until a maintainer answers it, and
// both the owner decision and the merge check for it. The record is flagged from what
// it holds now, and read again when another step wrote in between
export async function reportApp(env, ctx, app, requestId, person) {
  const db = env.DB;
  await decided(db, app, "reporter", "report", { person: person.id, why: `#${requestId}`, detail: { request: requestId } });
  if (app.request_id) await addEvent(db, app.request_id, en("Reported in #{id}: a maintainer looks at it", { id: requestId }));
  for (let n = 0; n < 5; n++) {
    const cur = await appById(db, app.id), pull = await pullOf(db, cur.pr);
    if (["stopped", "left", "refused", "withdrawn"].includes(cur.state)) return;
    const live = !!pull && pull.state === "open";
    const before = cur.state === "flagged" ? cur.back_state : ["published", "approved"].includes(cur.state) && !live ? cur.state : null;
    if (!(await setApp(db, app.id, { state: "flagged", flags: flagsOf(list(cur.flags), ["reported"]), clock_until: null, clock_sha: null, back_state: before }, AS_WAS, asWas(cur)))) continue;
    if (live && cur.head_sha === pull.head_sha && cur.status && cur.status !== "failure") await quiet(app, status(env, cur, "pending", "Someone reported it: a maintainer decides."));
    return;
  }
}

// What Undo can take back now: a step still as it was left. An approval
// only until the pull request is merged, which the Board does right after
// its yes: so only one whose merge GitHub did not take. ZyperBot's clear
// while it waits
export function undoable(app, pull, d) {
  if (!d || d.undone_at) return false;
  const open = !!pull && pull.state === "open" && app.pr === d.pr && app.head_sha === d.sha;
  if (d.what === "clear") return app.state === "waiting" && open;
  if (d.what === "approve") return open && !!d.sha && ((app.status === "success" && app.state === "approved") || (app.state === "flagged" && list(app.flags).includes("merge_failed")));
  if (d.what === "refuse") return open && app.status === "failure";
  if (d.what === "stop") return app.state === "stopped";
  if (d.what === "leave") return app.state === "left";
  return false;
}

// Undo, by a maintainer. A clear, an approval or a refusal taken back makes
// the version a maintainer's (a hold, kept as its own row): nothing goes
// out by itself after a person stepped in. A stop or a leave taken back
// takes its line out of the catalog's file, and the app is where it was.
// The decision is taken first, in one statement, so two Undos of it run
// once; when the step then does not go through, it is given back
export async function undoDecision(env, ctx, shown, decisionId, person) {
  const db = env.DB;
  const lease = await claim(db, shown.id);
  if (!lease) return no("not-busy");
  try {
    // Read once the record is this step's: the app, its pull request and the
    // newest decision as they are now, not as the page that was pressed had them
    const app = await appById(db, shown.id), pull = await pullOf(db, app.pr);
    const d = await db.prepare("SELECT * FROM app_decisions WHERE id = ? AND app_id = ?").bind(decisionId, app.id).first();
    // Only the newest step that can be undone: an older one is under it
    const newest = await db.prepare("SELECT id FROM app_decisions WHERE app_id = ? AND undone_at IS NULL AND what IN ('clear', 'approve', 'refuse', 'stop', 'leave') ORDER BY id DESC LIMIT 1").bind(app.id).first();
    if (!undoable(app, pull, d) || !newest || newest.id !== d.id) return no("not-app");
    if (!catalog.publishOn(env) && ["stop", "leave"].includes(d.what)) return no("not-app");
    return await undoStep(env, ctx, app, pull, d, person);
  } finally { await release(db, shown.id, lease); }
}
async function undoStep(env, ctx, app, pull, d, person) {
  const db = env.DB, t = now();
  if (!(await db.prepare("UPDATE app_decisions SET undone_at = ?, undone_by = ? WHERE id = ? AND undone_at IS NULL RETURNING id").bind(t, person.id, d.id).first())) return no("not-app");
  const giveBack = () => db.prepare("UPDATE app_decisions SET undone_at = NULL, undone_by = NULL WHERE id = ? AND undone_at = ? AND undone_by = ?").bind(d.id, t, person.id).run();
  const detail = d.detail ? JSON.parse(d.detail) : {};
  if (d.what === "stop" || d.what === "leave") {
    const file = d.what === "stop" ? "stops.txt" : "left.txt";
    try { await catalog.editFile(env, file, `${d.what === "stop" ? "Stop" : "Left"} undone: ${app.id}`, was => withLine(was, app.id, d.what === "stop" ? detail.had || null : null).text); } catch (e) { await giveBack(); return fail(e); }
    const prev = d.what === "stop" && detail.had ? detail.had.split(" ") : null;
    // Once the catalog has the change, where the app goes is worked out from the record as it is then
    const pullNow = await pullOf(db, (await appById(db, app.id)).pr);
    let live = false;
    const was = await onRecord(db, app.id, cur => {
      // A stop that changed an older stop's line puts that line back: the app is still stopped
      if (prev) return { stop_build: Number(prev[1]), stop_reason: prev.slice(2).join(" ") };
      const back = d.was && !["stopped", "left", "flagged", "waiting", "approved", "review"].includes(d.was) ? d.was : cur.published_build ? "published" : "withdrawn";
      // A version being decided is a maintainer's after it: nothing goes out by itself
      live = decidable(cur, pullNow);
      return { ...(live ? { state: "flagged", flags: "held", back_state: null } : { state: back, flags: null, back_state: null }), ...(d.what === "stop" ? { stop_build: null, stop_reason: null } : {}) };
    });
    if (was && live) await decided(db, was, "maintainer", "hold", { person: person.id, why: `After the ${d.what} was taken back.` });
    // What people left on the app is still there, and still a maintainer's
    if (!prev) await showMarks(db, app.id);
    if (!prev) await tell(env, ctx, app, d.what === "stop" ? en("The stop was taken back") : en("It is back in the store"), { by: person.id, all: true });
    return done();
  }
  const never = !app.published_build;
  if (!(await setApp(db, app.id, { state: "flagged", flags: flagsOf(await marksOf(db, app.id), ["held"]), clock_until: null, clock_sha: null, back_state: null, ...(never && pull ? await lent(db, pull) : {}), ...(never ? { source: app.source || (reportOf(app) || { source: {} }).source.repository || null } : {}) },
    AS_WAS, asWas(app)))) { await giveBack(); return no("not-app"); }
  // The hold is a row of its own, and the app's: a close or a new commit does
  // not shed it. It is written before GitHub is asked, so nothing that runs
  // while GitHub answers (the clock, a merge) finds the app without it
  const hold = await decided(db, app, "maintainer", "hold", { person: person.id, why: `Took back: ${d.what}.` });
  try { await status(env, app, "pending", "A maintainer holds it."); } catch (e) {
    // GitHub did not take it: the step is taken back whole, the hold with it
    await db.prepare("UPDATE app_decisions SET undone_at = ?, undone_by = ? WHERE id = ?").bind(now(), person.id, hold).run();
    await setApp(db, app.id, { state: app.state, flags: app.flags, clock_until: app.clock_until, clock_sha: app.clock_sha, back_state: app.back_state, maker_github: app.maker_github, maker_login: app.maker_login, maker_id: app.maker_id, source: app.source }, AS_WAS, ["flagged", app.head_sha]);
    await giveBack();
    return fail(e);
  }
  if (d.what === "refuse" && detail.comment) await db.prepare("UPDATE comments SET hidden = 1 WHERE id = ?").bind(detail.comment).run();
  if (app.request_id) await addEvent(db, app.request_id, en("{name} took a step back: a maintainer decides", { name: person.name }), person.id);
  return done();
}

// ---- lists ---------------------------------------------------------------------

// The Apps area: every app with an item, the ones being decided first
export async function listApps(db, { all = false } = {}) {
  return (await db.prepare(`SELECT a.*, r.title, (SELECT COUNT(*) FROM comments c WHERE c.request_id = a.request_id AND c.hidden = 0) AS comments
    FROM apps a LEFT JOIN requests r ON r.id = a.request_id WHERE ${all ? "1" : "a.request_id IS NOT NULL AND r.status NOT IN ('hidden', 'draft', 'closed') AND a.state NOT IN ('withdrawn', 'refused') AND NOT (a.state = 'flagged' AND a.back_state = 'withdrawn')"}
    ORDER BY CASE a.state WHEN 'flagged' THEN 0 WHEN 'review' THEN 1 WHEN 'waiting' THEN 2 WHEN 'approved' THEN 3 WHEN 'stopped' THEN 4 WHEN 'published' THEN 5 ELSE 6 END, a.updated_at DESC LIMIT 300`).all()).results;
}
// Both outcomes of a review need an owner decision.
export const flaggedApps = async db => (await db.prepare("SELECT * FROM apps WHERE state IN ('flagged','waiting') ORDER BY updated_at LIMIT 100").all()).results;
export const flaggedCount = async db => (await db.prepare("SELECT COUNT(*) AS n FROM apps WHERE state IN ('flagged','waiting')").first()).n;
