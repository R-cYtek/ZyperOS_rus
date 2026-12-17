// GitHub's webhook: PRs link to requests ("Fixes zyperos.com/board/12" or
// "Part of ..."), a merge moves them, and a release that has the merge marks
// them Ready to test (an rc) or Released (a final). Nobody types a status.
import { json } from "./http.js";
import { now, setStatus, addEvent, putSetting } from "./db.js";
import { touch } from "./claims.js";
import { notify } from "./notify.js";

const LINK = /^\s*(fixes|part of)\s+(?:https?:\/\/)?zyperos\.com\/board\/(\d+)\b/gim;
export function parseLinks(body) {
  const out = [];
  for (const m of String(body || "").matchAll(LINK)) out.push({ n: Number(m[2]), rel: m[1].toLowerCase() === "fixes" ? "fixes" : "part" });
  return out;
}

// Only v1.2.3 and v1.2.3-rc.4 count; test/, cores-, kit and backup tags do not
const COUNTS = /^v(\d+)\.(\d+)\.(\d+)(?:-rc\.(\d+))?$/;
const key = tag => { const m = tag.match(COUNTS); return [+m[1], +m[2], +m[3], m[4] == null ? Infinity : +m[4]]; };
const cmp = (a, b) => { const x = key(a), y = key(b); for (let i = 0; i < 4; i++) if (x[i] !== y[i]) return x[i] < y[i] ? -1 : 1; return 0; };
const label = tag => tag.slice(1);

async function verify(req, env, body) {
  if (!env.GITHUB_WEBHOOK_SECRET) return false;
  const sig = req.headers.get("X-Hub-Signature-256") || "";
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(env.GITHUB_WEBHOOK_SECRET || ""), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const want = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  if (sig.length !== want.length) return false;
  let d = 0;
  for (let i = 0; i < want.length; i++) d |= want.charCodeAt(i) ^ sig.charCodeAt(i);
  return d === 0;
}

