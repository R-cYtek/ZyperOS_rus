// "For you", the Control Room's first lane: one row for each thing that waits
// for the maintainer who looks. This file gathers the rows and puts them in
// order; the words and the buttons are src/pages/for-you.js.
//
// A row is there while its source has it, and goes when the source does not.
// Only a decision is a record made for this lane (src/decisions.js). The
// sources:
// - decision: what a session of theirs asked them, with its answers. It stays,
//   quiet, once it is answered, until the day after it is done. Quiet rows
//   wait for nobody, so the page has them in a fold of their own.
// - pull: a contributor's pull request that waits for us (waitsOf in
//   src/github.js), one row for each pull request. One that this maintainer
//   said "Not yet" to (src/pull-holds.js) is quiet while that counts, and
//   after it the row says why it is back: "new", "out", "old", "unsent" or
//   "undone". While a reply about it waits for its answer, and until that
//   reply went out, the two are one row, the decision's, with the older wait
//   (r.pull).
// - session: an open question of a coding session on this maintainer's own
//   machine, or one that stopped after a step was refused (src/machines.js), when it did not post it as a decision. Level
//   3: only its session takes the answer. After a minute: a permission that
//   is given at once is no row. What it posted as a decision does not wait.
// - draft: the Board changes of this maintainer's tools that wait for an OK,
//   one row for each item, the boxes of /board/inbox/sessions.
// - post: a new post that is ready for a maintainer, one row for each, with
//   every answer to it. A draft on it is in its row, not a row of its own.
// - close: a reporter's ask to close an item that others share.
// - claim: somebody's ask to work on an item whose design is agreed.
// - prlink: a contributor's pull request with no Board item.
// - report: a test report without logs of its build that ZyperBot did not count
//   (src/reports-bot.js). It is the coordinator's, and stays with it.
// - publish: the posts moved from Discord and GitHub that are not published
//   yet (src/imports.js), one row with their count.
// - alarm: an alarm that is on, whose last note asks this maintainer by name.
//
// A maintainer can have a coordinator: one long-running session that runs
// their other sessions. Their machine says which, and when it last had that
// duty (src/machines.js). While it is on duty the routine rows wait with it
// first (with: "coordinator"), and the rest with the maintainer (with: "you"):
// - a decision and an alarm's note, which are how a row is put to them;
// - a session that asks for a permission or shows a form, which only a person
//   at the machine can answer;
// - the coordinator's own session;
// - a row that waited longer than UP_MS, with up: true.
// With no coordinator on duty every row is the maintainer's, but for a test
// report: it is the coordinator's to check, on duty or not, for as long as it takes.
//
// Some rows wait for any maintainer, not for one (SHARED). A maintainer can
// pick "Only mine": then such a row is in their lane only when it is about
// them (isMine), and else it is apart, which their lane leaves out. No
// row may be in nobody's lane, so the pick is taken, and counts, only while
// another maintainer has everything, and a pull request that another
// maintainer said "Not yet" to, which is quiet for that one, is left out for
// nobody. The pick is about the lane alone: a coordinator's list
// (coordinator_rows) has the same rows with it and without it.
//
// A new post whose reporter was asked something waits for the reporter
// (statesOf in src/zyperbot-queue.js), so it is in neither list until the
// answer, or for the days that a reporter has. A draft on it is a step that
// waits for an OK now, so that is a row meanwhile.
import { waitingDrafts, boxesOf } from "./mcp/drafts.js";
import { decisionsOf, prOf, LATER } from "./decisions.js";
import { lapsed } from "./pull-holds.js";
import { waitsFor, ALARM } from "./control-room.js";
import { asker } from "./decisions.js";
import { currentPerson } from "./auth/session.js";
import { roleSince } from "./auth/oauth.js";
import { done, redirect } from "./http.js";
import { notFound } from "./pages/layout.js";

// Who waits, the first thing the order goes by: a contributor, then what
// holds the line, then the rest. Inside each the oldest is first.
export const RANK = { contributor: 0, line: 1, rest: 2 };
export const RANKS = Object.keys(RANK);
// The alarms with the same limit as a red lamp, and a red lamp is what the
// page calls a line that is held. The others are red or amber beside a line
// that moves
const HOLDS = ["queue", "held", "gates"];
// A coordinator is on duty for this long after its last beat, so a restart of
// the machine or of its watch moves no row
export const DUTY_MS = 90 * 60000;
// A row waits with the coordinator for this long at most (a test report: any time)
export const UP_MS = 24 * 3600000;
const ROUTINE = ["draft", "post", "close", "pull", "session", "claim", "prlink", "publish"];
// What a session waits for that nobody can answer from another session
const IN_PERSON = ["permission", "form"];

