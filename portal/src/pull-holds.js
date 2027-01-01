// "Not yet": a maintainer's answer to a contributor's pull request that waits
// for us, in the Control Room's For you lane (src/for-you.js). It changes
// nothing on GitHub: it takes the row out of that one maintainer's lists until
// there is something new to look at, for HOLD_MS at most. While anyone's counts,
// the alarm Contributors wait, which is one for the whole Board, does not count
// that pull request either: somebody here decided about it.
//
// The rules, each kept by the statement that writes it:
// 1. Only the person's own browser says it or takes it back, as for a decision
//    (asker in src/decisions.js). A tool reads it, and never writes it.
// 2. It is about what the page showed: seen is the time of the read of GitHub
//    that the row was drawn from. What the contributor did after that time is
//    new, also when it came before the answer.
// 3. Only a pull request that waits now can be held, and one that is held
//    already is not held again.
//
// "Send it and put it away", an answer to a reply about the pull request
// (src/decisions.js), is one too, kept in that decision: it counts while the
// answer does, until the version it names is out (until), however long that
// is, or until the contributor does something new.
import { now } from "./db.js";
import { asker, lines, prOf, stateOf, LIMITS } from "./decisions.js";
import { cmpVersion } from "./plans.js";
import { keptGithub, newestOf, STATE_KEY } from "./github.js";
import { done, redirect } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { notFound } from "./pages/layout.js";

const DAY = 86400000;
export const HOLD_MS = 14 * DAY;
const KEEP_MS = 90 * DAY;

// Everyone's: a few rows, one for each open pull request that somebody said it
// to, and those of the decisions, the newest first. Every page of the Control
// Room and the alarms read this, so a row that is not whole is passed by
export async function allHolds(db, env = {}, t = now()) {
  const [said, put] = await db.batch([db.prepare("SELECT person_id, pr, note, seen, at, undone FROM pull_holds"),
    db.prepare("SELECT id, person_id, url, later, state, answer, answer_note, answered_at, seen FROM decisions WHERE held = 1 AND answer = 'later' AND later IS NOT NULL AND state NOT IN ('open', 'withdrawn')")]);
  return [...said.results, ...put.results.map(d => ({ person_id: d.person_id, pr: prOf(d.url, env), note: d.answer_note, seen: d.seen, at: d.answered_at, undone: 0, decision: d.id, until: JSON.parse(d.later).after, over: stateOf(d, t) === "expired" ? "unsent" : "" }))].sort((a, b) => b.at - a.at);
}
// Why a hold counts no more: "undone", "unsent" (no session took the answer
// that it is part of), "new", "out" (the version it waited for), "old", or ""
// while it does. final: the newest release
export const lapsed = (h, newest, t, final) => (h.undone ? "undone" : h.over ? h.over : newest > h.seen ? "new" : h.until ? (final && cmpVersion(final, h.until) >= 0 ? "out" : "") : t - h.at >= HOLD_MS ? "old" : "");

// Each write takes the highest id, which is part of the page's stamp
const NEXT = "(SELECT COALESCE(MAX(id), 0) + 1 FROM pull_holds)";
const BACK = "/board/control-room", back = (n, said) => done(`${BACK}?row=pr-${n}`, said);
const away = async (req, env) => ((await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(BACK)));
export async function holdPage(req, env, n) {
  const p = await asker(req, env);
  if (!p) return away(req, env);
  const f = await req.formData(), seen = Number(f.get("seen")), note = lines(f.get("thoughts") ?? "") || null, t = now();
  if (note && note.length > LIMITS.thoughts) return back(n, "not-long");
  const gh = await keptGithub(env), pr = gh && gh.open.find(x => x.n === n);
  if (!pr || !(pr.waits || []).length) return back(n, "not-waiting");
  const newest = newestOf(pr.waits);
  if (!Number.isInteger(seen) || seen > t || newest > seen) return back(n, "not-same");
  const r = await env.DB.prepare(`INSERT INTO pull_holds (id, person_id, pr, note, seen, at) VALUES (${NEXT}, ?1, ?2, ?3, ?4, ?5)
    ON CONFLICT (person_id, pr) DO UPDATE SET id = excluded.id, note = excluded.note, seen = excluded.seen, at = excluded.at, undone = 0 WHERE pull_holds.undone = 1 OR pull_holds.seen < ?6 OR pull_holds.at <= ?7 RETURNING pr`).bind(p.id, n, note, seen, t, newest, t - HOLD_MS).first();
  return back(n, r ? "held" : "not-waiting");
}
export async function unholdPage(req, env, n) {
  const p = await asker(req, env);
  if (!p) return away(req, env);
  const db = env.DB, t = now(), r = await db.prepare(`UPDATE pull_holds SET id = ${NEXT}, undone = 1 WHERE person_id = ? AND pr = ? AND undone = 0 RETURNING pr`).bind(p.id, n).first();
  // One that an answer made: the reply went out, and the pull request comes back
  const put = (await db.prepare("SELECT id, url FROM decisions WHERE person_id = ? AND held = 1").bind(p.id).all()).results.filter(d => prOf(d.url, env) === n);
  for (const d of put) await db.batch([db.prepare("UPDATE decisions SET held = 0, seen = NULL WHERE id = ? AND held = 1").bind(d.id),
    db.prepare("INSERT INTO decision_steps (decision_id, person_id, step, via, version, created_at) SELECT id, person_id, 'undo', 'browser', version, ? FROM decisions WHERE id = ? AND changes() = 1").bind(t, d.id)]);
  return back(n, r || put.length ? "undone" : "not-same");
}

// Once a day: the holds of pull requests that are open no more, by the kept
// read of GitHub, and those that nobody needs
export const dropOldHolds = (db, t = now()) => db.batch([
  db.prepare("DELETE FROM pull_holds WHERE at < ?").bind(t - KEEP_MS),
  db.prepare(`DELETE FROM pull_holds WHERE (SELECT json_type(value, '$.open') FROM settings WHERE key = ?1) = 'array'
    AND pr NOT IN (SELECT json_extract(o.value, '$.n') FROM settings s, json_each(s.value, '$.open') o WHERE s.key = ?1)`).bind(STATE_KEY),
]);
