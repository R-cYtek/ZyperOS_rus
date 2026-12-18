// Pixel glyphs on whole cells, Zyper's way (DESIGN.md 10.1): drawn in the
// text's own color, crisp at any size that is a whole number of cells.
import { raw } from "../http.js";

const GLYPHS = {
  bug: ["..X.....X..", "...X...X...", "....XXX....", "..XXXXXXX..", "X.XX.X.XX.X", ".XXX.X.XXX.", "..XX.X.XX..", "X.XX.X.XX.X", ".XXX.X.XXX.", "...XXXXX...", "..........."],
  idea: ["...XXXXX...", "..XX...XX..", ".XX.....XX.", ".X...X...X.", ".X..X.X..X.", ".XX..X..XX.", "..XX.X.XX..", "...XXXXX...", "...XXXXX...", "....XXX....", "..........."],
  bell: [".....X.....", "....XXX....", "...XXXXX...", "..XXXXXXX..", "..XXXXXXX..", "..XXXXXXX..", ".XXXXXXXXX.", "XXXXXXXXXXX", "...........", "....XXX....", "..........."],
  up: ["...X...", "..XXX..", ".XXXXX.", "XXXXXXX", "..XXX..", "..XXX..", "..XXX.."],
  find: ["..XXXX.....", ".XX..XX....", "XX....XX...", "XX....XX...", ".XX..XX....", "..XXXXXX...", "......XXX..", ".......XXX.", "........XX."],
  mail: ["XXXXXXXXXXX", "XX.......XX", "X.X.....X.X", "X..X...X..X", "X...XXX...X", "X.........X", "X.........X", "XXXXXXXXXXX"],
  term: ["XXXXXXXXXXX", "X.........X", "X.X.......X", "X..X......X", "X...X.....X", "X..X......X", "X.X..XXXX.X", "X.........X", "XXXXXXXXXXX"],
  warn: [".....X.....", "....XXX....", "....X.X....", "...XX.XX...", "...X.X.X...", "..XX.X.XX..", "..X..X..X..", ".XX.....XX.", ".X...X...X.", "XXXXXXXXXXX"],
  x: ["X.....X", ".X...X.", "..X.X..", "...X...", "..X.X..", ".X...X.", "X.....X"],
  merge: ["X.....X", "X.....X", ".X...X.", "..X.X..", "...X...", "...X...", "...X..."],
  pic: ["XXXXXXXXXXX", "X.........X", "X......XX.X", "X......XX.X", "X...X.....X", "X..XXX.X..X", "X.XXXXXXX.X", "XXXXXXXXXXX"],
  check: ["......X", ".....XX", "X...XX.", "XX.XX..", ".XXX...", "..X....", "......."],
};

const cache = {};
function path(rows) {
  let d = "";
  rows.forEach((r, y) => { for (const m of r.matchAll(/X+/g)) d += `M${m.index} ${y}h${m[0].length}v1h-${m[0].length}z`; });
  return d;
}

// px("bug") -> an inline SVG glyph, its size set by CSS (.px)
export function px(name, cls = "") {
  const rows = GLYPHS[name];
  if (!cache[name]) cache[name] = path(rows);
  return raw(`<svg class="px px-${name}${cls ? " " + cls : ""}" viewBox="0 0 ${rows[0].length} ${rows.length}" aria-hidden="true" shape-rendering="crispEdges"><path fill="currentColor" d="${cache[name]}"/></svg>`);
}
