import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";
import { expireClaims } from "../src/claims.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const act = (id, what, cookie) => call(`/board/${id}/${what}`, { method: "POST", cookie });
const told = async id => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(id).all()).results.map(r => r.text);
const DAY = 86400000;

describe("claiming", () => {
  it("only developers; a claim starts the work and tells followers", async () => {
    const id = await request({ status: "accepted" });
    const fan = await person("fan");
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
    const [c] = await signedIn("nora");
    expect((await act(id, "claim", c)).status).toBe(403);
    const [d] = await signedIn("kai", { github: "kai-dev" });
    expect((await act(id, "claim", d)).status).toBe(303);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await told(fan)).toEqual(["kai is working on it."]);
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("Who works on it");
    expect(t).toContain("kai");
  });
  it("on Needs design, the claim waits for a maintainer", async () => {
    const id = await request({ status: "accepted" });
    await env.DB.prepare("UPDATE requests SET needs_design = 1 WHERE id = ?").bind(id).run();
    const [d] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", d);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await (await call(`/board/${id}`)).text()).toContain("waits for a maintainer");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await act(id, "claim/approve", d)).status).toBe(404);
    await act(id, "claim/approve", m);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await one("SELECT approved FROM claims WHERE request_id = ?", id)).toEqual({ approved: 1 });
  });
  it("join, then letting go by the last person opens it again", async () => {
    const id = await request({ status: "accepted" });
    const [a] = await signedIn("kai", { github: "kai-dev" });
    const [b] = await signedIn("lumen", { github: "lumen" });
    await act(id, "claim", a);
    await act(id, "join", b);
    expect(await one("SELECT COUNT(*) AS n FROM claim_people WHERE request_id = ?", id)).toEqual({ n: 2 });
    await act(id, "letgo", a);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    await act(id, "letgo", b);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
});

describe("expiry", () => {
  let id, kai;
  beforeEach(async () => {
    id = await request({ status: "accepted" });
    let c; [c, kai] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", c);
    id = Number(id);
  });
  const age = days => env.DB.prepare("UPDATE claims SET last_activity = ?").bind(Date.now() - days * DAY).run();
  it("warns once at day 11", async () => {
    await age(11.1);
    await expireClaims(env, { waitUntil() {} }, Date.now());
    await expireClaims(env, { waitUntil() {} }, Date.now());
    expect(await told(kai)).toEqual([`Your claim on #${id} ends in 3 days. A PR, a comment or Still on it keeps it.`]);
  });
  it("ends at day 14 and opens it again", async () => {
    await age(14.1);
    await expireClaims(env, { waitUntil() {} }, Date.now());
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
    expect((await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC").bind(id).first()).text).toBe("Open again");
  });
  it("Still on it starts the 14 days again", async () => {
    await age(13);
    const s = await signedInAs(kai);
    await act(id, "still", s);
    await expireClaims(env, { waitUntil() {} }, Date.now() + 2 * DAY);
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 1 });
  });
});

import { startSession } from "../src/auth/session.js";
async function signedInAs(id) { return "zb_s=" + (await startSession(env, id)).match(/zb_s=([^;]+)/)[1]; }
