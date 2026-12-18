/**
 * The full-frame layer over the room ("lineup", timeline.ts's `layer`): the
 * room's wall again, with three pixel shelves, and the nine handhelds ZyperOS
 * runs on in pixel art (./hand.ts, one art pixel a millimetre, all to one
 * scale), each screen showing the launcher's own home for that handheld
 * (Reddit112.tsx lays the pictures from `layerPics` over the screens). The
 * back canvas is drawn under the pictures, the front one over them.
 */
import { HANDS, Hand } from "./hand";
import { C, clamp, Ctx } from "./pixel";
import { R112, SceneR, SCENES_R } from "./timeline";
import { drawBand, H, Now, PIX, stepped, W } from "./world";

export type Pic = { src: string; x: number; y: number; w: number; h: number };

/* ---------- the nine on their shelves, two video pixels an art pixel ---------- */
const S = 2;
const ROWS: { ids: string[]; foot: number }[] = [
  { ids: ["pixel2", "r36s", "rgb20s", "g350"], foot: 586 },
  { ids: ["brick", "brickpro", "rg35xxsp"], foot: 1000 },
  { ids: ["smartpro", "smartpros"], foot: 1236 },
];
/** The handhelds scene: each drops onto its shelf half a beat after the one before */
const ORDER = ["pixel2", "r36s", "rgb20s", "g350", "brick", "brickpro", "rg35xxsp", "smartpro", "smartpros"];
const fall = (id: string, sc: SceneR, b: number) => {
  if (sc.id !== "handhelds") return { show: true, dy: 0 };
  const at = 0.5 + ORDER.indexOf(id) * 0.5;
  if (b < at) return { show: false, dy: 0 };
  const k = stepped(clamp((b - at) / 0.45, 0, 1), 6);
  return { show: true, dy: [-90, -60, -30, 0, -8, 0, 0][Math.round(k * 6)] };
};
type Slot = { hand: Hand; x: number; y: number; cx: number; foot: number; show: boolean; s: number };
function lineup(sc: SceneR, b: number): Slot[] {
  const out: Slot[] = [];
  for (const row of ROWS) {
    const hands = row.ids.map((id) => HANDS[id]);
    const total = hands.reduce((a, h) => a + h.w * S, 0), gap = (W - total) / (hands.length + 1);
    let x = gap;
    for (const hand of hands) {
      const f = fall(hand.id, sc, b);
      out.push({ hand, x: Math.round(x), y: row.foot - hand.h * S + f.dy, cx: x + (hand.w * S) / 2, foot: row.foot, show: f.show, s: S });
      x += hand.w * S + gap;
    }
  }
  return out;
}

/** The pictures over the handhelds' screens: each one's own home */
export function layerPics(n: Now): Pic[] {
  const { sc, b } = n;
  if (sc.layer !== "lineup") return [];
  return lineup(sc, b).filter((s) => s.show).map((s) => ({
    src: `img/hh/home-${s.hand.id}.png`, x: s.x + s.hand.scr.x * s.s, y: s.y + s.hand.scr.y * s.s, w: s.hand.scr.w * s.s, h: s.hand.scr.h * s.s,
  }));
}

/* ---------- the back: the wall, the shelves, the handhelds ---------- */
const WALL = "#22262f";
function wall(c: Ctx) {
  c.fillStyle = WALL; c.fillRect(0, 0, W, H);
  c.fillStyle = "#2b303d"; for (let x = 12; x < W; x += 36) c.fillRect(x, 0, 3, H);
}
/** A wooden shelf board across the frame, its top at y, two brackets under it */
function shelf(c: Ctx, y: number, x0 = 24, x1 = W - 24) {
  c.fillStyle = "rgba(0,0,0,.3)"; c.fillRect(x0 + 6, y + 18, x1 - x0, 8);
  c.fillStyle = "#8a5a3b"; c.fillRect(x0, y, x1 - x0, 14);
  c.fillStyle = "#a87250"; c.fillRect(x0, y, x1 - x0, 2);
  c.fillStyle = "#5c3a26"; c.fillRect(x0, y + 12, x1 - x0, 2);
  c.fillStyle = "#3e271a"; [x0 + 30, x1 - 42].forEach((x) => c.fillRect(x, y + 14, 12, 16));
}
/** A handheld's sprite at s video pixels an art pixel, with its shadow on the shelf */
function put(c: Ctx, slot: Slot) {
  const im = slot.hand.sprite();
  c.fillStyle = "rgba(0,0,0,.28)"; c.fillRect(Math.round(slot.x + 4 * slot.s), slot.foot - slot.s, Math.round((slot.hand.w - 6) * slot.s), 2 * slot.s);
  c.drawImage(im, 0, 0, slot.hand.w, slot.hand.h, slot.x, Math.round(slot.y), slot.hand.w * slot.s, slot.hand.h * slot.s);
}

export function drawLayerBack(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  wall(c);
  if (sc.layer === "lineup") {
    for (const row of ROWS) shelf(c, row.foot);
    for (const s of lineup(sc, b)) if (s.show) put(c, s);
  }
}

/* ---------- the front: the names, the title, the band ---------- */
const centred = (c: Ctx, text: string, x: number, y: number, size: number, color: string, weight = 700) => {
  c.font = `${weight} ${size}px ${PIX}`;
  c.textAlign = "center"; c.fillStyle = "#000"; c.fillText(text, x + 3, y + 3);
  c.fillStyle = color; c.fillText(text, x, y);
  c.textAlign = "left";
};

export function drawLayerFront(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  if (sc.layer === "lineup") {
    for (const s of lineup(sc, b)) if (s.show) centred(c, s.hand.name, s.cx, s.foot + 50, s.hand.name.length > 15 ? 25 : 27, C.cream, 600);
    if (sc.id === "open") {
      // the poster: the name and what it is, standing from frame 0
      c.font = `700 104px ${PIX}`; c.fillStyle = "#000"; c.fillText("ZyperOS", 66, 132);
      c.fillStyle = C.cream; c.fillText("ZyperOS", 60, 126);
      c.font = `700 44px ${PIX}`; c.fillStyle = "#000"; c.fillText("Free, open source firmware", 64, 203);
      c.fillText("for retro handhelds", 64, 253);
      c.fillStyle = C.lime; c.fillText("Free, open source firmware", 60, 199);
      c.fillText("for retro handhelds", 60, 249);
    }
  }
  if (sc.label) drawBand(c, n);
  // a pixel dissolve from the room into the layer, over its first five frames
  const into = n.frame - R112.starts[n.i];
  if (n.i > 0 && into < 5 && !SCENES_R[n.i - 1].layer) {
    const blk = 54;
    c.fillStyle = WALL;
    for (let by = 0; by * blk < H; by++) for (let bx = 0; bx * blk < W; bx++)
      if (((bx * 7 + by * 13) % 5) / 5 >= into / 5) c.fillRect(bx * blk, by * blk, blk, blk);
  }
}
