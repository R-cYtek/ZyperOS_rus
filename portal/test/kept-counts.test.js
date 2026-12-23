// What is kept on an item (migrations/0043): its votes that count, and when it
// came to its step. Each is held against the same thing counted from the
// tables, for every item, after every kind of write that can change it.
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn, vote } from "./helpers.js";
import { meter, bigBoard } from "./rows.js";
import { setStatus, addEvent, requestById, listRequests } from "../src/db.js";
import { COUNTS_NOW, countSeasoned, refreshSeasoned } from "../src/trust.js";
import { applyInterest } from "../src/imports.js";
import { mergeItem } from "../src/maint.js";
import { mergePeople } from "../src/auth/oauth.js";
import { planChoices, plannedVersions } from "../src/plans.js";
import { boardNow } from "../src/readme.js";
import { checkKept, recount } from "../src/kept.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import worker from "../src/index.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
// The rule, counted vote by vote, with the Board's own words for who counts
const VOTES = `((SELECT COUNT(*) FROM votes v JOIN people p ON p.id = v.person_id WHERE v.request_id = r.id
    AND (${COUNTS_NOW} OR (v.imported = 1 AND p.blocked = 0 AND p.deleted_at IS NULL)))
  + (SELECT COUNT(*) FROM pending_interest w WHERE w.request_id = r.id AND w.vote = 1))`;
// When an item came to its step, from its events: the first one in that step
// since the last one in another, or its last change for one with none
const STEP_AT = `COALESCE((SELECT MIN(e.created_at) FROM events e WHERE e.request_id = r.id AND e.step = r.status
    AND e.created_at >= COALESCE((SELECT MAX(x.created_at) FROM events x WHERE x.request_id = r.id AND x.step IS NOT r.status), 0)), r.updated_at)`;
const counts = () => all("SELECT n FROM changes ORDER BY id").then(l => l.map(x => x.n));
beforeEach(wipe);

