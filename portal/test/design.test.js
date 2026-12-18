// The design pass: the status track, Zyper at the moments that matter, link previews
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();
const setR = (id, sql, ...b) => env.DB.prepare(`UPDATE requests SET ${sql} WHERE id = ?`).bind(...b, id).run();

describe("the status track", () => {
  it("says the step, what it means and what comes next", async () => {
    const id = await request({ status: "accepted" });
    let t = await text(call(`/board/${id}`));
    expect(t).toContain("Step 2 of 5");
    expect(t).toContain("On the board. Waiting for someone to work on it.");
    expect(t).toContain("Next: In progress");
    await setR(id, "status = 'ready', ready_in = '1.1.2-rc.4'");
    t = await text(call(`/board/${id}`));
    expect(t).toContain("Step 4 of 5");
    expect(t).toContain("Try it in 1.1.2-rc.4, then say if it works.");
    await setR(id, "status = 'released', released_in = '1.1.2'");
    t = await text(call(`/board/${id}`));
    expect(t).toContain("Released in 1.1.2. Get it with System Update.");
    expect(t).not.toContain("Next:");
  });
  it("has one segment per step, the current one marked", async () => {
    const id = await request({ status: "progress" });
    const t = await text(call(`/board/${id}`));
    expect((t.match(/class="seg[ "]/g) || []).length).toBe(5);
    expect(t).toMatch(/class="seg now"[^>]*aria-current="step"/);
  });
});

describe("Zyper", () => {
  it("stands over the sign-in heading, and on the empty board", async () => {
    expect(await text(call("/board/signin"))).toContain('class="zy"');
    expect(await text(call("/board"))).toContain('class="zy');
  });
  it("hops for a sent request, and cocks his head on a 404", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ person_id: p });
    expect(await text(call(`/board/${id}?sent=1`, { cookie: c }))).toMatch(/class="zy[^"]*hop/);
    expect(await text(call("/board/nope"))).toMatch(/class="zy[^"]*tilt/);
  });
});

describe("link previews", () => {
  it("the board and a request carry Open Graph tags", async () => {
    let t = await text(call("/board"));
    expect(t).toContain('<meta property="og:title" content="Bugs and ideas · ZyperOS">');
    // The Board's own card, its address versioned by content so apps that keep a card fetch the new one
    expect(t).toMatch(/<meta property="og:image" content="https:\/\/zyperos\.com\/board\/og\.png\?v=[0-9a-f]{10}">/);
    expect(t).toMatch(/<meta name="twitter:image" content="https:\/\/zyperos\.com\/board\/og\.png\?v=[0-9a-f]{10}">/);
    const id = await request({ status: "accepted", title: "Swap buttons", body: "One switch for menus and games." });
    t = await text(call(`/board/${id}`));
    expect(t).toContain('<meta property="og:title" content="Swap buttons · ZyperOS">');
    expect(t).toContain('<meta property="og:description" content="One switch for menus and games.">');
  });
});

describe("the track's steps", () => {
  it("never wear a class another part styles (done is the Done means list's)", async () => {
    const id = await request({ status: "progress" });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).not.toMatch(/class="seg [^"]*\bdone\b/);
    expect((t.match(/class="seg past"/g) || []).length).toBe(2);
  });
});
