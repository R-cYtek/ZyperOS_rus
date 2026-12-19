// Item history: every text change is kept (edits), and one stream mixes
// steps, edits, files, interest and comments in time order.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn } from "./helpers.js";
import { translateRequest, translateComment, MODEL } from "../src/translate.js";

beforeEach(wipe);
const model = answer => ({ async run(m, input) { return { response: answer(JSON.parse(input.messages[1].content)) }; } });
const edits = async () => (await env.DB.prepare("SELECT request_id, comment_id, field, old, new, person_id, via, kind FROM edits ORDER BY id").all()).results;
const tarik = () => signedIn("tarik", { github: "tarikbc", maint: true });
const pid = async name => (await env.DB.prepare("SELECT id FROM people WHERE name = ?").bind(name).first()).id;

describe("edits", () => {
  it("a maintainer's edit records the old and new text, one row per changed field", async () => {
    const id = await request({ status: "accepted", kind: "bug", body: "Old text" });
    const [c] = await tarik();
    await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Clean title", body: "New text", kind: "bug", handheld: "GKD Pixel 2" } });
    const t = await pid("tarik");
    expect(await edits()).toEqual([
      { request_id: id, comment_id: null, field: "title", old: "A request", new: "Clean title", person_id: t, via: null, kind: "edit" },
      { request_id: id, comment_id: null, field: "body", old: "Old text", new: "New text", person_id: t, via: null, kind: "edit" }]);
    await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Clean title", body: "New text", kind: "idea", handheld: "GKD Pixel 2" } });
    expect((await edits()).length).toBe(2);
  });
  it("a draft's edit records the maintainer's change", async () => {
    const id = await request({ status: "draft", title: "Draft title", body: "Draft text" });
    const [c] = await tarik();
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: c, form: { title: "Better title", body: "Draft text", action: "save" } });
    expect((await edits()).map(e => [e.field, e.old, e.new, e.kind])).toEqual([["title", "Draft title", "Better title", "edit"]]);
  });
  it("a translation records a translate row with the original as old", async () => {
    const id = await request({ status: "accepted", title: "Título", body: "Texto" });
    await translateRequest({ ...env, AI: model(() => ({ lang: "pt", title: "Title", body: "Text" })) }, id);
    const pidV = await person("vieira");
    const cid = (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'Olá', ?) RETURNING id").bind(id, pidV, Date.now()).first()).id;
    await translateComment({ ...env, AI: model(() => ({ lang: "pt", title: "", body: "Hello" })) }, cid);
    expect(await edits()).toEqual([
      { request_id: id, comment_id: null, field: "title", old: "Título", new: "Title", person_id: null, via: "Workers AI", kind: "translate" },
      { request_id: id, comment_id: null, field: "body", old: "Texto", new: "Text", person_id: null, via: "Workers AI", kind: "translate" },
      { request_id: id, comment_id: cid, field: "comment", old: "Olá", new: "Hello", person_id: null, via: "Workers AI", kind: "translate" }]);
  });
  it("the migration copies today's originals into translate rows", async () => {
    const { BACKFILL_SQL } = await import("../src/history.js");
    const id = await request({ status: "accepted", title: "Title", body: "Text" });
    await env.DB.prepare("UPDATE requests SET lang = 'pt', orig_title = 'Título', orig_body = 'Texto' WHERE id = ?").bind(id).run();
    await env.DB.batch(BACKFILL_SQL.map(q => env.DB.prepare(q)));
    expect((await edits()).map(e => [e.field, e.old, e.new, e.kind, e.via])).toEqual([["title", "Título", "Title", "translate", "Workers AI"], ["body", "Texto", "Text", "translate", "Workers AI"]]);
  });
});

describe("history lines", () => {
  it("done means, area, needs design and crash write history lines", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const [c] = await tarik();
    const post = (path, form) => call(`/board/${id}/${path}`, { method: "POST", cookie: c, form });
    await post("done", { add: "Boots in 10 s" });
    const line = (await env.DB.prepare("SELECT id FROM done_items WHERE request_id = ?").bind(id).first()).id;
    await post("done", { tick: String(line) });
    await post("done", { tick: String(line) });
    await post("done", { remove: String(line) });
    await post("area", { area: "site" });
    await post("needs-design", {});
    await post("needs-design", {});
    await post("crash", {});
    const t = await pid("tarik");
    const ev = (await env.DB.prepare("SELECT text, person_id FROM events WHERE request_id = ? AND text NOT IN ('Accepted', 'Set by the test') ORDER BY id").bind(id).all()).results;
    expect(ev.map(e => e.text)).toEqual(['Done means: added "Boots in 10 s"', 'Done means: ticked "Boots in 10 s"', 'Done means: unticked "Boots in 10 s"', 'Done means: removed "Boots in 10 s"',
      "Area: Site", "Needs design", "Design is agreed", "It was a crash"]);
    expect(ev.every(e => e.person_id === t)).toBe(true);
  });
});

