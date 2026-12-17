// Claims: who works on a request. Activity (a PR, a developer comment,
// "Still on it") keeps a claim; 14 days without any ends it.
import { now } from "./db.js";

// Activity by someone on the claim, or by anyone when personId is null (a PR)
export async function touch(db, requestId, personId = null) {
  const on = personId == null ? true : await db.prepare("SELECT 1 FROM claim_people WHERE request_id = ? AND person_id = ?").bind(requestId, personId).first();
  if (on) await db.prepare("UPDATE claims SET last_activity = ?, warned = 0 WHERE request_id = ?").bind(now(), requestId).run();
}
