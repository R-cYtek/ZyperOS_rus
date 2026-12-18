// The Founding Pack: people the release notes thanked before the Board. A
// list (name, Discord id when known, the releases that name them) comes in
// with the import token; each person gets 20 bones a release and the toy
// when their Discord account signs in (or at once, if it already has).
import { html, json, done } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { page, notFound } from "./pages/layout.js";
import { tokenOk } from "./imports.js";
import { planVersion } from "./plans.js";
import { award, giveToy } from "./bones.js";

const DID = /^\d{17,20}$/;

export async function giveFounding(env, ctx, personId, discordId) {
  if (!DID.test(String(discordId || ""))) return;
  const db = env.DB;
  const rows = (await db.prepare("SELECT name, releases FROM founding WHERE discord_id = ? AND (given_to IS NULL OR given_to = ?)").bind(discordId, personId).all()).results;
  if (!rows.length) return;
  for (const r of rows) {
    for (const v of JSON.parse(r.releases)) await award(env, personId, "founding", `rel:${v}`, 20, { ctx });
    await db.prepare("UPDATE founding SET given_to = ? WHERE name = ?").bind(personId, r.name).run();
  }
  await giveToy(env, ctx, personId, "founding");
}
async function creditKnown(env, discordId) {
  const who = await env.DB.prepare("SELECT person_id FROM identities WHERE provider = 'discord' AND provider_id = ?").bind(discordId).first();
  if (who) await giveFounding(env, null, who.person_id, discordId);
}

export async function importFounding(req, env) {
  if (!tokenOk(req, env)) return json({ error: "no" }, 401);
  let items;
  try { items = await req.json(); } catch { return json({ error: "not JSON" }, 400); }
  if (!Array.isArray(items)) return json({ error: "an array, please" }, 400);
  let saved = 0;
  for (const x of items) {
    const name = String(x.name || "").trim().slice(0, 60);
    const rels = [...new Set((Array.isArray(x.releases) ? x.releases : []).map(planVersion).filter(Boolean))];
    const did = DID.test(String(x.discord_id || "")) ? String(x.discord_id) : null;
    if (!name || !rels.length) continue;
    await env.DB.prepare(`INSERT INTO founding (name, discord_id, releases) VALUES (?, ?, ?)
      ON CONFLICT(name) DO UPDATE SET discord_id = COALESCE(excluded.discord_id, founding.discord_id), releases = excluded.releases`).bind(name, did, JSON.stringify(rels)).run();
    saved++;
    if (did) await creditKnown(env, did);
  }
  return json({ saved });
}

export async function foundingPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const rows = (await env.DB.prepare("SELECT name, discord_id, releases, given_to FROM founding ORDER BY discord_id IS NOT NULL, name").all()).results;
  const missing = rows.filter(r => !r.discord_id);
  return page({ title: "Founding Pack", person: p, crumb: "Founding Pack", body: html`<h1>The Founding Pack</h1>
<p class="sub">${rows.length} people the release notes thanked. ${rows.length - missing.length} have a Discord account set; ${rows.filter(r => r.given_to).length} got their bones.</p>
${missing.length ? html`<h2 class="sm">No Discord account yet</h2><div class="stack">${missing.map(r => html`<form method="post" action="/board/founding" class="row2">
<input type="hidden" name="name" value="${r.name}"><label for="${"d-" + r.name}">${r.name} <span class="small">(${JSON.parse(r.releases).join(", ")})</span></label>
<input id="${"d-" + r.name}" name="discord_id" inputmode="numeric" pattern="[0-9]{17,20}" placeholder="Discord id" required><button class="btn">Set</button></form>`)}</div>` : ""}` });
}
export async function setFounding(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const f = await req.formData();
  const did = String(f.get("discord_id") || "");
  if (DID.test(did)) {
    await env.DB.prepare("UPDATE founding SET discord_id = ? WHERE name = ?").bind(did, String(f.get("name") || "")).run();
    await creditKnown(env, did);
  }
  return done("/board/founding", "saved");
}