const gh = (env, path) => fetch(`https://api.github.com/repos/${env.REPO || "tarikbc/ZyperOS"}${path}`,
  { headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" } });

async function countedReleases(env) {
  const r = await gh(env, "/releases?per_page=50");
  if (!r.ok) return [];
  return (await r.json()).filter(x => !x.draft && COUNTS.test(x.tag_name)).map(x => ({ tag: x.tag_name, pre: !!x.prerelease })).sort((a, b) => cmp(a.tag, b.tag));
}

async function contains(env, sha, tag, cache) {
  const k = sha + "@" + tag;
  if (!(k in cache)) {
    const r = await gh(env, `/compare/${sha}...${encodeURIComponent(tag)}`);
    cache[k] = r.ok && ["ahead", "identical"].includes((await r.json()).status);
  }
  return cache[k];
}

// The merged "Fixes" PRs of a request, or null while any is not merged
async function fixesShas(db, id) {
  const rows = (await db.prepare("SELECT state, merge_sha FROM prs WHERE request_id = ? AND rel = 'fixes'").bind(id).all()).results;
  if (!rows.length || rows.some(x => x.state !== "merged" || !x.merge_sha)) return null;
  return rows.map(x => x.merge_sha);
}

// Move a firmware request on to the first rc and the first final that have all its fixes
async function advance(env, ctx, id, rels, cache) {
  const db = env.DB;
  const r = await db.prepare("SELECT id, status, area, ready_in FROM requests WHERE id = ?").bind(id).first();
  if (!r || r.area !== "firmware" || !["accepted", "progress", "ready"].includes(r.status)) return;
  const shas = await fixesShas(db, id);
  if (!shas) return;
  let rc = null, fin = null;
  for (const x of rels) {
    if ((x.pre ? rc : fin)) continue;
    let all = true;
    for (const s of shas) if (!(await contains(env, s, x.tag, cache))) { all = false; break; }
    if (all) { if (x.pre) rc = x.tag; else fin = x.tag; }
  }
  if (fin) {
    await setStatus(db, id, "released", `Released in ${label(fin)}`, { released_in: label(fin), ready_in: r.ready_in || (rc && cmp(rc, fin) < 0 ? label(rc) : null) });
    await notify(env, ctx, id, `Released in ${label(fin)}.`, { to: "followers" });
  } else if (rc && r.status !== "ready") {
    await setStatus(db, id, "ready", `Ready to test in ${label(rc)}`, { ready_in: label(rc) });
    await notify(env, ctx, id, `Ready to test in ${label(rc)}. Install it, then tell us if it works.`, { to: "followers" });
  }
}

// The versions a bug's form offers: the newest final, and the newest rc when it is newer
async function keepVersions(db, rels) {
  const fin = rels.filter(x => !x.pre).at(-1), rc = rels.filter(x => x.pre).at(-1);
  const v = [fin, rc && (!fin || cmp(rc.tag, fin.tag) > 0) ? rc : null].filter(Boolean).map(x => label(x.tag));
  if (v.length) await putSetting(db, "versions", v.join(","));
}

async function onPull(env, ctx, p, action) {
  const db = env.DB, n = p.number;
  // A merged PR's links are what they were at the merge: a later edit moves nothing
  if (p.merged && action !== "closed") return;
  // Closed without a merge: it no longer links anything
  if (p.state === "closed" && !p.merged) { await db.prepare("DELETE FROM prs WHERE number = ?").bind(n).run(); return; }
  const links = parseLinks(p.body);
  const state = p.merged ? "merged" : p.state === "closed" ? "closed" : p.draft ? "draft" : "open";
  const known = (await db.prepare(`SELECT id FROM requests WHERE id IN (${links.map(() => "?").join(",") || "NULL"}) AND status NOT IN ('hidden', 'draft')`).bind(...links.map(l => l.n)).all()).results.map(x => x.id);
  const mine = links.filter(l => known.includes(l.n));
  await db.batch([
    db.prepare(`DELETE FROM prs WHERE number = ?${mine.length ? ` AND request_id NOT IN (${mine.map(() => "?").join(",")})` : ""}`).bind(n, ...mine.map(l => l.n)),
    ...mine.map(l => db.prepare("INSERT INTO prs (number, request_id, rel, state, merge_sha) VALUES (?, ?, ?, ?, ?) ON CONFLICT(number, request_id) DO UPDATE SET rel = excluded.rel, state = excluded.state, merge_sha = excluded.merge_sha")
      .bind(n, l.n, l.rel, state, p.merged ? p.merge_commit_sha : null)),
  ]);
  // A PR is activity on a claim only when its author is on that claim
  const author = p.user && await db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(String(p.user.id)).first();
  if (author) for (const l of mine) await touch(db, l.n, author.person_id);
  if (!p.merged) return;
  let rels = null;
  const cache = {};
  for (const l of mine) {
    await addEvent(db, l.n, `#${n} merged`);
    if (l.rel !== "fixes" || !(await fixesShas(db, l.n))) continue;
    const r = await db.prepare("SELECT area, status FROM requests WHERE id = ?").bind(l.n).first();
    if (r.area !== "firmware") {
      if (r.status !== "released") {
        await setStatus(db, l.n, "released", "Released");
        await notify(env, ctx, l.n, "Released: it is live now.", { to: "followers" });
      }
    } else {
      rels = rels || await countedReleases(env);
      await advance(env, ctx, l.n, rels, cache);
    }
  }
}

async function onRelease(env, ctx, rel) {
  if (!rel || rel.draft || !COUNTS.test(rel.tag_name)) return;
  const rels = await countedReleases(env);
  if (!rels.some(x => x.tag === rel.tag_name)) rels.push({ tag: rel.tag_name, pre: !!rel.prerelease }), rels.sort((a, b) => cmp(a.tag, b.tag));
  await keepVersions(env.DB, rels);
  const waiting = (await env.DB.prepare(`SELECT DISTINCT r.id FROM requests r JOIN prs p ON p.request_id = r.id
    WHERE r.area = 'firmware' AND r.status IN ('accepted', 'progress', 'ready') AND p.rel = 'fixes'`).all()).results;
  const cache = {};
  for (const w of waiting) await advance(env, ctx, w.id, rels, cache);
}

export async function webhook(req, env, ctx) {
  const body = await req.text();
  if (!(await verify(req, env, body))) return json({ error: "bad signature" }, 401);
  const id = req.headers.get("X-GitHub-Delivery") || "";
  const fresh = await env.DB.prepare("INSERT OR IGNORE INTO webhook_deliveries (id, received_at) VALUES (?, ?)").bind(id, now()).run();
  if (!fresh.meta.changes) return json({ ok: true, seen: true });
  const ev = req.headers.get("X-GitHub-Event"), p = JSON.parse(body || "{}");
  if (ev === "pull_request" && p.pull_request) await onPull(env, ctx, p.pull_request, p.action);
  if (ev === "release" && ["published", "released", "prereleased"].includes(p.action)) await onRelease(env, ctx, p.release);
  return json({ ok: true });
}