describe("the votes kept on an item", () => {
  // Every item's number against the rule, and this item's as a number
  const agree = async (what, id, n) => {
    const rows = await all(`SELECT r.id, r.votes_n AS kept, ${VOTES} AS n FROM requests r`);
    for (const r of rows) expect(r.kept, `${what}: #${r.id}`).toBe(r.n);
    expect(rows.find(r => r.id === id).kept, what).toBe(n);
  };
  it("is right after each write that can change it, whatever path it takes", async () => {
    const [maint, m] = await signedIn("tarik", { github: "tarikbc", maint: true }), [ana, a] = await signedIn("ana", { github: "ana" });
    const by = { id: m, roles: new Set(["maint"]) }, ctx = { waitUntil() {} };
    const one = await request({ status: "accepted", title: "One" }), two = await request({ status: "accepted", title: "Two" }), other = await request({ status: "accepted", title: "Other" });
    const press = cookie => call(`/board/${one}/vote`, { method: "POST", cookie, form: {} });
    await vote(other, m);
    await agree("none yet", one, 0);
    await press(ana); await agree("a vote", one, 1);
    await press(ana); await agree("taken back", one, 0);
    await press(ana); await press(maint); await agree("two", one, 2);
    // The old threads: people not here yet, and one of them signs in
    const url = "https://discord.com/channels/1/2";
    await run("UPDATE requests SET origin_provider = 'discord', origin_id = '1', origin_url = ? WHERE id = ?", url, one);
    expect((await call("/board/admin/import", { method: "POST", body: JSON.stringify([{ kind: "idea", title: "One", origin_provider: "discord", origin_id: "1", origin_url: url, voters: [{ provider: "discord", id: "77" }], followers: [{ provider: "discord", id: "78" }] }]),
      headers: { Authorization: "Bearer imp", "content-type": "application/json" }, envOver: { IMPORT_TOKEN: "imp" } })).status).toBe(200);
    await agree("one who is not here", one, 3);
    await run("UPDATE pending_interest SET vote = 1 WHERE provider_id = '78'"); await agree("the other one too", one, 4);
    await run("UPDATE pending_interest SET vote = 0 WHERE provider_id = '78'"); await agree("no more", one, 3);
    const late = await person("late", { young: true });
    await applyInterest(env.DB, late, "discord", "77"); await agree("they signed in, with an account too young", one, 3);
    await run("UPDATE votes SET imported = 0 WHERE person_id = ?", late); await agree("as a vote of today", one, 2);
    await run("UPDATE votes SET imported = 1 WHERE person_id = ?", late); await agree("and as it was", one, 3);
    await run("UPDATE votes SET request_id = ? WHERE person_id = ?", two, late); await agree("moved by hand, from", one, 2); await agree("moved by hand, to", two, 1);
    // Two items become one: ana's vote is on both
    await vote(two, a); await agree("before the merge", two, 2);
    await run("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'github', '9', 1)", two);
    await mergeItem(env, ctx, by, two, { id: one, title: "One" }); await agree("merged into", one, 4); await agree("merged away", two, 0);
    // People: blocked and back, gone, two accounts of one person
    await run("UPDATE people SET blocked = 1 WHERE id = ?", late); await agree("blocked", one, 3);
    await run("UPDATE people SET blocked = 0 WHERE id = ?", late); await agree("and back", one, 4);
    const twin = await person("ana again"); await vote(one, twin); await vote(other, twin); await agree("another account", one, 5);
    await mergePeople(env.DB, a, twin); await agree("is ana's", one, 4); await agree("and so is its other vote", other, 2);
    const [gone, g] = await signedIn("gone"); await vote(one, g); await agree("one who leaves", one, 5);
    await call("/board/me/delete", { method: "POST", cookie: gone, form: {} });
    await agree("left", one, 4);
    // A post hidden with its person
    const [, bad] = await signedIn("bad"), post = await request({ title: "Bad", person_id: bad }); await vote(one, bad); await agree("before the block", one, 5);
    expect((await call(`/board/inbox/${post}/block`, { method: "POST", cookie: maint, form: {} })).status).toBe(303); await agree("blocked in To review", one, 4);
    // The account's own dates
    const young = await person("young", { young: true }); await vote(one, young); await agree("too young", one, 4);
    await run("UPDATE people SET discord_created_at = 1 WHERE id = ?", young); await refreshSeasoned(env.DB, young); await agree("an old Discord account", one, 5);
    await run("UPDATE people SET seasoned_at = NULL WHERE id = ?", young); await agree("not known any more", one, 4);
  });
  it("a vote that only time brings in is counted by the timer, once, and by its people alone", async () => {
    const id = await request({ status: "accepted" }), still = await request({ status: "accepted", title: "Still" }), p = await person("young", { young: true });
    const later = Date.now() + 1500;
    await run("UPDATE people SET seasoned_at = ? WHERE id = ?", later, p); await vote(id, p);
    await countSeasoned(env.DB); await agree("not yet", id, 0);
    await run("UPDATE requests SET votes_n = 7 WHERE id = ?", still);
    while (Date.now() < later + 1000) await new Promise(r => setTimeout(r, 100));
    expect((await all("SELECT votes_n FROM requests WHERE id = ?", id))[0].votes_n).toBe(0);
    const [n] = await counts();
    await countSeasoned(env.DB);
    // The other item's number (wrong here, to see it) is not touched
    expect((await all("SELECT votes_n FROM requests WHERE id = ?", still))[0].votes_n).toBe(7);
    await run("UPDATE requests SET votes_n = 0 WHERE id = ?", still); await agree("now", id, 1);
    expect((await counts())[0]).toBe(n + 2);
    await countSeasoned(env.DB); expect((await counts())[0]).toBe(n + 2);
    // Lost its mark: it counts for everyone again
    await run("UPDATE requests SET votes_n = 9 WHERE id = ?", id); await run("DELETE FROM settings"); await countSeasoned(env.DB); await agree("with no mark", id, 1);
  });
  it("is what the list, an item and the README's picture show", async () => {
    await bigBoard();
    await run("UPDATE people SET blocked = 1 WHERE id % 7 = 0");
    const want = new Map((await all(`SELECT r.id, ${VOTES} AS n FROM requests r`)).map(r => [r.id, r.n]));
    for (const r of await listRequests(env.DB)) expect(r.votes, r.id).toBe(want.get(r.id));
    expect((await requestById(env.DB, 50)).votes).toBe(want.get(50));
    const top = await all(`SELECT r.id, ${VOTES} AS votes FROM requests r WHERE r.kind = 'idea' AND r.status IN ('accepted', 'progress') ORDER BY votes DESC, r.id DESC LIMIT 5`);
    expect((await boardNow(env.DB)).wanted.map(({ id, votes }) => ({ id, votes }))).toEqual(top);
  });
});

