// Zyper on Discord: the rank and season roles, and shout-outs for big
// moments. Nothing here may stop the Board: every call is best-effort.
import { now } from "./db.js";

// A shout-out waits in shouts until it goes; one for each (kind, ref)
export async function queueShout(env, ctx, personId, kind, ref, text) {
  await env.DB.prepare("INSERT OR IGNORE INTO shouts (person_id, kind, ref, text, created_at) VALUES (?, ?, ?, ?, ?)")
    .bind(personId, kind, `${personId}:${ref}`, text, now()).run();
}

export async function syncRole(env, ctx, personId) {}
