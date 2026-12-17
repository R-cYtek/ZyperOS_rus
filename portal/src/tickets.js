// Logs from a handheld's Report a Bug, sent with Wi-Fi on and no sign-in:
// the Download logs file (.tar.gz) and nothing else, read through the same
// checks as any log; 5 an hour and 20 a day from one address; 500 waiting at
// most. The answer is a ticket the QR code carries; the report sent with it
// takes the logs as the reporter's own, once, within the hour.
import { now, addEvent } from "./db.js";
import { randomToken, sha256 } from "./auth/session.js";
import { archiveProblem } from "./scrub.js";

const MAX = 10 * 1024 * 1024, HOUR = 3600000, PER_HOUR = 5, PER_DAY = 20, WAITING = 500;
const ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";
export const TICKET = /^[a-z2-9]{10}$/;
const text = (status, body) => new Response(body + "\n", { status, headers: { "content-type": "text/plain; charset=utf-8", "x-board": "1" } });

export async function postTicket(req, env) {
  const len = Number(req.headers.get("content-length") || 0);
  if (len > MAX) return text(413, "Logs can be 10 MB at most.");
  const ip = await sha256("ticket:" + (req.headers.get("CF-Connecting-IP") || "unknown"));
  const t = now();
  const c = await env.DB.prepare(`SELECT (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?2) AS hour,
    (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?3) AS day, (SELECT COUNT(*) FROM tickets WHERE request_id IS NULL) AS waiting`)
    .bind(ip, t - HOUR, t - 24 * HOUR).first();
  if (c.hour >= PER_HOUR || c.day >= PER_DAY) return text(429, "Too many logs from here. Try again later.");
  if (c.waiting >= WAITING) return text(503, "The Board is busy. Try again later.");
  const bytes = new Uint8Array(await req.arrayBuffer());
  if (bytes.length > MAX) return text(413, "Logs can be 10 MB at most.");
  if (bytes[0] !== 0x1f || bytes[1] !== 0x8b) return text(400, "Send the Download logs file (.tar.gz).");
  const bad = await archiveProblem(bytes, "zyperos-logs.tar.gz");
  if (bad) return text(400, bad);
  const id = Array.from(crypto.getRandomValues(new Uint8Array(10)), b => ALPHABET[b % ALPHABET.length]).join("");
  const key = `t/${id}-${randomToken(8)}.tar.gz`;
  await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: "application/octet-stream" } });
  await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES (?, ?, ?, ?, ?)").bind(id, key, bytes.length, ip, t).run();
  return text(201, id);
}

// The new report takes the ticket's logs: claimed in one statement, so twice is never
export async function claimTicket(env, ticket, requestId, personId) {
  if (!TICKET.test(String(ticket || ""))) return false;
  const row = await env.DB.prepare("UPDATE tickets SET request_id = ? WHERE id = ? AND request_id IS NULL AND created_at > ? RETURNING key, size")
    .bind(requestId, ticket, now() - HOUR).first();
  if (!row) return false;
  const o = await env.MEDIA.get(row.key);
  if (!o) return false;
  const key = `l/${requestId}/${randomToken(12)}-zyperos-logs.tar.gz`;
  await env.MEDIA.put(key, await o.arrayBuffer(), { httpMetadata: { contentType: "application/octet-stream" } });
  await env.MEDIA.delete(row.key);
  await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) VALUES (?, ?, ?, 'application/octet-stream', ?, 100, 'log', 'zyperos-logs.tar.gz', ?)")
    .bind(key, requestId, personId, row.size, now()).run();
  await addEvent(env.DB, requestId, "Logs came from the handheld", personId);
  return true;
}

// Daily: tickets nobody claimed within the hour go, with their logs
export async function expireTickets(env, t = now()) {
  const old = (await env.DB.prepare("SELECT id, key FROM tickets WHERE request_id IS NULL AND created_at < ?").bind(t - HOUR).all()).results;
  for (const r of old) { await env.MEDIA.delete(r.key); await env.DB.prepare("DELETE FROM tickets WHERE id = ?").bind(r.id).run(); }
}
