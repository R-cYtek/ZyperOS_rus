// Sessions: a random token in the zb_s cookie; the database keeps only its
// SHA-256, so a copy of the database signs nobody in.
import { cookies, setCookie } from "../http.js";
import { now } from "../db.js";

const DAYS_90 = 90 * 24 * 3600;
const b64url = bytes => btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
export const randomToken = (n = 32) => b64url(crypto.getRandomValues(new Uint8Array(n)));
export async function sha256(s) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  return [...new Uint8Array(d)].map(b => b.toString(16).padStart(2, "0")).join("");
}

export async function startSession(env, personId) {
  const token = randomToken();
  await env.DB.prepare("INSERT INTO sessions (token_hash, person_id, expires_at) VALUES (?, ?, ?)")
    .bind(await sha256(token), personId, now() + DAYS_90 * 1000).run();
  return setCookie("zb_s", token, { maxAge: DAYS_90 });
}

export async function endSession(req, env) {
  const t = cookies(req).zb_s;
  if (t) await env.DB.prepare("DELETE FROM sessions WHERE token_hash = ?").bind(await sha256(t)).run();
  return setCookie("zb_s", "", { maxAge: 0 });
}

// The signed-in person, with roles: 'dev' for a GitHub sign-in, 'maint' for
// one with write access to the repository (role_cache, kept by oauth.js)
export async function currentPerson(req, env) {
  const t = cookies(req).zb_s;
  if (!t) return null;
  const p = await env.DB.prepare(`SELECT p.id, p.name, p.email, p.created_at, p.discord_created_at, p.blocked, p.notify,
        (SELECT i.login FROM identities i WHERE i.person_id = p.id AND i.provider = 'github') AS github,
        (SELECT rc.role FROM identities i JOIN role_cache rc ON rc.login = i.login WHERE i.person_id = p.id AND i.provider = 'github') AS role
      FROM sessions s JOIN people p ON p.id = s.person_id
      WHERE s.token_hash = ? AND s.expires_at > ? AND p.deleted_at IS NULL`).bind(await sha256(t), now()).first();
  if (!p) return null;
  const roles = new Set();
  if (p.github) roles.add("dev");
  if (p.role === "maint") roles.add("maint");
  return { ...p, roles };
}

// Only paths of the Board itself: never a way to send someone elsewhere
export function safeReturn(v) {
  return typeof v === "string" && /^\/board(?:[/?#]|$)/.test(v) && !v.includes("//") && !v.includes("\\") ? v : "/board";
}
