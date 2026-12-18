/**
 * The full-frame layers over the room (timeline.ts's `layer`): the room's
 * wall again, with pixel shelves, and the handhelds in pixel art (./hand.ts,
 * one art pixel a millimetre, all to one scale), each screen showing the
 * launcher's own home for that handheld (Reddit112.tsx lays the pictures
 * from `layerPics` over the screens). "lineup": the nine on three shelves;
 * "close": the R36S large, its screen playing a take; "wifi": three with a
 * USB Wi-Fi adapter; "phone": the Android installer's own pages on a phone.
 * The back canvas is drawn under the pictures, the front one over them.
 */
import { HANDS, Hand, Rect } from "./hand";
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

/* ---------- the R36S large ("close"), its screen playing the scene's take ---------- */
const CS = 8;
const CLOSE = { x: Math.round((W - HANDS.r36s.w * CS) / 2), y: 300 };
export const closeScreen = (): Rect => {
  const r = HANDS.r36s.scr;
  return { x: CLOSE.x + r.x * CS, y: CLOSE.y + r.y * CS, w: r.w * CS, h: r.h * CS };
};

/* ---------- three with a USB Wi-Fi adapter ("wifi"), four video pixels an art pixel ---------- */
const WS = 4, WIFI = ["pixel2", "g350", "r36s"], WIFI_FOOT = 1060;
function wifiSlots(): Slot[] {
  const hands = WIFI.map((id) => HANDS[id]);
  const total = hands.reduce((a, h) => a + h.w * WS, 0), gap = (W - total) / 4;
  let x = gap;
  return hands.map((hand) => {
    const s = { hand, x: Math.round(x), y: WIFI_FOOT - hand.h * WS, cx: x + (hand.w * WS) / 2, foot: WIFI_FOOT, show: true, s: WS };
    x += hand.w * WS + gap;
    return s;
  });
}

/* ---------- the phone ("phone"): the installer's pages, a page a beat or two ---------- */
const PHONE = { x: 150, y: 300, w: 456, h: 988 };
const PAGES: [number, string][] = [[0, "01-device-chosen"], [2, "04-board"], [3.5, "07-systems"], [5, "09-working-write"], [6.5, "10-finished"]];

const slotsOf = (sc: SceneR, b: number) => (sc.layer === "lineup" ? lineup(sc, b) : sc.layer === "wifi" ? wifiSlots() : []);

