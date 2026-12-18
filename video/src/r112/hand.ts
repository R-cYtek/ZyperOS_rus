/**
 * The handhelds ZyperOS runs on, in pixel art, one art pixel a millimetre, as
 * the R36S and TrimUI launch videos drew theirs: the Brick and the Smart Pro
 * (./pixel.ts, the TrimUI video's), the R36S and the GKD Pixel 2 (the R36S
 * video's, ../r36s/pixel.ts), and here the others, each from its own
 * src/device/<id>_model.c millimetres (its flat drawing's body, glass,
 * screen, keys and sticks, and its colours): the BatleXP G350, the Powkiddy
 * RGB20S, the TrimUI Brick Pro, the Anbernic RG35XX SP open flat, and the
 * TrimUI Smart Pro S, the Smart Pro's body (smartpros_model.c reads the
 * Smart Pro's measures) in its yellow (the site's model). The side keys and
 * the shoulders are left out, a clean outline, as the Brick's.
 *
 * Each comes with its sprite's size and its lit screen's rectangle in it, so
 * the video lays the launcher's own home over the screen.
 */
import { pixel2 as p2Sprite, P2, r36s as r36Sprite, SCR as R36SCR, R36_H, R36_W } from "../r36s/pixel";
import { brick, BRICK_H, BRICK_W, BSCR, C, disc, dpad, mk, roundKey, rr, smartpro, SP_H, SP_W, SSCR } from "./pixel";

export type Rect = { x: number; y: number; w: number; h: number };
export type Hand = { id: string; name: string; sprite: () => HTMLCanvasElement; w: number; h: number; scr: Rect };
type Keys = { cap: string; hi: string; lo: string; mark: string; shadow: string };
type Ctx = CanvasRenderingContext2D;

/** The sprite's margin round the body */
const M = 2;
/** A model's millimetres (from the body's middle, up positive) in the sprite */
const at = (w: number, h: number) => ({ x: (mx: number) => M + w / 2 + mx, y: (my: number) => M + h / 2 - my });

/** The body: its outline, its lower and right edge darker, the face, a light along its top and left */
function body(c: Ctx, w: number, h: number, rt: number, rb: number, hi: string, mid: string, lo: string) {
  rr(c, M, M, Math.round(w), Math.round(h), rt, rb, C.ink);
  rr(c, M + 1, M + 1, Math.round(w) - 2, Math.round(h) - 2, Math.max(0, rt - 1), Math.max(0, rb - 1), lo);
  rr(c, M + 1, M + 1, Math.round(w) - 4, Math.round(h) - 4, Math.max(0, rt - 1), Math.max(0, rb - 1), mid);
  c.fillStyle = hi; c.fillRect(M + rt + 1, M + 1, Math.round(w) - 2 * rt - 2, 1); c.fillRect(M + 1, M + rt + 1, 1, Math.round(h) - 2 * rb - 4);
}
/** The glass round the picture, and the picture's place (C.off: the video lays the home over it) */
function glass(c: Ctx, P: ReturnType<typeof at>, g: number[], s: number[], r: number, col: string): Rect {
  rr(c, Math.round(P.x(g[0] - g[2] / 2)), Math.round(P.y(g[1] + g[3] / 2)), Math.round(g[2]), Math.round(g[3]), r, r, col);
  c.fillStyle = "#2f3235"; c.fillRect(Math.round(P.x(g[0] - g[2] / 2)) + 2, Math.round(P.y(g[1] + g[3] / 2)), Math.round(g[2]) - 4, 1);
  const scr = { x: P.x(s[0] - s[2] / 2), y: P.y(s[1] + s[3] / 2), w: s[2], h: s[3] };
  c.fillStyle = C.off; c.fillRect(Math.round(scr.x), Math.round(scr.y), Math.round(scr.w), Math.round(scr.h));
  return scr;
}
/** A pill key (SELECT, START, FN): outline, cap, a light along its top */
function pill(c: Ctx, cx: number, cy: number, w: number, h: number, k: Keys) {
  const x = Math.round(cx - w / 2), y = Math.round(cy - h / 2), r = Math.floor(h / 2);
  rr(c, x - 1, y - 1, Math.round(w) + 2, Math.round(h) + 2, r + 1, r + 1, C.ink);
  rr(c, x, y, Math.round(w), Math.round(h), r, r, k.cap);
  c.fillStyle = k.hi; c.fillRect(x + r, y, Math.max(1, Math.round(w) - 2 * r), 1);
}
/** A stick in its well: the well, the cap, a light on the cap */
function stick(c: Ctx, cx: number, cy: number, well: number, cap: number, wellCol: string, k: Keys) {
  disc(c, cx, cy, well + 0.6, C.ink);
  disc(c, cx, cy, well, wellCol);
  disc(c, cx, cy, cap + 0.7, C.ink);
  disc(c, cx, cy, cap, k.cap);
  disc(c, cx - 0.8, cy - 0.8, cap - 1.6, k.hi);
  disc(c, cx, cy, cap - 1.8, k.cap);
}
/** Speaker holes: rows of single dots */
function grille(c: Ctx, x: number, y: number, cols: number, rows: number, col: string) {
  c.fillStyle = col;
  for (let j = 0; j < rows; j++) for (let i = 0; i < cols; i++) c.fillRect(Math.round(x + i * 2 + (j % 2)), Math.round(y + j * 2), 1, 1);
}
const cache = new Map<string, HTMLCanvasElement>();
const once = (id: string, w: number, h: number, draw: (c: Ctx) => void) => () => {
  let v = cache.get(id);
  if (!v) { v = mk(Math.ceil(w) + 2 * M, Math.ceil(h) + 2 * M); draw(v.getContext("2d")!); cache.set(id, v); }
  return v;
};

