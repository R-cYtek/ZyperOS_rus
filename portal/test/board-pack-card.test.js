// The board's pack card: who leads this season, your place, and the way in
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { award } from "../src/bones.js";

beforeEach(wipe);
const card = h => (h.match(/<a class="packcard"[^]*?<\/a>/) || [""])[0];

describe("the pack card on the board", () => {
  it("names the leader and links to the pack", async () => {
    await award(env, await person("fededonna"), "pr_merged", "a1", 185);
    await award(env, await person("moroboshi69"), "pr_merged", "r1", 140);
    const c = card(await (await call("/board")).text());
    expect(c).toContain('href="/board/pack"');
    expect(c).toContain("fededonna leads with 185 bones");
    expect(c).not.toContain("pcyou");
  });
  it("shows your place when you are signed in", async () => {
    await award(env, await person("fededonna"), "pr_merged", "a1", 185);
    const [ck, me] = await signedIn("me");
    await award(env, me, "bug_ok", "r2", 20);
    expect(card(await (await call("/board", { cookie: ck })).text())).toContain("#2, 166 to pass fededonna");
    await award(env, me, "pr_merged", "r3", 200);
    expect(card(await (await call("/board", { cookie: ck })).text())).toContain("You lead");
  });
  it("gives the leader and your place separate lines on a narrow board", async () => {
    const leader = "Pixel".repeat(6), ahead = "W".repeat(32);
    await award(env, await person(leader), "pr_merged", "leader", 185);
    await award(env, await person(ahead), "pr_merged", "ahead", 21);
    const [cookie, me] = await signedIn("third");
    await award(env, me, "bug_ok", "third", 20);
    const c = card(await (await call("/board", { cookie })).text());
    expect(c).toContain(leader + " leads with 185 bones");
    expect(c).toContain("#3, 2 to pass " + ahead);
    expect(c).toContain('href="/board/pack"');
    const pt = card(await (await call("/board", { cookie: cookie + "; zy_lang=pt-BR" })).text());
    expect(pt).toContain(leader + " lidera com 185 ossos");
    expect(pt).toContain("#3, faltam 2 para passar " + ahead);
    const css = await (await call("/board/board.css")).text();
    expect(css).not.toMatch(/\.packcard\s+\.pcyou\s*\{[^}]*white-space\s*:\s*nowrap\b/);
    expect(css).toMatch(/\.packcard\s+\.pcyou\s*\{[^}]*grid-column\s*:\s*2\b/);
  });
  it("invites the first bones when nobody has any", async () => {
    expect(card(await (await call("/board")).text())).toContain("Nobody leads yet");
  });
});
