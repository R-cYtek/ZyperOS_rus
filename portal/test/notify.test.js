import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, mailbox } from "./helpers.js";
import { notify } from "../src/notify.js";
import { letter, split } from "../src/letter.js";

let box, dms, dmFail;
beforeEach(async () => {
  await wipe();
  box = mailbox(); dms = []; dmFail = false;
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u === "https://discord.com/api/v10/users/@me/channels") {
      if (dmFail) return Response.json({ code: 50007, message: "Cannot send messages to this user" }, { status: 403 });
      return Response.json({ id: "dm" + JSON.parse(init.body).recipient_id });
    }
    const m = u.match(/^https:\/\/discord\.com\/api\/v10\/channels\/(\w+)\/messages$/);
    if (m) { dms.push({ channel: m[1], content: JSON.parse(init.body).content }); return Response.json({ id: "x" }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

const E = () => ({ ...env, ORIGIN: "https://zyperos.com", EMAIL: box, DISCORD_TOKEN: "bot" });
async function run(fn) { const waits = []; await fn({ waitUntil: p => waits.push(p) }); await Promise.all(waits); }
const ident = (p, provider, id) => env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES (?, ?, ?)").bind(provider, id, p).run();

describe("the letter", () => {
  it("splits the news from the words after it, never inside a version", () => {
    expect(split("Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.")).toEqual(["Ready to test in 1.1.2-rc.4", "Install it, then tell us if it works."]);
    expect(split("Released in 1.1.2.")).toEqual(["Released in 1.1.2", ""]);
    expect(split("已在 1.1.2-rc.4 中可供测试。请安装后告诉我们。")).toEqual(["已在 1.1.2-rc.4 中可供测试", "请安装后告诉我们。"]);
  });
  it("keeps to what every mail program takes", () => {
    const h = letter({ code: "en", title: "t", news: "n", body: "b", post: { id: 1, title: "x", status: "ready", ready_in: "1.1.2" }, button: { href: "https://zyperos.com", label: "Open #1" }, foot: "f" });
    expect(h).not.toMatch(/display:\s*(flex|grid)|position:|<svg|var\(--|rgba?\(|margin:[^;"]*-\d/);
    // Every picture has its size and an alt, and a fill has its bgcolor for Outlook
    for (const i of h.match(/<img[^>]*>/g)) expect(i).toMatch(/width="\d+" height="\d+" alt="/);
    for (const t of h.match(/<t[dr][^>]*[;"]background:[^>]*>/g)) expect(t).toContain("bgcolor=");
    // Gmail drops a style sheet past 8192 characters, and a letter past 102 KB is cut
    expect(h.match(/<style>[\s\S]*?<\/style>/g).join("").length).toBeLessThan(8192);
    expect(h.length).toBeLessThan(20000);
    expect((h.match(/<table/g) || []).length).toBe((h.match(/<\/table>/g) || []).length);
  });
});

describe("delivery", () => {
  it("email people get an email with the link and a way to stop", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.", { to: p }));
    expect(box.sent).toHaveLength(1);
    expect(box.sent[0].to).toBe("d@example.com");
    expect(box.sent[0].subject).toBe(`#${id} Black screen after sleep: Ready to test in 1.1.2-rc.4`);
    expect(box.sent[0].text).toContain(`https://zyperos.com/board/${id}`);
    expect(box.sent[0].text).toContain("https://zyperos.com/board/me");
    expect(dms).toHaveLength(0);
    // The letter (src/letter.js): the news, the post with its marks, one button
    const h = box.sent[0].html;
    expect(h).toContain(">Ready to test in 1.1.2-rc.4</h1>");
    expect(h).toContain(">Install it, then tell us if it works.</p>");
    expect(h).toMatch(/https:\/\/zyperos\.com\/board\/mail-board\.png\?v=/);
    expect(h).toContain("Black screen after sleep");
    expect((h.match(/<td class="on"/g) || []).length).toBe(2);
    expect((h.match(/<td class="off"/g) || []).length).toBe(3);
    expect(h).toContain(`>Open #${id}</a>`);
    expect(h).toContain('href="https://zyperos.com/board/me"');
    expect(h).toMatch(/https:\/\/zyperos\.com\/board\/mail-zyper\.png\?v=[0-9a-f]{10}/);
  });
  it("the email is in the person's language, and a title is text, never markup", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    await env.DB.prepare("UPDATE people SET lang = 'pt-BR' WHERE id = ?").bind(p).run();
    const id = await request({ title: "<img src=x> & sleep", status: "closed" });
    await run(ctx => notify(E(), ctx, id, "Released in 1.1.2.", { to: p }));
    const h = box.sent[0].html;
    expect(h).toContain('<html lang="pt-BR"');
    expect(h).toContain(`>Abrir #${id}</a>`);
    expect(h).toContain("&lt;img src=x&gt; &amp; sleep");
    expect(h).not.toContain("<img src=x>");
    // Closed is no step: its name, no marks
    expect(h).not.toContain('<td class="on"');
    expect(h).toContain("Fechado");
  });
  it("with email off (SEND_EMAIL), no email goes: the update stays on the bell", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "" }, ctx, id, "Ready to test in 1.1.2-rc.4.", { to: p }));
    expect(box.sent).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?").bind(p).first()).n).toBe(1);
  });
  it("with Resend's key, the email goes through Resend, with SEND_EMAIL off", async () => {
    const sent = [];
    globalThis.fetch.mockImplementation(async (url, init) => { sent.push([String(url), init]); return Response.json({ id: "e1" }); });
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "google", "g1");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "", RESEND_KEY: "k" }, ctx, id, "Ready to test in 1.1.2-rc.4.", { to: p }));
    expect(box.sent).toHaveLength(0);
    expect(sent).toHaveLength(1);
    const [url, init] = sent[0], b = JSON.parse(init.body);
    expect(url).toBe("https://api.resend.com/emails");
    expect(init.headers.Authorization).toBe("Bearer k");
    expect(init.headers["User-Agent"]).toBeTruthy();
    expect([b.from, b.to]).toEqual(["ZyperOS Board <board@zyperos.com>", ["d@example.com"]]);
    expect(b.text).toContain(`https://zyperos.com/board/${id}`);
    expect(b.html).toContain(`https://zyperos.com/board/${id}`);
  });
  it("Resend refusing one email (the day's limit) stops nothing, and the log names no address", async () => {
    let n = 0; const log = vi.spyOn(console, "error").mockImplementation(() => {});
    globalThis.fetch.mockImplementation(async () => ++n === 1 ? Response.json({ name: "daily_quota_exceeded", message: "d@example.com" }, { status: 429 }) : Response.json({ id: "e2" }));
    const a = await person("dario", { email: "d@example.com" }), b = await person("rui", { email: "r@example.com" });
    const id = await request({ status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "", RESEND_KEY: "k" }, ctx, id, "Released in 1.1.2.", { to: [a, b] }));
    expect(n).toBe(2);
    expect(log.mock.calls.flat().join(" ")).toContain("429 daily_quota_exceeded");
    expect(log.mock.calls.flat().join(" ")).not.toContain("@");
  });
  it("Discord people get a message from Zyper", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(dms).toEqual([{ channel: "dm123", content: `Accepted. Your request is on the board now.\nhttps://zyperos.com/board/${id}` }]);
    expect(box.sent).toHaveLength(0);
  });
  it("a GitHub person with no email, and people with messages off, get the bell only", async () => {
    const g = await person("kai"); await ident(g, "github", "42");
    const off = await person("quiet", { email: "q@example.com" }); await ident(off, "email", "q@example.com");
    await env.DB.prepare("UPDATE people SET notify = 0 WHERE id = ?").bind(off).run();
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Released in 1.1.2.", { to: [g, off] }));
    expect(box.sent).toHaveLength(0);
    expect(dms).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates").first()).n).toBe(2);
  });
  it("a Discord message that cannot go stays on the site, once", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    dmFail = true;
    await run(ctx => notify(E(), ctx, id, "Accepted.", { to: p }));
    await run(ctx => notify(E(), ctx, id, "Second.", { to: p }));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE sent = 1").first()).n).toBe(2);
    const calls = globalThis.fetch.mock.calls.filter(c => String(c[0]).includes("/users/@me/channels"));
    expect(calls).toHaveLength(2);
  });
  it("the person who did it is not told", async () => {
    const p = await person("kai", { email: "k@example.com" }); await ident(p, "email", "k@example.com");
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
    await run(ctx => notify(E(), ctx, id, "kai is working on it.", { to: "followers", actor: p }));
    expect(box.sent).toHaveLength(0);
  });
});

