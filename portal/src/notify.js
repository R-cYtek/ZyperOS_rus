// Updates: what a person hears when something they care about moves. Each
// becomes a row (the bell lists them); delivery by email or Discord follows.
import { now } from "./db.js";

// to: 'reporter' | 'followers' | 'claimers' | a person id | an array of those.
// The person whose action it was is not told about it.
export async function notify(env, ctx, requestId, text, { to = "followers", actor = 0 } = {}) {
  const db = env.DB, ids = new Set();
  for (const t of [].concat(to)) {
    let rows = [];
    if (t === "reporter") rows = (await db.prepare("SELECT person_id AS id FROM requests WHERE id = ? AND person_id IS NOT NULL").bind(requestId).all()).results;
    else if (t === "followers") rows = (await db.prepare("SELECT person_id AS id FROM follows WHERE request_id = ?").bind(requestId).all()).results;
    else if (t === "claimers") rows = (await db.prepare("SELECT person_id AS id FROM claim_people WHERE request_id = ?").bind(requestId).all()).results;
    else if (typeof t === "number") rows = [{ id: t }];
    rows.forEach(r => ids.add(r.id));
  }
  ids.delete(actor);
  if (!ids.size) return [];
  const t = now();
  await db.batch([...ids].map(id => db.prepare("INSERT INTO updates (person_id, request_id, text, created_at) SELECT ?, ?, ?, ? FROM people WHERE id = ? AND deleted_at IS NULL")
    .bind(id, requestId, text, t, id)));
  if (env.deliver) ctx.waitUntil(env.deliver(env, [...ids]));
  return [...ids];
}
