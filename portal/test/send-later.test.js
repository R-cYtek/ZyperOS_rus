// A reply about a contributor's pull request and that pull request are one row,
// and its third answer, "Send it and put it away" (src/decisions.js, src/for-you.js,
// src/pull-holds.js, src/plans.js).
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { newMachine } from "../src/machines.js";
import { line, snapshot, recordAlarms } from "../src/control-room.js";
import { UNDO_MS, dropOldDecisions } from "../src/decisions.js";

const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR;
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const wait = (what, ago, o = {}) => ({ what, since: Date.now() - ago, last: Date.now() - ago, ...o });
const github = (waits, at = Date.now() - 1000, o = {}) => run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at, merged: [], releases: [], form: 2, out: [], open: [{ n: 955, title: "A quieter <wheel>", branch: "wheel", author: "jhb", outside: true, created: Date.now() - 9 * DAY, waits, ...o }] }));
const REPLY = { kind: "reply", level: 1, who: "jhb", question: "Answer jhb?", why: "It goes in after 1.1.3", later: { after: "1.1.3", plan: "1.1.4" }, reply: { to: "jhb", url: "https://github.com/tarikbc/ZyperOS/pull/955", text: "It goes in after 1.1.3." } };
const { later: LATER, ...PLAIN } = REPLY;

