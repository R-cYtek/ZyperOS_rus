// What's wrong with what's to be copied, in one box a page: what it is and Fix It…, which opens the Fix problems window
// (addfiles.js). Red, and glowing, is what stops the copy ("Must be fixed"): amber is what can wait. Gone through and left
// for later, a problem isn't shown again until it changes; one that must be fixed stays till it is. Not on Setup's pages,
// which go step by step already (the user, 2026-12-23).
// On Migration Settings the box is beside the two cards (migration.js, spotDraw): there the rows have no height to spare.
(() => {
	"use strict";
	const M = () => window.zMig.M;
	// a migration's pages: its own, and the lists it opens
	const mig = () => M().picked && (/^imp-/.test(state.step) || M().pick === state.step);
	const TRI = '<svg class="pb-tri" viewBox="0 0 24 22" aria-hidden="true"><path class="pb-tri-f" d="M12 1.6 22.8 20.4H1.2Z" stroke-width="2" stroke-linejoin="round"/><path d="M12 8v6" stroke="#fff" stroke-width="2.4" stroke-linecap="round"/><circle cx="12" cy="17.4" r="1.4" fill="#fff"/></svg>';
	const OK = '<svg class="pb-ok" viewBox="0 0 28 28" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><circle cx="14" cy="14" r="12"/><path d="m8.5 14.4 3.8 3.8 7.4-8"/></svg>';
	window.zProblemTri = TRI;

	// ---- the problems, those that must be fixed first
	const later = new Set(), keyOf = (s) => s.what + "\n" + s.items.map((x) => x.name).join("\n");
	// (`s`: one, or a list of them, the page drawn once)
	window.zProblemLater = (s, on) => { for (const x of [].concat(s)) if (on) later.add(keyOf(x)); else later.delete(keyOf(x)); render(); };
	// they don't fit: each way to make them fit
	let full = 0;
	const HOLD = " " + tr("larger than what the ZyperOS card can hold"), WONT = tr("The current selections will not fit on the ZyperOS SD card");
	const tooBig = (need, free, stop, ways) => ({ must: true, where: tr("Must be fixed"), stop, what: full ? trn(full, "{full} game will not fit", "{full} games will not fit", { full: full.toLocaleString() }) : WONT, sum: full ? tr("The card is {size} short.", { size: size(need - free) }) : size(need - free) + HOLD, unit: ["", ""],
		items: [{ name: tr("{size} selected", { size: size(need) }), note: tr("{size} free on the ZyperOS SD card", { size: size(free) }) }], ways });
	// (no compressing makes it fit: a card with more room does)
	const larger = (need, leave) => ({ b: tr("Use a larger card"), p: tr("Needs {size} free.", { size: size(need) }), go: tr("Choose Card…"), leave });
	function fits() {
		if (mig()) {
			const z = window.zMig, m = M();
			if (!m.plan || z.waiting() || !z.over()) return null;
			const c = selected(), games = c && c.games ? (trn(c.games, "{games} game", "{games} games", { games: c.games.toLocaleString() })) : tr("games");
			return tooBig(z.need(), z.free(), tr("Migration cannot continue until this is fixed."), [
				z.least() ? null : { b: tr("Compress the files"), p: tr("Makes the files smaller, then copies all of them."), go: tr("Compress to Fit"), busy: tr("Calculating…"), said: tr("Compressed to fit"), run: z.fit },
				{ b: tr("Copy fewer files"), p: z.least() ? tr("Even at their smallest, the files will not fit. Leaves out the files you deselect.") : tr("Leaves out the files you deselect."), go: tr("Choose…"), leave: () => z.list("games") },
				z.least() ? larger(z.need(), z.toCard) : null,
				z.eraseFits() ? { b: tr("Erase the ZyperOS card"), p: tr("Makes room for everything."), del: tr("Deletes the {games} and all saves on the ZyperOS card.", { games }), go: tr("Erase…"), leave: z.keep } : null].filter(Boolean));
		}
		const c = selected(), free = roomLeft(c), g = state.games;
		if (free == null || state.step === "games" && !gamesCard() && !gamesFirst()) return null;
		// (Add Files' own sum leaves out the BIOS files, which are a few MB: the one its space bar counts)
		const need = basicBytes();
		if (need <= free) return null;
		const adv = (step) => () => { state.basic = false; go(step); };
		return tooBig(need, free, tr("Copying cannot start until this is fixed."), [
			// (Add Files and Easy's Review have the slider that fits it; from the rest, the page it is on)
			slides() ? window.zMig.least() ? null : { b: tr("Compress the files"), p: tr("Makes the files smaller, then copies all of them."), go: tr("Compress to Fit"), busy: tr("Calculating…"), said: tr("Compressed to fit"), run: window.zMig.fit }
				: canCompress() && state.step !== "compress" ? { b: tr("Compress the files"), p: g.compress ? tr("Makes the files smaller still.") : tr("Makes the files smaller, so more of them fit."), go: tr("Compression Settings…"), leave: () => { adv("compress")(); window.zAskCompress(); } } : null,
			{ b: tr("Copy fewer files"), p: slides() && window.zMig.least() ? tr("Even at their smallest, the files will not fit. Leaves out the files you deselect.") : tr("Leaves out the files you deselect."), go: tr("Choose…"), leave: () => { adv("games")(); g.view = "add"; render(); } },
			state.action !== "fresh" && !gamesFirst() ? { b: tr("Delete files from the card"), p: tr("Frees space by deleting the files you select."), go: tr("Choose…"), leave: () => { adv("games")(); roomOpen(); } } : null,
			slides() && window.zMig.least() && flow(c).includes("card") ? larger(need, () => go("card")) : null].filter(Boolean));
	}
	const slides = () => ["games", "summary"].includes(state.step) && window.zMig.canComp();
	// ---- making room: the card's own list, its largest first, and a box that counts down what is still needed as files
	// are selected. Nothing is deleted before Save to Card
	let room = null, box = null;
	function roomOpen() {
		const g = state.games, a = state.av;
		room = { card: g.cardFor, was: [g.group, g.cardSort] };
		g.view = "card"; g.group = false; g.cardSort = { key: "size", dir: -1 };
		if (a.sort) a.sort.card = { key: "size", dir: -1 };
		render();
	}
	const roomOn = () => room && !mig() && state.screen === "main" && state.step === "games" && state.games.view === "card";
	function roomShut() { const g = state.games; g.group = room.was[0]; g.cardSort = room.was[1]; room = null; render(); }
	const roomGames = () => { const g = state.games; return (g.cardGames || []).filter((x) => !cardGone(x) && g.cardSel.has(ckey(x))); };
	window.zRoomDraw = () => { const c = selected(); if (roomOn() && c) roomDraw(c); };
	// [files selected to delete, their bytes]
	function roomPicked() {
		const l = [...roomGames().map((x) => x.bytes + (x.art || 0) + (x.video || 0)), ...window.zCardHl()];
		return [roomGames().length + window.zCardHlN(), l.reduce((n, b) => n + b, 0)];
	}
	function roomDraw(c) {
		const over = basicBytes() - roomLeft(c), [n, b] = roomPicked(), left = over - b;
		meter.firstChild.style.width = (over <= 0 ? 100 : Math.min(100, 100 * b / over)).toFixed(1) + "%";
		const files = trn(n, "{n} file selected", "{n} files selected", { n: n.toLocaleString() }) + " · " + size(b);
		if (over <= 0) return box.say("ok", tr("Everything fits"), cardStage.length || cardFreed() ? tr("Nothing is deleted until you click “Save to Card”.") : "", 1, { go: tr("Review"), run: () => { const f = flow(c), to = ["review", "summary"].find((s) => f.includes(s)); if (to) go(to); } });
		// (selected in both lists: each list's own Delete takes its own)
		const del = { go: tr("Delete Selected"), run: () => { const on = roomGames(); if (window.zCardHl().length) window.zCardHlDel(); if (on.length) delAsk(on); } };
		if (left <= 0) return box.say("ok", tr("Everything fits once these are deleted"), files, 1, del);
		box.say("stop", (n ? tr("Free up {size} more", { size: size(left) }) : tr("Free up {size}", { size: size(left) })), n ? files : tr("Select files to delete from the card. The largest are first."), n ? 1 : 0, del);
	}
	// the finished page's Make Room…: once the card and the files are read again, what does not fit and each way to fix it
	let after = false, left = 0;
	window.zMakeRoom = (games) => { after = true; left = games; };
	function afterDraw(c) {
		if (!after) return;
		if (state.screen !== "main") { after = false; return; }
		const g = state.games, z = window.zMig, busy = () => g.scanning || g.paths.length && !g.scan || g.mediaLooking || avLooking() || mig() && z.waiting();
		if (!c || busy()) return;
		// (the look for box art starts right after the games' own is drawn)
		queueMicrotask(() => {
			if (!after || busy()) return;
			after = false;
			if (!fits()) return;
			// (named for what the copy just left out, in this window only)
			full = left; try { window.__mkFixer(); } finally { full = 0; }
		});
	}
	// ZyperOS not installed while the files were chosen: nothing can be copied until it is, so it's the one shown
	const failed = () => {
		const s = state.install;
		if (!s || s.how !== "failed" || state.screen !== "main") return null;
		return { must: true, where: tr("Must be fixed"), what: tr("Installing ZyperOS failed"), stop: s.error, sum: "", unit: ["", ""], items: [], go: tr("Install Again…"), run: installBack };
	};
	// macOS refuses this app the card: said on the page that is open, as soon as anything read of it was refused
	const blocked = () => {
		const c = selected(), from = mig() || /^imp-/.test(state.step) ? M().from && M().from.card : null, b = [c, from].find((x) => x && x.blocked);
		return b ? { must: true, where: tr("Must be fixed"), what: tr("macOS is blocking the SD card"), stop: tr("The card cannot be read until this is allowed."), sum: "", unit: ["", ""], items: [], go: tr("Fix It…"), run: () => window.zAccessHow(() => refresh()) } : null;
	};
	// a BIOS file the games selected need, coming from nowhere: nothing stops, but they will not start
	window.zBiosBox = () => {
		if (mig() || state.step !== "summary") return null;
		const l = basicBiosMissing(), n = l.reduce((t, x) => t + x[1], 0);
		return l.length ? { where: "BIOS", what: trn(n, "{n} game will not start", "{n} games will not start", { n: n.toLocaleString() }), sum: window.zBiosSay(l.map(([b]) => [b.tag, biosFile(b)])), unit: ["", ""], items: [], go: tr("Add BIOS Files…"), run: () => goFiles("bios") } : null;
	};
	// "PlayStation needs scph5501.bin"
	window.zBiosSay = (l) => l.slice(0, 2).map(([t, f]) => tr("{SHELF_NAME} needs {f}", { SHELF_NAME: SHELF_NAME[t] || t, f })).join(" · ") + (l.length > 2 ? " · " + trn(l.length - 2, "and {l} more file", "and {l} more files", { l: (l.length - 2).toLocaleString() }) : "");
	window.zProblems = () => {
		const no = state.screen === "main" ? blocked() : null; if (no) return [no];
		const bad = failed(); if (bad) return [bad];
		const big = fits(), on = mig(), out = big ? [big] : [];
		// (in a migration, not the card's own from before it: those show in Add Files)
		if (on || state.step === "games") for (const s of window.__mkPXreal()) if (!on || s.where !== "SD card") out.push({ ...s, later: !s.none && !s.dup });
		const bios = big ? null : window.zBiosBox(); if (bios) out.push(bios);
		return out.filter((s) => s.must || !later.has(keyOf(s)));
	};
	// under what is wrong: the file or game it is, or each problem's name; never that all is well
	window.zProblemSub = (l) => {
		// (each game with two copies is a problem of its own: its words once, with how many)
		if (l.length > 1) return [...new Set(l.map((s) => s.what))].map((x) => { const n = l.filter((s) => s.what === x).length; return n > 1 ? x + " (" + n.toLocaleString() + ")" : x; }).join(" · ");
		const s = l[0], n = s.items.length, on = s.where === "SD card" && ![tr("Games on your SD card are missing files"), tr("A game on your SD card is missing files")].includes(s.what);
		if (!n && s.sum) return s.sum;
		return (on ? tr("On your SD card: {name}", { name: n === 1 ? s.items[0].name.replace(/\.(cue|gdi|ccd|mds|m3u)$/i, "") : s.sum || plural(n, ...s.unit) }) : n === 1 ? s.items[0].name.replace(/\.(cue|gdi|ccd|mds|m3u)$/i, "") : s.sum || plural(n, ...s.unit));
	};

	// ---- the box: say(state, what, more, problems), "stop", "soft", "ok" or "wait"; written in place
	window.zProblemBox = (cls) => {
		const i = h("span", { class: "pb-i", "aria-hidden": "true" }), b = h("b"), sm = h("small"), f = h("button", { type: "button", class: "src-btn pb-f", onclick: () => { sfx("tap"); if (el.run) el.run(); else window.__mkFixer(); } });
		i.innerHTML = TRI + '<span class="pb-am">⚠</span>' + OK;
		const el = h("div", { class: "pb " + cls, role: "status" }, i, h("span", { class: "pb-t" }, b, sm), f), put = (e, t) => { if (e.textContent !== t) e.textContent = t; };
		// (`way`: what fixes it in one click, its button's name and what it does)
		el.say = (st, what, more, n, way) => {
			el.run = way && way.run;
			for (const k of ["stop", "soft", "ok", "wait"]) el.classList.toggle(k, k === st);
			put(b, what); put(sm, more); f.hidden = !n; if (n) put(f, way ? way.go : n > 1 ? tr("Fix {n} Problems…", { n }) : tr("Fix It…"));
		};
		return el;
	};

	// ---- the pages' own: at the top of Add Files, Review and the migration's lists, opened and closed on the shared spring
	box = window.zProblemBox("page");
	const meter = h("div", { class: "pb-m", "aria-hidden": "true" }, h("i"));
	box.querySelector(".pb-t").append(meter);
	const wrap = h("div", { class: "pb-w" }, h("div", {}, box));
	let last = null, drag = false, swap = "";
	addEventListener("pointerdown", (e) => { drag = !!(e.target.closest && e.target.closest('input[type="range"]')); }, true);
	addEventListener("pointerup", () => { if (drag) { drag = false; draw(); } }, true);
	// The card chosen was taken out, or another is in its place: past its page it is chosen again by hand (app.js, another),
	// with one click for the same card back in
	const lost = () => !mig() && !state.install && state.screen === "main" && !selected() && !!state.cardId && FLOW.indexOf(state.step) > FLOW.indexOf("card");
	const lostSay = () => {
		const c = inPlace(), name = c ? [c.name, printedSize(c)].filter(Boolean).join(" · ") : "";
		if (!c) box.say("stop", (last ? tr("The {last} was removed", { last: last[0] }) : tr("The SD card was removed")), [tr("Insert it again to continue."), last && last[1]].filter(Boolean).join(" "), 0);
		else if (c.key && c.key === state.cardKey && c.size_bytes === state.cardSize && choosable(c)) box.say("stop", tr("The card was taken out and put back"), name, 1, { go: tr("Use This Card"), run: () => { holdCard(c); render(); } });
		else box.say("stop", tr("Choose the card again"), tr("The card in this computer may not be the one you chose. {name}", { name }), 1, { go: tr("Choose Card…"), run: () => go("card") });
	};
	const home = () => {
		if (state.screen !== "main") return null;
		// (the last step of Setup, where the step's own page is not shown)
		if (window.zEraseTop()) return window.zEraseTop();
		if (state.step === "imp-review") return document.querySelector(".imp-rev");
		if (state.step === "imp-swap") return document.querySelector('.step[data-step="imp-swap"]');
		if (state.step === "games" || state.step === "compress") return mig() ? document.getElementById("mig-duo") : document.querySelector(`.step[data-step="${state.step}"]`);
		// (on the steps before, only a card that cannot be read)
		return ["review", "summary"].includes(state.step) || blocked() || lost() ? document.querySelector(`.step[data-step="${state.step}"]`) : null;
	};
	// an Update that writes the version the card has already: said where Update is selected and on Review
	const same = window.zProblemBox("page"), sameW = h("div", { class: "pb-w" }, h("div", {}, same));
	function sameDraw(c) {
		const at = state.screen === "main" && state.step === "review" && (window.zEraseTop() || document.querySelector(`.step[data-step="${state.step}"]`));
		if (!at) return;
		if (sameW.parentElement !== at) { sameW.classList.remove("on"); at.prepend(sameW); void sameW.offsetHeight; }
		if (upToDate(c)) same.say("ok", tr("This card already has the latest version, {version}.", { version: c.version }), tr("Updating again writes the same version. Games, music and saves are kept."), 0);
		sameW.classList.toggle("on", upToDate(c));
	}
	// a card with no ZyperOS chosen for an update or for games: said under the cards, with the way to have it on there
	const none = window.zProblemBox("page"), noneW = h("div", { class: "pb-w under" }, h("div", {}, none)); $("cards").after(noneW);
	const cardAsks = () => { const b = $("card-ask-use"); return !!b && !b.closest("[hidden]"); }; let nextWhy = "";
	function noneDraw(c) {
		const on = state.screen === "main" && state.step === "card" && !!state.device && noSystem(c);
		if (on) none.say("stop", tr("There is no ZyperOS on this card"), (state.want === "update" ? tr("Only a ZyperOS card can be updated. Installing ZyperOS erases everything on this card.") : tr("Games can only be added to a ZyperOS card. Installing ZyperOS erases everything on this card.")), 1,
			{ go: tr("Install ZyperOS…"), run: () => { chooseWant("fresh"); window.zSetupOn("card"); } });
		// (it says why Next is off, so it is never out of view: under two cards in a small window it was)
		// (and so the question which handheld it's for)
		const asks = state.screen === "main" && state.step === "card" && cardAsks(), why = on ? "none" : asks ? "asks" : "";
		if (why && why !== nextWhy) window.zMig.ride(() => state.step === "card" && nextWhy ? noneW.closest(".wf-step") : null, (r) => Math.max(0, r.end + 8 - (r.view - 30)), "none");
		nextWhy = why;
		noneW.classList.toggle("on", on); $("card-say").classList.toggle("quiet", on);
	}
	function draw() {
		const at = home(), c = selected();
		sameDraw(c);
		noneDraw(c);
		if (state.step !== "imp-swap") swap = "";
		if (!at) { wrap.classList.remove("on"); return; }
		if (wrap.parentElement !== at) { const lead = at.querySelector(".sa-lead"); wrap.classList.remove("on"); if (lead) lead.after(wrap); else at.prepend(wrap); void wrap.offsetHeight; }
		// (nothing opens or closes under a slider being moved)
		if (drag) return;
		if (state.step === "imp-swap") return swapDraw(c);
		box.classList.toggle("room", !!roomOn());
		if (roomOn()) { box.classList.remove("slim"); roomDraw(c); wrap.classList.add("on"); return; }
		const l = window.zProblems(), stop = l[0] && l[0].must ? l[0] : null, review = ["review", "summary", "imp-review"].includes(state.step);
		if (c) last = [(c.os ? tr("{os} SD card", { os: c.os }) : tr("SD card")), [c.name, printedSize(c)].filter(Boolean).join(" · ")];
		const list = at.id === "mig-duo" || ["games", "compress"].includes(state.step) && !state.basic;
		box.classList.toggle("slim", list);
		// a card taken out: nothing to choose, it clears once the card is back
		const gone = lost(), out = gone || !c && review && (state.cardId || mig() && M().dest);
		if (gone) lostSay();
		else if (out) box.say("stop", (last ? tr("The {last} was removed", { last: last[0] }) : tr("The SD card was removed")), [(mig() ? tr("Migration cannot continue until the card is back in this computer.") : tr("Copying cannot continue until the card is back in this computer.")), last && last[1]].filter(Boolean).join(" "), 0);
		// (over a list, one line: its rows need the height)
		else if (stop && stop.run) box.say("stop", stop.what, stop.stop, 1, stop);
		else if (stop) list ? box.say("stop", tr("{sum} will not fit", { sum: stop.sum.replace(HOLD, "") }), tr("Must be fixed to continue"), l.length) : box.say("stop", stop.what, stop.stop + " " + stop.sum + ".", l.length);
		else if (l.length) box.say("soft", l.length === 1 ? l[0].what : tr("{l} problems found", { l: l.length }), list ? "" : window.zProblemSub(l), l.length, l.length === 1 && l[0].run ? l[0] : null);
		wrap.classList.toggle("on", !!out || l.length > 0);
	}
	// Swap Cards: whether it all fits, once the card is in. Fixed, the box stays and says so, so nothing under it moves
	function swapDraw(c) {
		const z = window.zMig, bad = z.swapBad(), l = bad ? window.zProblems() : [], id = c ? c.id : "", wait = z.waiting();
		if (bad && !wait) swap = id;
		const on = !!swap && swap === id;
		box.classList.remove("slim");
		// (the steps are put on the page after it was: it stays above them)
		const at = wrap.parentElement; if (at.firstElementChild !== wrap) at.prepend(wrap);
		if (on) {
			if (wait) box.say("wait", tr("Calculating…"), tr("Working out how much smaller the files get."), 0);
			else if (bad) box.say("stop", tr("{size} will not fit", { size: size(z.need() - z.free()) }), tr("Migration cannot continue until this is fixed."), l.length);
			else box.say("ok", tr("Everything fits"), tr("{size} selected, {size2} free", { size: size(z.need()), size2: size(z.free()) }), 0);
		}
		wrap.classList.toggle("on", on);
	}
	const printedSize = (c) => window.zMig.printedSize(c.size_bytes);
	const r0 = render;
	render = function () { if (room && state.screen === "main" && !roomOn()) roomShut(); const x = r0.apply(this, arguments), c = selected(); draw(); afterDraw(c); return x; };
	draw();
})();