// What waits for any maintainer
const SHARED = ["pull", "post", "close", "claim", "prlink", "report", "publish"];
// Whether a shared row is this maintainer's: it is about an item they work on
// or that a draft of theirs is on, or a pull request that such a draft names,
// or they said Not yet to it, which promises that it comes back to them. Also
// one that another maintainer's Not yet counts for (r.away): it waits in no
// list of that one, who may be the only one with everything.
// theirs: { ids, prs }, from theirsOf
const isMine = (r, theirs) => !!(r.hold || r.box || r.away) || (r.kind === "pull" ? theirs.prs.has(r.pr) : r.kind === "prlink" ? theirs.prs.has(r.link.number)
  : r.kind === "close" ? theirs.ids.has(r.ask.id) : r.kind === "claim" && theirs.ids.has(r.claim.id));
// The items that are this maintainer's and the pull requests of those: the
// ones they work on, and what a waiting draft of theirs would change
function theirsOf(me, items, drafts) {
  const ids = new Set(items.filter(it => it.who.includes(me.id)).map(it => it.id)), prs = new Set();
  for (const d of drafts) {
    if (d.request_id) ids.add(d.request_id);
    if (["link_pr", "unlink_pr"].includes(d.tool)) prs.add(Number(JSON.parse(d.args).number));
  }
  for (const it of items) if (ids.has(it.id)) for (const p of it.prs) prs.add(p.n);
  return { ids, prs };
}

// SQL: another maintainer than ?1 has everything. A role that was not asked
// again since ?2 (roleSince) is no proof that they still are one: they may have
// lost it, and have not been here to find out. The roles first, so only a
// maintainer's account is looked up, not everyone's
const OTHER_HAS_ALL = `EXISTS (SELECT 1 FROM role_cache rc CROSS JOIN identities i ON i.provider = 'github' AND i.provider_id = rc.github_id CROSS JOIN people o ON o.id = i.person_id
  WHERE rc.role = 'maint' AND rc.checked_at > ?2 AND o.id <> ?1 AND o.only_mine = 0 AND o.blocked = 0 AND o.deleted_at IS NULL)`;
// SQL: 1 when ?1 has Only mine and it counts, by the roles as they are since
// ?2. For the lane, and for the short string that an open page asks for
// (stamp in src/control-room.js), so a pick that ends by itself, with no
// change to any row, turns an open page too
export const ONLY_MINE = `(SELECT 1 FROM people WHERE id = ?1 AND only_mine = 1 AND ${OTHER_HAS_ALL})`;
// The pick, from the person's own page only. The rule is in the statement, so
// of two maintainers who pick it at once one is refused
export async function pickLane(req, env) {
  const p = await asker(req, env), to = "/board/control-room";
  if (!p) return (await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(to));
  const show = (await req.formData()).get("show");
  if (show === "all") await env.DB.prepare("UPDATE people SET only_mine = 0 WHERE id = ?").bind(p.id).run();
  else if (show !== "mine" || !(await env.DB.prepare(`UPDATE people SET only_mine = 1 WHERE id = ?1 AND ${OTHER_HAS_ALL} RETURNING id`).bind(p.id, roleSince()).first())) return done(to, "not-only-mine");
  return redirect(to);
}

// This maintainer's coordinator on duty now, or null: the newest beat that one
// of their own machines told, silent or not
export function dutyOf(me, machines, t) {
  const c = machines.filter(m => m.person_id === me.id && m.state && m.state.coordinator).map(m => m.state.coordinator).sort((a, b) => Date.parse(b.beat) - Date.parse(a.beat))[0];
  const until = c ? Date.parse(c.beat) + DUTY_MS : 0;
  return until >= t ? { session: c.session, host: c.host, until } : null;
}