let c, me, tok, sid, item;
const mcp = (name, args = {}) => tool(tok, sid, name, args);
const data = async (name, args) => { const r = await mcp(name, args); expect(r.isError, JSON.stringify(r.content)).toBeFalsy(); return r.data; };
const refused = async (name, args) => { const r = await mcp(name, args); expect(r.isError, JSON.stringify(r)).toBe(true); return r.content[0].text; };
const pageOf = async (q = "") => (await call("/board/control-room" + q, { cookie: c })).text();
const laneOf = t => t.split('id="for-you"')[1].split("</section>")[0];
// The rows that wait, and the answered ones
const lists = t => { const l = laneOf(t), cut = l.indexOf('id="fy-answered"'), ids = s => [...s.matchAll(/<details class="fy [^>]* id="fy-([\w-]+)"/g)].map(m => m[1]).sort(); return cut < 0 ? [ids(l), []] : [ids(l.slice(0, cut)), ids(l.slice(cut))]; };
const rows = async () => lists(await pageOf());
const post = async (path, form) => { const r = await call("/board/control-room/" + path, { method: "POST", cookie: c, form, headers: { "x-zb-async": "1" } }); expect(r.status).toBe(200); return (await r.json()).ok; };
const seen = async () => String(JSON.parse((await one("SELECT value FROM settings WHERE key = 'control_room_github'")).value).at);
const answer = async (id, key = "later", o = {}) => post(`decisions/${id}`, { version: "1", answer: key, text: "It goes in after 1.1.3.", seen: await seen(), ...o });
const past = (id, ms = UNDO_MS) => run("UPDATE decisions SET answered_at = answered_at - ? WHERE id = ?", ms, id);
const planOf = async () => (await one("SELECT planned_for FROM requests WHERE id = ?", item)).planned_for;
const events = async () => (await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id").bind(item).all()).results.map(e => e.text).filter(x => x !== "Set by the test");
const alarm = async () => line(await snapshot(env, null)).alarms.find(a => a.key === "contributors").on;

beforeEach(async () => {
  await wipe();
  [c, me] = await signedIn("Tarik C", { github: "tarikbc", maint: true });
  tok = await toolToken(c); sid = (await session(tok)).id;
  await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('versions', '1.1.2')");
  await github([wait("answer", 5 * HOUR)]);
  item = await request({ title: "A quieter wheel", status: "accepted" });
  await run("INSERT INTO prs (number, request_id, rel, state) VALUES (955, ?, 'fixes', 'open')", item);
});

describe("one row", () => {
  it("of the reply and its pull request, with the older wait, the title, the draft and the link; counted once", async () => {
    expect(await rows()).toEqual([["pr-955"], []]);
    const { id } = await data("ask", PLAIN), t = await pageOf(), l = laneOf(t);
    expect(lists(t)).toEqual([[`decision-${id}`], []]);
    expect(l).toContain('For you <span class="cnt some">1</span>');
    expect(l).toContain('<span class="who">jhb<small>waits 5 hours</small></span><span class="q">Answer jhb?<small>#955 A quieter &lt;wheel&gt;</small></span>');
    expect(l).toContain('<span class="tg contributor">Contributor</span>');
    expect(l).toContain("<dt>An answer</dt><dd>waits 5 hours</dd>");
    expect(l).toContain("\nIt goes in after 1.1.3.</textarea>");
    expect(l).toContain('href="https://github.com/tarikbc/ZyperOS/pull/955" target="_blank" rel="noopener">Open on GitHub<');
    expect(l).not.toContain("Not yet");
    // The draft's own wait, when it is the older one
    await run("UPDATE decisions SET since = ? WHERE id = ?", Date.now() - 2 * DAY, id);
    expect(laneOf(await pageOf())).toContain("waits 2 days");
    expect(await alarm()).toBe(true);
    // A link to the pull request opens it
    expect(laneOf(await pageOf("?row=pr-955"))).toContain(`data-says="Reply to jhb" id="fy-decision-${id}" open>`);
  });
  it("the tools show the same one, with the decision and the pull request", async () => {
    const { token } = await newMachine(env, me, "Mac");
    expect((await call("/board/machine", { method: "POST", headers: { Authorization: "Bearer " + token }, body: JSON.stringify({ lanes: [], coordinator: { session: "co-1", host: "local_1", beat: new Date().toISOString().replace(/\.\d+Z$/, "Z") } }) })).status).toBe(200);
    expect((await data("coordinator_rows")).rows).toMatchObject([{ id: "pr-955", pr: 955 }]);
    const { id } = await data("ask", PLAIN), mine = { id: `decision-${id}`, decision: id, pr: 955, who: "jhb", about: "#955 A quieter <wheel>" };
    expect((await data("control_room")).for_you).toMatchObject([mine]);
    expect(await data("coordinator_rows")).toMatchObject({ rows: [], replies_with_maintainer: [mine] });
  });
  it("until the reply went out; one that is not sent gives the pull request its own row back", async () => {
    const { id } = await data("ask", PLAIN);
    expect(await answer(id, "send")).toBe("answered");
    expect(await rows()).toEqual([[], [`decision-${id}`]]);
    await past(id); await data("decision_progress", { id, state: "in work" });
    expect(await rows()).toEqual([[], [`decision-${id}`]]);
    await data("decision_progress", { id, state: "done" });
    // GitHub was not read since
    expect(await rows()).toEqual([[], [`decision-${id}`]]);
    await github([wait("answer", 5 * HOUR)], Date.now() + 50);
    expect(await rows()).toEqual([["pr-955"], [`decision-${id}`]]);
    const b = await data("ask", { ...PLAIN, question: "Again?" });
    expect((await rows())[0]).toEqual([`decision-${b.id}`]);
    expect(await answer(b.id, "ignore")).toBe("answered");
    expect((await rows())[0]).toEqual(["pr-955"]);
  });
  it("a pull request with no draft, and a reply about something else, are their own rows", async () => {
    const { id } = await data("ask", { ...PLAIN, reply: { ...PLAIN.reply, url: "https://github.com/other/ZyperOS/pull/955" } });
    expect((await rows())[0]).toEqual([`decision-${id}`, "pr-955"]);
    const b = await data("ask", { ...PLAIN, question: "Issue?", reply: { ...PLAIN.reply, url: "https://github.com/tarikbc/ZyperOS/issues/955" } });
    expect((await rows())[0]).toHaveLength(3);
    await data("revise", { id: b.id, reply: { url: "https://github.com/tarikbc/ZyperOS/pull/955#issuecomment-1" } });
    expect((await rows())[0]).toEqual([`decision-${id}`, `decision-${b.id}`]);
  });
});

describe("Send it and put it away: what a session asks", () => {
  it("is there only when the draft names the version it waits for, between the two, with what it does", async () => {
    const plain = await data("ask", PLAIN);
    expect(laneOf(await pageOf())).not.toContain("Send it and put it away");
    await data("withdraw", { id: plain.id, why: "x" });
    const { id } = await data("ask", REPLY), l = laneOf(await pageOf());
    expect([...l.matchAll(/name="answer" value="(\w+)"( checked)?/g)].map(m => [m[1], !!m[2]])).toEqual([["send", true], ["later", false], ["ignore", false]]);
    expect(l).toContain(`<b data-short="Send, put away">Send it and put it away</b><small>Comes back when 1.1.3 is out, or when jhb does something new. Plans #${item} for 1.1.4.</small>`);
    // The asker suggests it: it is first, and picked. Its words are the Board's own
    await data("revise", { id, answers: [{ key: "later", label: "Later!" }, { key: "send", label: "Send it" }, { key: "ignore", label: "Do not send" }] });
    const m = laneOf(await pageOf());
    expect(m).toMatch(/value="later" checked><span><b data-short="Send, put away">Send it and put it away<\/b> <span class="tg">Suggested<\/span><small>Why: It goes in after 1\.1\.3<\/small><small>Comes back when 1\.1\.3/);
    expect(m).not.toContain("Later!");
    // Taken out again
    await data("revise", { id, later: null });
    expect(laneOf(await pageOf())).not.toContain("Send it and put it away");
  });
  it("a version that the Board does not have, or that is out, is refused, and says so", async () => {
    const ask = later => refused("ask", { ...REPLY, later });
    expect(await ask({ after: "1.1.9", plan: "1.2.0" })).toBe("The Board has no version 1.1.9. It has 1.1.3, 1.1.4, 1.2.0.");
    expect(await ask({ after: "1.1.3", plan: "7.0.0" })).toBe("The Board has no version 7.0.0. It has 1.1.3, 1.1.4, 1.2.0.");
    expect(await ask({ after: "1.1.2", plan: "1.1.4" })).toContain("1.1.2 is out already");
    expect(await ask({ after: "1.1.4", plan: "1.1.3" })).toBe("later.plan is a version after 1.1.4.");
    expect(await ask({ after: "soon" })).toBe("later.after is a version, such as 1.1.3.");
    expect(await refused("ask", { ...REPLY, reply: { ...REPLY.reply, url: "https://discord.com/channels/1/2/3" } })).toContain("later is for a reply whose url is a pull request");
    await run("DELETE FROM prs");
    expect(await ask(LATER)).toContain("has no open item on the Board, so there is nothing to plan for 1.1.4");
    const { id } = await data("ask", { ...REPLY, later: { after: "1.1.3" } });
    expect(laneOf(await pageOf())).toContain("<small>Comes back when 1.1.3 is out, or when jhb does something new.</small>");
    expect(JSON.parse((await one("SELECT later FROM decisions WHERE id = ?", id)).later)).toEqual({ after: "1.1.3", plan: null, items: [] });
  });
  it("another version is another question", async () => {
    const { id } = await data("ask", REPLY);
    expect(await data("ask", REPLY)).toMatchObject({ id, already: true });
    expect(await data("revise", { id, later: { after: "1.1.4", plan: "1.2.0" } })).toMatchObject({ version: 2 });
    expect(await answer(id)).toBe("not-same");
  });
});

describe("Send it and put it away: what the one answer does", () => {
  it("the reply goes to its session, the pull request is out of the lists and of the alarm, and its item is planned", async () => {
    const { id } = await data("ask", REPLY);
    expect(await answer(id, "later", { text: "Mine." })).toBe("answered");
    const t = await pageOf(), l = laneOf(t);
    expect(lists(t)).toEqual([[], [`decision-${id}`]]);
    expect(l).toContain('<b class="said">Send it and put it away</b>');
    // What it waited for is not beside the answer it got
    expect(l).not.toContain("<dd>waits 5 hours</dd>");
    expect(l).toContain(`<p class="fyn">Comes back when 1.1.3 is out, or when jhb does something new. Plans #${item} for 1.1.4.</p>`);
    expect(await alarm()).toBe(false);
    // Nothing that others see changed while it can be undone
    expect([await planOf(), await events()]).toEqual([null, []]);
    await past(id);
    const got = await data("decision_progress", { id, state: "in work" });
    expect(got.answer).toMatchObject({ key: "later", label: "Send it and put it away", text: "Mine.", edited: true });
    expect(got.next).toContain(`Send the text now. The Board did the rest: pull request #955 is out of the maintainer's lists until 1.1.3 is out, and #${item} is planned for 1.1.4.`);
    expect([await planOf(), await events()]).toEqual(["1.1.4", ["Planned for 1.1.4"]]);
    // A second word of the session plans nothing again, whatever was planned since
    await run("UPDATE requests SET planned_for = '1.2.0' WHERE id = ?", item);
    await data("decision_progress", { id, state: "in work", note: "Half way" }); await data("decision_progress", { id, state: "done", note: "Sent" });
    expect([await planOf(), await events()]).toEqual(["1.2.0", ["Planned for 1.1.4"]]);
    await github([wait("answer", 5 * HOUR)], Date.now() + 50);
    expect(await rows()).toEqual([[], [`decision-${id}`, "pr-955"]]);
    expect(laneOf(await pageOf())).toContain("It comes back when 1.1.3 is out, or when jhb does something new.");
    expect((await data("control_room")).not_yet).toMatchObject([{ pr: 955, until_version: "1.1.3" }]);
  });
  it("an answer with nothing to do after it plans too, and an item that was planned moves", async () => {
    await run("UPDATE requests SET planned_for = '1.1.3' WHERE id = ?", item);
    const { id } = await data("ask", REPLY);
    await answer(id); await past(id); await data("decision_progress", { id, state: "done" });
    expect([await planOf(), await events()]).toEqual(["1.1.4", ["Moved from 1.1.3 to 1.1.4"]]);
  });
  it("Undo takes back all three", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id, "later", { text: "Mine.", thoughts: "After the release" });
    expect(await post(`decisions/${id}/undo`, {})).toBe("undone");
    const t = await pageOf();
    expect(lists(t)).toEqual([[`decision-${id}`], []]);
    expect(laneOf(t)).toContain("\nMine.</textarea>");
    expect(await alarm()).toBe(true);
    await past(id);
    expect(await refused("decision_progress", { id, state: "in work" })).toContain("Do not act");
    expect([await planOf(), await events()]).toEqual([null, []]);
    await data("withdraw", { id, why: "x" });
    expect((await rows())[0]).toEqual(["pr-955"]);
  });
  it("a plain Send it hides nothing and plans nothing", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id, "send"); expect(await alarm()).toBe(true);
    await past(id); await data("decision_progress", { id, state: "done" });
    expect([await planOf(), await one("SELECT held FROM decisions")]).toEqual([null, { held: 0 }]);
  });
  it("it needs the words of the reply, and is about what the page showed", async () => {
    const { id } = await data("ask", { ...REPLY, answers: [{ key: "later", label: "x" }, { key: "send", label: "Send it" }, { key: "ignore", label: "Do not send" }] });
    for (const key of ["later", "send"]) expect(await answer(id, key, { text: " " })).toBe("not-empty");
    const was = await seen();
    await github([wait("answer", 0, { did: "wrote" })], Date.now() - 1);
    expect(await answer(id, "later", { seen: String(Number(was) - 1000) })).toBe("not-same");
  });
});

