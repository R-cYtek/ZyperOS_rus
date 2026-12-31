// From one stage to the next (Setup, Files, Finish), Zyper's face, as the scene changes in the 1966 Batman (the user,
// 2026-12-24). Setup to Files: the page spins, he flies up till he fills the window, the next page is put in behind him
// spinning to a stop, and he shrinks onto his face in the header. Files to Finish: he eats the page, and the next one
// comes out of his mouth. Never between pages of one stage, nor for a window over a page; and nothing moves with Reduce
// Motion on. Loaded last: it wraps the app's go, show, sfx and renderNow.
//
//   Turn.spin(swap)   Setup to Files: `swap` puts the next page in, once he covers it (at once where nothing plays)
"use strict";

const Turn = (() => {
	const cl = (v) => Math.max(0, Math.min(1, v)), sp = (t, a, b) => cl((t - a) / (b - a)), sm = (v) => v * v * (3 - 2 * v);
	const SECS = 1.8; // (as the user approved both)
	const el = (t) => document.createElement(t), dark = matchMedia("(prefers-color-scheme: dark)"), still = matchMedia("(prefers-reduced-motion: reduce)");
	// his head, from the header's own drawing, each theme's
	let parts = [], body = null; const heads = {};
	for (const f of ["mark.svg", "mark-light.svg"]) fetch(f).then((r) => r.text()).then((t) => {
		const ps = [...new DOMParser().parseFromString(t, "image/svg+xml").querySelectorAll("path")].filter((p) => p.getAttribute("fill") !== "none").map((p) => ({ c: p.getAttribute("fill"), p: new Path2D(p.getAttribute("d")) }));
		const b = new Path2D(); for (const x of ps) b.addPath(x.p);
		heads[f] = [ps, b];
	});
	const cv = el("canvas"), g = cv.getContext("2d"); cv.className = "sw-cv"; cv.setAttribute("aria-hidden", "true"); document.documentElement.append(cv);
	let busy = false, over0 = false, step = null, song = null;
	// (an older WebKit, macOS before 14, has no way to ask what's in sight: the page just changes there)
	const able = () => !still.matches && !document.hidden && !!heads["mark.svg"] && !!heads["mark-light.svg"] && !!Element.prototype.checkVisibility && !!CanvasRenderingContext2D.prototype.roundRect;
	function begin() {
		[parts, body] = heads[dark.matches ? "mark.svg" : "mark-light.svg"];
		busy = true; over0 = false; cv.style.display = "block";
	}
	// the finished page of a job that ended while he was still at it: put up once he and his music are through
	let ends = [], until = 0;
	const finish0 = finish;
	finish = (f) => { if (busy) ends.push(f); else finish0(f); };
	function end() { document.documentElement.classList.remove("sw-land"); cv.style.display = "none"; g.clearRect(0, 0, cv.width, cv.height); busy = false; step = null;
		if (ends.length) { const l = ends.splice(0); setTimeout(() => l.forEach(finish0), Math.max(0, until - performance.now())); } }
	// (a frame that fails takes the picture off the window, the page under it, and the error goes on to be reported)
	const frames = (f) => (now) => { try { f(now); } catch (e) { document.body.style.transform = document.body.style.opacity = ""; end(); throw e; } };
	// (the window hidden: no frames are drawn, so it's over at once, the next page in)
	document.addEventListener("visibilitychange", () => { if (document.hidden && step) { over0 = true; step(performance.now()); } });
	// nothing is clicked or typed on a page on its way out
	for (const type of ["keydown", "keyup"]) addEventListener(type, (e) => { if (busy && !e.metaKey && !e.ctrlKey) { e.preventDefault(); e.stopImmediatePropagation(); } }, true);
	// the page itself as a picture, no ground: its boxes, pictures, drawings and words, where they are and in their colors.
	// Turned many times over at slightly different angles, that's the page blurred by its own spin
	const clear = (c) => !c || c === "none" || c === "transparent" || /, 0\)$/.test(c);
	function picture(W, H, k) {
		const c = el("canvas"); c.width = W * k; c.height = H * k; const q = c.getContext("2d"), base = () => q.setTransform(k, 0, 0, k, 0, 0);
		const walk = (e, x0, y0, x1, y1, op) => {
			const s = getComputedStyle(e); if (s.display === "none" || s.visibility === "hidden") return;
			op *= +s.opacity; if (op < .03 || e.matches(".logo.blink, .zv-face, .zv-ring")) return;
			const b = e.getBoundingClientRect(); if (s.display !== "contents" && !(e instanceof SVGElement) && s.overflow !== "visible") { x0 = Math.max(x0, b.left); y0 = Math.max(y0, b.top); x1 = Math.min(x1, b.right); y1 = Math.min(y1, b.bottom); }
			if (x1 <= x0 || y1 <= y0) return;
			q.save(); base(); q.beginPath(); q.rect(x0, y0, x1 - x0, y1 - y0); q.clip(); q.globalAlpha = op;
			if (e.matches(".sw-land header.top .logo")) { q.beginPath(); q.rect(e.getBoundingClientRect().left + e.getBoundingClientRect().width * .27, y0, x1, y1); q.clip(); }
			const seen = b.width && b.height && b.right > x0 && b.left < x1 && b.bottom > y0 && b.top < y1;
			if (e instanceof SVGElement) {
				if (seen && e.getScreenCTM && /^(path|rect|circle)$/.test(e.localName)) {
					const m = e.getScreenCTM(), v = (n) => +e.getAttribute(n) || 0, d = e.localName === "path" ? new Path2D(e.getAttribute("d") || "") : new Path2D();
					if (e.localName === "rect") d.rect(v("x"), v("y"), v("width"), v("height")); if (e.localName === "circle") d.arc(v("cx"), v("cy"), v("r"), 0, 6.284);
					if (m) { q.transform(m.a, m.b, m.c, m.d, m.e, m.f); if (!clear(s.fill)) { q.fillStyle = s.fill; q.fill(d); } if (!clear(s.stroke)) { q.strokeStyle = s.stroke; q.lineWidth = parseFloat(s.strokeWidth) || 1; q.lineCap = s.strokeLinecap; q.lineJoin = s.strokeLinejoin; q.setLineDash(s.strokeDasharray === "none" ? [] : s.strokeDasharray.split(/[ ,]+/).map(parseFloat)); q.lineDashOffset = parseFloat(s.strokeDashoffset) || 0; q.stroke(d); } }
				}
			} else if (seen) {
				const box = () => { q.beginPath(); q.roundRect(b.left, b.top, b.width, b.height, Math.min(parseFloat(s.borderTopLeftRadius) || 0, b.height / 2, b.width / 2)); };
				if (!clear(s.backgroundColor) && b.width * b.height < W * H * .9) { q.fillStyle = s.backgroundColor; box(); q.fill(); }
				// (a line that fills, as the bar at the top does: plain colors, each so much of its width)
				if (/^linear-gradient/.test(s.backgroundImage)) { const cs = [...s.backgroundImage.matchAll(/linear-gradient\((?:[^,()]+deg, )?(rgba?\([^)]*\))/g)].map((m) => m[1]), z = s.backgroundSize.split(","); for (let i = cs.length - 1; i >= 0; i--) { const w = (z[i] || z[0]).trim().split(" ")[0]; q.fillStyle = cs[i]; q.save(); box(); q.clip(); q.fillRect(b.left, b.top, /%$/.test(w) ? b.width * parseFloat(w) / 100 : b.width, b.height); q.restore(); } }
				if (parseFloat(s.borderTopWidth) && s.borderTopStyle !== "none" && !clear(s.borderTopColor)) { q.strokeStyle = s.borderTopColor; const bw = q.lineWidth = parseFloat(s.borderTopWidth); q.setLineDash(s.borderTopStyle === "dashed" ? [bw * 2, bw * 2] : []); box(); q.stroke(); q.setLineDash([]); }
				if (e.localName === "img" && e.complete && e.naturalWidth || e.localName === "canvas" && e.width) {
					const w = e.naturalWidth || e.width, h = e.naturalHeight || e.height, z = s.objectFit === "contain" ? Math.min(b.width / w, b.height / h) : 0, dw = z ? w * z : b.width, dh = z ? h * z : b.height;
					q.drawImage(e, b.left + (b.width - dw) / 2, b.top + (b.height - dh) / 2, dw, dh);
				}
			}
			for (const n of e.childNodes) if (n.nodeType === 3 && n.data.trim()) {
				q.fillStyle = s.color; const zoom = e.offsetWidth ? b.width / e.offsetWidth : 1; q.font = `${s.fontWeight} ${parseFloat(s.fontSize) * zoom}px ${s.fontFamily}`; q.letterSpacing = s.letterSpacing === "normal" ? "0px" : s.letterSpacing; q.textBaseline = "middle";
				// (word by word, each where it stands)
				const g2 = document.createRange(); for (const m of n.data.matchAll(/\S+/g)) { g2.setStart(n, m.index); g2.setEnd(n, m.index + m[0].length); const x = g2.getBoundingClientRect(); if (x.width) q.fillText(m[0], x.left, x.top + x.height / 2); }
			}
			q.restore();
			for (const x of e.children) walk(x, x0, y0, x1, y1, op);
		};
		walk(document.body, 0, 0, W, H, 1); return c;
	}
	// ---- Setup to Files
	function spin(swap) {
		if (busy || !able()) return swap();
		begin();
		// IN: the window is full of him, and the next page is put in; OUT: he starts back, the new page drawn by then
		const W = innerWidth, H = innerHeight, k = Math.min(2, devicePixelRatio), T = SECS * 1000, IN = .44, OUT = .56, STOP = .93, D = Math.ceil(Math.hypot(W, H)), max = D / 2 / 10, min = .15, B = document.body.style, root = document.documentElement;
		const GROUND = getComputedStyle(root).getPropertyValue("--ground").trim();
		cv.width = W * k; cv.height = H * k;
		// (square, as wide as the page is corner to corner: turned in there, no corner is cut off)
		const sq = () => { const c = el("canvas"); c.width = c.height = D; return c; }, buf = [sq(), sq()];
		let pic = picture(W, H, k), done = false, drawn = false, last = false, to = [W / 2, H / 2, .6]; sound((c, g, at) => score(c, g, at, SECS, IN, .97)); const t0 = performance.now();
		// how far round the page is, in turns: faster and faster to IN, and from OUT slower and slower till it's upright
		const turn = (t) => t < .5 ? 1.6 * sp(t, 0, IN) ** 3 : -1.6 * (1 - sp(t, OUT, STOP)) ** 3;
		const near = (t) => 1 + .5 * (t < .5 ? sp(t, 0, IN) ** 2 : (1 - sp(t, OUT, STOP)) ** 2);
		// the page turned 7 times over a little, that 7 times over more, and that 7 times over all of it: smooth, no lines
		const smearOf = (s) => {
			const N = 7, put = (q, im, w, h, a, al) => { q.setTransform(1, 0, 0, 1, 0, 0); q.clearRect(0, 0, D, D); q.globalAlpha = al; for (let i = 0; i < N; i++) { const x = (i / (N - 1) - .5) * a * 6.2832, c = Math.cos(x), n = Math.sin(x); q.setTransform(c, n, -n, c, D / 2, D / 2); q.drawImage(im, -w / 2, -h / 2, w, h); } };
			put(buf[0].getContext("2d"), pic, W, H, s / N / N, .36); put(buf[1].getContext("2d"), buf[0], D, D, s / N, .36); put(buf[0].getContext("2d"), buf[1], D, D, s, .36); return buf[0];
		};
		const frame = frames((now) => {
			const t = over0 ? 1 : Math.min(1, (now - t0) / T);
			if (t >= IN && !done) {
				// (the page itself stands still and out of sight from here: what measures itself on it is right)
				done = true; B.transform = ""; B.opacity = ""; swap(); root.classList.add("sw-land");
				// (the header's own drawing, 145 wide: his head's middle is at 19, 19. The header's is hidden till he lands on it)
				const r = document.querySelector("header.top .lockup .logo").getBoundingClientRect(), s = r.width / 145; to = [r.left + 19 * s, r.top + 19 * s, s];
			}
			if (t >= OUT - .015 && !drawn) { drawn = true; for (const x of document.getAnimations()) if (x.effect && x.effect.getComputedTiming().endTime !== Infinity) x.finish(); pic = picture(W, H, k); }
			if (t >= STOP - .03 && !last) { last = true; pic = picture(W, H, k); }
			if (t >= 1) return end();
			const a = turn(t), z0 = near(t), smear = Math.min(.22, Math.abs(turn(Math.min(t + .03, t < .5 ? IN : 1)) - turn(Math.max(t - .03, t < .5 ? 0 : OUT)))), over = done ? 1 - sp(t, STOP, STOP + .04) : sm(sp(smear, .002, .02));
			if (!done) { B.transform = `rotate(${a}turn) scale(${z0})`; B.opacity = over >= 1 ? "0" : ""; }
			g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
			if (over) {
				g.globalAlpha = over; g.fillStyle = GROUND; g.fillRect(0, 0, W, H);
				g.save(); g.translate(W / 2, H / 2); g.rotate(a * 6.2832); g.scale(z0, z0);
				// (nearly still: the page's picture as sharp as it is)
				const soft = sm(sp(smear, .001, .012)); if (soft < 1) { g.globalAlpha = over * (1 - soft); g.drawImage(pic, -W / 2, -H / 2, W, H); }
				if (soft) { g.globalAlpha = over * soft; g.drawImage(smearOf(smear), -D / 2, -D / 2, D, D); }
				g.restore();
			}
			// he comes up, all of the window from IN to OUT, then goes to the header
			const up = t < .5, u = up ? sp(t, .1, IN - .02) : sp(t, OUT, .97); if (up && !u) return requestAnimationFrame(frame);
			const z = up ? min * (max / min) ** (u * u * .5 + u * .5) : max * (to[2] / max) ** sm(u), m = up ? 0 : sm(sp(u, .35, 1)), wide = z * 34 / Math.min(W, H);
			g.save(); g.translate(W / 2 + (to[0] - W / 2) * m, H / 2 + (to[1] - H / 2) * m); g.scale(z, z); g.translate(-19, -19);
			const show = 1 - sp(wide, 1.3, 2.4);
			g.fillStyle = "#e4e2d8"; g.fill(body);
			g.globalAlpha = show; if (show) for (const x of parts) { g.fillStyle = x.c; g.fill(x.p); }
			g.restore(); requestAnimationFrame(frame);
		});
		step = frame;
		requestAnimationFrame(frame);
	}
	// ---- Files to Finish: he eats the page. Everything on it is drawn round and into his mouth, the mouth comes up until it
	// fills the window, and as he goes back the next page's things come out of it, each to its place. The same music
	function items(W, H) {
		const out = [], M = document.getElementById("main").getBoundingClientRect(), walk = (e) => {
			if (out.length > 110 || e.matches(".lockup, .zv-face, .zv-ring") || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) return;
			let { left: x0, top: y0, right: x1, bottom: y1 } = e.getBoundingClientRect(); const inMain = e.closest("#main");
			x0 = Math.max(0, x0); x1 = Math.min(W, x1); y0 = Math.max(inMain ? M.top : 0, y0); y1 = Math.min(inMain ? M.bottom : H, y1); const w = x1 - x0, h = y1 - y0;
			const one = e.matches("button, img, canvas, svg, input, label, .sum-row, .mq, .mq-said, .scene-lane, .lane-scene, .wf-head, .lane-head, .lane-bars, .lane-figs, .lane-now") || [...e.childNodes].some((n) => n.nodeType === 3 && n.data.trim());
			if (one && w > 3 && h > 3 && w * h < W * H * .3) return void out.push({ x: x0 - 1, y: y0 - 1, w: w + 2, h: h + 2 });
			for (const c of e.children) walk(c);
		};
		walk(document.body);
		const cx = W / 2, cy = H / 2; for (const o of out) { o.dx = o.x + o.w / 2 - cx; o.dy = o.y + o.h / 2 - cy; o.r = Math.hypot(o.dx, o.dy); o.a = Math.atan2(o.dy, o.dx); }
		out.sort((a, b) => a.r - b.r).forEach((o, i) => { o.n = out.length > 1 ? i / (out.length - 1) : 0; }); return out;
	}
	// (nothing in the page's picture: said in the log, to find out why it happens)
	function seen(pic) {
		const c = el("canvas"); c.width = c.height = 16; const q = c.getContext("2d"); q.drawImage(pic, 0, 0, 16, 16);
		if (!q.getImageData(0, 0, 16, 16).data.some((v, i) => i % 4 === 3 && v)) logPage("turn: the page's picture came out blank (" + pic.width + " x " + pic.height + ")");
	}
	// a page taken apart: its things, and what's left behind them
	function apart(W, H, k) {
		const pic = picture(W, H, k), list = items(W, H); seen(pic); const back = el("canvas"); back.width = pic.width; back.height = pic.height; const q = back.getContext("2d"); q.drawImage(pic, 0, 0);
		for (const o of list) q.clearRect(o.x * k, o.y * k, o.w * k, o.h * k); return { pic, list, back };
	}
	// (times in parts of SECS: IN his mouth fills the window, OUT he starts back; then nine mouthfuls, one each GAP from SPIT, FLY long; LAND in the header)
	const IN = .44, OUT = .56, SPIT = .68, GAP = .055, FLY = .3, N9 = 9, LAND = 1.46, END = 1.5;
	function eat(old) {
		if (busy) return;
		begin();
		const W = innerWidth, H = innerHeight, k = Math.min(2, devicePixelRatio), T = SECS * 1000, D = Math.hypot(W, H), root = document.documentElement, big = Math.min(W, H) / 34 * .5, max = D / 2 / 1.9;
		const GROUND = getComputedStyle(root).getPropertyValue("--ground").trim(), MOUTH = "#111310"; cv.width = W * k; cv.height = H * k;
		root.classList.add("sw-land"); let next = null, last = false; sound((c, g, at) => meal(c, g, at, SECS)); const t0 = performance.now(); until = song ? t0 + (SECS * LAND + .7) * 1000 : 0;
		const r = document.querySelector("header.top .lockup .logo").getBoundingClientRect(), hs = r.width / 145, hx = r.left + 19 * hs, hy = r.top + 19 * hs;
		const draw = (P, o, x, y, a, s) => { g.save(); g.translate(x, y); g.rotate(a); g.scale(s, s); g.drawImage(P.pic, o.x * k, o.y * k, o.w * k, o.h * k, -o.w / 2, -o.h / 2, o.w, o.h); g.restore(); };
		// one thing on its way in, `e` of the way
		const into = (o, e) => { const w = 2.4 * e, R = o.r * (1 - e), A = o.a + w; draw(old, o, W / 2 + Math.cos(A) * R, H / 2 + Math.sin(A) * R, w, 1 - .97 * e); };
		// and on its way out: small enough for his mouth, thrown up and over, tumbling and growing till it's in its place
		const mouth = big * 5, from = (o) => {
			const u = o.u, go = u < 1 ? 1 - (1 - u) ** 2 : 1, s0 = Math.min(.5, mouth / Math.max(o.w, o.h)), s = s0 + (1 - s0) * sm(sp(u, .02, .72)) * (1 + .06 * Math.sin(Math.PI * sp(u, .6, 1))), lift = Math.sin(Math.PI * go) * -(50 + o.r * .22);
			draw(next, o, W / 2 + o.dx * go, H / 2 + o.dy * go + lift, o.spin * (1 - go) ** 1.3, s);
		};
		// him, his mouth, as it's drawn, in the middle of the window; `m` of the way to the header
		const him = (z, m) => {
			const cx = 14 + 5 * m, cy = 25 - 6 * m, wide = z * 34 / Math.min(W, H), dark = sp(wide, 9, 18); g.save(); g.translate(W / 2 + (hx - W / 2) * m, H / 2 + (hy - H / 2) * m); g.scale(z, z); g.translate(-cx, -cy);
			for (const x of parts) { g.fillStyle = x.c; g.fill(x.p); }
			g.restore(); if (dark) { g.globalAlpha = dark; g.fillStyle = MOUTH; g.fillRect(0, 0, W, H); g.globalAlpha = 1; }
		};
		// crumbs with each mouthful
		const rnd = (n) => { const v = Math.sin(n * 127.1 + 3.7) * 43758.5453; return v - Math.floor(v); };
		const crumbs = (t) => { for (let b = 0; b < N9; b++) { const u = sp(t, SPIT + b * GAP, SPIT + b * GAP + .16); if (u > 0 && u < 1) for (let i = 0; i < 9; i++) { const q = b * 9 + i, a = -Math.PI / 2 + (rnd(q) - .5) * 4.6, R = (1 - (1 - u) ** 2) * big * (12 + rnd(q + 99) * 16), z = Math.max(3, big * .7 * (1 - u)); g.fillStyle = ["#E4E2D8", "#F3C84B", "#DE929E", "#7FB0E8"][q % 4]; g.fillRect(W / 2 + Math.cos(a) * R - z / 2, H / 2 + Math.sin(a) * R + u * u * 60 - z / 2, z, z); } } };
		const frame = frames((now) => {
			const t = over0 ? END : Math.min(END, (now - t0) / T);
			if (t >= OUT - .015 && !next) {
				for (const x of document.getAnimations()) if (x.effect && x.effect.getComputedTiming().endTime !== Infinity) x.finish();
				next = apart(W, H, k);
				// (what goes farthest is out first, so his mouth stays in sight; what lies over him last)
				next.list.reverse().forEach((o, i, l) => { o.at = SPIT + Math.floor(i / l.length * N9) * GAP + rnd(i) * GAP * .5; o.spin = (rnd(i + 50) < .5 ? -1 : 1) * (1.2 + rnd(i + 20) * 1.6); });
			}
			if (t >= LAND - .09 && !last) { last = true; next = { ...next, pic: picture(W, H, k) }; }
			if (t >= END) return end();
			const over = 1 - sp(t, LAND - .07, LAND - .02); g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H); g.globalAlpha = over; g.fillStyle = GROUND; g.fillRect(0, 0, W, H);
			if (t < .5) {
				g.globalAlpha = 1 - sm(sp(t, .06, .3)); if (g.globalAlpha) g.drawImage(old.back, 0, 0, W, H); g.globalAlpha = 1;
				const u = sp(t, .02, .15), z = big * (1 - (1 - u) ** 3) * (1 + .05 * Math.sin(t * 95) * sp(t, .15, .2) * (1 - sp(t, .33, .37))), go = sp(t, .36, IN - .01);
				if (u) him(go ? z * (max / big) ** (go * go) : z, 0);
				if (t < .4) for (let i = old.list.length; i--;) { const o = old.list[i], e = sp(t, .04 + o.n * .12, .24 + o.n * .12) ** 2.4; if (e < 1) into(o, e); }
			} else if (next) {
				if (last) g.drawImage(next.pic, 0, 0, W, H); else { g.globalAlpha = sm(sp(t, 1.02, 1.32)); if (g.globalAlpha) g.drawImage(next.back, 0, 0, W, H); }
				g.globalAlpha = 1; const go = sp(t, OUT, SPIT - .02), m = sm(sp(t, SPIT + N9 * GAP + .06, LAND));
				// (what's in its place is behind him, what's in the air in front)
				if (!last) for (const o of next.list) { o.u = sp(t, o.at, o.at + FLY); if (o.u >= 1) from(o); }
				// a small push with each mouthful
				const b = (t - SPIT) / GAP, beat = b >= 0 && b < N9 ? 1 - b % 1 : 0;
				him((go < 1 ? max * (big / max) ** (1 - (1 - go) ** 2) : big * (hs / big) ** m) * (1 + .04 * beat), m);
				crumbs(t);
				if (!last) for (const o of next.list) if (o.u > 0 && o.u < 1) from(o);
			} else him(max, 0);
			requestAnimationFrame(frame);
		});
		step = frame;
		frame(performance.now());
	}
	// ---- the fanfare: brass running up as he comes, a hit with a drum and a cymbal as he fills the window, the air going
	// out, and two bright notes as he lands. Written for ZyperOS, in the opening scene's key.
	const hz = (m) => 440 * 2 ** ((m - 69) / 12);
	function score(c, out, at, S, IN, LAND) {
		const horn = (t, m, len, v) => { const g = c.createGain(), lp = c.createBiquadFilter(), a = at + t; lp.type = "lowpass"; lp.Q.value = 1.2; lp.frequency.setValueAtTime(500, a); lp.frequency.exponentialRampToValueAtTime(3800, a + .035); lp.frequency.exponentialRampToValueAtTime(1100, a + len);
			g.gain.setValueAtTime(.0001, a); g.gain.exponentialRampToValueAtTime(v, a + .018); g.gain.setValueAtTime(v, a + len * .55); g.gain.exponentialRampToValueAtTime(.0001, a + len);
			for (const d of [-7, 0, 6]) { const o = c.createOscillator(); o.type = "sawtooth"; o.detune.value = d; o.frequency.setValueAtTime(hz(m) * .97, a); o.frequency.exponentialRampToValueAtTime(hz(m), a + .03); o.connect(lp); o.start(a); o.stop(a + len + .02); } lp.connect(g).connect(out); };
		const air = (t, len, f0, f1, v, type = "bandpass", peak = .7) => { const n = Math.round(c.sampleRate * len), b = c.createBuffer(1, n, c.sampleRate), d = b.getChannelData(0), s = c.createBufferSource(), q = c.createBiquadFilter(), g = c.createGain(), a = at + t; for (let i = 0; i < n; i++) d[i] = Math.random() * 2 - 1;
			s.buffer = b; q.type = type; q.Q.value = .9; q.frequency.setValueAtTime(f0, a); q.frequency.exponentialRampToValueAtTime(f1, a + len); g.gain.setValueAtTime(.0001, a); g.gain.linearRampToValueAtTime(v, a + Math.max(.004, len * peak)); g.gain.exponentialRampToValueAtTime(.0001, a + len); s.connect(q).connect(g).connect(out); s.start(a); };
		const drum = (t, v) => { const o = c.createOscillator(), g = c.createGain(), a = at + t; o.frequency.setValueAtTime(130, a); o.frequency.exponentialRampToValueAtTime(48, a + .16); g.gain.setValueAtTime(v, a); g.gain.exponentialRampToValueAtTime(.0001, a + .5); o.connect(g).connect(out); o.start(a); o.stop(a + .52); };
		const hit = S * IN, st = Math.min(.105, hit / 6);
		air(0, hit, 250, 3200, .16, "bandpass", .92);
		[[4, 57], [3, 61], [2, 64], [1, 68]].forEach(([n, m]) => { horn(hit - n * st, m, st * .95, .05); horn(hit - n * st, m + 12, st * .95, .035); });
		for (const m of [45, 57, 61, 64, 69, 73]) horn(hit, m, .62, .05);
		drum(hit, .5); air(hit, .9, 7000, 5000, .09, "highpass", .004);
		air(hit + .12 * S, S * (LAND - IN) - .12 * S, 2600, 300, .09, "bandpass", .15);
		for (const [t, m] of [[S * LAND - .11, 76], [S * LAND, 81]]) { horn(t, m, t < S * LAND ? .1 : .4, .045); horn(t, m - 5, t < S * LAND ? .1 : .4, .03); }
	}
	// ---- his meal: a tuba tiptoeing up under quick chomps, one big gulp and a thump, a pop for each thing coming back out,
	// climbing, and the brass and a cymbal as he lands. The same key, and times as eat()'s own
	function meal(c, out, at, S) {
		const env = (a, len, v, up = .008) => { const g = c.createGain(); g.gain.setValueAtTime(.0001, a); g.gain.exponentialRampToValueAtTime(v, a + up); g.gain.exponentialRampToValueAtTime(.0001, a + len); g.connect(out); return g; };
		const tone = (t, m0, m1, len, v, type = "sine", cut = 4000) => { const a = at + t, o = c.createOscillator(), lp = c.createBiquadFilter(); o.type = type; o.frequency.setValueAtTime(hz(m0), a); if (m1 !== m0) o.frequency.exponentialRampToValueAtTime(hz(m1), a + len * .85); lp.type = "lowpass"; lp.frequency.value = cut; o.connect(lp).connect(env(a, len, v)); o.start(a); o.stop(a + len + .02); };
		const air = (t, len, f, v, q = 1.4) => { const n = Math.round(c.sampleRate * len), b = c.createBuffer(1, n, c.sampleRate), d = b.getChannelData(0), s = c.createBufferSource(), k = c.createBiquadFilter(), a = at + t; for (let i = 0; i < n; i++) d[i] = Math.random() * 2 - 1; s.buffer = b; k.type = "bandpass"; k.Q.value = q; k.frequency.value = f; s.connect(k).connect(env(a, len, v, .004)); s.start(a); };
		const horn = (t, m, len, v) => { for (const d of [-7, 6]) { const a = at + t, o = c.createOscillator(), lp = c.createBiquadFilter(), g = env(a, len, v, .018); o.type = "sawtooth"; o.detune.value = d; o.frequency.value = hz(m); lp.type = "lowpass"; lp.Q.value = 1.2; lp.frequency.setValueAtTime(600, a); lp.frequency.exponentialRampToValueAtTime(3600, a + .04); lp.frequency.exponentialRampToValueAtTime(1000, a + len); o.connect(lp).connect(g); o.start(a); o.stop(a + len + .02); } };
		// the tuba, and the chomps on its off beats
		[33, 40, 34, 41, 35, 42, 36, 43].forEach((m, i) => { const t = S * (.05 + i * .04); tone(t, m + 12, m + 12, .1, .3, "triangle", 900); if (i > 1) { air(t + S * .02, .045, 1500 + (i % 2) * 500, .3); tone(t + S * .02, 62 + i, 50 + i, .05, .12, "square", 1400); } });
		// gulp: down his throat, and the thump at the bottom
		tone(S * .355, 76, 45, S * .085, .3); tone(S * .37, 64, 38, S * .07, .2, "triangle", 1200);
		tone(S * .44, 45, 26, .5, .55); air(S * .44, .14, 260, .35, .8); for (const m of [45, 52, 57]) horn(S * .44, m, .42, .06);
		// out they come: a pop and a puff with each mouthful
		[69, 73, 76, 78, 81, 85, 88, 90, 93].forEach((m, i) => { const t = S * (SPIT + i * GAP); tone(t, m - 12, m, .1, .17); tone(t, 50, 40, .07, .2, "triangle", 900); air(t, .07, 1300 + i * 130, .16, .9); });
		// what's still in the air falls into place, and he lands
		tone(S * (SPIT + N9 * GAP), 88, 69, S * (LAND - SPIT - N9 * GAP) * .8, .05);
		horn(S * LAND - .12, 64, .1, .06); horn(S * LAND - .12, 69, .1, .05); for (const m of [57, 64, 69, 73, 76]) horn(S * LAND, m, .55, .05); air(S * LAND, .7, 8000, .1, .5); tone(S * LAND, 45, 33, .3, .35);
	}
	// (with the sound effects on, as every other)
	function sound(play) {
		song = null;
		if (!settings.sfx) return;
		const c = musicAudio(); if (!musicReady()) return;
		song = c.createGain(); song.connect(c.destination); play(c, song, c.currentTime + .01);
	}
	const hush = () => { if (song) song.gain.setTargetAtTime(0, song.context.currentTime, .03); };

	// ---- when: a click on Next from Setup to Files, and the working page opened from Files
	let click = null; // (Next's click while it's handled: { chime (asked for), turned })
	const lastOf = () => { const f = flow(selected()); return zStage(state.step) === 1 && f.indexOf(state.step) === f.length - 1; };
	addEventListener("click", (e) => {
		if (!e.target.closest) return;
		if (busy && e.isTrusted) { e.preventDefault(); return e.stopImmediatePropagation(); }
		if (state.opening && e.target.closest("#back")) { e.stopImmediatePropagation(); return openStop(); }
		// (the rest of a copy, from the finished page: that is no page of Files)
		if (e.target.closest("#fin [data-rest]")) { plain = true; setTimeout(() => { plain = false; }, 0); }
		if (!e.target.closest("#next") || state.screen !== "main") return;
		// (its own sound in place of Next's chime; a write of ZyperOS waits for the card, so that one chimes)
		const c = click = { chime: false, turned: false, eats: able() && lastOf() && (!!state.install || state.action !== "fresh" && state.action !== "update") };
		setTimeout(() => { if (click === c) click = null; if (c.chime && !c.turned && !c.eats) sfx0("next"); }, 0);
	}, true);
	const sfx0 = sfx;
	sfx = (n) => { if (n === "next" && click) { click.chime = true; return; } sfx0(n); };
	const go0 = go;
	go = (s) => {
		if (click && !state.opening && !state.install && state.screen === "main" && able() && zStage(state.step) === 0 && zStage(s) === 1) {
			click.turned = true;
			return spin(() => go0(s));
		}
		return go0(s);
	};
	let plain = false;
	const show0 = show;
	show = (n) => {
		if (n === "finished") hush(); // (nothing to copy: the end has its own music)
		const old = n === "working" && state.screen === "main" && !plain && !busy && able() && zStage(state.step) === 1 ? apart(innerWidth, innerHeight, Math.min(2, devicePixelRatio)) : null;
		const r = show0(n);
		if (old) eat(old);
		return r;
	};
	const now0 = renderNow;
	renderNow = () => { now0(); if (state.opening) openDraw(); openWhyDraw(); };
	return { spin, eatTo(swap) { const o = able() ? apart(innerWidth, innerHeight, Math.min(2, devicePixelRatio)) : null; swap(); if (o) eat(o); } };
})();
