// Similar by meaning. Each item's title and text become a vector (Workers
// AI, @cf/baai/bge-m3: multilingual) kept in a Vectorize index by the item's
// id; a new text's nearest items come back with a match percentage. Without
// the AI (tests, or an outage) the word match (requests.js similar) answers.
import { now, VOTES } from "./db.js";
import { similar } from "./requests.js";

const MODEL = "@cf/baai/bge-m3";
const MIN = 70; // percent
const TEXT_MAX = 2000;

async function embed(env, texts) {
  if (!env.AI || !env.VECTORIZE) return null;
  try {
    const r = await env.AI.run(MODEL, { text: texts.map(t => String(t).slice(0, TEXT_MAX)) });
    return Array.isArray(r && r.data) ? r.data : null;
  } catch { return null; }
}

export async function indexRequest(env, id) {
  const r = await env.DB.prepare("SELECT id, title, body FROM requests WHERE id = ?").bind(id).first();
  if (!r) return false;
  const v = await embed(env, [`${r.title}\n${r.body || ""}`]);
  if (!v) return false;
  try {
    await env.VECTORIZE.upsert([{ id: String(r.id), values: v[0] }]);
    await env.DB.prepare("UPDATE requests SET vector_at = ? WHERE id = ?").bind(now(), r.id).run();
    return true;
  } catch { return false; }
}

// Daily: items never indexed, or edited since (100 a day)
export async function indexMissing(env) {
  if (!env.AI || !env.VECTORIZE) return;
  const rows = (await env.DB.prepare("SELECT id FROM requests WHERE status != 'draft' AND (vector_at IS NULL OR vector_at < updated_at) ORDER BY id LIMIT 100").all()).results;
  for (const r of rows) await indexRequest(env, r.id);
}

// ZyperBot's look at the Board (src/zyperbot.js): the n nearest items to a
// new post, by meaning, each with its match; by words when the AI is not
// there. New and closed ones too: a second report of a New item, or of an
// idea closed as not planned, is what the review looks for.
const NEAR = "('new', 'accepted', 'progress', 'ready', 'released', 'closed')";
export async function nearest(env, text, exclude, n = 10) {
  let near = [];
  const v = await embed(env, [text]);
  if (v) {
    try { near = ((await env.VECTORIZE.query(v[0], { topK: n + 1 })).matches || []).map(m => ({ id: Number(m.id), match: Math.round(m.score * 100) })); } catch { near = []; }
  }
  if (!near.length) near = (await similar(env.DB, text, "", { exclude })).map(w => ({ id: w.id }));
  near = near.filter(m => m.id !== exclude).slice(0, n);
  if (!near.length) return [];
  const rows = (await env.DB.prepare(`SELECT id, kind, title, status, handheld, close_reason FROM requests WHERE id IN (${near.map(() => "?").join(",")}) AND status IN ${NEAR}`)
    .bind(...near.map(m => m.id)).all()).results;
  return near.map(m => { const r = rows.find(x => x.id === m.id); return r ? { ...r, ...(m.match !== undefined ? { match: m.match } : {}) } : null; }).filter(Boolean);
}

// The nearest items a person may see, by meaning first, then by words
export async function findSimilar(env, text, handheld, { exclude = 0, includeNew = true } = {}) {
  const words = await similar(env.DB, text, handheld, { exclude, includeNew });
  const v = await embed(env, [text]);
  if (!v) return words;
  let matches = [];
  try { matches = ((await env.VECTORIZE.query(v[0], { topK: 10 })).matches || []); } catch { return words; }
  const near = matches.map(m => ({ id: Number(m.id), match: Math.round(m.score * 100) })).filter(m => m.match >= MIN && m.id !== exclude);
  if (!near.length) return words;
  const shown = includeNew ? "('new', 'accepted', 'progress', 'ready', 'released')" : "('accepted', 'progress', 'ready', 'released')";
  const rows = (await env.DB.prepare(`SELECT r.id, r.title, r.status, r.handheld, ${VOTES} AS votes FROM requests r
    WHERE r.id IN (${near.map(() => "?").join(",")}) AND r.status IN ${shown}`).bind(...near.map(m => m.id)).all()).results;
  const byMeaning = near.map(m => { const r = rows.find(x => x.id === m.id); return r ? { ...r, match: m.match } : null; }).filter(Boolean);
  const out = [...byMeaning];
  for (const w of words) if (!out.some(o => o.id === w.id)) out.push(w);
  return out.slice(0, 5);
}
