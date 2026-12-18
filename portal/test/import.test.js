import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const DRAFT = { kind: "idea", title: "Cover art: box, screenshot or title", body: "Box art looks busy.", handheld: "GKD Pixel 2", area: "firmware",
  origin_provider: "github", origin_id: "1234", origin_name: "trebol", origin_url: "https://github.com/tarikbc/ZyperOS/issues/916" };
const send = (items, token = "imp") => worker.fetch(new Request("https://zyperos.com/board/admin/import", { method: "POST", body: JSON.stringify(items),
  headers: { Authorization: "Bearer " + token, "content-type": "application/json" } }), { ...env, ORIGIN: "https://zyperos.com", IMPORT_TOKEN: "imp" }, { waitUntil() {} });

describe("the import", () => {
  it("needs the token", async () => {
    expect((await send([DRAFT], "nope")).status).toBe(401);
    const r = await worker.fetch(new Request("https://zyperos.com/board/admin/import", { method: "POST", body: "[]", headers: { Authorization: "Bearer " } }), { ...env, IMPORT_TOKEN: "" }, { waitUntil() {} });
    expect(r.status).toBe(401);
  });
  it("makes drafts, once per source", async () => {
    expect(await (await send([DRAFT, DRAFT])).json()).toEqual({ created: 1, skipped: 1 });
    expect(await (await send([DRAFT])).json()).toEqual({ created: 0, skipped: 1 });
    expect(await one("SELECT status, origin_name FROM requests")).toEqual({ status: "draft", origin_name: "trebol" });
  });
  it("takes a GitHub source only by account id", async () => {
    const r = await send([{ ...DRAFT, origin_id: "trebol" }]);
    expect(r.status).toBe(400);
    expect(await one("SELECT COUNT(*) AS n FROM requests")).toEqual({ n: 0 });
  });
  it("drafts show to maintainers only, never in lists", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [c] = await signedIn("someone");
    expect((await call(`/board/${id}`, { cookie: c })).status).toBe(404);
    expect(await (await call("/board?f=new", { cookie: c })).text()).not.toContain("Cover art");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const t = await (await call("/board/inbox?drafts=1", { cookie: m })).text();
    expect(t).toContain("Cover art: box, screenshot or title");
  });
  it("Tarik edits, then publishes: on the board, with where it came from", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { title: "Choose the cover art: box, screenshot or title", body: "Box art looks busy on a small screen.", action: "publish" } });
    expect(await one("SELECT status, title FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", title: "Choose the cover art: box, screenshot or title" });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("from trebol on GitHub");
    expect(t).toContain('href="https://github.com/tarikbc/ZyperOS/issues/916"');
    expect(t).toContain("Moved here from GitHub");
  });
  it("discard hides it", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { action: "discard" } });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "hidden" });
  });
});
