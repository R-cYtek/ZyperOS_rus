// What takes a vote, and what a press does in each state (src/vote-rule.js)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person, vote } from "./helpers.js";
import { setStatus } from "../src/db.js";
import { canVote, canSame, TAKES } from "../src/vote-rule.js";
import { boardNow } from "../src/readme.js";
import { cardSvg } from "../src/card.js";
import { requestById } from "../src/db.js";
import { notify } from "../src/notify.js";
import { meter } from "./rows.js";
import { mergePeople } from "../src/auth/oauth.js";
import { countSeasoned } from "../src/trust.js";

beforeEach(wipe);
const text = async r => (await r).text();
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const votes = async id => (await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = ?", id)).n;
const press = (id, cookie, form = {}, headers = {}) => call(`/board/${id}/vote`, { method: "POST", cookie, form, headers });
const said = r => (r.headers.get("set-cookie") || "").match(/zb_ok=([\w-]+)/)?.[1];
const plan = (id, v) => env.DB.prepare("UPDATE requests SET planned_for = ? WHERE id = ?").bind(v, id).run();
const PAGE = { "sec-fetch-dest": "empty" }, NOW = { ...PAGE, "x-zb-async": "1" };

describe("the rule", () => {
  it("says the same in the pages and in the database, for each kind, step and plan", async () => {
    for (const kind of ["idea", "bug"]) for (const status of ["new", "accepted", "progress", "ready", "released", "closed", "merged", "hidden", "draft"]) for (const v of [null, "1.1.3"]) {
      const id = await request({ kind, status }); if (v) await plan(id, v);
      const r = await requestById(env.DB, id);
      expect(!!(await one(`SELECT 1 FROM requests r WHERE r.id = ? AND ${TAKES}`, id)), `${kind} ${status} ${v}`).toBe(canVote(r) || canSame(r));
    }
  });
  it("an idea takes votes until a version has it or somebody works on it, and again when it comes back", async () => {
    const [c] = await signedIn("noor"), id = await request({ status: "accepted" });
    expect(said(await press(id, c))).toBe("voted"); expect(await votes(id)).toBe(1);
    expect(said(await press(id, c))).toBe("unvoted"); expect(await votes(id)).toBe(0);
    for (const s of ["progress", "ready"]) { await setStatus(env.DB, id, s, "x"); expect(said(await press(id, c)), s).toBe("vote-closed"); expect(await votes(id)).toBe(0); }
    await setStatus(env.DB, id, "released", "x"); await env.DB.prepare("DELETE FROM follows").run(); expect(said(await press(id, c))).toBe("vote-out");
    expect(await one("SELECT COUNT(*) AS n FROM follows")).toEqual({ n: 0 });
    await setStatus(env.DB, id, "accepted", "x"); await plan(id, "1.1.3"); expect(said(await press(id, c))).toBe("vote-closed");
    await plan(id, null); expect(said(await press(id, c))).toBe("voted"); expect(await votes(id)).toBe(1);
  });
  it("a vote that was given stays, and its person hears the next steps", async () => {
    const [c, p] = await signedIn("noor"), id = await request({ status: "accepted" });
    await press(id, c); await setStatus(env.DB, id, "progress", "x");
    expect(said(await press(id, c))).toBe("vote-stays"); expect(await votes(id)).toBe(1);
    await notify(env, { waitUntil() {} }, id, "Ready to test.");
    expect((await one("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?", p)).n).toBe(1);
  });
  it("a late one follows the item, as its line says", async () => {
    const [c, p] = await signedIn("noor"), id = await request({ status: "progress" });
    expect(said(await press(id, c))).toBe("vote-closed");
    expect(await one("SELECT 1 AS y FROM follows WHERE request_id = ? AND person_id = ?", id, p)).toEqual({ y: 1 });
  });
  it("an open page hears it too: this script by its word, the one from before by the page it then gets", async () => {
    const [c] = await signedIn("noor"), id = await request({ status: "progress" });
    expect(await (await press(id, c, {}, NOW)).json()).toMatchObject({ ok: "vote-closed" });
    expect((await press(id, c, {}, PAGE)).status).toBe(503);
    expect(said(await press(id, c))).toBe("vote-closed");
    expect((await call("/board/board.js")).status).toBe(200);
  });
});

describe("a bug", () => {
  it("takes Same here with a handheld, also while somebody works on it, and shows on what it happens", async () => {
    const [c] = await signedIn("noor"), id = await request({ kind: "bug", status: "progress", handheld: "R36S" });
    expect(said(await press(id, c, { handheld: "TrimUI Brick" }))).toBe("same");
    expect((await one("SELECT handheld FROM votes WHERE request_id = ?", id)).handheld).toBe("TrimUI Brick");
    expect(await text(call(`/board/${id}`))).toContain("R36S, TrimUI Brick");
    // Pressed again with another one: changed, not taken back
    await press(id, c, { handheld: "GKD Pixel 2" });
    expect(await votes(id)).toBe(1); expect((await one("SELECT handheld FROM votes WHERE request_id = ?", id)).handheld).toBe("GKD Pixel 2");
    expect(await text(call(`/board/${id}`))).toContain("R36S, GKD Pixel 2</p>");
    // A handheld that is not on the list is not kept
    const [d] = await signedIn("mila"); await press(id, d, { handheld: "<b>x</b>" });
    expect((await one("SELECT COUNT(*) AS n FROM votes WHERE handheld LIKE '%<%'")).n).toBe(0);
    await setStatus(env.DB, id, "ready", "x"); const [e] = await signedIn("theo");
    expect(said(await press(id, e, { handheld: "R36S" }))).toBe("vote-closed");
    expect(await text(call(`/board/${id}`))).not.toContain('id="same"');
  });
});

describe("the handhelds of a bug", () => {
  const on = async id => (await one("SELECT same_on FROM requests WHERE id = ?", id)).same_on, say = (id, p, h) => env.DB.prepare("INSERT INTO votes (request_id, person_id, handheld) VALUES (?, ?, ?)").bind(id, p, h).run();
  it("are kept on it by each write, so its page reads no vote however many there are", async () => {
    const id = await request({ kind: "bug", status: "progress" }), m = meter(), cost = async () => { m.reset(); await (await call(`/board/${id}`, { envOver: { DB: m.DB } })).text(); return m.rows(); };
    const none = await cost(); expect(await on(id)).toBe(null);
    const all = []; for (let i = 0; i < 12; i++) { all.push(await person("p" + i)); await say(id, all[i], ["R36S", "TrimUI Brick", "GKD Pixel 2", null][i % 4]); }
    expect((await on(id)).split(",").sort()).toEqual(["GKD Pixel 2", "R36S", "TrimUI Brick"]);
    expect(await cost()).toBe(none);
    await env.DB.prepare("DELETE FROM votes WHERE handheld = 'R36S'").run(); expect((await on(id)).split(",").sort()).toEqual(["GKD Pixel 2", "TrimUI Brick"]);
    await env.DB.prepare("UPDATE votes SET handheld = 'R36H' WHERE handheld = 'TrimUI Brick'").run(); expect((await on(id)).split(",").sort()).toEqual(["GKD Pixel 2", "R36H"]);
    await env.DB.prepare("DELETE FROM votes WHERE request_id = ?").bind(id).run(); expect(await on(id)).toBe(null);
  });
  it("are of the votes that count: not of a blocked person, and of a young account from the day its votes count", async () => {
    const id = await request({ kind: "bug", status: "progress" }), a = await person("a"), b = await person("b", { young: true });
    await say(id, a, "R36S"); await say(id, b, "R36H"); expect(await on(id)).toBe("R36S");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(a).run(); expect(await on(id)).toBe(null);
    await env.DB.prepare("UPDATE people SET blocked = 0 WHERE id = ?").bind(a).run(); expect(await on(id)).toBe("R36S");
    // Its day comes by the clock alone, and the timer counts it
    await env.DB.prepare("UPDATE people SET seasoned_at = ? WHERE id = ?").bind(Date.now() + 700, b).run(); expect(await on(id)).toBe("R36S");
    await new Promise(r => setTimeout(r, 2000)); await countSeasoned(env.DB); expect((await on(id)).split(",").sort()).toEqual(["R36H", "R36S"]);
  });
  it("stay with their person when two accounts become one, and go with a deleted account", async () => {
    const id = await request({ kind: "bug", status: "progress" }), a = await person("a"), [c, b] = await signedIn("b", { github: "b" });
    await say(id, a, "R36S"); await mergePeople(env.DB, b, a);
    expect(await one("SELECT person_id, handheld FROM votes WHERE request_id = ?", id)).toEqual({ person_id: b, handheld: "R36S" }); expect(await on(id)).toBe("R36S");
    await call("/board/me/delete", { method: "POST", cookie: c }); expect(await votes(id)).toBe(0); expect(await on(id)).toBe(null);
  });
  it("a new one ends the kept page, a vote for an idea writes nothing there", async () => {
    const n = async () => (await one("SELECT n FROM changes WHERE id = 1")).n, id = await request({ kind: "bug", status: "progress" }), p = await person("noor");
    await env.DB.prepare("INSERT INTO votes (request_id, person_id) VALUES (?, ?)").bind(id, p).run(); expect(await on(id)).toBe(null);
    const a = await n(); await env.DB.prepare("UPDATE votes SET handheld = 'R36S' WHERE request_id = ?").bind(id).run(); expect(await n()).toBe(a + 1); expect(await on(id)).toBe("R36S");
    const [c] = await signedIn("mila"), idea = await request({ status: "accepted" }); await press(idea, c, { handheld: "R36S" });
    expect([await votes(idea), await on(idea), (await one("SELECT handheld FROM votes WHERE request_id = ?", idea)).handheld]).toEqual([1, null, null]);
  });
});

describe("without an account", () => {
  const cookieOf = r => (r.headers.get("set-cookie") || "").match(/zb_want=[^;]+/)?.[0];
  it("Vote goes to a sign-in that names the item, and the vote counts right after it", async () => {
    const id = await request({ status: "accepted", title: "Play a game together" });
    const r = await press(id, undefined, { return: "board" }), to = r.headers.get("location");
    expect(to).toBe(`/board/signin?return=%2Fboard&for=vote.${id}`);
    const t = await text(call(to, { cookie: cookieOf(r) })); expect(t).toContain("Sign in to vote"); expect(t).toContain("Play a game together");
    const [c] = await signedIn("noor"), back = await call("/board", { cookie: `${c}; ${cookieOf(r)}` });
    expect(back.status).toBe(303); expect(said(back)).toBe("voted"); expect(await votes(id)).toBe(1);
    expect(back.headers.getSetCookie().some(x => /^zb_want=;/.test(x))).toBe(true);
  });
  it("a wish for an item that moved on, or that is not there, changes nothing", async () => {
    const id = await request({ status: "progress" }), [c] = await signedIn("noor");
    expect(said(await call("/board", { cookie: `${c}; zb_want=vote.${id}.` }))).toBe("vote-closed"); expect(await votes(id)).toBe(0);
    expect((await call("/board", { cookie: `${c}; zb_want=vote.999999.x` })).status).toBe(303);
    // The sign-in never says the title of an item that waits
    const fresh = await request({ title: "Not accepted yet" });
    expect(await text(call(`/board/signin?for=vote.${fresh}`, { cookie: `zb_want=vote.${fresh}.` }))).not.toContain("Not accepted yet");
  });
  it("a link alone makes nobody vote, and names nothing", async () => {
    const id = await request({ status: "accepted", title: "Vote for me" }), [c] = await signedIn("noor"), to = `/board/signin?return=%2Fboard%2F${id}&for=vote.${id}`;
    const r = await call(to); expect(r.headers.get("set-cookie") || "").not.toContain("zb_want"); expect(await r.text()).not.toContain("Vote for me");
    for (const path of [to, `/board/${id}?for=vote.${id}`, `/board?for=vote.${id}`]) await call(path, { cookie: c });
    // The press itself, sent from another site
    expect((await call(`/board/${id}/vote`, { method: "POST", headers: { Origin: "https://evil.example" } })).status).toBe(403);
    expect(await votes(id)).toBe(0);
  });
  it("another way to the sign-in ends the press before it, so the next person here does not vote", async () => {
    const id = await request({ status: "accepted" }), cookie = `zb_want=vote.${id}.`, drops = r => /zb_want=;[^]*Max-Age=0/.test(r.headers.get("set-cookie") || "");
    expect(drops(await call("/board/signin?return=%2Fboard", { cookie }))).toBe(true);
    expect(drops(await call(`/board/signin?for=vote.${id + 1}`, { cookie }))).toBe(true);
    expect(drops(await call(`/board/signin?for=vote.${id}`, { cookie }))).toBe(false);
    // The ways in on that page name it too; the address of one alone does not
    expect(await text(call(`/board/signin?for=vote.${id}`, { cookie }))).toContain(`for=vote.${id}`);
    expect(drops(await call(`/board/signin/github?for=vote.${id}`, { cookie }))).toBe(false); expect(drops(await call("/board/signin/github", { cookie }))).toBe(true);
  });
  it("Follow does the same", async () => {
    const id = await request({ status: "progress" }), r = await call(`/board/${id}/follow`, { method: "POST" }), [c, p] = await signedIn("noor");
    expect(said(await call(`/board/${id}`, { cookie: `${c}; ${cookieOf(r)}` }))).toBe("followed");
    expect(await one("SELECT 1 AS y FROM follows WHERE request_id = ? AND person_id = ?", id, p)).toEqual({ y: 1 });
  });
});

describe("the lists", () => {
  const ids = async q => [...(await text(q)).matchAll(/<a class="rt" href="\/board\/(\d+)"/g)].map(m => Number(m[1]));
  const buttons = t => (t.match(/class="do vote/g) || []).length;
  it("have each item once, and only an idea that nobody has chosen has a vote button", async () => {
    const at = {};
    for (const kind of ["idea", "bug"]) for (const status of ["accepted", "planned", "progress", "ready", "released"]) { const id = at[kind + status] = await request({ kind, status: status === "planned" ? "accepted" : status, title: `${kind} item ${status}` }); if (status === "planned") await plan(id, "1.1.3"); }
    expect(await ids(call("/board"))).toEqual([at.ideaaccepted]);
    expect(await ids(call("/board?f=bugs"))).toEqual([at.bugaccepted]);
    expect((await ids(call("/board?f=way"))).sort()).toEqual([at.ideaplanned, at.ideaprogress, at.bugplanned, at.bugprogress].sort());
    expect((await ids(call("/board?f=ready"))).sort()).toEqual([at.ideaready, at.bugready].sort());
    expect((await ids(call("/board?f=released"))).sort()).toEqual([at.ideareleased, at.bugreleased].sort());
    // A search looks in all of them, each row with its own action
    const t = await text(call("/board?q=item"));
    expect(buttons(t)).toBe(1); expect((t.match(/#test"/g) || []).length).toBe(2); expect((t.match(/#same"/g) || []).length).toBe(1); expect((t.match(/class="do follow/g) || []).length).toBe(4);
    expect(buttons(await text(call("/board/v/1.1.3")))).toBe(0);
    for (const [k, id] of Object.entries(at)) expect(buttons(await text(call(`/board/${id}`))), k).toBe(k === "ideaaccepted" ? 1 : 0);
  });
  it("show the newest few first, then the most voted, and a person's own list of what is left to vote on", async () => {
    const DAY = 86400000, old = [], [c, p] = await signedIn("noor"), kai = await person("kai");
    for (let i = 0; i < 4; i++) { const id = await request({ status: "accepted", title: `Old ${i}` }); await env.DB.prepare("UPDATE requests SET created_at = ?, step_at = ? WHERE id = ?").bind(Date.now() - 60 * DAY, Date.now() - (i ? 50 : 1) * DAY, id).run(); old.push(id); }
    await vote(old[2], p); await vote(old[2], kai); await vote(old[1], kai);
    const fresh = await request({ status: "accepted", title: "Just in" });
    const t = await text(call("/board")); expect(t.indexOf("New this week")).toBeLessThan(t.indexOf("Just in"));
    // An old idea that came back to the list is not new
    expect(await ids(call("/board"))).toEqual([fresh, old[2], old[1], old[3], old[0]]);
    expect(await ids(call("/board?sort=newest"))).toEqual([fresh, ...old.toReversed()]);
    expect(await ids(call("/board?sort=todo", { cookie: c }))).toEqual([fresh, old[1], old[3], old[0]].sort((a, b) => (a === old[1] ? -1 : b === old[1] ? 1 : b - a)));
    expect(t).not.toContain("Not voted yet"); expect(await text(call("/board", { cookie: c }))).toContain("Not voted yet");
  });
  it("show a New post to signed-in people only", async () => {
    const id = await request({ title: "Waits" }), [c] = await signedIn("noor");
    expect(await ids(call("/board"))).toEqual([]); expect(await ids(call("/board", { cookie: c }))).toEqual([id]);
  });
});

describe("the pictures", () => {
  it("README's most wanted are the ideas to vote on; a card has the arrow while its item takes a vote", async () => {
    const a = await request({ status: "accepted", title: "Open" }), b = await request({ status: "progress", title: "In work" }), c = await request({ status: "accepted", title: "Planned" }); await plan(c, "1.1.3");
    expect((await boardNow(env.DB)).wanted.map(r => r.id)).toEqual([a]);
    const svg = async id => cardSvg(await requestById(env.DB, id));
    expect(await svg(a)).toContain("translate(90 524)"); expect(await svg(b)).not.toContain("translate(90 524)"); expect(await svg(b)).toContain("0 votes");
  });
});

describe("Still broken", () => {
  const again = (id, c) => call(`/board/${id}/broken`, { method: "POST", cookie: c }), back = (id, c) => call(`/board/${id}/pr/back`, { method: "POST", cookie: c });
  const step = async id => (await one("SELECT status FROM requests WHERE id = ?", id)).status, rel = async id => (await env.DB.prepare("SELECT number, rel FROM prs WHERE request_id = ? ORDER BY number").bind(id).all()).results.map(x => `${x.number} ${x.rel}`);
  it("is five a day for a person, and has no count for a maintainer", async () => {
    const [c] = await signedIn("noor"), [m] = await signedIn("boss", { github: "boss", maint: true }), ids = []; for (let i = 0; i < 7; i++) ids.push(await request({ status: "ready" }));
    for (const id of ids.slice(0, 5)) expect(said(await again(id, c))).toBe("broken");
    const r = await again(ids[5], c); expect(r.status).toBe(429); expect(await r.text()).toContain("5 times a day"); expect(await step(ids[5])).toBe("ready");
    for (const id of ids.slice(5)) expect(said(await again(id, m))).toBe("broken");
  });
  it("a maintainer who looked gives the links back in one press, of the last time only", async () => {
    const [c] = await signedIn("noor"), [m] = await signedIn("boss", { github: "boss", maint: true }), id = await request({ status: "ready" }), link = n => env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, 'fixes', 'open')").bind(n, id).run();
    await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (1, ?, 'part', 'merged')").bind(id).run(); await link(2); await link(3);
    await again(id, c); expect(await rel(id)).toEqual(["1 part", "2 part", "3 part"]);
    expect(await text(call(`/board/${id}`, { cookie: m }))).toContain(`/board/${id}/pr/back`); expect(await text(call(`/board/${id}`, { cookie: c }))).not.toContain("/pr/back");
    expect((await back(id, c)).status).toBe(404); expect(await rel(id)).toEqual(["1 part", "2 part", "3 part"]);
    await back(id, m); expect(await rel(id)).toEqual(["1 part", "2 fixes", "3 fixes"]);
    expect(await text(call(`/board/${id}`, { cookie: m }))).not.toContain("/pr/back");
    await env.DB.prepare("UPDATE prs SET rel = 'part', sent_back = 5 WHERE number = 2").run(); await setStatus(env.DB, id, "ready", "x"); await again(id, c); await back(id, m);
    expect(await rel(id)).toEqual(["1 part", "2 part", "3 fixes"]);
    // A second press reaches no link of an earlier time
    await back(id, m); expect(await rel(id)).toEqual(["1 part", "2 part", "3 fixes"]);
  });
});