describe("it comes back by itself, and says why", () => {
  const sent = async () => { const { id } = await data("ask", REPLY); await answer(id); await past(id); await data("decision_progress", { id, state: "done" }); await run("UPDATE decisions SET answered_at = answered_at - ?, closed_at = closed_at - ? WHERE id = ?", 3 * DAY, 3 * DAY, id); return id; };
  it("when the version is out, however long that took", async () => {
    await sent();
    await run("UPDATE decisions SET answered_at = answered_at - ?", 40 * DAY);
    expect(await rows()).toEqual([[], ["pr-955"]]);
    await run("UPDATE settings SET value = '1.1.2,1.1.3-rc.4' WHERE key = 'versions'");
    expect(await rows()).toEqual([[], ["pr-955"]]);
    await run("UPDATE settings SET value = '1.1.3,1.1.3-rc.4' WHERE key = 'versions'");
    const t = await pageOf();
    expect(lists(t)).toEqual([["pr-955"], []]);
    expect(laneOf(t)).toContain("<small>You put it away 43 days ago. 1.1.3 is out.</small>");
    expect(await alarm()).toBe(true);
    // And can be put away again
    expect(await post("pulls/955/hold", { seen: await seen() })).toBe("held");
    expect(await rows()).toEqual([[], ["pr-955"]]);
  });
  it("when its author does something new", async () => {
    await sent();
    for (const [did, says] of [["pushed", "jhb pushed a commit."], ["wrote", "jhb wrote a comment."], ["asked", "jhb asked for a review."], ["ready", "jhb marked it as ready."], [undefined, "Something new came since."]]) {
      await github([wait("run", 5 * DAY), wait("answer", 0, { did, last: Date.now() + 10 })], Date.now() + 20);
      const t = await pageOf();
      expect(lists(t)).toEqual([["pr-955"], []]);
      expect(laneOf(t)).toContain(`<small>You put it away 3 days ago. ${says}</small>`);
    }
  });
  it("when no session took the answer in a day, for the reply never went out", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id); await past(id, DAY + MIN);
    const t = await pageOf();
    expect(lists(t)).toEqual([["pr-955"], [`decision-${id}`]]);
    expect(laneOf(t)).toContain("<small>No session took your answer within a day, so the reply did not go out.</small>");
    expect([await planOf(), await alarm()]).toEqual([null, true]);
  });
  it("when the session asks something else, or withdraws", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id); await data("revise", { id, question: "Now?" });
    expect([await rows(), await alarm()]).toEqual([[[`decision-${id}`], []], true]);
    await answer(id, "later", { version: "2" }); await data("withdraw", { id, why: "Not needed" });
    expect([(await rows())[0], await alarm()]).toEqual([["pr-955"], true]);
  });
  it("the hold ends with its answer, and a row with nothing to wait for stops neither the page nor the alarms", async () => {
    const held = async id => one("SELECT held, seen FROM decisions WHERE id = ?", id), none = { held: 0, seen: null };
    // The new version of it names no version to wait for
    const a = await data("ask", REPLY);
    await answer(a.id); expect(await held(a.id)).toEqual({ held: 1, seen: expect.any(Number) });
    await data("revise", { id: a.id, later: null });
    expect([await rows(), await alarm()]).toEqual([[[`decision-${a.id}`], []], true]);
    await recordAlarms(env);
    expect(await held(a.id)).toEqual(none);
    await data("withdraw", { id: a.id, why: "x" });
    // Undo, and a withdraw, end it too
    const b = await data("ask", REPLY);
    await answer(b.id); await post(`decisions/${b.id}/undo`, {}); expect(await held(b.id)).toEqual(none);
    await answer(b.id); await data("withdraw", { id: b.id, why: "x" }); expect(await held(b.id)).toEqual(none);
    // Whatever left a row like that, it is passed by
    const WHOLE = '{"after":"1.1.3","plan":null,"items":[]}', then = Date.now() - DAY;
    for (const [state, key, later] of [["done", "later", null], ["done", "send", WHOLE], ["open", "later", WHOLE]]) {
      await run("UPDATE decisions SET held = 1, seen = ?, state = ?, answer = ?, later = ?, answered_at = ?, closed_at = ? WHERE id = ?", Date.now(), state, key, later, then, state === "open" ? null : then, b.id);
      expect([(await rows())[0], await alarm()]).toEqual([[state === "open" ? `decision-${b.id}` : "pr-955"], true]);
    }
    await recordAlarms(env);
    expect(await alarm()).toBe(true);
  });
  it("when the maintainer takes it back after the reply went out", async () => {
    await sent();
    expect(await post("pulls/955/hold/undo", {})).toBe("undone");
    expect(await rows()).toEqual([["pr-955"], []]);
    expect(await post("pulls/955/hold/undo", {})).toBe("not-same");
  });
  it("is kept while it counts, a year at most", async () => {
    const id = await sent(), t = Date.now();
    await dropOldDecisions(env.DB, t + 200 * DAY); expect(await one("SELECT id FROM decisions WHERE id = ?", id)).toEqual({ id });
    await dropOldDecisions(env.DB, t + 400 * DAY); expect(await one("SELECT id FROM decisions WHERE id = ?", id)).toBeNull();
  });
});