/* ---------- the BatleXP G350: src/device/g350_model.c, 81 x 128, warm grey, dark keys ---------- */
const G350 = { w: 81, h: 128 }, PG = at(G350.w, G350.h);
const GK: Keys = { cap: "#2d2f33", hi: "#4a4d52", lo: "#17181b", mark: "#a9abb0", shadow: "#8d867d" };
const G350_SCR = { x: PG.x(-35), y: PG.y(32 + 26.25), w: 70, h: 52.5 };
const g350 = once("g350", G350.w, G350.h, (c) => {
  body(c, 81, 128, 4, 4, "#d5cec5", "#c5bdb3", "#aea69c");
  // the curved bottom-right corner, Game Boy style
  rr(c, M + 61, M + 108, 20, 20, 0, 12, C.ink); rr(c, M + 61, M + 108, 19, 19, 0, 11, "#aea69c"); rr(c, M + 61, M + 107, 18, 18, 0, 11, "#c5bdb3");
  c.fillStyle = "#11130f"; c.fillRect(M + 79, M + 112, 2, 16); c.fillRect(M + 64, M + 126, 17, 2);
  glass(c, PG, [0, 32, 73.2, 55], [0, 32, 70, 52.5], 2, "#0a0b0d");
  dpad(c, PG.x(-22.7), PG.y(-16.9), 11.4, 3.75, undefined, GK);
  roundKey(c, PG.x(31.2), PG.y(-17), 4, false, "A", GK);
  roundKey(c, PG.x(23), PG.y(-25.2), 4, false, "B", GK);
  roundKey(c, PG.x(23), PG.y(-8.8), 4, false, "X", GK);
  roundKey(c, PG.x(14.8), PG.y(-17), 4, false, "Y", GK);
  roundKey(c, PG.x(0), PG.y(-8.8), 2.75, false, undefined, GK);
  pill(c, PG.x(-6.8), PG.y(-29.9), 8, 3, GK); pill(c, PG.x(6.8), PG.y(-29.9), 8, 3, GK);
  stick(c, PG.x(-21.6), PG.y(-44.8), 11.5, 7.7, "#a69e94", GK);
  stick(c, PG.x(21.6), PG.y(-44.8), 11.5, 7.7, "#a69e94", GK);
  // six slots of the speaker in the curved corner
  c.fillStyle = "#76787d"; for (let i = 0; i < 6; i++) c.fillRect(M + 64 + i * 2, M + 116 - i, 1, 5);
});

