// Comments: a Helpful vote (up only) and up to 3 pictures.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request } from "./helpers.js";
import { jpeg, png } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const page = async (id, cookie) => (await call(`/board/${id}`, { cookie })).text();
async function comment(id, cookie, body, files = []) {
  const fd = new FormData(); fd.append("body", body);
  for (const f of files) fd.append("pics", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/comment`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
}
const pic = (bytes, name = "a.jpg", type = "image/jpeg") => new File([bytes], name, { type });

describe("Helpful", () => {
  it("counts once a person, toggles off, and not on your own comment", async () => {
    const [a, pa] = await signedIn("author"); const [b] = await signedIn("reader");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Holding SELECT fixes it.");
    const cid = (await one("SELECT id FROM comments")).id;
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect(await page(id, b)).toMatch(/aria-pressed="true"[^>]*>[^<]*Helpful · 1/);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: a });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(1);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(0);
  });
  it("a comment with 3 counted votes is marked Most helpful; young accounts do not count", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "The fix.");
    const cid = (await one("SELECT id FROM comments")).id;
    for (const n of ["r1", "r2"]) await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn(n))[0] });
    const [y] = await signedIn("young", { young: true, discordCreatedAt: Date.now() - 86400000 });
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: y });
    expect(await page(id)).not.toContain("Most helpful");
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn("r3"))[0] });
    expect(await page(id)).toContain("Most helpful");
  });
});

describe("pictures in comments", () => {
  it("up to 3, cleaned, shown with the comment", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "Like this:", [pic(jpeg()), pic(png(), "b.png", "image/png"), pic(jpeg()), pic(jpeg())]);
    expect(r.status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, comment_id, type FROM media ORDER BY slot").all()).results;
    expect(rows.length).toBe(3);
    expect(rows.every(x => x.comment_id)).toBe(true);
    const h = await page(id);
    for (const x of rows) expect(h).toContain(`/board/media/${x.key}`);
    const got = new Uint8Array(await (await call(`/board/media/${rows[0].key}`)).arrayBuffer());
    expect(new TextDecoder("latin1").decode(got)).not.toContain("GPS-21.5S");
  });
  it("refuses a file that is not a picture, and keeps no comment for it", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "See this", [pic(new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]), "x.jpg")]);
    expect(r.status).toBe(400);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
  });
  it("a hidden comment's pictures are not served", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Pic", [pic(jpeg())]);
    await env.DB.prepare("UPDATE comments SET hidden = 1").run();
    const key = (await one("SELECT key FROM media")).key;
    expect((await call(`/board/media/${key}`)).status).toBe(404);
  });
});