describe("the date of an item's step", () => {
  it("is what its events say, through several changes of step", async () => {
    let t = Date.now() - 1e7;
    const clock = vi.spyOn(Date, "now").mockImplementation(() => t), ids = [];
    for (let i = 0; i < 4; i++) { t += 1000; ids.push(await request({ title: "Item " + i })); await addEvent(env.DB, ids[i], "Posted"); }
    const [a, b, c, d] = ids, same = async what => { for (const r of await all(`SELECT r.id, r.step_at AS kept, ${STEP_AT} AS at FROM requests r`)) expect(r.kept, `${what}: #${r.id}`).toBe(r.at); };
    await same("posted");
    for (const [id, status] of [[a, "accepted"], [b, "accepted"], [a, "progress"], [c, "closed"], [a, "ready"], [a, "progress"], [b, "progress"], [a, "progress"], [c, "accepted"], [a, "ready"], [d, "hidden"], [a, "released"]]) {
      t += 60000; await setStatus(env.DB, id, status, "Now " + status); await same(`#${id} ${status}`);
      // Words and edits in the step move nothing
      t += 1000; await addEvent(env.DB, id, "A word"); await run("UPDATE requests SET title = 'Edited', updated_at = ? WHERE id = ?", t, id); await same(`#${id} ${status}, later`);
    }
    clock.mockRestore();
  });
  it("orders the README's picture as the events do", async () => {
    await bigBoard();
    for (const id of [3, 40, 131, 9]) await setStatus(env.DB, id, id % 2 ? "progress" : "ready", "x");
    const got = await boardNow(env.DB), ids = (statuses, n) => all(`SELECT r.id FROM requests r WHERE r.status IN (${statuses}) ORDER BY r.step_at DESC, r.id DESC LIMIT ${n}`).then(l => l.map(x => x.id));
    expect(got.going.map(r => r.id)).toEqual(await ids("'progress', 'ready'", 4));
    expect(got.released.map(r => r.id)).toEqual(await ids("'released'", 5));
  });
});

describe("the migration", () => {
  it("fills both for the items of before it, as the rules say", async () => {
    await bigBoard();
    await run("UPDATE people SET blocked = 1 WHERE id % 9 = 0"); await run("UPDATE people SET seasoned_at = 9e15 WHERE id % 5 = 0"); await run("UPDATE votes SET imported = 1 WHERE person_id % 10 = 0");
    await run("UPDATE events SET step = (SELECT status FROM requests WHERE id = request_id) WHERE id % 3 = 0"); await run("UPDATE events SET step = NULL WHERE id % 50 = 0");
    await run("UPDATE requests SET votes_n = 0, step_at = NULL");
    const fill = env.TEST_MIGRATIONS.find(m => m.name.startsWith("0043")).queries.filter(q => /(^|\n)\s*UPDATE requests SET votes_n[\s\S]*step_at = COALESCE/.test(q) && !q.includes("TRIGGER"));
    expect(fill).toHaveLength(1);
    await run(fill[0]);
    for (const r of await all(`SELECT r.id, r.votes_n AS votes, r.step_at AS at, ${VOTES} AS n, ${STEP_AT} AS step FROM requests r`)) expect([r.votes, r.at], r.id).toEqual([r.n, r.step]);
  });
});

