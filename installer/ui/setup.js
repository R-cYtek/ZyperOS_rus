// The first pages as one, Setup: What to do, Handheld, Card, Games, Board and ZyperOS, a numbered step each, as the migration's cards; only
// the open one with its choices, a done one its answer on a line. A pick goes on to the next step by itself; leaving the
// page is always the footer's button. New Install's erase is its last step,
// never a window over the steps, with the app's own checkbox: a second click on Next can't erase a card.
// The app's own steps are kept: state.step is the open one, so every check it makes is made.
(() => {
	document.body.classList.add("su");
	const SU = ["action", "device", "card", "setup", "board", "source"], Z = window.zMig, main = $("main");
	const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
	const sec = (s) => document.querySelector(`.step[data-step="${s}"]`);
	const ASK = { device: tr("Choose your handheld"), card: tr("Choose your card"), action: tr("What do you want to do?"), setup: tr("Add games now or later"), board: tr("Choose the board"), source: tr("Choose your ZyperOS") };
	const cardStep = sec("card");
	// a choice made in a window, said in the steps on a line of its own: On with Turn Off, or Off with Change, which asks again
	const line = (id, what, off, ask) => {
		const a = h("b"), b = h("button", { type: "button", id }), el = h("div", { class: "su-line" }, h("span", { text: what }), a, b); let is = null;
		b.addEventListener("click", () => { sfx("tap"); (is ? off : ask)(); });
		return { el, set: (on) => { if (on === is) return; is = on; a.textContent = on ? tr("On") : tr("Off"); b.textContent = on ? tr("Turn Off") : tr("Change"); b.setAttribute("aria-label", b.textContent + ": " + what); el.classList.toggle("on", on); }, lock: (v) => { b.hidden = v; } };
	};
	// ---- a rumble motor: its line right under the board it was answered for (app.js, askMotor)
	const motor = line("su-motor-b", tr("Rumble motor"), () => { state.motor = false; render(); }, () => askMotor(() => {}));
	const li = (k, cls, ...kids) => h("li", { class: "wf-step wf-off " + (cls || ""), "data-su": k }, h("div", { class: "wf-w" }, ...kids));
	const X = SU.map((k) => {
		const x = { k, n: h("span", { class: "wf-n" }), t: h("span", { class: "wf-t", text: ASK[k] }), a: h("span", { class: "wf-a" }), in: h("div", { class: "wf-in" }), ch: h("span", { class: "wf-ch", text: tr("Change") }) };
		x.head = h("button", { type: "button", class: "wf-head", "data-su-go": k }, x.n, x.t, x.a, x.ch);
		x.in.append(sec(k)); x.li = li(k, "", x.head, h("div", { class: "wf-body" }, x.in)); x.body = x.li.querySelector(".wf-body");
		return x;
	}), G = (k) => X.find((x) => x.k === k);
	const motorW = h("div", { class: "su-motor" }, h("div", {}, motor.el)); G("board").head.after(motorW);
	const ol = h("ol", { class: "wf", id: "su" }, ...X.map((x) => x.li)), after = h("div", { id: "su-after" });
	ol.style.setProperty("--spring", "var(--slide)");
	const er = { k: "erase", n: h("span", { class: "wf-n" }), t: h("span", { class: "wf-t", text: tr("Erase and install") }), a: h("span", { class: "wf-a" }), in: h("div", { class: "wf-in" }), ch: h("span", { class: "wf-ch" }) };
	er.head = h("button", { type: "button", class: "wf-head", disabled: true }, er.n, er.t, er.a, er.ch); er.li = li("erase", "", er.head, h("div", { class: "wf-body" }, er.in)); er.body = er.li.querySelector(".wf-body"); ol.append(er.li);
	const page = h("div", { id: "su-page" }, ol, after); main.querySelector(".head").after(page);

	// ---- the handheld: nine in a 3x3 grid; the one clicked large, the others a strip under it, and the footer's button goes on
	//

	// ---- the cards: small buttons with the card's picture, as the migration's; one with a lot to say,
	// a ZyperOS card's systems and sizes, twice as wide. Which it is is known before its sizes are read, so none grows
	const rc = renderCards; let migWas = null;
	renderCards = function () {
		const list = $("cards"), is = JSON.stringify([Z.newCard(), state.cards.map((c) => Z.osOf(c))]); if (is !== migWas) { migWas = is; list.dataset.key = ""; } // (its system, once read)
		rc();
		const many = state.cards.filter((c) => !cardLeftOut(c)).length > 1;
		for (const b of list.children) {
			const c = state.cards.find((x) => x.id === b.dataset.id); if (!c || b.classList.contains("su-card")) continue;
			const t = b.querySelector(".text"), name = b.querySelector(".text > b"), what = b.querySelector(".card-what"), os = c.device ? "ZyperOS" : Z.osOf(c), hh = c.device ? DEVICE[c.device] || "" : "";
			b.classList.add("su-card"); b.classList.toggle("wide", !!(c.device && c.volume && c.free_bytes != null && c.size_bytes));
			b.querySelector(".sd").replaceWith(h("span", { class: "su-card-pic", "aria-hidden": "true" }, Z.sdPic(os || "SD", "", hh && Z.shortOf(hh))));
			name.replaceChildren(h("span", { class: "card-name", text: c.flash_drive ? cardName(c) : os ? tr("{os} card", { os }) : c.name || "SD card" }));
			// (which reader it's in only where there's another card to tell it from)
			const said = [hh && hh + (c.version ? " · " + c.version : ""), [(os || c.flash_drive) && c.name !== hh && c.name, Z.printedSize(c.size_bytes)].filter(Boolean).join(" · "), many && c.reader !== c.name && c.reader].filter(Boolean);
			name.after(...said.map((x) => h("span", { class: "card-id", text: x })));
			if (os && !c.device && what.textContent.startsWith("No ZyperOS")) what.textContent = contents(c).join(" · ");
			if (!what.textContent) what.remove();
			b.querySelector(".value").remove();
		}
	};

	// ---- which steps have been answered
	const seen = new Set(); let srcUp = false, srcWas = null, was = "", first = true;
	const inSetup = (s) => SU.includes(s);
	const setupOf = () => { const f = flow(selected()), l = []; for (const s of f) { if (!inSetup(s)) break; l.push(s); } return l; };
	const mine = () => gamesFirst() && !Z.M.picked;
	// (Review straight after Setup is a window over it: New Install, an update with no files)
	const revStep = () => { const f = flow(selected()), i = f.indexOf("review"); return state.step === "review" && i > 0 && inSetup(f[i - 1]); };
	const shown = () => state.screen === "main" && (inSetup(state.step) || revStep());
	const okd = (s) => s === "action" ? !!state.want : seen.has(s);
	const wrong = (s) => {
		// (the erase, not confirmed yet, is its own step's to say)
		const e = state.eraseFor; state.eraseFor = eraseKey(selected());
		try { const p = problem(s, selected()); return p && !(s === "source" && p.wait) ? p : null; } finally { state.eraseFor = e; }
	};
	// the erase's step is open: with games now on the ZyperOS step's page, its version settled; with none, on Review's
	// (and while the card is out: it says so, and is Review again once it's back)
	const atErase = () => !Z.M.picked && !state.install && !!state.cardId && (revStep() || state.step === "source" && mine() && !srcUp && !wrong("source"));
	window.zAtErase = () => state.screen === "main" && atErase();
	// on from a step just answered: to the first one after it not answered yet, or that no longer holds
	function on(from) {
		if (!shown()) return render();
		if (wrong(from)) return render();
		seen.add(from);
		const l = setupOf(), i = l.indexOf(from), next = l.slice(i + 1).find((s) => !okd(s) || wrong(s)) || (l.includes("source") ? !wrong("source") && flow(selected())[l.length] === "review" ? "review" : "source" : null);
		// (all of them answered already: on to the last one that is a step of its own)
		if (!next && from === "action") return go(seen.has("device") ? "card" : "device");
		if (!next || next === from) return render();
		sfx("next"); go(next);
	}
	const go1 = go;
	go = (s) => {
		if (state.screen === "main" && inSetup(state.step)) { const f = flow(selected()), i = f.indexOf(s); if (i > f.indexOf(state.step)) for (const x of f.slice(0, i)) if (inSetup(x)) seen.add(x); }
		// (the version opens to be chosen, the latest release selected, until it has been answered here: never skipped)
		srcUp = s === "source" && (state.step === "review" || !seen.has("source"));
		return go1(s);
	};
	const later = (fn) => setTimeout(fn, 0);
	document.addEventListener("click", (e) => {
		const t = e.target, hd = t.closest("[data-su-go]");
		if (hd) { if (hd.disabled) return; sfx("tap"); const k = hd.dataset.suGo; if (k === "source" && state.step === "source") { srcUp = !srcUp; return render(); } go(k); if (k === "source") { srcUp = true; render(); } return; }
		if (!shown() || Z.M.picked && !["action", "device"].includes(state.step)) return;
		if (state.step === "card" && t.closest("#cards [data-id], #card-ask button")) return later(() => { if (state.step === "card" && selected()) on("card"); });
		if (state.step === "action" && t.closest('[data-group="action"] [data-value]')) return later(() => { if (state.step === "action" && state.want) on("action"); });
		if (state.step === "setup" && t.closest('[data-group="setup"] [data-value]')) return later(() => on("setup"));
		if (state.step === "board" && t.closest("#boards [data-value]")) return later(() => askMotor(() => on("board")));
		if (state.step === "source" && t.closest('[data-value="release"]')) { srcUp = false; return later(() => on("source")); }
	}, true); // (before the app's own handlers: they draw the list anew, and what was clicked is gone from the page)
	// (its version open to change: the footer's button settles it, and never erases from there)
	addEventListener("click", (e) => {
		if (!e.target.closest || !e.target.closest("#next") || !shown() || state.step !== "source" || !srcUp || !mine() || state.install) return;
		e.stopPropagation(); e.preventDefault(); if ($("next").disabled) return;
		sfx("next"); srcUp = false; seen.add("source"); render();
	}, true);
	// (and Back from the erase is a step up too: the version, on this same page with games now)
	const eraseHere = () => state.screen === "main" && state.step === "source" && atErase();
	addEventListener("click", (e) => {
		if (!e.target.closest || !e.target.closest("#back") || !eraseHere()) return;
		e.stopPropagation(); e.preventDefault(); sfx("back"); srcUp = true; render();
	}, true);

	// ---- the last step: what's erased. The steps above it say the card, the version and the games
	// (the problem box's place on it, over the rest: problems.js)
	const erBox = h("div", {}), erPut = (...k) => { while (erBox.nextSibling) erBox.nextSibling.remove(); er.in.append(...k); };
	er.in.append(erBox); window.zEraseTop = () => window.zAtErase() ? erBox : null;
	function eraseDraw() {
		const c = selected(), fresh = state.action === "fresh";
		er.li.classList.toggle("su-erases", fresh);
		if (!c) {
			er.t.textContent = trackName("review"); if (er.key === "out") return; er.key = "out";
			return erPut();	// (the box says it)
		}
		const left = $("review-left"), warn = left && !left.hidden ? left.textContent.trim() : "", on = state.eraseFor === eraseKey(c), key = JSON.stringify([c, fresh, warn, on, state.verifyData, state.dark, darkOffered(c), saveName(), upToDate(c)]);
		er.t.textContent = trackName("review"); if (er.key === key) return; er.key = key;
		const has = contents(c), and = (l) => l.length > 1 ? tr("{l} and {l2}", { l: l.slice(0, -1).join(", "), l2: l[l.length - 1] }) : l[0], f = document.activeElement && document.activeElement.id;
		const os = c.device ? "ZyperOS" : Z.osOf(c), name = (os ? tr("the {os} card ({printedSize})", { os, printedSize: Z.printedSize(c.size_bytes) }) : (c.name || tr("the SD card")) + " (" + Z.printedSize(c.size_bytes) + ")");
		// (an empty card has the few files a computer puts on any)
		const used = c.free_bytes != null && c.size_bytes - c.free_bytes > 1e8 ? c.size_bytes - c.free_bytes : 0;
		const box = (id, v, text, fn) => { const i = h("input", { type: "checkbox", id }); i.checked = v; i.addEventListener("change", () => { fn(i.checked); render(); }); return h("label", { class: "check" }, i, h("span", { text })); };
		erPut(...[fresh ? h("div", { class: "imp-rev-erase su-erase" }, h("img", { src: "zyper/head-worried.svg", alt: "", width: 48, height: 48 }), h("div", {}, h("p", { text: (used ? (has.length ? tr("Erases everything on {name}: {size} of files, including {and}.", { name, size: size(used), and: and(has) }) : tr("Erases everything on {name}: {size} of files.", { name, size: size(used) })) : (has.length ? tr("Erases everything on {name}, including {and}.", { name, and: and(has) }) : tr("Erases everything on {name}.", { name }))) }),
				used || has.length ? h("p", { class: "su-keep", text: tr("To keep any of them, copy them to this computer first.") }) : null,
				box("su-erase", on, tr("Erase this card"), (v) => { state.eraseFor = v ? eraseKey(selected()) : null; }))) : null,
			// (an update: what its button does. The question it opens says the versions)
			fresh ? null : h("p", {}, tr("Click") + " ", h("span", { class: "btn-ref", text: saveName() }), " " + tr("to update the ZyperOS card.") + (upToDate(c) ? "" : " " + tr("Games, music and saves are kept."))),
			warn ? h("p", { class: "imp-rev-note", text: warn }) : null, fresh ? h("div", { class: "su-under" }, box("su-verify", !!state.verifyData, tr("Verify data after writing"), (v) => { state.verifyData = v; }), h("p", { text: tr("Reads the card back to check that everything was written correctly. Takes longer.") })) : null,
			// Fix a dark screen (Tarik's; its place and words the user's, 2026-12-27): this update, with both start lines written (install.rs, Dark)
			!fresh && darkOffered(c) ? h("div", { class: "su-under" }, box("su-dark", state.dark, tr("Fix a dark screen"), (v) => { state.dark = v; }), h("p", { text: tr("For an R36S that shows nothing since an update. Turns its fast start off. Games and saves are kept.") })) : null,
			h("p", { class: "sa-note", text: (fresh ? tr("Once started, these steps cannot be changed. Your computer may ask for your password or fingerprint.") : tr("Your computer may ask for your password or fingerprint.")) })].filter(Boolean));
		if (f && $(f)) $(f).focus({ preventScroll: true });
	}

	// ---- a done step's answer
	function said(k) {
		const c = selected();
		if (k === "device") return DEVICE[state.device] || "";
		if (k === "card") return c ? [c.device ? "ZyperOS" : "", cardName(c), cardGB(c.size_bytes)].filter((x, i, l) => x && l.findIndex((y) => y.toLowerCase() === x.toLowerCase()) === i).join(" · ") : "";
		if (k === "action") return WANTS[state.want] || "";
		if (k === "setup") return state.setup === "now" ? tr("Games now") : tr("Games later");
		if (k === "board") { const b = sec("board").querySelector('[data-value][aria-checked="true"], [data-value].on'); return b ? (b.dataset.tip || (b.querySelector("b") || b).textContent.trim()) : motorOn() ? tr("Rumble motor") : ""; }
		return state.source === "file" ? state.image ? state.image.name : "" : state.release ? tr("Latest release {release}", { release: state.release }) : tr("Latest release");
	}
	const mini = (k) => {
		if (k === "device") { const p = document.querySelector(`.pick[data-value="${state.device}"] .pick-poster`); return p && p.src ? h("img", { class: "su-mini", src: p.src, alt: "" }) : null; }
		if (k === "card") { const c = selected(); return h("span", { class: "wf-mini" + (c && c.device ? " zy" : " any") }); }
		return null;
	};
	function draw() {
		const open = shown(), M = Z.M;
		document.body.classList.toggle("su-on", open); page.hidden = !open && !(cardStep.parentElement === after && !cardStep.hidden);
		if (state.image !== srcWas) { srcWas = state.image; if (state.source === "file" && state.image) { srcUp = false; seen.add("source"); } }
		// a migration's cards are steps of their own, right under the handheld
		const own = Z.newCard(), at = own ? after : G("card").in;
		if (cardStep.parentElement !== at) { at.append(cardStep); if (open && !still()) cardStep.animate([{ opacity: 0, transform: "translateY(10px)" }, { opacity: 1, transform: "none" }], { duration: 420, easing: "ease-out" }); }
		if (!open) { was = ""; return; }
		const l = setupOf(), last = atErase(), cur = last ? "erase" : state.step === "source" && Z.M.picked && !srcUp && !wrong("source") ? null : state.step, i = cur && !last ? l.indexOf(cur) : l.length;
		// (the first question alone on the page until it is answered; the steps it leaves after the handheld's)
		const early = !state.want || state.step === "action" && !seen.has("action"), start = early || !state.device || state.step === "device" && !seen.has("device");
		let n = 0;
		for (const x of X) {
			const idx = l.indexOf(x.k);
			const has = idx >= 0 && !(own && x.k === "card") && (x.k === "action" || !early && x.k === "device" || !start), isOn = has && x.k === cur, done = has && !isOn && (x.k === "source" ? okd("source") && !wrong("source") && l.slice(0, idx).every((s) => okd(s)) : idx < i || okd(x.k)) && !!said(x.k);
			const can = has && !isOn && (idx < i || done);
			if (has) { const t = String(++n); if (x.n.textContent !== t) x.n.textContent = t; }
			x.li.classList.toggle("wf-off", !has); x.li.inert = !has; x.li.classList.toggle("on", isOn); x.li.classList.toggle("done", done); x.li.classList.toggle("can", can);
			x.head.disabled = !can; x.head.setAttribute("aria-expanded", String(isOn)); x.body.inert = !isOn; if (isOn) x.head.setAttribute("aria-current", "step"); else x.head.removeAttribute("aria-current");
			const t = isOn && x.k === "device" ? $("step-sub").hidden || state.device && $("step-sub").textContent.startsWith("Last time") ? "" : $("step-sub").textContent : done ? said(x.k) : "", key = t + isOn + (done ? state.device + state.cardId : "");
			if (x.key !== key) { x.key = key; const m = done && !isOn ? mini(x.k) : null; x.a.classList.toggle("su-hint", isOn); x.a.replaceChildren(...(t ? [m, h("span", { text: t })].filter(Boolean) : [])); }
		}
		const erHas = !start && !M.picked && !own && state.action === "fresh" || last; er.li.classList.toggle("wf-off", !erHas); er.li.inert = !erHas; er.li.classList.toggle("on", last); er.body.inert = !last;
		if (erHas) { const t = String(++n); if (er.n.textContent !== t) er.n.textContent = t; eraseDraw(); }
		// (the card being backed up meanwhile is a migration's: nothing else can be chosen until it is done)
		for (const b of document.querySelectorAll("[data-group=action] [data-value]")) b.disabled = Z.bg() && b.dataset.value !== "migrate";
		// (the board's own page asks, or has its button: the line is for once it's been left)
		const bd = G("board"), ml = bd.li.classList.contains("done") && !boardKept(state.device, state.action) && motorAsks() && state.motorAsked === motorKey();
		motorW.classList.toggle("open", ml); motorW.inert = !ml; if (ml) { motor.set(motorOn()); /* (being installed: nothing to change any more) */ motor.lock(!!state.install && state.install.how !== "failed"); }
		ol.classList.toggle("su-own", own);
		const key = cur + "|" + own; if (was !== key) { const flip = cur === "card" && /^card\|/.test(was || ""); was = key; if (flip) return; // (migrating, turned on or off here: the page stays put)
		 if (first) { first = false; main.scrollTop = 0; } else if (!own) see(cur); }
	}
	// the open step in view: as little scrolling as shows all of its choices, on the steps' own curve
	function see(k) {
		Z.ride(() => !shown() ? null : k === "erase" ? er.li : (k ? G(k) : X[0]).li, (r) => {
			if (!k) return -1e6;
			// (one too long for the window: from the step before it, so what was chosen stays in view)
			const at = k === "erase" ? X.length : X.indexOf(G(k)), pv = X.slice(0, at).filter((s) => !s.li.classList.contains("wf-off")).pop();
			return Math.min(r.end + 8 - (r.view - 30), (pv ? r.top - pv.head.offsetHeight - 24 : r.top) - 10);
		}, "su " + k);
	}
	window.zSetupOn = on;
	const r0 = render; let deep = false;
	render = (...a) => {
		const r = r0(...a);
		if (deep) return r;
		deep = true;
		try {
			const nx = $("next");
			if (shown() && state.step === "source" && mine() && !state.install && srcUp) { footLabel(nx, tr("Next"), 1); nx.classList.remove("erase", "dl"); nx.style.removeProperty("--fill"); nx.disabled = !!wrong("source"); if (!nx.disabled) { $("note").textContent = ""; $("note").classList.remove("warn"); } }
			if (eraseHere()) { footLabel($("back"), TRACK.source, -1); delete $("back").dataset.tip; }
			draw();
		} finally { deep = false; }
		return r;
	};
	// (Back goes a step up; the first has none)
	render();
})();