/* ---------- the Powkiddy RGB20S: src/device/rgb20s_model.c, 83 x 120, black, grey keys ---------- */
const RGB = { w: 83, h: 120 }, PR = at(RGB.w, RGB.h);
const RK: Keys = { cap: "#9c9ea1", hi: "#c4c6c9", lo: "#7c7e81", mark: "#2a2b2e", shadow: "#111214" };
const RGB_SCR = { x: PR.x(-35), y: PR.y(27 + 26.25), w: 70, h: 52.5 };
const rgb20s = once("rgb20s", RGB.w, RGB.h, (c) => {
  body(c, 83, 120, 5, 6, "#3a3b3e", "#2a2b2e", "#1c1d1f");
  glass(c, PR, [0, 27, 79.1, 61.1], [0, 27, 70, 52.5], 2, "#0a0b0d");
  stick(c, PR.x(-25.5), PR.y(-20.7), 7.7, 6, "#161719", RK);
  stick(c, PR.x(25.5), PR.y(-20.7), 7.7, 6, "#161719", RK);
  dpad(c, PR.x(-26.3), PR.y(-44.5), 11.2, 3.6, undefined, RK);
  roundKey(c, PR.x(34.2), PR.y(-44.8), 3.45, false, "A", RK);
  roundKey(c, PR.x(26.1), PR.y(-52.9), 3.45, false, "B", RK);
  roundKey(c, PR.x(26.2), PR.y(-36.4), 3.45, false, "X", RK);
  roundKey(c, PR.x(17.9), PR.y(-44.7), 3.45, false, "Y", RK);
  pill(c, PR.x(0), PR.y(-41.8), 10, 5, RK);
  roundKey(c, PR.x(-7.5), PR.y(-32.3), 3.6, false, undefined, RK);
  roundKey(c, PR.x(7.5), PR.y(-32.3), 3.6, false, undefined, RK);
  grille(c, PR.x(-6), PR.y(-52), 6, 3, "#111214");
});

/* ---------- the TrimUI Brick Pro: src/device/brickpro_model.c, 86 x 130, white ---------- */
const BP = { w: 86, h: 130 }, PB = at(BP.w, BP.h);
const BPK: Keys = { cap: "#8e8c8d", hi: "#b2b0b1", lo: "#6e6c6d", mark: "#eeeeea", shadow: "#b6b5b1" };
const BP_SCR = { x: PB.x(-40.15), y: PB.y(31.2 + 30.1), w: 80.3, h: 60.2 };
const brickpro = once("brickpro", BP.w, BP.h, (c) => {
  body(c, 86, 130, 2, 7, "#deddd9", "#d5d4d0", "#c7c6c2");
  glass(c, PB, [0, 31.2, 84, 65.9], [0, 31.2, 80.3, 60.2], 1, "#141414");
  dpad(c, PB.x(-25.7), PB.y(-17.3), 10.3, 3.9, undefined, BPK);
  roundKey(c, PB.x(33.25), PB.y(-17), 3.95, false, "A", BPK);
  roundKey(c, PB.x(25.8), PB.y(-24.45), 3.95, false, "B", BPK);
  roundKey(c, PB.x(25.8), PB.y(-9.55), 3.95, false, "X", BPK);
  roundKey(c, PB.x(18.35), PB.y(-17), 3.95, false, "Y", BPK);
  pill(c, PB.x(-6.05), PB.y(-8.3), 7, 3, BPK); pill(c, PB.x(6.05), PB.y(-8.3), 7, 3, BPK);
  stick(c, PB.x(-17.9), PB.y(-39.9), 7.3, 5.6, "#c2c1bd", BPK);
  stick(c, PB.x(17.9), PB.y(-39.9), 7.3, 5.6, "#c2c1bd", BPK);
  [-9.95, 0, 9.95].forEach((x) => roundKey(c, PB.x(x), PB.y(-56.75), 2.55, false, undefined, BPK));
  grille(c, PB.x(-36), PB.y(-52), 4, 3, "#9a9995"); grille(c, PB.x(29), PB.y(-52), 4, 3, "#9a9995");
});

