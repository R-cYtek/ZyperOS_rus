// A watch on the numbers that triggers keep on an item (votes_n and step_at,
// migrations/0043). Once a day the timer compares a part of the items with
// what their votes and events say. A difference is not mended here: a trigger
// missed a way to write, and a number that is quietly right again would hide
// it. It is kept in settings, the Control Room shows it as an alarm, and a
// maintainer's tool counts again (recount, src/mcp/writes.js).
import { getSetting, putSetting } from "./db.js";

export const CHECKED = "kept_checked";
const LATE = 60000;
// How many items a day: the whole Board of today in 6 days
export const PART = 60;
export const wrongIn = value => { try { return JSON.parse(value).wrong || []; } catch { return []; } };

// An item's kept numbers, and the same from its tables: last is its newest
// event in another step, first its oldest one in this step since then
const read = async (db, where, ...b) => (await db.prepare(`SELECT p.*, (SELECT MIN(e.created_at) FROM events e WHERE e.request_id = p.id AND e.step = p.status AND e.created_at >= p.last) AS first
  FROM (SELECT r.id, r.status, r.votes_n, r.step_at, (SELECT n FROM vote_counts WHERE request_id = r.id) AS votes,
    COALESCE((SELECT MAX(x.created_at) FROM events x WHERE x.request_id = r.id AND x.step IS NOT r.status), 0) AS last FROM requests r WHERE ${where}) p`).bind(...b).all()).results;
// The step's date is the change itself, so it is after every event of the
// step before and no later than the first of this one (a minute for the time
// between two writes). With no event in the step there is nothing to say
const judge = rows => rows.flatMap(r => [
  ...(r.votes_n !== r.votes ? [{ id: r.id, what: "votes", kept: r.votes_n, counted: r.votes }] : []),
  ...(r.step_at == null || (r.first != null && ((r.step_at <= r.last && r.first > r.last) || r.step_at > r.first + LATE)) ? [{ id: r.id, what: "step", kept: r.step_at, counted: r.first }] : []),
]);

// The next items, and again those that were wrong, so an alarm ends when its
// item is right. Just after countSeasoned (src/trust.js), so no vote is due
export async function checkKept(db) {
  const value = await getSetting(db, CHECKED);
  let after = 0;
  try { after = Number(JSON.parse(value).after) || 0; } catch {}
  const again = [...new Set(wrongIn(value).map(w => w.id))].slice(0, PART), part = await read(db, "r.id > ? ORDER BY r.id LIMIT ?", after, PART), seen = new Set(part.map(r => r.id));
  const rows = [...part, ...await read(db, `r.id IN (${again.filter(id => !seen.has(id)).join(",")})`)], wrong = judge(rows);
  await putSetting(db, CHECKED, JSON.stringify({ after: part.length < PART ? 0 : part.at(-1).id, wrong }));
  return wrong;
}

// Count again for one item, or for all, and say what was wrong
export async function recount(db, id = null) {
  const rows = await (id ? read(db, "r.id = ?", id) : read(db, "1")), wrong = judge(rows);
  if (id && !rows.length) return { error: `No item #${id}.` };
  const steps = wrong.map(w => (w.what === "votes" ? db.prepare("UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id = ?").bind(w.id)
    : db.prepare("UPDATE requests SET step_at = COALESCE(?, updated_at) WHERE id = ?").bind(w.counted, w.id)));
  for (let i = 0; i < steps.length; i += 100) await db.batch(steps.slice(i, i + 100));
  const value = await getSetting(db, CHECKED), left = wrongIn(value).filter(w => id && w.id !== id);
  if (value) await putSetting(db, CHECKED, JSON.stringify({ ...JSON.parse(value), wrong: left }));
  return { items: rows.length, mended: wrong };
}