describe("the two counts of changes", () => {
  it("one vote moves the pages' count once; what no page shows moves nothing, and the line's own things only the line's", async () => {
    const id = await request({ status: "accepted" }), p = await person("sami"), young = await person("young", { young: true }), before = [];
    const moved = async f => { before.splice(0, 2, ...await counts()); await f(); const now = await counts(); return [now[0] - before[0], now[1] - before[1]]; };
    expect(await moved(() => vote(id, p))).toEqual([1, 0]);
    expect(await moved(() => vote(id, young))).toEqual([0, 0]);
    expect(await moved(() => run("DELETE FROM votes WHERE person_id = ?", p))).toEqual([1, 0]);
    for (const col of ["vector_at", "review_told_at", "asked_reminded", "crash", "taken_down_from"]) expect(await moved(() => run(`UPDATE requests SET ${col} = 1 WHERE id = ?`, id)), col).toEqual([0, 0]);
    expect(await moved(() => run("UPDATE requests SET area = 'site' WHERE id = ?", id))).toEqual([0, 0]);
    for (const col of ["lang", "urgent"]) expect(await moved(() => run(`UPDATE requests SET ${col} = 1 WHERE id = ?`, id)), col).toEqual([0, 1]);
    expect(await moved(() => run("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, created_at) VALUES (?, 'x', 'comment', '{}', 's', 1)", p))).toEqual([0, 1]);
    expect(await moved(() => run("UPDATE mcp_drafts SET status = 'done'"))).toEqual([0, 1]);
    expect(await moved(() => run("DELETE FROM mcp_drafts"))).toEqual([0, 1]);
    // Every other column of an item is on some page
    const cols = (await all("SELECT name FROM pragma_table_info('requests')")).map(c => c.name), quiet = ["id", "vector_at", "review_told_at", "asked_reminded", "crash", "taken_down_from", "area", "lang", "urgent", "votes_n", "step_at"];
    for (const col of cols.filter(c => !quiet.includes(c))) expect(await moved(() => run(`UPDATE requests SET ${col} = ${col} WHERE id = ?`, id)), `${col}: say in migrations who reads it (changes_requests_update)`).toEqual([1, 0]);
  });
  it("a visitor's page stays kept while a session writes drafts", async () => {
    const [, p] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", title: "One" }), m = meter(), envOver = { DB: m.DB, PAGE_CACHE_SECONDS: "300" };
    const cost = async () => { m.reset(); expect((await call(`/board/${id}`, { envOver })).status).toBe(200); return m.rows(); };
    await cost(); expect(await cost()).toBeLessThanOrEqual(2);
    await run("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'comment', '{}', 's', ?, 1)", p, id);
    expect(await cost()).toBeLessThanOrEqual(2);
    await vote(id, p); expect(await cost()).toBeGreaterThan(2);
  });
});

describe("the versions with something planned", () => {
  it("are the same as before, in a few rows", async () => {
    await bigBoard();
    for (const [v, status] of [["1.1.4", "accepted"], ["1.10.0", "progress"], ["1.2.0", "closed"], ["1.0.9", "new"]]) await request({ planned_for: v, status }).then(id => run("UPDATE requests SET planned_for = ? WHERE id = ?", v, id));
    const m = meter(), rows = async f => { m.reset(); return [await f({ ...env, DB: m.DB }), m.rows()]; };
    const [planned, a] = await rows(e => plannedVersions(e.DB)), [choices, b] = await rows(e => planChoices(e));
    expect(planned).toEqual(["1.1.3", "1.1.4", "1.10.0"]);
    expect(choices).toEqual(expect.arrayContaining(["1.0.9", "1.1.3", "1.1.4", "1.2.0", "1.10.0"]));
    expect(a, m.top()).toBeLessThanOrEqual(35); expect(b).toBeLessThanOrEqual(35);
    await run("UPDATE requests SET planned_for = NULL");
    expect(await plannedVersions(env.DB)).toEqual([]);
  });
});

