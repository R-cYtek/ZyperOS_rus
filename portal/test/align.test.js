// Alignment: the bug form's handheld part is one grid of cells on fixed rows,
// so a label in the left column lines up with the one on its right
import { describe, it, expect, beforeEach } from "vitest";
import { wipe, call } from "./helpers.js";

beforeEach(wipe);
const cells = t => [...t.match(/<div class="pair">([\s\S]*?)<\/div><!-- \/pair -->/)[1].matchAll(/<div class="field (cell-[a-z]+)/g)].map(m => m[1]);

describe("the handheld part of the form", () => {
  it("is five cells for a bug: handheld, version, its name, its board, how installed", async () => {
    expect(cells(await (await call("/board/new?kind=bug")).text())).toEqual(["cell-hh", "cell-ver", "cell-other", "cell-board", "cell-inst"]);
  });
  it("is two cells for an idea: handheld and its name", async () => {
    expect(cells(await (await call("/board/new?kind=idea")).text())).toEqual(["cell-hh", "cell-other"]);
  });
  it("places the cells on rows in the style sheet, and plain links only get the link hover", async () => {
    const css = await (await call("/board/board.css")).text();
    for (const c of [".cell-hh", ".cell-ver", ".cell-other", ".cell-board", ".cell-inst"]) expect(css).toContain(c + " {");
    expect(css).toContain("main a:not([class]):hover");
    expect(css).not.toContain("main a:not(.btn):not(.tile)");
  });
});
