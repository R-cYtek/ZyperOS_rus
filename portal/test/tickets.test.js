// Logs from the handheld: Report a Bug sends them (Wi-Fi on) to the Board
// with no sign-in and gets a one-time ticket; the code carries the ticket,
// and the report sent with it gets those logs. An hour to claim, once.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn } from "./helpers.js";
import { tarGz, zip } from "./fixtures.js";
import { expireClaims } from "../src/claims.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const send = (bytes, ip = "203.0.113.7") => worker.fetch(new Request("https://zyperos.com/board/tickets", { method: "POST", body: bytes,
  headers: { "content-type": "application/gzip", "CF-Connecting-IP": ip } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
const logs = () => tarGz(["zyperos-logs/about.txt", "zyperos-logs/zyperos.log"]);
const report = (cookie, t, extra = {}) => call("/board/new", { method: "POST", cookie, form: { kind: "bug", title: "Froze after sleep", handheld: "GKD Pixel 2", found_on: "1.1.1", t, confirm: "new", ...extra } });
const idOf = r => Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);

describe("sending logs from the handheld", () => {
  it("takes a Download logs file with no sign-in and answers with a ticket", async () => {
    const r = await send(await logs());
    expect(r.status).toBe(201);
    const t = (await r.text()).trim();
    expect(t).toMatch(/^[a-z2-9]{10}$/);
    const row = await one("SELECT key, size, request_id FROM tickets WHERE id = ?", t);
    expect(row.request_id).toBe(null);
    expect(await env.MEDIA.get(row.key)).not.toBe(null);
  });
  it("refuses what is not a log archive, an archive with a program, and more than 10 MB", async () => {
    expect((await send(new TextEncoder().encode("hello"))).status).toBe(400);
    expect((await send(await tarGz(["logs/boot.log", "logs/run.sh"]))).status).toBe(400);
    expect((await send(zip(["logs/boot.log"]))).status).toBe(400);
    expect((await send(new Uint8Array(11 * 1048576))).status).toBe(413);
    expect((await one("SELECT COUNT(*) AS n FROM tickets")).n).toBe(0);
  });
  it("takes 5 an hour from one address", async () => {
    for (let i = 0; i < 5; i++) expect((await send(await logs())).status).toBe(201);
    expect((await send(await logs())).status).toBe(429);
    expect((await send(await logs(), "198.51.100.9")).status).toBe(201);
  });
});

describe("the report that carries the ticket", () => {
  it("gets the logs, as the reporter's own, once", async () => {
    const t = (await (await send(await logs())).text()).trim();
    const [c, p] = await signedIn("sami");
    // An account older than a day may post more than once
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 3 * 86400000, p).run();
    const id = idOf(await report(c, t));
    const m = await one("SELECT person_id, kind, key FROM media WHERE request_id = ?", id);
    expect(m.person_id).toBe(p); expect(m.kind).toBe("log"); expect(m.key).toMatch(new RegExp(`^l/${id}/`));
    expect(await env.MEDIA.get(m.key)).not.toBe(null);
    expect((await one("SELECT request_id FROM tickets WHERE id = ?", t)).request_id).toBe(id);
    const id2 = idOf(await report(c, t, { title: "Another one" }));
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id2)).n).toBe(0);
  });
  it("an hour old, it is not taken, and the daily clean-up removes it", async () => {
    const t = (await (await send(await logs())).text()).trim();
    await env.DB.prepare("UPDATE tickets SET created_at = ? WHERE id = ?").bind(Date.now() - 61 * 60000, t).run();
    const [c] = await signedIn("sami");
    const id = idOf(await report(c, t));
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id)).n).toBe(0);
    const key = (await one("SELECT key FROM tickets WHERE id = ?", t)).key;
    await expireClaims(env, { waitUntil() {} });
    expect(await one("SELECT 1 AS x FROM tickets WHERE id = ?", t)).toBe(null);
    expect(await env.MEDIA.get(key)).toBe(null);
  });
  it("the form from the code says the logs come with it", async () => {
    const t = (await (await send(await logs())).text()).trim();
    const page = await (await call(`/board/r?h=pixel2&v=1.1.1&t=${t}`, {})).headers.get("location");
    const html = await (await call(page)).text();
    expect(html).toContain(`<input type="hidden" name="t" value="${t}">`);
    expect(html).toContain("Your logs come with it");
  });
});

describe("the day's post limit", () => {
  it("does not hold a maintainer back; a developer gets 20", async () => {
    const { dayLimit } = await import("../src/requests.js");
    const young = { created_at: Date.now(), roles: new Set() };
    expect(dayLimit(young)).toBe(1);
    expect(dayLimit({ ...young, roles: new Set(["dev"]) })).toBe(20);
    expect(dayLimit({ ...young, roles: new Set(["maint"]) })).toBe(Infinity);
  });
});
