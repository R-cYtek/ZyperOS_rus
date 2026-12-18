// The track's five bars carry what happened in each step, in a tooltip on
// hover, tap or keyboard focus, in place of a "What happened so far" list
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request } from "./helpers.js";
import { setStatus, addEvent } from "../src/db.js";

beforeEach(wipe);
const text = async r => (await r).text();
const tip = (t, k) => (t.match(new RegExp(`<div class="tip" role="tooltip" id="tip-${k}">([\\s\\S]*?)</div>`)) || [])[1] || "";

describe("the step tooltips", () => {
  it("has no collapsed history; each bar is a button tied to its tooltip", async () => {
    const id = await request({ status: "accepted" });
    const t = await text(call(`/board/${id}`));
    expect(t).not.toContain("What happened so far");
    expect(t).not.toContain('<details class="history"');
    for (const k of ["new", "accepted", "progress", "ready", "released"]) expect(t).toContain(`<button type="button" class="segb" aria-describedby="tip-${k}">`);
  });
  it("puts each event under the step it happened in", async () => {
    const id = await request();
    await addEvent(env.DB, id, "Sami posted it");
    await setStatus(env.DB, id, "accepted", "Tarik accepted it");
    await addEvent(env.DB, id, "Kai asked for your logs");
    await setStatus(env.DB, id, "progress", "Kai is working on it");
    const t = await text(call(`/board/${id}`));
    expect(tip(t, "new")).toContain("Sami posted it");
    expect(tip(t, "accepted")).toContain("Tarik accepted it");
    expect(tip(t, "accepted")).toContain("Kai asked for your logs");
    expect(tip(t, "progress")).toContain("Kai is working on it");
    expect(tip(t, "accepted")).not.toContain("Kai is working on it");
  });
  it("a step not reached yet says what happens in it", async () => {
    const id = await request({ status: "accepted" });
    const t = await text(call(`/board/${id}`));
    expect(tip(t, "ready")).toContain("A test build has the fix");
    expect(tip(t, "released")).toContain("System Update");
  });
  it("events while closed go to the step before; a closed request lists them in the open", async () => {
    const id = await request({ status: "accepted" });
    await setStatus(env.DB, id, "closed", "Closed: not a bug", { close_reason: "not a bug" });
    const t = await text(call(`/board/${id}`));
    expect(t).toMatch(/<section class="happened"[^>]*><h2>What happened<\/h2><ul class="tl">[\s\S]*Closed: not a bug/);
  });
});

describe("contrast", () => {
  it("fields have a 3:1 edge, lime fills an accent-ink edge, the path separator the dim text color", async () => {
    const css = await text(call("/board/board.css"));
    expect(css).toContain("--field-edge: color-mix(in srgb, var(--text-dim) 75%, var(--ground));");
    expect(css).toMatch(/input, select, textarea \{[^}]*border-color: var\(--field-edge\)/);
    expect(css).toContain(".btn.pri { background: var(--accent); color: var(--on-accent); border-color: var(--accent-ink); }");
    expect(css).toContain(".bbar .crumb { color: var(--text-dim);");
  });
});
