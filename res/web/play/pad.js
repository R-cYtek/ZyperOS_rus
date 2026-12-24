/* SPDX-License-Identifier: GPL-3.0-only */
/* The play page's pad as plain functions: where its parts are, and which
 * buttons a finger holds. Points in, buttons out, with no document and no
 * event in it, so tools/p2pad-check.js runs every rule of it under node
 * (make check-p2pad) and play.js only draws what these say and sends the
 * mask.
 *
 * A thumb does not look where it lands: the eyes are on the game. So a
 * touch is not asked to hit a drawing.
 *
 *   - Held upright, everything under SELECT and START is the pad; on its
 *     side, everything under them too, the picture between the halves
 *     included. The left half steers and the right half is the round
 *     buttons, the nearest one: no touch there does nothing.
 *   - The d-pad's middle is where it is drawn until the thumb goes past its
 *     arrows; then the middle comes along, so the way back to the other
 *     side stays as short as on a real d-pad, wherever the thumb has
 *     drifted to.
 *   - The place between B and A is both, a run and a jump with one thumb,
 *     and a thumb rolls from one to the other with a button held all the
 *     way.
 *   - SELECT and START take only a touch that starts on them, and a finger
 *     that started elsewhere never becomes one of them.
 *
 * The bits are libretro's RetroPad's, the ones p2d puts in the share.
 */
