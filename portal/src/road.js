// The next test version's road, for everyone: its page (src/plans.js) and the
// card on the Board's first page. Where the version is, and what got done lately.
//
// The road is one row of settings, so a visitor's page reads one row for it. It is written
// with the alarms (recordAlarms in src/control-room.js), from what that has read
// already: the Board's items, GitHub's kept read and the machines' reports. It
// is written only when it is another, and nobody writes any of it by hand.
//
// What is in the row is public, whoever reads it: the step's name and nothing
// of how it is known, numbers of items that are on the Board for everyone, and
// merged pull requests as GitHub shows them. An item is a number here, never
// its title: the page takes that from the item as it reads it, so one that is
// hidden meanwhile is gone at once.
import { getSetting } from "./db.js";
import { RELEASE_IMAGES, HANDHELD_IDS } from "./gen/devices.js";

const HOUR = 3600000, DAY = 24 * HOUR, KEY = "road", FORM = 1;
export const ROAD = ["work", "main", "build", "hands", "release"];
// The five states of an item of a release, the nearest to the player first
export const STATES = ["ready", "done", "work", "reporter", "none"];
// A test version that is out keeps the road for a day; then the next one has it
const OUT_MS = DAY, LATELY_MS = 14 * DAY, LATELY = 6;
// A source that says nothing for this long: the page shows since when
const OLD_MS = 2 * HOUR;

// Where an item is, from its row on the page. One that waits for an answer says that, also when somebody is on it
export const stateOf = r => (r.status === "ready" || r.status === "released" ? "ready" : r.merged ? "done" : r.asked ? "reporter" : r.status === "accepted" ? "none" : "work");
// The test versions of a release that are out, the newest first
export const testsOf = (gh, version) => (gh ? gh.releases : []).map(r => ({ m: r.tag.match(/^v([\d.]+)-rc\.(\d+)$/), at: r.at })).filter(x => x.m && x.m[1] === version).map(x => ({ v: `${version}-rc.${x.m[2]}`, n: Number(x.m[2]), at: x.at })).sort((a, b) => b.n - a.n);

// snap and room: what recordAlarms has (snapshot() and line() in src/control-room.js)
export function publicRoad(snap, room) {
  const { now: t, gh } = snap, version = room.version;
  if (!version || !gh) return null;
  const tests = testsOf(gh, version), last = tests[0] || null, out = !!last && t - last.at < OUT_MS, v = out ? last.v : `${version}-rc.${(last ? last.n : 0) + 1}`;
  const stage = new Map(room.top.rel.map(x => [x.id, x.stage])), items = snap.items.filter(it => stage.has(it.id));
  // ---- the step. The version's own pull request closes its list: what is still in work then goes into the next one
  // The version's pull request is called "1.1.3-rc.3: ...", and it is the repository's own. A second one can come after the first is merged: then it is in its checks again
  const mine = p => !p.outside && p.title.replace(/^ZyperOS /, "").startsWith(v + ":"), opened = gh.open.some(mine), merged = !opened && gh.merged.some(mine), work = items.some(it => it.status === "progress" && stage.get(it.id) !== "merged" && !it.asked);
  const m = snap.machines.filter(m => m.state && m.state.release && m.state.release.version === v).sort((a, b) => b.seen_at - a.seen_at)[0] || null, said = m ? m.state.release : { done: [], tried: [] };
  const built = said.done.length >= RELEASE_IMAGES.length, hands = m ? m.state.lanes.filter(l => l.kind === "device" && l.connected != null).map(l => l.name) : [];
  const ran = hands.length > 0 && hands.every(name => said.tried.some(x => x.ok && HANDHELD_IDS[x.device] === name));
  const at = out ? "release" : !merged ? (work && !opened ? "work" : "main") : !built ? "build" : !ran ? "hands" : "release";
  // Since when nothing is known: an old step is never shown as today's
  const heard = !out && merged && m ? Math.min(gh.at, m.seen_at) : gh.at;
  // ---- lately: each merged pull request once, with the items it fixes. One
  // that fixes none shows when it is a contributor's, with their name as on GitHub
  const after = x => x > t - LATELY_MS && x <= t, lately = tests.filter(x => after(x.at)).map(x => ({ at: x.at, v: x.v }));
  for (const p of gh.merged) {
    if (!after(p.merged)) continue;
    const ids = items.filter(it => it.prs.some(x => x.n === p.n && x.rel === "fixes" && x.state === "merged")).sort((a, b) => b.votes - a.votes || b.id - a.id).map(it => it.id);
    if (ids.length || p.outside) lately.push({ at: p.merged, pr: p.n, ids, ...(p.outside ? { title: p.title, by: p.author } : {}) });
  }
  const done = items.filter(it => ["merged", "ready"].includes(stage.get(it.id))).length;
  // blind: nobody says how far the build is, so the page names both of the steps that can be now
  return { form: FORM, version, v, at, out, ...(at === "build" && !m ? { blind: true } : {}), ...(t - heard > OLD_MS ? { heard: heard - heard % HOUR } : {}), done, total: items.length, lately: lately.sort((a, b) => b.at - a.at).slice(0, LATELY) };
}

export const keepRoad = (env, road) => env.DB.prepare("INSERT INTO settings (key, value) VALUES (?1, ?2) ON CONFLICT(key) DO UPDATE SET value = excluded.value WHERE value != excluded.value").bind(KEY, JSON.stringify(road)).run();
// The road as it is kept, or none: the pages are then as they were before there was a road
export async function roadNow(env) {
  let road = null;
  try { road = JSON.parse(await getSetting(env.DB, KEY)); } catch {}
  return road && road.form === FORM ? road : null;
}
