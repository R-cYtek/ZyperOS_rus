// Games that would be made into .hive files the card's ZyperOS cannot play: a box with both answers, on Compression
// Settings and on Review. A .hive opens only in the Beehive cores, which not every ZyperOS has (hive.rs looks for them on
// the card, or in the ZyperOS being installed). Answered with Keep .hive, it stays shut for that card and ZyperOS.
(() => {
	"use strict";
	const mig = () => { const m = window.zMig.M; return m.picked && (/^imp-/.test(state.step) || m.pick === state.step); };
	// the ZyperOS the games go to, as hive_shelves asks for it: null while it isn't chosen yet
	function target() {
		if (["fresh", "update"].includes(state.action)) {
			if (!state.device || state.source === "file" && !state.image) return null;
			const image = state.source === "file" ? state.image.path : null;
			return { card: null, device: state.device, image, key: ["new", state.device, image || state.release].join("|") };
		}
		const c = selected();
		return c && c.volume ? { card: c.id, device: state.device || "", image: null, key: ["card", c.id, c.size_bytes, c.version].join("|") } : null;
	}
	// ---- what each can play, asked once; one that could not be looked at is asked again on the next page
	const asked = new Map(), kept = new Set();
	function plays(t) {
		let a = asked.get(t.key);
		if (!a || a.error && a.step !== state.step) {
			asked.set(t.key, a = { step: state.step, error: a && a.error });
			invoke("hive_shelves", { card: t.card, device: t.device, image: t.image })
				.then((tags) => { a.tags = tags; a.error = null; }, (e) => { a.error = String(e); }).then(() => render());
		}
		return a;
	}
	// the games it's about: {t, list, error}, or null with nothing to say (nothing made into a .hive, all of them play,
	// or not known yet)
	function found() {
		const hives = picked().filter((x) => x.make === "hive"), t = hives.length ? target() : null;
		if (!t) return null;
		const a = plays(t);
		if (!a.tags && !a.error) return null;
		const list = a.tags ? hives.filter((x) => !a.tags.includes(x.tag)) : hives;
		return list.length ? { t, list, tags: a.tags || [], error: a.tags ? null : a.error } : null;
	}
	const who = (t) => t.image ? tr("The ZyperOS in this image file") : !t.card ? tr("ZyperOS {release}", { release: state.release || "" }) : mig() ? tr("Your ZyperOS card") : tr("This card's ZyperOS");
	const NOTE = tr("These play only in the Beehive cores, which are only in some versions of ZyperOS. Keep your originals.");
	// a line about the .hive games among those selected, for the places with no room for the box
	window.zHiveLine = () => { const f = found(); return f && !f.error ? tr("{who} cannot play .hive games yet.", { who: who(f.t) }) : tr("Includes .hive games. {NOTE}", { NOTE }); };
	window.zHiveBad = () => { const f = found(); return !!f && !f.error; };

	// ---- the box
	const b = h("b"), sm = h("small"), tri = h("span", { class: "hv-i", "aria-hidden": "true" });
	tri.innerHTML = window.zProblemTri;
	const box = h("div", { class: "hv", role: "status" }, tri, h("span", { class: "hv-t" }, b, sm), h("span", { class: "hv-b" },
		h("button", { type: "button", class: "src-btn", id: "hv-keep", text: tr("Keep .hive"), onclick: () => { const f = found(); sfx("tap"); if (f) kept.add(f.t.key); render(); } }),
		h("button", { type: "button", class: "go", id: "hv-no", text: tr("Do Not Use .hive"), onclick: () => { sfx("tap"); plain(found()); render(); } })));
	const wrap = h("div", { class: "pb-w hv-w" }, h("div", {}, box));
	// each made into a .chd where it can be, else copied as it is: the game's own choice, as one made in its row
	function plain(f) {
		if (!f) return;
		for (const x of f.list) {
			if (!makesOf(x.game).includes("chd")) { czSet(x, false); continue; }
			const own = state.games.own[x.id] || (state.games.own[x.id] = {});
			own.make = "chd"; own.preset = null; delete own.auto;
		}
		// (none of them play: the games added next start as .chd too)
		if (!f.tags.length) state.games.make = "chd";
	}
	function home() {
		if (state.screen !== "main") return null;
		if (state.step === "imp-review") return document.querySelector(".imp-rev");
		if (state.step === "compress") return $("cz-panes-in");
		return ["review", "summary"].includes(state.step) ? document.querySelector(`.step[data-step="${state.step}"]`) : null;
	}
	let at = null;
	function draw() {
		const was = at; at = home();
		if (!at) { wrap.classList.remove("on"); return; }
		if (wrap.parentElement !== at) {
			// (the migration's Review draws itself again around it: put back as it was)
			if (was !== at) wrap.classList.remove("on");
			// (one of the Games tab's parts there: addfiles.js shows each tab's own)
			if (at.id === "cz-panes-in") { wrap.dataset.czTab = "games"; at.prepend(wrap); }
			else { const after = at.querySelector(":scope > .pb-w:not(.hv-w)") || at.querySelector(".sa-lead"); if (after) after.after(wrap); else at.prepend(wrap); }
			if (was !== at) void wrap.offsetHeight;
		}
		const f = found(), on = !!f && !kept.has(f.t.key), put = (e, t) => { if (e.textContent !== t) e.textContent = t; };
		if (on) {
			const n = f.list.length;
			put(b, f.error ? tr("Could not check for the Beehive cores") : tr("{who} cannot play .hive games yet", { who: who(f.t) }));
			put(sm, trn(n, "1 game will be .hive. It needs a ZyperOS with the Beehive cores.", "{n} games will be .hive. They need a ZyperOS with the Beehive cores.", { n: n.toLocaleString() }));
		}
		wrap.classList.toggle("mk-cz-away", state.step === "compress" && !!window.czTabNow && window.czTabNow !== "games");
		wrap.classList.toggle("on", on);
		wrap.inert = !on;
		$("compress-games-head").classList.toggle("hv-on", on);
	}
	const r0 = render;
	render = function () { const x = r0.apply(this, arguments); draw(); return x; };
	draw();
})();