// +r.status: found by the few asks (requests_close_ask), not by every open item
export async function forYouSources(env, person, t) {
  const [drafts, closes, decisions, links, only] = await Promise.all([
    waitingDrafts(env.DB, person.id),
    env.DB.prepare(`SELECT r.id, r.kind, r.title, r.close_ask, r.close_ask_note, r.close_ask_at, COALESCE(p.name, r.origin_name) AS name FROM requests r LEFT JOIN people p ON p.id = r.person_id
      WHERE r.close_ask IS NOT NULL AND +r.status IN ('new', 'accepted', 'progress')`).all(),
    decisionsOf(env, person, t),
    // A few rows, and no count of changes tells of them (migrations/0043)
    env.DB.prepare("SELECT number, title, url, author_login, state, created_at FROM unlinked_prs WHERE dismissed = 0 ORDER BY created_at, number").all(),
    env.DB.prepare(`SELECT ${ONLY_MINE} AS m`).bind(person.id, roleSince(t)).first(),
  ]);
  return { drafts, closes: closes.results, decisions, links: links.results, onlyMine: !!only.m };
}

// What a note asks of this person: "needs <their first name>: the decision",
// or with their GitHub login. "" when it asks nothing of them
export function asksFor(note, person) {
  const said = String(note || "").trim();
  for (const name of [String(person.name || "").trim().split(/\s+/)[0], person.login]) {
    const start = `needs ${name}`;
    if (!name || said.slice(0, start.length).toLowerCase() !== start.toLowerCase()) continue;
    const rest = said.slice(start.length);
    if (/^[\p{L}\p{N}_-]/u.test(rest)) continue;
    return /^\s*[:,.]?\s+\S/.test(rest) ? rest.replace(/^[\s:,.]+/, "") : said;
  }
  return "";
}

// The rows that wait for the maintainer now, and not with their coordinator: the
// lane's count, and the bar's
export const waitsForYou = rows => rows.filter(r => r.with === "you" && !r.quiet);