describe("the bell", () => {
  it("counts unseen updates, lists them, and clears the count", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ title: "Sync saves", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(await (await call("/board", { cookie: c })).text()).toMatch(/aria-label="Updates, 1 new"[\s\S]*?class="count-dot">1<\/b>/);
    const list = await (await call("/board/updates", { cookie: c })).text();
    expect(list).toContain("Accepted. Your request is on the board now.");
    expect(list).toContain(`href="/board/${id}"`);
    expect(await (await call("/board", { cookie: c })).text()).not.toContain('class="count-dot"');
  });
});

// Each person reads an update in their own language (people.lang); the
// stored text stays English
describe("in the reader's language", () => {
  const READY = "Ready to test in {v}. Install it, then tell us if it works.";
  it("Zyper's message, the email and the bell", async () => {
    const { trIn } = await import("../src/i18n.js");
    const d = await person("dario", { email: "d@example.com" }); await ident(d, "email", "d@example.com");
    const s = await person("sami"); await ident(s, "discord", "123");
    await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind("de", d).run();
    await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind("pt-BR", s).run();
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    const text = trIn("en", READY, { v: "1.1.2-rc.4" });
    await run(ctx => notify(E(), ctx, id, text, { to: [d, s] }));
    const pt = trIn("pt-BR", READY, { v: "1.1.2-rc.4" }), de = trIn("de", READY, { v: "1.1.2-rc.4" });
    expect(pt).not.toBe(text);
    // Zyper's messages escape Discord's marks (the "-" in a version)
    expect(dms).toEqual([{ channel: "dm123", content: `${pt.replace("1.1.2-rc.4", "1.1.2\\-rc.4")}\nhttps://zyperos.com/board/${id}` }]);
    expect(box.sent[0].text.startsWith(de)).toBe(true);
    expect(box.sent[0].text).toContain(trIn("de", "To stop these messages: {link}", { link: "https://zyperos.com/board/me" }));
    expect((await env.DB.prepare("SELECT text FROM updates WHERE person_id = ?").bind(s).first()).text).toBe(text);
  });
  it("a reporter from Zyper's Discord forms, in the language they wrote in", async () => {
    const { trIn } = await import("../src/i18n.js");
    const id = await request({ status: "accepted", origin_provider: "discord", origin_id: "123456789012345678" });
    await env.DB.prepare("UPDATE requests SET person_id = NULL, origin_provider = 'discord', origin_id = '123456789012345678', lang = 'es' WHERE id = ?").bind(id).run();
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { origin: true }));
    expect(dms).toHaveLength(1);
    expect(dms[0].content.startsWith(trIn("es", "Accepted. Your request is on the board now."))).toBe(true);
    expect(dms[0].content).toContain(trIn("es", "Sign in to the Board with Discord to follow it, or to turn these messages off: {link}", { link: "https://zyperos.com/board/signin" }));
  });
  it("the bell's page, in the page's language", async () => {
    const { trIn } = await import("../src/i18n.js");
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, trIn("en", "{name} is working on it.", { name: "Kai" }), { to: p }));
    const t = await (await call("/board/updates", { cookie: c + "; zy_lang=ja" })).text();
    expect(t).toContain(`<b>${trIn("ja", "{name} is working on it.", { name: "Kai" })}</b>`);
  });
});
