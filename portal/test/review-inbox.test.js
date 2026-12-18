// The review inbox: a maintainer fixes a post before it goes live, and Zyper
// tells the staff channel on Discord when a post comes in
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";
import { tellReviewers } from "../src/discord.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

describe("editing a post under review", () => {
  it("the card has Edit, and saving comes back to the review", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "new", title: "Vulken Support" });
    const inbox = await (await call("/board/inbox", { cookie: c })).text();
    expect(inbox).toContain(`href="/board/${id}/edit?from=inbox"`);
    const form = await (await call(`/board/${id}/edit?from=inbox`, { cookie: c })).text();
    expect(form).toContain('name="from" value="inbox"');
    expect(form).toContain('href="/board/inbox"');
    const r = await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Vulkan support", body: "Vulkan for ports and cores", kind: "idea", handheld: "Every handheld", from: "inbox" } });
    expect(r.headers.get("location")).toBe("/board/inbox");
    expect((await env.DB.prepare("SELECT title, status FROM requests WHERE id = ?").bind(id).first())).toEqual({ title: "Vulkan support", status: "new" });
  });
});

describe("Zyper tells the reviewers", () => {
  it("posts the new item to the staff channel, with no pings and the inbox link", async () => {
    const sent = [];
    vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { sent.push({ u: String(url), body: init.body ? JSON.parse(init.body) : null }); return Response.json({ id: "m" }); });
    const p = await person("Nathan Simmons");
    const id = await request({ status: "new", kind: "idea", title: "Vulken Support @everyone", person_id: p });
    await tellReviewers({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD", ORIGIN: "https://zyperos.com" }, id);
    expect(sent).toHaveLength(1);
    expect(sent[0].u).toBe("https://discord.com/api/v10/channels/MOD/messages");
    expect(sent[0].body.allowed_mentions).toEqual({ parse: [] });
    expect(sent[0].body.content).toContain("Nathan Simmons");
    expect(sent[0].body.content).toContain("https://zyperos.com/board/inbox");
    expect(sent[0].body.content).not.toContain("@everyone");
  });
  it("stays quiet without a channel set", async () => {
    const spy = vi.spyOn(globalThis, "fetch");
    const id = await request({ status: "new" });
    await tellReviewers({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "" }, id);
    expect(spy).not.toHaveBeenCalled();
  });
});
