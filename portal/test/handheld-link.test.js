// "Report a bug" on the handheld: its QR code opens the Board's form already
// filled with what the handheld knows: which it is, its version, its board
// (as ZyperOS Installer wrote it on the card) and its Last Restart code
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();
const form = q => text(call("/board/new?kind=bug&from=hh&" + q));
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("the form from the handheld's QR code", () => {
  it("picks the handheld, version and exact board, and shows what came from the handheld", async () => {
    const t = await form("hh=r36s&v=1.1.1&b=v12-panel4&rs=" + encodeURIComponent("K1W · 0.6 s"));
    expect(t).toMatch(/<option data-boards selected>R36S<\/option>/);
    expect(t).toMatch(/<option selected>1\.1\.1<\/option>/);
    expect(t).toMatch(/<option selected>R36S-V12 · panel 4<\/option>/);
    expect(t).toContain("Filled in from your handheld");
    expect(t).toContain('<input type="hidden" name="restart" value="K1W · 0.6 s">');
    expect(t).toContain("Last Restart K1W · 0.6 s");
  });
  it("a clone's id names its board; a panel shared by several boards lists them first, none picked", async () => {
    expect(await form("hh=r36s&v=1.1.1&c=v1p3a")).toMatch(/<option selected>R36S-V12 Variant 1 · Panel 3 A<\/option>/);
    const t = await form("hh=r36s&v=1.1.1&p=4");
    const g = t.match(/<optgroup label="Boards with panel 4">([\s\S]*?)<\/optgroup>/);
    expect(g && [...g[1].matchAll(/<option>([^<]+)<\/option>/g)].map(m => m[1])).toEqual(["R36S-V12 · panel 4", "R36S-V21 2537 or 2547", "HL-R36H-V20", "RK3326-D3", "Panel 4"]);
  });
  it("a test build's version is offered as it is; anything else is left out", async () => {
    expect(await form("hh=pixel2&v=1.1.2-r36sfeat.1")).toMatch(/<option selected>1\.1\.2-r36sfeat\.1<\/option>/);
    const bad = await form("hh=pixel2&v=" + encodeURIComponent("<b>1</b>") + "&rs=" + encodeURIComponent("<script>"));
    expect(bad).not.toContain("<b>1</b>");
    expect(bad).not.toContain('name="restart" value="<');
    expect(bad).toMatch(/<option selected>GKD Pixel 2<\/option>/);
  });
  it("keeps the Last Restart code and a test build's version on the request", async () => {
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze in a game", handheld: "GKD Pixel 2", found_on: "1.1.2-r36sfeat.1", restart: "H1W · 312.4 s", confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect(await one("SELECT found_on, restart FROM requests WHERE id = ?", id)).toEqual({ found_on: "1.1.2-r36sfeat.1", restart: "H1W · 312.4 s" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Last Restart H1W · 312.4 s");
  });
  it("refuses a restart code or a version that is not one", async () => {
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze in a game", handheld: "GKD Pixel 2", found_on: "1.1.1", restart: "x".repeat(40), confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect((await one("SELECT restart FROM requests WHERE id = ?", id)).restart).toBe(null);
    expect((await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze again", handheld: "GKD Pixel 2", found_on: "<b>x</b>", confirm: "new" } })).status).toBe(400);
  });
});

describe("signing in at Send", () => {
  it("comes back to the same filled-in form, with only the link's own keys", async () => {
    const r = await call("/board/new", { method: "POST", form: { kind: "bug", title: "x", hhq: "from=hh&hh=r36s&v=1.1.1&rs=K1W&evil=1" } });
    const ret = decodeURIComponent(r.headers.get("location").split("return=")[1]);
    expect(ret).toBe("/board/new?kind=bug&from=hh&hh=r36s&v=1.1.1&rs=K1W");
  });
});

describe("the short link a QR code carries", () => {
  it("/board/r?h=&v=&b=&r= opens the same filled-in form, its keys checked", async () => {
    const r = await call("/board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W&t=abc&evil=1");
    expect(r.status).toBe(302);
    expect(r.headers.get("location")).toBe("/board/new?kind=bug&from=hh&hh=r36s&v=1.1.2-rc.3&b=v21&rs=K1W&t=abc");
  });
  it("is short enough for a small QR code: under 62 characters with a board and a restart code", () => {
    expect("https://zyperos.com/board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W".length).toBeLessThanOrEqual(62);
  });
});

// ZyperOS Installer's Report a Bug (installer/src-tauri/src/savelogs.rs, link):
// the same link with from=installer, and the words the form starts with
describe("the link from ZyperOS Installer", () => {
  const WORDS = "What happened:\n\n\nWhat I did just before:\n\n\n---\nHandheld: R36S & co <b>\n";
  const LINK = "/board/r?from=installer&v=1.1.3-rc.1&h=r36s&b=v21&t=abcdefgh23&title=Installer%3A%20&body=" + encodeURIComponent(WORDS);
  const open = async (link, o) => text(call((await call(link, o)).headers.get("location"), o));

  it("fills in the title, the description, the handheld, the version and the logs, and says where from", async () => {
    await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES ('abcdefgh23', 't/x', 1, 'x', ?)").bind(Date.now()).run();
    const t = await open(LINK);
    expect(t).toMatch(/<input id="title"[^>]* value="Installer: "/);
    expect(t).toContain(">What happened:\n\n\nWhat I did just before:\n\n\n---\nHandheld: R36S &amp; co &lt;b&gt;\n</textarea>");
    expect(t).toMatch(/<option data-boards selected>R36S<\/option>/);
    expect(t).toMatch(/<option selected>1\.1\.3-rc\.1<\/option>/);
    expect(t).toContain('<input type="hidden" name="t" value="abcdefgh23">');
    expect(t).toContain("Filled in from the Installer.");
    expect(t).not.toContain("Filled in from your handheld.");
    expect(t).toContain("Your logs come with it.");
    expect(t).toMatch(/<b>ZyperOS Installer logs<\/b><span>Attached\. Sent with your report\.<\/span>/);
  });
  it("says where the Installer's logs are when none came", async () => {
    const t = await open("/board/r?from=installer&v=1.1.3&title=Installer%3A%20");
    expect(t).toContain("<b>Help &gt; Save Logs…</b> in the Installer makes a .zip of its logs.");
    expect(t).not.toContain("zyperos-logs.tar.gz");
  });
  it("opening it sends nothing", async () => {
    const [c] = await signedIn("sami");
    await open(LINK, { cookie: c });
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(0);
  });
  it("takes text only, and no more than the form does", async () => {
    const to = (await call("/board/r?from=installer&title=" + encodeURIComponent("a\u0000\u202e\n b" + "c".repeat(300)) + "&body=" + encodeURIComponent("x\r\ny\u0007" + "z".repeat(6000)))).headers.get("location");
    const q = new URL(to, "https://zyperos.com").searchParams;
    expect(q.get("title")).toBe("a b" + "c".repeat(117));
    expect(q.get("body")).toBe("x\ny" + "z".repeat(4997));
  });
  it("the words are for a link's form only, and the page's own Sign in and language switch leave them out", async () => {
    expect(await text(call("/board/new?kind=bug&title=Hello&body=There"))).not.toContain("Hello");
    const t = await open(LINK);
    const backs = [...t.matchAll(/\/board\/signin\?return=([^"]+)"/g)].map(m => decodeURIComponent(m[1]));
    expect(backs.length).toBeGreaterThan(1);
    for (const b of backs) { expect(b).toContain("from=installer"); expect(b).toContain("t=abcdefgh23"); expect(b).not.toMatch(/title=|body=/); }
    expect(t.match(/name="return" value="([^"]*)"/)[1]).not.toMatch(/title=|body=/);
  });
  it("Send without an account comes back to the Installer's form", async () => {
    const r = await call("/board/new", { method: "POST", form: { kind: "bug", title: "x", hhq: "from=installer&hh=r36s&v=1.1.3&b=v21&t=abcdefgh23&title=no" } });
    expect(decodeURIComponent(r.headers.get("location").split("return=")[1])).toBe("/board/new?kind=bug&from=installer&hh=r36s&v=1.1.3&b=v21&t=abcdefgh23");
  });
  it("an idea works the same way, with no logs and no version field", async () => {
    const t = await open("/board/r?from=installer&k=i&v=1.1.3&h=pixel2&t=abcdefgh23&title=Installer%3A%20&body=When%20I%20copy");
    expect(t).toContain('<input type="hidden" name="kind" value="idea">');
    expect(t).toMatch(/<input id="title"[^>]* value="Installer: "/);
    expect(t).toContain(">When I copy</textarea>");
    expect(t).toMatch(/<option selected>GKD Pixel 2<\/option>/);
    expect(t).toContain("Filled in from the Installer.");
    expect(t).toContain("Check it, then say what you want.");
    expect(t).not.toContain('name="t"');
    expect(t).not.toContain('id="found_on"');
  });
  it("only from=installer names the Installer", async () => {
    for (const from of ["", "&from=hh", "&from=evil"]) expect((await call("/board/r?h=r36s" + from)).headers.get("location")).toBe("/board/new?kind=bug&from=hh&hh=r36s");
  });
});