describe("the watch on the kept numbers", () => {
  const nine = h => ({ cron: "*/15 * * * *", scheduledTime: Date.UTC(2026, 11, 22, h) }), tick = h => worker.scheduled(nine(h), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
  const alarm = async () => (await all("SELECT key FROM alarms WHERE key = 'kept' AND off_at IS NULL")).length;
  it("finds a number that is wrong and names it, once a day; a right one lights nothing", async () => {
    const [c, p] = await signedIn("tarik", { github: "tarikbc", maint: true }), ids = [];
    for (let i = 0; i < 3; i++) ids.push(await request({ status: "accepted", title: "Item " + i }));
    await vote(ids[0], p); await setStatus(env.DB, ids[1], "progress", "Now in progress");
    await tick(9); expect(await alarm()).toBe(0);
    await run("UPDATE requests SET votes_n = 5 WHERE id = ?", ids[0]);
    // The date of the step before it, as when a change of status is missed
    const right = (await all("SELECT step_at FROM requests WHERE id = ?", ids[1]))[0].step_at;
    await run("UPDATE requests SET step_at = 1000 WHERE id = ?", ids[1]);
    await tick(10); expect(await alarm()).toBe(0);
    await tick(9); expect(await alarm()).toBe(1);
    // It is not mended, and is found again the next day
    expect((await all("SELECT votes_n FROM requests WHERE id = ?", ids[0]))[0].votes_n).toBe(5);
    const tok = await toolToken(c), s = await session(tok), utc = t => new Date(t).toISOString().slice(0, 16).replace("T", " ") + " UTC";
    const seen = async () => (await tool(tok, s.id, "control_room")).data.alarms.find(a => a.key === "kept");
    expect(await seen()).toMatchObject({ on: true, level: "warn", station: "backlog", title: "A kept number is wrong", wrong: [{ id: ids[0], what: "votes", kept: 5, counted: 1 }, { id: ids[1], what: "step", kept: "1970-01-01 00:00 UTC", counted: utc(right) }] });
    expect((await seen()).detail).toBe(`#${ids[0]}, votes: 5, counted 1; #${ids[1]}, step since 1970-01-01 00:00 UTC, by its events ${utc(right)}`);
    expect(await (await call("/board/control-room", { cookie: c })).text()).toContain(`#${ids[0]}, votes: 5, counted 1`);
    // One item counted again, then all
    expect((await tool(tok, s.id, "recount", { id: ids[0] })).data).toMatchObject({ items: 1, mended: [{ id: ids[0], what: "votes", kept: 5, counted: 1 }] });
    expect((await seen()).wrong).toHaveLength(1);
    expect((await tool(tok, s.id, "recount")).data).toMatchObject({ items: 3, mended: [{ id: ids[1], what: "step" }] });
    expect(await seen()).toMatchObject({ on: false });
    expect((await all("SELECT votes_n, step_at FROM requests WHERE id IN (?, ?) ORDER BY id", ids[0], ids[1])).map(r => [r.votes_n, r.step_at])).toEqual([[1, expect.any(Number)], [0, right]]);
    expect((await tool(tok, s.id, "recount")).data.mended).toEqual([]);
    expect((await tool(tok, s.id, "recount", { id: 9999 })).content[0].text).toMatch(/No item #9999/);
    await tick(9); expect(await alarm()).toBe(0);
    const [d] = await signedIn("dev", { github: "dev" }), dt = await toolToken(d), ds = await session(dt);
    expect((await tool(dt, ds.id, "recount")).error).toBeTruthy();
  });
  it("goes over every item in a few days, for a few hundred rows a day, and none is wrong after a day of changes", async () => {
    await bigBoard();
    // The fixture writes its events by hand, each in one step only
    await run("UPDATE requests SET step_at = COALESCE((SELECT MIN(created_at) FROM events e WHERE e.request_id = requests.id AND e.step = requests.status), updated_at)");
    for (const id of [3, 60, 130, 200, 235]) for (const status of ["accepted", "progress", "ready", "progress", "released"]) await setStatus(env.DB, id, status, "Now " + status);
    await run("UPDATE requests SET votes_n = 99 WHERE id = 353");
    const m = meter(), found = [];
    for (let day = 0; day < 6; day++) { m.reset(); found.push(await checkKept(m.DB)); expect(m.rows(), m.top()).toBeLessThanOrEqual(900); }
    expect(found.slice(0, 5)).toEqual([[], [], [], [], []]);
    expect(found[5]).toEqual([{ id: 353, what: "votes", kept: 99, counted: 0 }]);
    // The next round starts at the first item, and looks at the wrong one too
    expect(await checkKept(env.DB)).toEqual(found[5]);
    await recount(env.DB, 353); expect(await checkKept(env.DB)).toEqual([]);
  });
});
