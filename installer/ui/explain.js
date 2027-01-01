// What a word means, for a player who hasn't met it (the user, 2026-12-27): one window, opened by a link beside the word, or
// before something is chosen or downloaded that needs explaining first. Nothing is done until its button is clicked
(() => {
	const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches, spring = getComputedStyle(document.documentElement).getPropertyValue("--slide").trim() || "ease-out";
	let open = false;
	// `x`: { title, pic, wide, body: [elements], go: [its words, what it does] }; with no `go`, only Close. `foot` is other
	// buttons than Close, of a window that does its work while it is open: its × closes it. Gives back { el, shut }
	function explain(x) {
		if (open) return null;
		open = true;
		const was = document.activeElement, no = h("button", { type: "button", class: x.go ? "src-btn" : "go", text: x.go ? tr("Cancel") : tr("Close"), onclick: () => { sfx("back"); shut(); } });
		const card = h("div", { class: "ex-card" + (x.wide ? " wide" : ""), role: "dialog", "aria-modal": "true", "aria-labelledby": "ex-h" },
			h("header", {}, x.pic ? h("img", { src: x.pic, alt: "", class: x.wide ? "" : "px" }) : null, h("div", {}, h("h2", { id: "ex-h", text: x.title }), x.lead ? h("p", { text: x.lead }) : null), x.foot ? h("button", { type: "button", class: "ex-x", "aria-label": tr("Close"), title: tr("Close (Esc)"), text: "×", onclick: () => { sfx("back"); shut(); } }) : null),
			h("div", { class: "ex-body" }, ...x.body),
			h("footer", {}, ...(x.foot || [no]), x.go ? h("button", { type: "button", class: "go", text: x.go[0], onclick: () => { sfx("next"); shut(); x.go[1](); } }) : null));
		const veil = h("div", { class: "ex", onclick: (e) => { /* (not the second click of a double one that opened it) */ if (e.target === veil && e.detail < 2) shut(); } }, card);
		function shut() {
			if (!open) return;
			open = false; document.removeEventListener("keydown", key, true); veil.style.pointerEvents = "none";
			const end = () => { veil.remove(); if (was && was.isConnected) was.focus({ preventScroll: true }); };
			still() ? end() : veil.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, fill: "forwards" }).finished.then(end);
		}
		const key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); shut(); return; }
			// (Tab stays in it: a window under it must not get the focus)
			if (e.key !== "Tab") return;
			const B = [...card.querySelectorAll("button, a[href]")].filter((x) => !x.disabled), i = B.indexOf(document.activeElement);
			if (B.length && (i < 0 || (e.shiftKey ? i === 0 : i === B.length - 1))) { e.preventDefault(); B[e.shiftKey ? B.length - 1 : 0].focus(); }
		};
		document.addEventListener("keydown", key, true);
		document.body.append(veil);
		if (!still()) { veil.animate([{ opacity: 0 }, { opacity: 1 }], 180); card.animate([{ transform: "translateY(16px) scale(.97)" }, { transform: "none" }], { duration: 480, easing: spring }); }
		card.querySelector("footer").lastElementChild.focus({ preventScroll: true });
		return { el: veil, shut };
	}
	const facts = (...l) => h("dl", {}, ...l.flatMap(([a, b]) => [h("dt", { text: a }), h("dd", {}, ...[].concat(b))])), p = (t) => h("p", { text: t });
	const X = {
		bios: () => ({ title: tr("What is a BIOS file?"), pic: "px/bios.png", lead: tr("It is the startup software of a real console. Some systems' games will not start without it."),
			body: [facts([tr("Where it comes from"), tr("Your own console. ZyperOS does not include BIOS files, and this app cannot download them.")],
				[tr("How to add it"), trKids("Click {button} and choose the folder they are in. The app finds the ones your games need.", { button: h("span", { class: "btn-ref", "data-ref": "#mk-folders", text: tr("Add BIOS folder") }) })])] }),
		beehive: () => {
			const bar = (k, w, t) => h("div", { class: "ex-bar" }, h("span", { text: "." + k }), h("i", { class: k }), h("b", { text: t }));
			const kind = (k, on, ...l) => h("section", { class: on ? "on" : "" }, h("h3", { text: "." + k }), facts(...l));
			return { title: tr("What is Beehive?"), pic: "beehive/logo.svg", wide: true, lead: tr("Beehive makes games with CD music much smaller, so more fit on the card."), body: [
				h("section", { class: "ex-size", "aria-label": tr("Sonic CD: 333 MB as .chd, 81 MB as .hive") }, h("h3", { text: tr("The same game, two sizes") }), bar("chd", 1, "333 MB"), bar("hive", 1, "81 MB"), h("small", { text: tr("Sonic CD, at Beehive's default music quality") })),
				h("div", { class: "ex-two" },
					kind("chd", false, [tr("What it is"), tr("A game disc in one compressed file")], [tr("Music"), tr("Same as the original")], [tr("Plays in"), tr("Most emulators")], [tr("Best for"), tr("Keeping the original quality")]),
					kind("hive", true, [tr("What it is"), tr("A game and its music in one much smaller file")], [tr("Music"), tr("Compressed, at a quality you choose")], [tr("Plays in"), tr("Only the Beehive cores")], [tr("Best for"), tr("Fitting more games")])),
				h("section", {}, h("h3", { text: tr("Why it was created") }), p(tr("A .chd can only store music in lossless formats, which keep every detail but take a lot of space. Beehive was created as an alternative for handhelds with less storage.")),
					p(tr("It stores music as Ogg Vorbis, an open source format that sounds better than MP3 at a smaller size. The game itself is not changed."))),
				h("section", {}, h("h3", { text: tr("What a core is") }), p(tr("A core is the part of ZyperOS that plays one kind of game. The usual ones cannot open a .hive, so custom cores were made for it, based on Snes9x, Genesis Plus GX, Beetle SuperGrafx, and YabaSanshiro. Some versions of ZyperOS have them.")))] };
		},
	};
	document.addEventListener("click", (e) => { const b = e.target.closest && e.target.closest("[data-explain]"); if (b) { e.stopPropagation(); sfx("tap"); explain(X[b.dataset.explain]()); } }, true);
	// PICO-8 and PortMaster, before the file is chosen or 664 MB are downloaded (their buttons: app.js)
	window.zExplain = {
		pico8: (go) => explain({ title: tr("Add PICO-8"), lead: tr("PICO-8 is a paid app for playing and making small, retro-style games."), body: [facts([tr("You need"), tr("The Raspberry Pi zip file of the PICO-8 you bought.")])], go: [tr("Choose Zip File…"), go] }),
		portmaster: (go) => explain({ title: tr("Add PortMaster"), lead: tr("PortMaster installs PC games that were adapted to play on handhelds."),
			body: [facts([tr("When to add it here"), tr("If your handheld has no Wi-Fi.")], [tr("Download"), tr("{pmSize}, kept on this computer for the next card.", { pmSize: pmSize() || tr("About 664 MB") })])], go: [tr("Download and Add"), go] }),
		open: explain, facts,
	};
})();
