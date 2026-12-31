// The next test version's road for everyone (src/road.js): what is in its row,
// and that a visitor's pages show nothing of how the step is known.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request } from "./helpers.js";
import { newMachine } from "../src/machines.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run(), H = 3600000;
const road = async () => JSON.parse((await env.DB.prepare("SELECT value FROM settings WHERE key = 'road'").first() || {}).value || "null");
const pull = (n, title, o = {}) => ({ n, title, created: Date.now() - 9 * H, merged: Date.now() - 2 * H, author: "tarikbc", outside: false, ...o });
const IDS = ["pixel2", "brick", "r36s", "smartpro", "g350", "smartpros", "rg35xxsp"];
// What a report says, and what GitHub said last
async function told({ merged = [], open = [], done = [], tried = [], says = true } = {}) {
  const t = Date.now();
  await run("INSERT OR REPLACE INTO people (id, name, created_at) VALUES (900, 'Boss', 1)");
  await run("INSERT OR REPLACE INTO identities (provider, provider_id, person_id, login) VALUES ('github', '900', 900, 'boss')");
  await run("INSERT OR REPLACE INTO role_cache (github_id, role, checked_at) VALUES ('900', 'maint', ?)", t);
  await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ form: 2, at: t + 60000, out: [], open, merged, releases: [{ tag: "v1.1.3-rc.2", pre: true, at: t - 72 * H }], runs: null }));
  await run("DELETE FROM settings WHERE key IN ('control_room_alarms', 'road')");
  const { token } = await newMachine(env, 900, "Secret Mac");
  const lane = { name: "R36S", kind: "device", connected: true, running: [{ what: "secret-job", since: t - H }], waiting: [] };
  const r = await call("/board/machine", { method: "POST", headers: { Authorization: "Bearer " + token }, body: JSON.stringify({ lanes: [lane], release: !says ? null : { version: "1.1.3-rc.3", done: done.map(d => [d, t - H]), tried } }) });
  expect(r.status).toBe(200);
}
const page = async (path = "/board/v/1.1.3") => (await call(path)).text();
beforeEach(async () => { await wipe(); await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('versions', '1.1.2,1.1.3-rc.2')"); });
const item = async (o = {}) => { const id = await request({ status: "progress", ...o }); await run("UPDATE requests SET planned_for = '1.1.3' WHERE id = ?", id); return id; };

describe("the road's row", () => {
  it("has the step, numbers and merged pull requests, and nothing of how the step is known", async () => {
    const id = await item({ title: "A title of an item" });
    await run("INSERT INTO prs (number, request_id, rel, state, merged_at) VALUES (7, ?, 'fixes', 'merged', ?)", id, Date.now() - 2 * H);
    await told({ merged: [pull(7, "Ours"), pull(8, "Theirs", { author: "kofi", outside: true }), pull(9, "Ours, with no item"), pull(10, "1.1.3-rc.3: all of it")], done: ["r36s"] });
    const r = await road(), text = JSON.stringify(r);
    expect(Object.keys(r).sort()).toEqual(["at", "done", "form", "lately", "out", "total", "v", "version"]);
    expect([r.v, r.at, r.done, r.total]).toEqual(["1.1.3-rc.3", "build", 1, 1]);
    expect(r.lately.map(x => x.pr).filter(Boolean).sort()).toEqual([7, 8]);
    for (const w of ["A title of an item", "Secret Mac", "secret-job", "R36S", "r36s", "Ours"]) expect(text).not.toContain(w);
  });
  it("goes a step on by what is known of each", async () => {
    await item();
    await told(); expect((await road()).at).toBe("work");
    await told({ open: [pull(10, "1.1.3-rc.3: all of it")] }); expect((await road()).at).toBe("main");
    const merged = [pull(10, "1.1.3-rc.3: all of it")];
    // Only the repository's own: the same title from elsewhere, open or merged, moves nothing
    const theirs = pull(12, "1.1.3-rc.3: mine", { author: "kofi", outside: true });
    await told({ open: [theirs], merged: [theirs] }); expect((await road()).at).toBe("work");
    await told({ merged, open: [theirs], done: IDS }); expect((await road()).at).toBe("hands");
    // A second one after the first: the version is in its checks again
    await told({ merged, open: [pull(11, "1.1.3-rc.3: one more repair")], done: IDS }); expect((await road()).at).toBe("main");
    await told({ merged, done: IDS.slice(1) }); expect((await road()).at).toBe("build");
    await told({ merged, done: IDS }); expect((await road()).at).toBe("hands");
    await told({ merged, done: IDS, tried: [{ device: "r36s", ok: false, at: Date.now() - H }] }); expect((await road()).at).toBe("hands");
    await told({ merged, done: IDS, tried: [{ device: "r36s", ok: true, at: Date.now() - H }] }); expect((await road()).at).toBe("release");
  });
});
describe("a visitor's pages", () => {
  it("are as before while there is no road", async () => {
    await item({ title: "Planned" });
    expect(await page()).toContain("Planned"); expect(await page()).not.toContain("rdcard"); expect(await page("/board")).toContain(`href="/board/v/1.1.3"`);
  });
  it("name both steps when nobody says how far the build is", async () => {
    await item(); const merged = [pull(10, "ZyperOS 1.1.3-rc.3: all of it")], both = "Now we build it and play it on real handhelds.";
    await told({ merged, says: false }); expect(await road()).toMatchObject({ at: "build", blind: true }); expect(await page()).toContain(both);
    await told({ merged }); expect((await road()).blind).toBeUndefined(); expect(await page()).not.toContain(both);
  });
  it("show an item that is hidden meanwhile no more, and nothing that only maintainers see", async () => {
    const id = await item({ title: "Gone soon" });
    await run("INSERT INTO prs (number, request_id, rel, state, merged_at) VALUES (7, ?, 'fixes', 'merged', ?)", id, Date.now() - 2 * H);
    await item({ status: "new", title: "Not on the Board yet" });
    await told({ merged: [pull(7, "Ours")] });
    const a = await page(), home = await page("/board");
    expect(a).toContain("Gone soon"); expect(home).toContain("rdhome");
    for (const w of ["Not on the Board yet", "Secret Mac", "secret-job"]) { expect(a).not.toContain(w); expect(home).not.toContain(w); }
    await run("UPDATE requests SET status = 'hidden' WHERE id = ?", id);
    expect(await page()).not.toContain("Gone soon");
  });
  // On a phone only the present step has its name: never none, also when the version is out
  it("mark one step as the present one in every state, and the styles go by that mark", async () => {
    await item(); await told();
    const row = await road(), css = await page("/board/board.css");
    for (const at of ["work", "main", "build", "hands", "release"]) for (const out of [false, true]) {
      await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('road', ?)", JSON.stringify({ ...row, at, out }));
      await run("DELETE FROM settings WHERE key LIKE 'page:%'");
      for (const path of ["/board/v/1.1.3", "/board"]) expect(((await page(path)).match(/<li[^>]*aria-current="step"/g) || []).length, `${path} ${at} ${out}`).toBe(1);
    }
    const hides = css.match(/[^{}]*\.rdway li:not\([^{}]*\) b\s*\{\s*display:\s*none[^}]*\}/g);
    expect(hides.length).toBe(2);
    for (const rule of hides) expect(rule).toContain("li:not([aria-current]) b");
  });
  it("invite a player to try only what waits for a try", async () => {
    const id = await item({ title: "Asked for a try" }), other = await item({ title: "Asked for logs" });
    await run("UPDATE requests SET handheld = 'TrimUI Brick', asked = 'retry' WHERE id = ?", id);
    await run("UPDATE requests SET handheld = 'R36S', asked = 'logs' WHERE id = ?", other);
    await told();
    const t = await page();
    expect(t).toContain("Can you test this on your TrimUI Brick?"); expect(t).not.toContain("on your R36S");
  });
});