/** The pictures over the handhelds' screens: each one's own home, and the phone's page */
export function layerPics(n: Now): Pic[] {
  const { sc, b } = n;
  if (sc.layer === "phone") {
    let page = PAGES[0][1];
    for (const [at, p] of PAGES) if (b >= at) page = p;
    return [{ src: `img/apk/${page}.png`, ...PHONE }];
  }
  return slotsOf(sc, b).filter((s) => s.show).map((s) => ({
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
  } else if (sc.layer === "wifi") {
    shelf(c, WIFI_FOOT);
    for (const s of wifiSlots()) put(c, s);
  } else if (sc.layer === "close") {
    const im = HANDS.r36s.sprite();
    c.drawImage(im, 0, 0, HANDS.r36s.w, HANDS.r36s.h, CLOSE.x, CLOSE.y, HANDS.r36s.w * CS, HANDS.r36s.h * CS);
  } else if (sc.layer === "phone") {
    // a phone in pixel steps: its outline, its body, a camera dot
    const q = 6, x = PHONE.x - 3 * q, y = PHONE.y - 7 * q, w = PHONE.w + 6 * q, h = PHONE.h + 14 * q;
    c.fillStyle = C.ink; c.fillRect(x + q, y, w - 2 * q, h); c.fillRect(x, y + q, w, h - 2 * q);
    c.fillStyle = "#2a2d31"; c.fillRect(x + 2 * q, y + q, w - 4 * q, h - 2 * q); c.fillRect(x + q, y + 2 * q, w - 2 * q, h - 4 * q);
    c.fillStyle = "#3d4147"; c.fillRect(x + 2 * q, y + q, w - 4 * q, q);
    c.fillStyle = C.ink; c.fillRect(PHONE.x + PHONE.w / 2 - q, y + 3 * q, 2 * q, 2 * q);
  }
}

/* ---------- the front: the words, the signs ---------- */
/** A Wi-Fi sign of three arcs at (cx, cy), s video pixels a dot, a pulse going out a beat */
function wifiBig(c: Ctx, cx: number, cy: number, gb: number, s: number) {
  const pulse = Math.floor((gb % 1) * 4);
  [3.5, 6.5, 9.5].forEach((r, i) => {
    c.fillStyle = pulse === i ? C.lime : "#6f8a2a";
    for (let d = -140; d <= -40; d += 3) {
      const a = (d * Math.PI) / 180;
      c.fillRect(Math.round(cx + Math.cos(a) * r * s), Math.round(cy + Math.sin(a) * r * s), s, s);
    }
  });
  c.fillStyle = C.lime; c.fillRect(Math.round(cx), Math.round(cy), s, s);
}
/** A USB Wi-Fi adapter in pixels, q video pixels an art pixel: its body, its plug, its light */
function adapter(c: Ctx, x: number, y: number, q: number, on: boolean) {
  c.fillStyle = C.ink; c.fillRect(x, y, 12 * q, 6 * q);
  c.fillStyle = "#3a3d40"; c.fillRect(x + q, y + q, 8 * q, 4 * q);
  c.fillStyle = "#55595c"; c.fillRect(x + q, y + q, 8 * q, q);
  c.fillStyle = "#c9c7bc"; c.fillRect(x + 9 * q, y + 2 * q, 3 * q, 2 * q);
  c.fillStyle = on ? C.lime : "#4a5a20"; c.fillRect(x + 2 * q, y + 3 * q, q, q);
}
const centred = (c: Ctx, text: string, x: number, y: number, size: number, color: string, weight = 700) => {
  c.font = `${weight} ${size}px ${PIX}`;
  c.textAlign = "center"; c.fillStyle = "#000"; c.fillText(text, x + 3, y + 3);
  c.fillStyle = color; c.fillText(text, x, y);
  c.textAlign = "left";
};

export function drawLayerFront(c: Ctx, n: Now) {
  const { sc, b, gb } = n;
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
  } else if (sc.layer === "phone") {
    // the card it writes: a microSD, the pages' steps going to it
    const X = 760, Y = 690, q = 12;
    c.fillStyle = "#000"; c.fillRect(X + 6, Y + 6, 11 * q, 15 * q);
    c.fillStyle = "#d3d5cf"; c.fillRect(X, Y + 3 * q, 11 * q, 12 * q); c.fillRect(X + 3 * q, Y, 8 * q, 3 * q);
    c.fillStyle = "#3a3d3c"; for (let i = 0; i < 7; i++) c.fillRect(X + 3 * q + i * q + 2, Y + q, q - 4, 3 * q);
    c.fillStyle = C.lime; c.fillRect(X + q, Y + 9 * q, 9 * q, 4 * q);
    c.fillStyle = C.ink; c.font = `700 22px ${PIX}`; c.textAlign = "center"; c.fillText("ZyperOS", X + 5.5 * q, Y + 11.6 * q); c.textAlign = "left";
    if (b >= 1) for (let i = 0; i < 6; i++) {
      const k = ((b * 2 + (i / 6) * 2) % 2) / 2;
      c.fillStyle = C.lime; c.fillRect(Math.round(640 + stepped(k, 8) * 100), 860, 12, 12);
    }
    centred(c, "microSD", X + 66, 920, 30, C.grey, 500);
  } else if (sc.layer === "wifi") {
    wifiSlots().forEach((s, i) => {
      const on = b >= 1 + i * 0.5;
      if (on) wifiBig(c, s.cx, s.y - 40, gb + i * 0.25, 12);
      adapter(c, Math.round(s.cx - 36), WIFI_FOOT + 60, 6, on);
      centred(c, s.hand.name, s.cx, WIFI_FOOT + 140, 28, C.cream, 600);
    });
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
