// Sign in with Discord (people) or GitHub (developers). A second method can
// be added from the profile; when that method already has a person of its
// own, the two people become one.
import { gate } from "./email.js";
import { zyper } from "../pages/zyper.js";
import { html, redirect, cookies, setCookie } from "../http.js";
import { now, identity, addIdentity, createPerson } from "../db.js";
import { randomToken, startSession, currentPerson, safeReturn } from "./session.js";
import { page } from "../pages/layout.js";
import { refreshSeasoned, keepJoined } from "../trust.js";
import { syncRole, refreshMod } from "../discord.js";
import { giveFounding } from "../founding.js";

// A Discord id holds the moment the account was made
export const discordCreatedAt = id => Number((BigInt(id) >> 22n) + 1420070400000n);

const PROVIDERS = {
  discord: {
    authorize: (env, state, cb) => "https://discord.com/oauth2/authorize?" + new URLSearchParams({ client_id: env.DISCORD_CLIENT_ID, redirect_uri: cb, response_type: "code", scope: "identify", state, prompt: "none" }),
    async user(env, code, cb) {
      const t = await (await fetch("https://discord.com/api/oauth2/token", { method: "POST", headers: { "content-type": "application/x-www-form-urlencoded" },
        body: new URLSearchParams({ client_id: env.DISCORD_CLIENT_ID, client_secret: env.DISCORD_CLIENT_SECRET, grant_type: "authorization_code", code, redirect_uri: cb }) })).json();
      if (!t.access_token) return null;
      const u = await (await fetch("https://discord.com/api/users/@me", { headers: { Authorization: "Bearer " + t.access_token } })).json();
      return u && u.id ? { id: String(u.id), login: u.username, name: u.global_name || u.username, discordCreatedAt: discordCreatedAt(u.id) } : null;
    },
  },
  github: {
    authorize: (env, state, cb) => "https://github.com/login/oauth/authorize?" + new URLSearchParams({ client_id: env.GITHUB_CLIENT_ID, redirect_uri: cb, scope: "read:user user:email", state, allow_signup: "true" }),
    async user(env, code, cb) {
      const t = await (await fetch("https://github.com/login/oauth/access_token", { method: "POST", headers: { Accept: "application/json", "content-type": "application/json" },
        body: JSON.stringify({ client_id: env.GITHUB_CLIENT_ID, client_secret: env.GITHUB_CLIENT_SECRET, code, redirect_uri: cb }) })).json();
      if (!t.access_token) return null;
      const h = { Authorization: "Bearer " + t.access_token, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" };
      const u = await (await fetch("https://api.github.com/user", { headers: h })).json();
      if (!u || !u.login) return null;
      let email = null;
      try { const es = await (await fetch("https://api.github.com/user/emails", { headers: h })).json(); const e = es.find(x => x.primary && x.verified); email = e ? e.email.toLowerCase() : null; } catch {}
      return { id: String(u.id), login: u.login, name: u.name || u.login, email, githubCreatedAt: Date.parse(u.created_at || "") || null };
    },
  },
};

export function start(req, env, provider, url) {
  const state = randomToken(16);
  const ret = safeReturn(url.searchParams.get("return") || "");
  const link = url.searchParams.get("link") === "1" ? "1" : "";
  const cb = `${env.ORIGIN}/board/signin/${provider}/callback`;
  return redirect(PROVIDERS[provider].authorize(env, state, cb), { "set-cookie": setCookie("zb_o", [state, provider, link, ret].join("|"), { maxAge: 600 }) });
}

// Write access to the repository makes a maintainer; asked once a day. Kept
// by the GitHub account's id: a login can change hands, an id cannot.
export async function refreshRole(env, githubId, login) {
  const c = await env.DB.prepare("SELECT role, checked_at FROM role_cache WHERE github_id = ?").bind(String(githubId)).first();
  if (c && c.checked_at > now() - 86400000) return c.role;
  let role = "dev";
  try {
    const r = await fetch(`https://api.github.com/repos/${env.REPO || "tarikbc/ZyperOS"}/collaborators/${encodeURIComponent(login)}/permission`,
      { headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" } });
    if (r.ok) role = ["admin", "maintain", "write"].includes((await r.json()).permission) ? "maint" : "dev";
  } catch {}
  await env.DB.prepare("INSERT INTO role_cache (github_id, role, checked_at) VALUES (?, ?, ?) ON CONFLICT(github_id) DO UPDATE SET role = excluded.role, checked_at = excluded.checked_at")
    .bind(String(githubId), role, now()).run();
  return role;
}

// Everything of `drop` moves to `keep`; a request both voted for keeps one vote
export async function mergePeople(db, keep, drop) {
  const both = sql => [db.prepare(`INSERT OR IGNORE INTO ${sql} SELECT request_id, ? FROM ${sql.split(" ")[0]} WHERE person_id = ?`).bind(keep, drop),
    db.prepare(`DELETE FROM ${sql.split(" ")[0]} WHERE person_id = ?`).bind(drop)];
  const dropRow = await db.prepare("SELECT email, blocked FROM people WHERE id = ?").bind(drop).first();
  // Bones and toys follow the person too
  await db.batch(["bones", "toys", "reports"].map(t => db.prepare(`UPDATE OR IGNORE ${t} SET person_id = ? WHERE person_id = ?`).bind(keep, drop)));
  await db.batch([
    ...both("votes (request_id, person_id)"), ...both("follows (request_id, person_id)"), ...both("claim_people (request_id, person_id)"), ...both("works (request_id, person_id)"),
    db.prepare("INSERT OR IGNORE INTO comment_votes (comment_id, person_id) SELECT comment_id, ? FROM comment_votes WHERE person_id = ?").bind(keep, drop),
    db.prepare("DELETE FROM comment_votes WHERE person_id = ?").bind(drop),
    ...["requests", "comments", "media", "updates", "identities"].map(t => db.prepare(`UPDATE ${t} SET person_id = ? WHERE person_id = ?`).bind(keep, drop)),
    db.prepare("DELETE FROM sessions WHERE person_id = ?").bind(drop),
    db.prepare("UPDATE people SET email = NULL, deleted_at = ?, name = 'deleted user' WHERE id = ?").bind(now(), drop),
    db.prepare("UPDATE people SET email = COALESCE(email, ?), blocked = MAX(blocked, ?) WHERE id = ?").bind(dropRow ? dropRow.email : null, dropRow ? dropRow.blocked : 0, keep),
    // The oldest account dates of both
    db.prepare(`UPDATE people SET discord_created_at = COALESCE(discord_created_at, (SELECT discord_created_at FROM people WHERE id = ?)),
      github_created_at = COALESCE(github_created_at, (SELECT github_created_at FROM people WHERE id = ?)),
      discord_joined_at = COALESCE(discord_joined_at, (SELECT discord_joined_at FROM people WHERE id = ?)) WHERE id = ?`).bind(drop, drop, drop, keep),
  ]);
  await refreshSeasoned(db, keep);
}

// Requests moved here from Discord or GitHub become theirs, with a follow
export async function linkOrigins(db, personId, provider, ids) {
  for (const oid of ids.filter(Boolean)) {
    await db.batch([
      db.prepare(`INSERT OR IGNORE INTO follows (request_id, person_id) SELECT id, ? FROM requests WHERE origin_provider = ? AND origin_id = ? AND person_id IS NULL`).bind(personId, provider, oid),
      db.prepare(`UPDATE requests SET person_id = ? WHERE origin_provider = ? AND origin_id = ? AND person_id IS NULL`).bind(personId, provider, oid),
    ]);
  }
}

const failed = () => page({ title: "Sign in", status: 400, body: gate(html`${zyper("tilt")}<h1>That did not work</h1>`, html`<a class="btn pri full" href="/board/signin">Try again</a>`) });

export async function callback(req, env, provider, url) {
  const [state, prov, link, ret] = (cookies(req).zb_o || "").split("|");
  const code = url.searchParams.get("code");
  if (!state || state !== url.searchParams.get("state") || prov !== provider || !code) return failed();
  const cb = `${env.ORIGIN}/board/signin/${provider}/callback`;
  let u;
  try { u = await PROVIDERS[provider].user(env, code, cb); } catch { u = null; }
  if (!u) return failed();
  const db = env.DB, clear = setCookie("zb_o", "", { maxAge: 0 });
  const found = await identity(db, provider, u.id);
  const current = link ? await currentPerson(req, env) : null;
  let id;
  if (current) {
    id = current.id;
    // One GitHub account a person: its roles come from that one
    if (provider === "github" && !found && await db.prepare("SELECT 1 FROM identities WHERE person_id = ? AND provider = 'github'").bind(id).first()) return failed();
    if (!found) await addIdentity(db, provider, u.id, id, u.login);
    else if (found.person_id !== id) await mergePeople(db, id, found.person_id);
  } else if (found) {
    id = found.person_id;
  } else {
    const sameEmail = u.email && await db.prepare("SELECT id FROM people WHERE email = ? AND deleted_at IS NULL").bind(u.email).first();
    id = sameEmail ? sameEmail.id : await createPerson(db, { name: [...u.name].slice(0, 32).join(""), email: u.email || null, discordCreatedAt: u.discordCreatedAt || null });
    await addIdentity(db, provider, u.id, id, u.login);
  }
  if (provider === "github") {
    await db.prepare("UPDATE identities SET login = ? WHERE provider = 'github' AND provider_id = ?").bind(u.login, u.id).run();
    await env.DB.prepare("DELETE FROM role_cache WHERE github_id = ?").bind(u.id).run();
    await refreshRole(env, u.id, u.login);
    if (u.githubCreatedAt) await db.prepare("UPDATE people SET github_created_at = MIN(COALESCE(github_created_at, ?), ?) WHERE id = ?").bind(u.githubCreatedAt, u.githubCreatedAt, id).run();
  }
  // How old the accounts are, and how long on our Discord: when votes and bones count
  if (provider === "discord") {
    await db.prepare("UPDATE people SET discord_created_at = COALESCE(discord_created_at, ?) WHERE id = ?").bind(u.discordCreatedAt || null, id).run();
    await keepJoined(env, id, u.id);
    // Thanked in past release notes: the Founding Pack's bones and toy
    await giveFounding(env, null, id, u.id);
    await refreshMod(env, id);
    // Bones earned before Discord was linked: the rank role now
    await syncRole(env, null, id);
  } else await refreshSeasoned(db, id);
  // Imports keep the GitHub account id, never the login (logins change hands)
  await linkOrigins(db, id, provider, [u.id]);
  const headers = new Headers({ location: safeReturn(ret), "x-board": "1" });
  headers.append("set-cookie", clear);
  if (!current) headers.append("set-cookie", await startSession(env, id));
  return new Response(null, { status: 303, headers });
}
