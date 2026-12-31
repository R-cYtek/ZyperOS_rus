// Moderators (the Discord Moderator role): they keep the Board clean, but
// do not run it: no accept, block, plans, tests or edits.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { refreshMod } from "../src/discord.js";
import { toolToken, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function mod() {
  const [c, id] = await signedIn("mia");
  await env.DB.prepare("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?").bind(Date.now(), id).run();
  return [c, id];
}

describe("what a moderator may do", () => {
  it("closes, merges, hides, and asks a reporter", async () => {
    const [c] = await mod();
    const a = await request({ status: "new", title: "Spam" });
    await call(`/board/inbox/${a}/close`, { method: "POST", cookie: c, form: { reason: "Not planned: it does not fit ZyperOS" } });
    expect((await one("SELECT status FROM requests WHERE id = ?", a)).status).toBe("closed");
    const t = await request({ status: "accepted" }), d = await request({ status: "new" });
    await call(`/board/inbox/${d}/merge/${t}`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", d)).status).toBe("merged");
    const h = await request({ status: "new" });
    await call(`/board/inbox/${h}/hide`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", h)).status).toBe("hidden");
    const q = await request({ status: "accepted", kind: "bug" });
    await call(`/board/${q}/ask`, { method: "POST", cookie: c, form: { need: "logs" } });
    expect((await one("SELECT asked FROM requests WHERE id = ?", q)).asked).toBeTruthy();
  });
  it("cannot accept, block, plan, edit, or read logs", async () => {
    const [c] = await mod();
    const n = await request({ status: "new", person_id: (await signedIn("rep"))[1] });
    for (const [path, form] of [[`/board/inbox/${n}/accept`, {}], [`/board/inbox/${n}/block`, {}], [`/board/${n}/plan`, { planned_for: "1.1.3" }], [`/board/${n}/edit`, { title: "x" }]])
      expect((await call(path, { method: "POST", cookie: c, form })).status).toBe(404);
    expect((await one("SELECT status FROM requests WHERE id = ?", n)).status).toBe("new");
    // The Control Room is the maintainers', and a moderator has no page of the posts now (README.md)
    expect((await call("/board/control-room", { cookie: c })).status).toBe(404);
    expect(await (await call("/board", { cookie: c })).text()).not.toContain('class="places"');
  });
});

describe("the role comes from Discord", () => {
  const E = () => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" });
  it("a member with the Moderator role becomes a moderator; without it, not", async () => {
    const [, id] = await signedIn("mia");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', 'D9', ?)").bind(id).run();
    let roles = ["MOD"];
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      const u = String(url);
      if (u.endsWith("/guilds/G/roles")) return Response.json([{ id: "MOD", name: "Moderator" }, { id: "T", name: "Tester" }]);
      if (u.endsWith("/guilds/G/members/D9")) return Response.json({ roles });
      return new Response("{}");
    });
    await refreshMod(E(), id);
    expect((await one("SELECT is_mod FROM people WHERE id = ?", id)).is_mod).toBe(1);
    roles = ["T"];
    await refreshMod(E(), id);
    expect((await one("SELECT is_mod FROM people WHERE id = ?", id)).is_mod).toBe(0);
  });
});

describe("moderator limits", () => {
  it("a blocked moderator is no moderator", async () => {
    const [c, id] = await mod();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(id).run();
    const post = await request({ status: "new" });
    expect((await call(`/board/inbox/${post}/hide`, { method: "POST", cookie: c })).status).toBe(404);
  });
  it("does not touch hidden items or drafts", async () => {
    const [c] = await mod();
    for (const st of ["hidden", "draft"]) {
      const h = await request({ status: st });
      await call(`/board/inbox/${h}/close`, { method: "POST", cookie: c, form: { reason: "Not planned: it does not fit ZyperOS" } });
      expect((await one("SELECT status FROM requests WHERE id = ?", h)).status).toBe(st);
    }
    const t = await request({ status: "hidden" }), d = await request({ status: "new" });
    await call(`/board/inbox/${d}/merge/${t}`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", d)).status).toBe("new");
  });
  it("cannot count the bones of their own test report", async () => {
    const [c, id] = await mod();
    await env.DB.prepare("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)").run();
    const rep = (await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, sent_at) VALUES ('1.1.3-rc.1', ?, 'R36S', 1, 1) RETURNING id").bind(id).first()).id;
    expect((await call(`/board/t/1.1.3-rc.1/report/${rep}/count`, { method: "POST", cookie: c })).status).toBe(404);
    expect((await one("SELECT checked FROM reports WHERE id = ?", rep)).checked).toBe(0);
  });
});

// What a moderator may not know of answers as a number that nothing has, on the page and by
// a tool. A maintainer keeps their answers
describe("a hidden item, a draft and a report that was not sent", () => {
  const NONE = 99999, V = "1.1.3-rc.1";
  const both = async () => { const [c] = await mod(), [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true }); return { c, m, mid, items: [await request({ status: "accepted" }), await request({ status: "accepted" })] }; };
  const away = async items => { for (const [i, st] of ["hidden", "draft"].entries()) await env.DB.prepare("UPDATE requests SET status = ? WHERE id = ?").bind(st, items[i]).run(); };
  it("the mark that a question was answered", async () => {
    const { c, m, items } = await both(); await away(items);
    await env.DB.prepare("UPDATE requests SET asked = 'logs', asked_at = 1").run();
    for (const id of [...items, NONE]) expect((await call(`/board/${id}/answered`, { method: "POST", cookie: c })).status, id).toBe(404);
    expect((await one("SELECT COUNT(*) AS n FROM requests WHERE asked = 'logs'")).n).toBe(2);
    expect((await call(`/board/${items[0]}/answered`, { method: "POST", cookie: m })).status).toBe(303);
  });
  it("a comment on it", async () => {
    const { c, m, mid, items } = await both(); await away(items);
    const say = async id => (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'Hi', 1) RETURNING id").bind(id, mid).first()).id;
    const said = [await say(items[0]), await say(items[1])], open = await say(await request({ status: "accepted" }));
    for (const id of [...said, NONE]) expect((await call(`/board/comment/${id}/hide`, { method: "POST", cookie: c })).status, id).toBe(404);
    expect((await one("SELECT COUNT(*) AS n FROM comments WHERE hidden = 1")).n).toBe(0);
    for (const [id, who] of [[open, c], [said[0], m]]) expect((await call(`/board/comment/${id}/hide`, { method: "POST", cookie: who })).status).toBe(303);
  });
  it("a tool's step on it", async () => {
    const { m, items } = await both(), [c] = await signedIn("joshua"); await away(items);
    const says = async (cookie, step) => { const t = await toolToken(cookie), s = await session(t), out = []; for (const id of [...items, NONE]) out.push((await tool(t, s.id, step, { id })).content[0].text); return out; };
    expect(await says(c, "works")).toEqual(["Not found.", "Not found.", "Not found."]);
    // (their works is a draft first, and is looked at when it runs; a claim runs at once)
    expect(await says(m, "claim")).toEqual([`#${items[0]} is Hidden now, so this no longer applies.`, `#${items[1]} is Draft now, so this no longer applies.`, "Not found."]);
  });
  it("a test report before it is sent: its tester's, and a maintainer's", async () => {
    const { c, m } = await both(), [t, tid] = await signedIn("tester");
    await env.DB.prepare("INSERT INTO runs (version, created_at) VALUES (?, 1)").bind(V).run();
    const id = (await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at) VALUES (?, ?, 'R36S', 1) RETURNING id").bind(V, tid).first()).id, at = `/board/t/${V}/report/${id}`;
    const seen = async () => { const out = {}; for (const [n, cookie] of Object.entries({ mod: c, tester: t, maint: m })) out[n] = (await call(at, { cookie })).status; return out; };
    expect(await seen()).toEqual({ mod: 404, tester: 200, maint: 200 });
    for (const what of ["count", "reject", "undo"]) expect((await call(`${at}/${what}`, { method: "POST", cookie: c })).status, what).toBe(404);
    await env.DB.prepare("UPDATE reports SET sent_at = 2 WHERE id = ?").bind(id).run();
    expect(await seen()).toEqual({ mod: 200, tester: 200, maint: 200 });
  });
});

describe("a report is checked once", () => {
  it("a report marked not real cannot be counted later, unless that is taken back first", async () => {
    const [c] = await mod();
    const [, rep] = await signedIn("tester");
    await env.DB.prepare("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)").run();
    const r = (await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, sent_at, checked) VALUES ('1.1.3-rc.1', ?, 'R36S', 1, 1, 2) RETURNING id").bind(rep).first()).id;
    expect((await call(`/board/t/1.1.3-rc.1/report/${r}/count`, { method: "POST", cookie: c })).status).toBe(409);
    expect((await one("SELECT checked FROM reports WHERE id = ?", r)).checked).toBe(2);
    for (const [what, checked] of [["undo", 0], ["count", 1]]) {
      expect((await call(`/board/t/1.1.3-rc.1/report/${r}/${what}`, { method: "POST", cookie: c })).status).toBe(303);
      expect((await one("SELECT checked FROM reports WHERE id = ?", r)).checked).toBe(checked);
    }
  });
});