/* ---------- the Anbernic RG35XX SP, open flat: src/device/rg35xxsp_model.c, 89 x 160.4, silver ---------- */
const SP35 = { w: 89, h: 160.4 }, PS = at(SP35.w, SP35.h);
const SK: Keys = { cap: "#9fa3a8", hi: "#c4c8cc", lo: "#84888d", mark: "#3a3d42", shadow: "#a8acb1" };
const SP35_SCR = { x: PS.x(-35), y: PS.y(44 + 26.25), w: 70, h: 52.5 };
const rg35xxsp = once("rg35xxsp", SP35.w, SP35.h, (c) => {
  // the lid above the hinge, the base under it: two bodies, a seam and the hinge between
  body(c, 89, 160, 3, 4, "#e2e4e7", "#d0d3d7", "#b8bcc1");
  c.fillStyle = C.ink; c.fillRect(M, Math.round(PS.y(0)), 89, 1);
  c.fillStyle = "#b8bcc1"; c.fillRect(M + 1, Math.round(PS.y(0)) - 2, 87, 2);
  rr(c, M + 8, Math.round(PS.y(0)) - 3, 73, 6, 2, 2, C.ink); rr(c, M + 9, Math.round(PS.y(0)) - 2, 71, 4, 1, 1, "#c2c5ca");
  glass(c, PS, [0, 44, 78.6, 59.9], [0, 44, 70, 52.5], 1, "#0a0b0d");
  dpad(c, PS.x(-20.7), PS.y(-33.6), 11.3, 4.1, undefined, SK);
  roundKey(c, PS.x(29.3), PS.y(-33.6), 4.4, false, "A", SK);
  roundKey(c, PS.x(21.2), PS.y(-41.7), 4.4, false, "B", SK);
  roundKey(c, PS.x(21.2), PS.y(-25.5), 4.4, false, "X", SK);
  roundKey(c, PS.x(13.1), PS.y(-33.6), 4.4, false, "Y", SK);
  roundKey(c, PS.x(0), PS.y(-16), 2.8, false, undefined, SK);
  roundKey(c, PS.x(-7.8), PS.y(-71.3), 3.1, false, undefined, SK);
  roundKey(c, PS.x(7.8), PS.y(-71.3), 3.1, false, undefined, SK);
  grille(c, PS.x(26), PS.y(-60), 5, 4, "#8f9398");
});

/* ---------- the TrimUI Smart Pro S: the Smart Pro's sprite in the S's yellow ---------- */
const YEL: Record<string, string> = { "#f1f0ea": "#e7b976", "#d6d4c9": "#c99a58", "#ffffff": "#f3d29e", "#c9c7bc": "#b88a4c" };
const smartpros = () => {
  let v = cache.get("smartpros");
  if (v) return v;
  const src = smartpro();
  v = mk(src.width, src.height);
  const c = v.getContext("2d")!;
  c.drawImage(src, 0, 0);
  const img = c.getImageData(0, 0, v.width, v.height), d = img.data;
  const hex = (i: number) => "#" + [d[i], d[i + 1], d[i + 2]].map((x) => x.toString(16).padStart(2, "0")).join("");
  for (let i = 0; i < d.length; i += 4) {
    const to = YEL[hex(i)];
    if (to && d[i + 3]) { d[i] = parseInt(to.slice(1, 3), 16); d[i + 1] = parseInt(to.slice(3, 5), 16); d[i + 2] = parseInt(to.slice(5, 7), 16); }
  }
  c.putImageData(img, 0, 0);
  cache.set("smartpros", v);
  return v;
};

export const HANDS: Record<string, Hand> = {
  pixel2: { id: "pixel2", name: "GKD Pixel 2", sprite: p2Sprite, w: P2.w, h: P2.h, scr: P2.scr },
  r36s: { id: "r36s", name: "R36S", sprite: () => r36Sprite(), w: R36_W, h: R36_H, scr: R36SCR },
  rgb20s: { id: "rgb20s", name: "Powkiddy RGB20S", sprite: rgb20s, w: RGB.w + 2 * M, h: RGB.h + 2 * M, scr: RGB_SCR },
  g350: { id: "g350", name: "BatleXP G350", sprite: g350, w: G350.w + 2 * M, h: G350.h + 2 * M, scr: G350_SCR },
  brick: { id: "brick", name: "TrimUI Brick", sprite: () => brick(), w: BRICK_W, h: BRICK_H, scr: BSCR },
  brickpro: { id: "brickpro", name: "TrimUI Brick Pro", sprite: brickpro, w: BP.w + 2 * M, h: BP.h + 2 * M, scr: BP_SCR },
  rg35xxsp: { id: "rg35xxsp", name: "Anbernic RG35XX SP", sprite: rg35xxsp, w: SP35.w + 2 * M, h: Math.ceil(SP35.h) + 2 * M, scr: SP35_SCR },
  smartpro: { id: "smartpro", name: "TrimUI Smart Pro", sprite: () => smartpro(), w: SP_W, h: SP_H, scr: SSCR },
  smartpros: { id: "smartpros", name: "TrimUI Smart Pro S", sprite: smartpros, w: SP_W, h: SP_H, scr: SSCR },
};