(function (root) {
	'use strict';

	const BIT = { b: 1, y: 2, select: 4, start: 8, up: 16, down: 32, left: 64, right: 128, a: 256, x: 512, l: 1024, r: 2048 };
	const DPAD = BIT.up | BIT.down | BIT.left | BIT.right;
	const AB = BIT.a | BIT.b;
	/* The d-pad's eight directions, an eighth of the circle each, from the
	 * right going clockwise */
	const DIRS = [BIT.right, BIT.right | BIT.down, BIT.down, BIT.down | BIT.left,
		BIT.left, BIT.left | BIT.up, BIT.up, BIT.up | BIT.right];

	/* The d-pad at its widest, and a round button, in CSS px: past these a
	 * larger phone gives room, not a larger pad */
	const DPAD_MAX = 236, ROUND_MAX = 112;
	/* The d-pad's round well is this much wider than the d-pad */
	const WELL = 1.16;
	/* The pad is drawn in pixel art on one grid (design/pixel/pad): with the
	 * cell of outline round each, the d-pad is 50 cells across, a round
	 * button 30 and a pill 36 by 14. A cell is as many whole device pixels
	 * as the d-pad and the round buttons have room for. */
	const ART_DPAD = 50, ART_ROUND = 30, ART_PILL_W = 36, ART_PILL_H = 14;
	/* With Picture off the round buttons may be this much larger */
	const ROUND_OFF = 1.2;
	/* The least between B's and A's edges */
	const ROUND_GAP = 12;
	/* On its side, each side of the picture keeps 3.6 thumbs for the pad (a
	 * thumb: 13% of the height, 48 to 76 px), no less than 170 px and no
	 * more than 240, or 28% of the width if that is less; the picture has
	 * the rest. With these the picture is whole device pixels on the common
	 * phones and fills a laptop's height (tools/p2pad-check.js has the list). */
	const SIDE_MIN = 170, SIDE_MAX = 240, SIDE_THUMBS = 3.6;
	/* The least a d-pad is on its side: three arrows of a thumb's 48 */
	const DPAD_MIN = 144;
	/* The bar's and the SELECT and START row's heights, upright and on its side */
	const BAR = [44, 40], PILL = [44, 40], PILL_W = 92;
	/* A game's buttons past the NES's (Y, X, L, R), for the systems to come:
	 * small round ones in a row over B and A, each its own touch as SELECT
	 * and START are, this wide and this far apart */
	const MORE = ['l', 'y', 'x', 'r'], MORE_D = 44, MORE_GAP = 8;
	const NES = 0x01fd;
	/* How far past a pill's own box a touch still starts on it */
	const PILL_SLOP = 4;
	/* Past this part of the d-pad's width from its middle, the middle
	 * comes along: where the arrows' own middles are, and a little */
	const FOLLOW = 0.36;
	/* The d-pad's dead middle: this part of its width, 12 px at the least */
	const DEAD = 0.09, DEAD_MIN = 12;
	/* A direction holds this much of an eighth past its edge, and a round
	 * button this many px past the line between the two, so neither
	 * flickers under a thumb that rests on the edge */
	const TURN_HOLD = 0.15, ROLL_HOLD = 10;

	const clamp = (lo, v, hi) => Math.max(lo, Math.min(v, hi));

	/* The picture as large as its room takes it: whole device pixels, so
	 * every pixel of the game is the same square, unless that leaves it
	 * under 85% of the room; then the room itself, still drawn as pixels.
	 * Gives the scale of one of the game's pixels in CSS px. */
	function fit(roomW, roomH, pw, ph, dpr) {
		if (roomW <= 0 || roomH <= 0) return 0;
		const exact = Math.min(roomW / pw, roomH / ph);
		const whole = Math.floor(exact * dpr) / dpr;
		return whole >= exact * 0.85 ? whole : exact;
	}

	/* Where everything is on a page of w by h CSS px. o.padonly: Picture
	 * off. o.inset: the screen's safe area, { top, right, bottom, left }.
	 * o.picture: the game's picture in its own pixels, { w, h } (an NES's
	 * 256 by 240 if not given), and o.dpr the screen's device pixels to a
	 * CSS px. o.has: the game's buttons (an NES's if not given). o.under:
	 * the height of a line under the bar, a computer's keys, upright. Gives the boxes play.js draws (bar, view, the picture's room,
	 * and pic, the picture in it; dpad, a, b, select, start),
	 * and what a touch is read by: `top`, above which nothing is the pad,
	 * and `mid`, the line between the halves. */
	function layout(w, h, o) {
		o = o || {};
		const ins = Object.assign({ top: 0, right: 0, bottom: 0, left: 0 }, o.inset);
		const W = w - ins.left - ins.right, H = h - ins.top - ins.bottom;
		/* On its side: wider than tall, and a phone's size (a small window
		 * on a computer that is only a little wider than tall stays upright) */
		const side = W > H && (W >= 560 || H < 400);
		const gut = W <= 340 ? 8 : 16;
		const L = { w, h, side, gut };
		const px = o.picture || { w: 256, h: 240 }, dpr = o.dpr || 1;
		const has = o.has === undefined ? NES : o.has;
		const more = MORE.filter((id) => has & BIT[id]);
		let D, R, cy, lx, rx, room, dx, dy;
		const grow = o.padonly ? ROUND_OFF : 1;
		/* B and A on the thumb's arc: A up and out, B down and in, as far
		 * apart sideways as their half lets them and never touching */
		const arc = () => {
			dx = Math.max(0, Math.min(room / 2 - R, R * 0.9));
			dy = Math.max(R * 0.88, Math.sqrt(Math.max(0, (2 * R + ROUND_GAP) * (2 * R + ROUND_GAP) - 4 * dx * dx)) / 2);
		};
		/* The row of a game's other buttons, its right end at x, at y: its height */
		const row = (x, y) => {
			L.more = more.map((id, i) => ({ id, bit: BIT[id], x: x - (more.length - i) * (MORE_D + MORE_GAP) + MORE_GAP,
				y: y + MORE_GAP / 2, w: MORE_D, h: MORE_D }));
			return more.length ? MORE_D + MORE_GAP : 0;
		};

		/* The art's cell, in CSS px: whole device pixels, as many as the
		 * d-pad and the round buttons have room for. SELECT and START are as
		 * large as they are drawn, a thumb's height at the least. */
		let pw0, ph0;
		const grid = () => {
			L.cell = Math.max(1, Math.floor(Math.min(D * dpr / ART_DPAD, 2 * R * dpr / ART_ROUND))) / dpr;
			pw0 = Math.max(PILL_W, ART_PILL_W * L.cell);
		};

		if (!side) {
			const bar = BAR[0] + (o.under || 0), half = (W - 2 * gut) / 2;
			D = Math.min(half - 4, DPAD_MAX);
			R = Math.min(half * 0.58, ROUND_MAX) * grow / 2;
			room = half;
			arc();
			grid();
			const pill = Math.max(PILL[0], ART_PILL_H * L.cell + 4);
			/* What the pad needs under the picture; the picture gives way */
			const own = Math.max(D, 2 * (dy + R)) + 20;
			const need = own + (more.length ? MORE_D + MORE_GAP : 0);
			const most = Math.max(0, H - bar - 8 - pill - need - 12);
			const s = o.padonly ? 0 : fit(W - 2 * gut, most, px.w, px.h, dpr);
			const pw = px.w * s, ph = px.h * s;
			L.bar = { x: 0, y: 0, w: W, h: bar };
			L.view = { x: gut, y: bar, w: W - 2 * gut, h: ph };
			L.pic = { x: (W - pw) / 2, y: bar, w: pw, h: ph };
			const py = bar + (ph ? ph + 8 : 0);
			L.select = { x: W / 2 - 6 - pw0, y: py, w: pw0, h: pill };
			L.start = { x: W / 2 + 6, y: py, w: pw0, h: pill };
			const top = py + pill + row(W - gut, py + pill), bottom = H - 12;
			/* Low, where the thumbs rest: its middle 42% up its room */
			cy = Math.max(bottom - Math.max(own / 2, (bottom - top) * 0.42), top + own / 2 - 10);
			lx = gut + half / 2;
			rx = W - gut - half / 2;
			L.top = top;
		} else {
			const bar = BAR[1];
			const least = Math.min(clamp(SIDE_MIN, SIDE_THUMBS * clamp(48, H * 0.13, 76), SIDE_MAX), (W - 2 * gut) * 0.28);
			const vw = W - 2 * gut - 2 * least, vh = H - 16;
			const s = o.padonly ? 0 : fit(vw, vh, px.w, px.h, dpr);
			const pw = px.w * s, ph = px.h * s;
			/* What the picture leaves is the pad's */
			room = o.padonly ? Math.min((W - 2 * gut) / 2, 300) : (W - pw) / 2 - gut;
			L.bar = { x: 0, y: 0, w: W, h: bar };
			L.view = { x: gut + least, y: 8, w: vw, h: vh };
			L.pic = { x: (W - pw) / 2, y: (H - ph) / 2, w: pw, h: ph };
			/* Its well stays clear of the picture where there is room for it */
			D = Math.max(Math.min(room - 6, DPAD_MIN), Math.min((room - 4) / WELL, H * 0.52, DPAD_MAX));
			R = Math.min(room * 0.56, H * 0.3, ROUND_MAX) * grow / 2;
			arc();
			grid();
			const pill = Math.max(PILL[1], ART_PILL_H * L.cell + 2);
			lx = gut + room / 2;
			rx = W - gut - room / 2;
			cy = Math.min(H * 0.6, H - 10 - Math.max(D / 2, dy + R));
			L.select = { x: lx - pw0 / 2, y: bar + 2, w: pw0, h: pill };
			L.start = { x: rx - pw0 / 2, y: bar + 2, w: pw0, h: pill };
			L.top = bar + pill + 4;
			L.top += row(W - gut, L.top);
			cy = Math.max(cy, Math.min(L.top + Math.max(D / 2, dy + R), H - 10 - Math.max(D / 2, dy + R)));
		}
		L.dpad = { cx: lx, cy, d: D, well: D * WELL };
		L.a = { cx: rx + dx, cy: cy - dy, r: R };
		L.b = { cx: rx - dx, cy: cy + dy, r: R };
		L.mid = W / 2;
		L.room = room;

		/* Into the screen's safe area */
		for (const r of [L.bar, L.view, L.pic, L.select, L.start].concat(L.more)) {
			r.x += ins.left;
			r.y += ins.top;
		}
		for (const k of ['dpad', 'a', 'b']) {
			L[k].cx += ins.left;
			L[k].cy += ins.top;
		}
		L.top += ins.top;
		L.mid += ins.left;
		return L;
	}

	/* The width of the place between B and A that is both: the gap between
	 * the two and a little of each */
	function between(L) {
		return Math.max(20, Math.hypot(L.a.cx - L.b.cx, L.a.cy - L.b.cy) - 2 * L.a.r + L.a.r * 0.36);
	}

	const inside = (r, p, slop) => p.x >= r.x - slop && p.x < r.x + r.w + slop &&
		p.y >= r.y - slop && p.y < r.y + r.h + slop;

	/* A finger that lands at p ({ x, y }): what it is from now to its lift.
	 * `has` is the game's buttons; a part the game has not got takes no
	 * finger. place: 'mid' (SELECT or START, held as long as the finger is
	 * down), 'dpad' (c: the d-pad's middle for this finger), 'face', or null
	 * (above the pad: nothing). */
	function land(L, p, has) {
		if ((has & BIT.select) && inside(L.select, p, PILL_SLOP)) return { place: 'mid', bits: BIT.select };
		if ((has & BIT.start) && inside(L.start, p, PILL_SLOP)) return { place: 'mid', bits: BIT.start };
		for (const m of L.more) if ((has & m.bit) && inside(m, p, PILL_SLOP)) return { place: 'mid', bits: m.bit };
		if (p.y < L.top) return { place: null, bits: 0 };
		if (p.x < L.mid) return (has & DPAD) ? { place: 'dpad', c: { x: L.dpad.cx, y: L.dpad.cy }, bits: 0 } : { place: null, bits: 0 };
		return (has & AB) ? { place: 'face', bits: 0 } : { place: null, bits: 0 };
	}

	/* What that finger holds with itself at p now */
	function track(L, f, p, has) {
		if (f.place === 'dpad') {
			const D = L.dpad.d;
			let dx = p.x - f.c.x, dy = p.y - f.c.y, far = Math.hypot(dx, dy);
			const reach = D * FOLLOW;
			if (far > reach) {
				f.c.x += dx * (1 - reach / far);
				f.c.y += dy * (1 - reach / far);
				dx = p.x - f.c.x;
				dy = p.y - f.c.y;
				far = reach;
			}
			if (far < Math.max(DEAD_MIN, D * DEAD)) return (f.bits = 0);
			const turn = Math.atan2(dy, dx) / (Math.PI / 4);
			let i = Math.round(turn) & 7;
			if (f.bits && f.dir !== undefined) {
				const off = (((turn - f.dir) % 8) + 12) % 8 - 4;
				if (Math.abs(off) < 0.5 + TURN_HOLD) i = f.dir;
			}
			f.dir = i;
			return (f.bits = DIRS[i] & has);
		}
		if (f.place === 'face') {
			if (!(has & BIT.a) || !(has & BIT.b)) return (f.bits = has & AB);
			const da = Math.hypot(p.x - L.a.cx, p.y - L.a.cy), db = Math.hypot(p.x - L.b.cx, p.y - L.b.cy);
			let bits = da <= db ? BIT.a : BIT.b;
			if (f.bits === BIT.a && da < db + ROLL_HOLD) bits = BIT.a;
			if (f.bits === BIT.b && db < da + ROLL_HOLD) bits = BIT.b;
			const vx = L.a.cx - L.b.cx, vy = L.a.cy - L.b.cy, len = Math.hypot(vx, vy);
			const along = ((p.x - L.b.cx) * vx + (p.y - L.b.cy) * vy) / (len * len);
			const beside = Math.abs((p.x - L.b.cx) * vy - (p.y - L.b.cy) * vx) / len;
			const band = between(L) / len * (f.bits === AB ? 1.3 : 1);
			if (Math.abs(along - 0.5) < band / 2 && beside < L.a.r * 0.75) bits = AB;
			return (f.bits = bits);
		}
		return f.bits;
	}

	/* The pad: every finger that is down, by its pointer's id, and the
	 * buttons they hold together. A finger the system took away (a call, a
	 * swipe from the screen's edge) goes with up(), as a lift does. `at` is
	 * a function that gives the layout now, and `has` one that gives the
	 * game's buttons, so a turned phone or another game needs no new pad. */
	function pad(at, has) {
		const fingers = new Map();
		return {
			fingers,
			down(id, p) {
				const f = land(at(), p, has());
				fingers.set(id, f);
				track(at(), f, p, has());
				return f;
			},
			move(id, p) {
				const f = fingers.get(id);
				if (!f) return null;
				track(at(), f, p, has());
				return f;
			},
			up(id) { return fingers.delete(id); },
			clear() { fingers.clear(); },
			mask() {
				let m = 0;
				for (const f of fingers.values()) m |= f.bits;
				return m & has();
			},
		};
	}

	const api = { BIT, DPAD, AB, NES, fit, layout, land, track, between, pad };
	if (typeof module === 'object' && module.exports) module.exports = api;
	else root.P2PAD = api;
})(typeof self !== 'undefined' ? self : this);