// Whether a reply is still between its question and its place on GitHub: it waits
// for the answer, or its answer sends it and the read of GitHub (read) is from
// before it went out. One that is not sent, or of which the pull request was put
// off (its own row says that), is not
const replies = (d, read) => d.kind === "reply" && (["open", "noted"].includes(d.now) || (["answered", "work"].includes(d.now) || (d.now === "done" && read <= d.closed_at && d.answer !== LATER.key)) && [LATER.key, d.answers.find(a => a.key !== LATER.key).key].includes(d.answer));
// The rows of one snapshot, in the lane's order. All of it is what line() in
// src/control-room.js has already: theirs (what contributors wait for), the
// alarms with their notes, the sessions, the trains that wait, the open pull
// requests, the open items, the posts that are ready for review
// ({ id, at, kind, title, hh, silent }),
// the coordinator on duty (dutyOf), and everyone's holds (src/pull-holds.js)
// final: the newest release; read: when GitHub was read, env: whose repository it is
export function forYou({ now: t, me, duty, sources, holds, items, posts, theirs, alarms, notes, sessions, trains, prs, machines, final = null, read = 0, env = {} }) {
  const rows = [];
  // Rank: a contributor waits, by what the source is
  for (const w of theirs) {
    const row = rows.find(r => r.pr === w.pr) || rows[rows.push({ id: `pr-${w.pr}`, kind: "pull", rank: RANK.contributor, since: w.since, last: w.last, did: w.did, pr: w.pr, title: w.title, author: w.author, waits: [] }) - 1];
    row.waits.push({ what: w.waits_for, since: w.since });
    row.since = Math.min(row.since, w.since);
    if (w.last > row.last) Object.assign(row, { last: w.last, did: w.did });
  }
  for (const r of rows) {
    // One that counts, or the newest, which says why it does not
    const own = holds.filter(h => h.person_id === me.id && h.pr === r.pr), hold = own.find(h => !lapsed(h, r.last, t, final)) || own[0], back = hold && lapsed(hold, r.last, t, final);
    if (hold) Object.assign(r, { hold, ...(back ? { back } : { quiet: true }) });
    if (holds.some(h => h.person_id !== me.id && h.pr === r.pr && !lapsed(h, r.last, t, final))) r.away = true;
  }
  // Rank: a contributor's when the session's branch is their pull request;
  // the line's when a train that waits is behind one of the session's jobs,
  // as the build queue says it (held_by); else the rest
  const mine = new Set(machines.filter(m => m.person_id === me.id).map(m => m.id)), outside = new Set(prs.filter(p => p.outside).map(p => p.n));
  const behind = new Set(trains.filter(r => r.state === "waiting" && r.held_by && r.held_by.session).map(r => r.held_by.session));
  const rankOf = s => (outside.has(s.pr) ? RANK.contributor : behind.has(s.host || s.session) ? RANK.line : RANK.rest);
  // What a session posted as a decision is that row, and the session's own
  // wait for it is no second one. Its wait for something else still is: a
  // permission, or a question that came after the answer
  const asks = new Set();
  for (const d of sources.decisions) {
    const s = d.session && sessions.find(s => mine.has(s.machine) && (s.host === d.session || s.session === d.session));
    if (s && s.state === "waits" && s.why === "answer" && (d.now === "open" || (["answered", "noted"].includes(d.now) && s.since <= d.answered_at))) asks.add(s);
    const row = { id: `decision-${d.id}`, kind: "decision", rank: s && !d.closed_at ? Math.min(d.rank, rankOf(s)) : d.rank, since: d.since, decision: d, session: s || null, quiet: d.now !== "open" };
    // The pull request that this reply is about
    const at = replies(d, read) ? rows.findIndex(r => r.kind === "pull" && r.pr === prOf(d.url, env)) : -1, pull = at < 0 ? null : rows.splice(at, 1)[0];
    rows.push(pull ? { ...row, pull, rank: Math.min(row.rank, pull.rank), since: Math.min(row.since, pull.since), ...(row.quiet || !pull.back ? {} : { hold: pull.hold, back: pull.back }) } : row);
  }
  for (const s of sessions) if (waitsFor(s, t, ALARM.rowMin) && mine.has(s.machine) && !asks.has(s))
    rows.push({ id: `session-${s.session}`, kind: "session", rank: rankOf(s), since: s.since, session: s });
  // Rank: the rest. A draft, a post and a close ask are about an item, and
  // the Board does not know that a contributor or a train waits for one
  const boxes = boxesOf(sources.drafts);
  for (const p of posts) rows.push({ id: `post-${p.id}`, kind: "post", rank: RANK.rest, since: p.at, post: p, box: boxes.find(b => b.id === p.id) || null });
  for (const b of boxes) if (!posts.some(p => p.id === b.id)) rows.push({ id: b.id ? `item-${b.id}` : `draft-${b.drafts[0].id}`, kind: "draft", rank: RANK.rest, since: Math.min(...b.drafts.map(d => d.created_at)), box: b });
  // Rank: a contributor waits, to start or to have their work seen
  for (const it of items) if (it.ask) rows.push({ id: `claim-${it.id}`, kind: "claim", rank: RANK.contributor, since: it.ask.at, claim: { id: it.id, title: it.title, names: it.ask.names } });
  for (const u of sources.links) rows.push({ id: `prlink-${u.number}`, kind: "prlink", rank: RANK.contributor, since: u.created_at, link: u });
  for (const x of sources.reports) rows.push({ id: `report-${x.id}`, kind: "report", rank: RANK.rest, since: x.at, report: x });
  if (sources.imports.n) rows.push({ id: "publish", kind: "publish", rank: RANK.rest, since: sources.imports.since, n: sources.imports.n });
  for (const c of sources.closes) rows.push({ id: `close-${c.id}`, kind: "close", rank: RANK.rest, since: c.close_ask_at, ask: c });
  // Rank: by the alarm. "contributors" is a contributor who waits, one with
  // a red lamp's own limit holds the line, any other is the rest
  for (const a of alarms) {
    const says = a.on && asksFor(a.note, me);
    if (says) rows.push({ id: `alarm-${a.key}`, kind: "alarm", rank: a.key === "contributors" ? RANK.contributor : HOLDS.includes(a.key) ? RANK.line : RANK.rest, since: a.note_at, alarm: a, says, by: (notes.find(n => n.key === a.key && n.at === a.note_at) || {}).via || "" });
  }
  const own = s => (duty.host && s.host === duty.host) || s.session === duty.session;
  const routine = r => !!duty && !r.quiet && ROUTINE.includes(r.kind) && !(r.kind === "session" && (IN_PERSON.includes(r.session.why) || own(r.session)));
  const theirOwn = sources.onlyMine ? theirsOf(me, items, sources.drafts) : null, others = r => !!theirOwn && SHARED.includes(r.kind) && !isMine(r, theirOwn);
  return rows.map(r => (others(r) ? { ...r, apart: true } : r)).map(r => (r.kind === "report" ? { ...r, with: "coordinator" } : !routine(r) ? { ...r, with: "you" } : t - r.since > UP_MS ? { ...r, with: "you", up: true } : { ...r, with: "coordinator" })).sort((a, b) => a.rank - b.rank || a.since - b.since);
}
