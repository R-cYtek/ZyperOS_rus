// Requests: posting, the similar ones, votes and follows, who may see what.
import { redirect } from "./http.js";
import { now, createRequest, requestById, countSince, addEvent, getSetting } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { HANDHELDS } from "./gen/devices.js";

export const TITLE_MAX = 120, BODY_MAX = 5000;
const DAY = 86400000;
export const ON_BOARD = ["accepted", "progress", "ready", "released"];

export function cutTitle(t) {
  const s = String(t || "").replace(/\s+/g, " ").trim();
  if (s.length <= TITLE_MAX) return s;
  const cut = s.slice(0, TITLE_MAX + 1);
  const sp = cut.lastIndexOf(" ");
  return (sp > 60 ? cut.slice(0, sp) : s.slice(0, TITLE_MAX)).trim();
}

// The versions a bug can be found on: the newest stable and rc (kept by the
// release webhook), else the VERSIONS var
export async function versions(env) {
  const v = (await getSetting(env.DB, "versions")) || env.VERSIONS || "";
  return v.split(",").map(s => s.trim()).filter(Boolean);
}
export const handhelds = () => HANDHELDS;

// Who may see a request
export function canSee(r, viewer) {
  if (!r) return false;
  if (r.status === "hidden" || r.status === "draft") return !!viewer && viewer.roles.has("maint");
  if (r.status === "new") return !!viewer;
  return true;
}

const STOP = new Set(["with", "that", "this", "when", "after", "from", "have", "does", "what", "they", "there", "would", "could", "should", "please", "also", "just", "like", "some", "into", "your", "about"]);
const words = t => [...new Set(String(t || "").toLowerCase().normalize("NFKD").replace(/[^\p{L}\p{N}\s]/gu, "").split(/\s+/)
  .filter(w => w.length >= 4 && !STOP.has(w)))];

// Requests that look like this text: title words count twice, body words
// once, the same handheld one more; the best 5
export async function similar(db, text, handheld, { exclude = 0, includeNew = true } = {}) {
  const ws = words(text);
  if (!ws.length) return [];
  const rows = (await db.prepare(`SELECT r.id, r.title, r.body, r.status, r.handheld,
      (SELECT COUNT(*) FROM votes v WHERE v.request_id = r.id) AS votes
    FROM requests r WHERE r.status IN ('new', 'accepted', 'progress', 'ready', 'released') AND (? OR r.status != 'new') AND r.id != ? ORDER BY r.id DESC LIMIT 1000`).bind(includeNew ? 1 : 0, exclude).all()).results;
  const flat = s => String(s || "").toLowerCase().normalize("NFKD").replace(/[^\p{L}\p{N}\s]/gu, "");
  return rows.map(r => {
    const t = flat(r.title), b = flat(r.body);
    let score = 0;
    for (const w of ws) { if (t.includes(w)) score += 2; else if (b.includes(w)) score += 1; }
    if (score && handheld && r.handheld === handheld) score += 1;
    return { id: r.id, title: r.title, status: r.status, votes: r.votes, handheld: r.handheld, score };
  }).filter(r => r.score >= 2).sort((a, b) => b.score - a.score || b.votes - a.votes).slice(0, 5)
    .map(({ score, ...r }) => r);
}

// How many requests a person may post in a day
export function dayLimit(p) {
  const young = now() - p.created_at < DAY || (p.discord_created_at && now() - p.discord_created_at < 7 * DAY);
  return young ? 1 : 5;
}

export async function addVote(db, requestId, personId) {
  await db.batch([
    db.prepare("INSERT OR IGNORE INTO votes (request_id, person_id) VALUES (?, ?)").bind(requestId, personId),
    db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(requestId, personId),
  ]);
}

const back = id => "/board/signin?return=" + encodeURIComponent(`/board/${id}`);

export async function toggleVote(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  const f = await req.formData().catch(() => new FormData());
  if (f.get("same") === "1") { await addVote(env.DB, id, p.id); return redirect(`/board/${id}`); }
  if (r.voted) await env.DB.prepare("DELETE FROM votes WHERE request_id = ? AND person_id = ?").bind(id, p.id).run();
  else await addVote(env.DB, id, p.id);
  return redirect(f.get("return") === "board" ? "/board" : `/board/${id}`);
}

export async function toggleFollow(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  await env.DB.prepare(r.followed ? "DELETE FROM follows WHERE request_id = ? AND person_id = ?" : "INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p.id).run();
  return redirect(`/board/${id}`);
}

// A new request. Returns {id} or {error, status} or {similar}
export async function postRequest(env, p, f) {
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  const title = cutTitle(f.get("title"));
  const body = String(f.get("body") || "").trim().slice(0, BODY_MAX);
  const hh = handhelds().includes(f.get("handheld")) ? f.get("handheld") : "Every handheld";
  const vs = await versions(env);
  const found = kind === "bug" && vs.includes(f.get("found_on")) ? f.get("found_on") : null;
  if (!title) return { error: "Give it a title: one line that says what it is.", status: 400 };
  if (p.blocked) return { error: "You cannot post here.", status: 403 };
  const n = await countSince(env.DB, "requests", p.id, now() - DAY);
  const lim = dayLimit(p);
  if (n >= lim) return { error: `You posted ${lim} today. Try again tomorrow.`, status: 429 };
  if (f.get("confirm") !== "new") {
    const sim = await similar(env.DB, title + " " + body, hh);
    if (sim.length) return { similar: sim, draft: { kind, title, body, handheld: hh, found_on: found || "" } };
  }
  const id = await createRequest(env.DB, { kind, title, body, handheld: hh, found_on: found, person_id: p.id, status: "new" });
  await addVote(env.DB, id, p.id);
  await addEvent(env.DB, id, "Posted by " + p.name);
  return { id };
}
