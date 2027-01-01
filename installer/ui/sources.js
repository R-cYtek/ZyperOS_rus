// Where artwork and details come from: the ScreenScraper account (screenscraper.rs), the sign-in window, "Choose
// Source…" on each picture of an info sheet with its menu, the window that searches for one game's artwork, and the
// artwork's own bar while copying (artwork.rs). app.js and addfiles.js have the lists; settings.js the Settings dialog.
"use strict";

const zSrc = (() => {
	const d = document, q = (s, r = d) => r.querySelector(s);
	const put = (e, t) => { if (e && e.textContent !== t) e.textContent = t; };
	const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
	const fadeIn = (e, ms = 180) => { if (!still()) e.animate([{ opacity: 0 }, { opacity: 1 }], ms); };
	// words that change where they stand: the old out, the new in
	const swap = (e, t) => {
		if (!e || e.dataset.t === t) return;
		const first = !("t" in e.dataset);
		e.dataset.t = t;
		if (first || still()) { e.textContent = t; return; }
		e.animate([{ opacity: 1 }, { opacity: 0 }], 110).finished.then(() => { e.textContent = e.dataset.t; fadeIn(e, 200); });
	};

	// ---- a window over the page: Esc, a click outside, and Tab kept inside; the focus goes back where it was
	const wins = [];
	const winKey = (e) => {
		const w = wins[wins.length - 1];
		// (an explanation or Report a Bug over it has the keys: explain.js)
		if (!w || menu || d.querySelector(".ex")) return;
		if (e.key === "Escape") { e.preventDefault(); e.stopImmediatePropagation(); if (!w.back || !w.back()) w.shut(); return; }
		if (e.key === "Tab") {
			const B = [...w.el.querySelectorAll("button, input, select, a[href]")].filter((x) => !x.disabled && x.tabIndex >= 0 && x.checkVisibility());
			const i = B.indexOf(d.activeElement);
			if (B.length && (i < 0 || (e.shiftKey ? i === 0 : i === B.length - 1))) { e.preventDefault(); B[e.shiftKey ? B.length - 1 : 0].focus(); }
		}
		// (the info sheet's own keys go to the next game: not from in here)
		e.stopPropagation();
	};
	addEventListener("keydown", winKey, true);
	const openWin = (cls, label, ...kids) => {
		const from = d.activeElement, el = h("div", { class: "ss-win " + cls }, h("div", { class: "ss-card", role: "dialog", "aria-modal": "true", "aria-label": label }, ...kids));
		const w = { el, back: null, onshut: null, shut() {
			const i = wins.indexOf(w);
			if (i < 0) return;
			wins.splice(i, 1);
			el.classList.remove("on");
			el.inert = true;
			setTimeout(() => el.remove(), 240);
			if (from && from.isConnected) from.focus({ preventScroll: true });
			if (w.onshut) w.onshut();
		} };
		el.addEventListener("pointerdown", (e) => { if (e.target === el) w.shut(); });
		d.body.append(el);
		wins.push(w);
		void el.offsetHeight;
		el.classList.add("on");
		return w;
	};

	// ---- the account
	const heard = [];
	const changed = () => { for (const f of heard) f(); };
	const take = (st) => { Object.assign(ssAcct, { ready: !!st.ready, user: st.user || null, used: st.used || 0, most: st.most || 0 }); render(); changed(); };
	const load = () => invoke("ss_state").then(take, (e) => logPage("ScreenScraper: " + e));
	const signOut = () => invoke("ss_sign_out").then(take, (e) => { toastSay(sentence(String(e))); });
	const used = () => ssAcct.most ? tr("{used} of {most} lookups used today", { used: ssAcct.used.toLocaleString("en-US"), most: ssAcct.most.toLocaleString("en-US") }) : "";
	const toastSay = (t) => { if (window.zToast) window.zToast(t); };
	const signIn = (next) => {
		const u = h("input", { id: "ss-u", autocomplete: "off", spellcheck: "false", autocapitalize: "off" }), p = h("input", { id: "ss-p", type: "password", autocomplete: "off" });
		const err = h("p", { class: "ss-err", role: "alert" }), ok = h("button", { type: "submit", class: "go", text: tr("Sign In") });
		const f = h("form", { class: "ss-body" }, h("p", { text: tr("Box art, game videos and game details. The account is free.") }),
			h("label", { for: "ss-u", text: tr("User name") }), u, h("label", { for: "ss-p", text: tr("Password") }), p, err,
			h("div", { class: "ss-acts" }, h("button", { type: "button", class: "link", text: tr("Create an account…"), onclick: () => invoke("open_page", { page: "screenscraper" }) }),
				h("button", { type: "button", class: "ss-no", text: tr("Cancel"), onclick: () => w.shut() }), ok));
		const w = openWin("", tr("Sign in to ScreenScraper"), h("div", { class: "ss-top" }, h("h3", { text: tr("Sign in to ScreenScraper") })), f);
		f.addEventListener("submit", async (e) => {
			e.preventDefault();
			if (ok.disabled) return;
			if (!u.value.trim() || !p.value) { err.textContent = tr("Type a user name and password."); (u.value.trim() ? p : u).focus(); return; }
			err.textContent = "";
			ok.disabled = true;
			ok.textContent = tr("Checking…");
			try {
				const st = await invoke("ss_sign_in", { user: u.value.trim(), password: p.value });
				setArtSrc("ss");
				take(st);
				w.shut();
				if (typeof next === "function") next();
			} catch (x) {
				err.textContent = sentence(String(x));
				p.select();
			}
			ok.disabled = false;
			ok.textContent = tr("Sign In");
		});
		u.focus();
	};

	// ---- the name with its ✓: a click shows the account
	let pop = null;
	const popShut = () => { if (!pop) return; pop.remove(); pop = null; for (const b of d.querySelectorAll(".ss-ok")) b.setAttribute("aria-expanded", "false"); };
	const popOpen = (b) => {
		if (pop) return popShut();
		const r = b.getBoundingClientRect();
		pop = h("div", { class: "ss-pop", role: "dialog", "aria-label": tr("ScreenScraper account") }, h("b", { text: tr("Signed in as {user}", { user: ssAcct.user }) }), h("p", { text: used() || tr("No lookups yet") }),
			h("button", { type: "button", text: tr("Sign Out"), onclick: () => { popShut(); signOut(); } }));
		d.body.append(pop);
		const H = pop.offsetHeight;
		pop.style.left = Math.max(12, Math.min(innerWidth - 302, r.left)) + "px";
		pop.style.top = (r.bottom + 8 + H > innerHeight - 90 ? r.top - H - 8 : r.bottom + 8) + "px";
		b.setAttribute("aria-expanded", "true");
		if (!still()) pop.animate([{ opacity: 0, transform: "translateY(-5px)" }, { opacity: 1, transform: "none" }], { duration: 180, easing: "ease-out" });
		q("button", pop).focus({ preventScroll: true });
	};
	d.addEventListener("pointerdown", (e) => { if (pop && !pop.contains(e.target) && !e.target.closest(".ss-ok")) popShut(); }, true);
	d.addEventListener("keydown", (e) => { if (pop && e.key === "Escape") { e.stopPropagation(); popShut(); } }, true);
	const chip = () => h("button", { type: "button", class: "ss-ok", "aria-expanded": "false", onclick: (e) => popOpen(e.currentTarget) });

	// ---- how long ScreenScraper takes: about 5 seconds a game (src/ssfetch.h's measurement, one request at a time)
	const long = (s) => s < 55 ? tr("about {max} seconds", { max: Math.max(5, Math.ceil(s / 5) * 5) }) : s < 3300 ? (Math.round(s / 60) <= 1 ? tr("about {max} minute", { max: Math.max(1, Math.round(s / 60)) }) : tr("about {max} minutes", { max: Math.max(1, Math.round(s / 60)) }))
		: tr("about {floor} h {round} min", { floor: Math.floor((s + 300) / 3600), round: Math.round(((s + 300) % 3600) / 600) * 10 });

	// ---- the Artwork tab: where the games' come from, under the table
	const strip = (mp) => {
		let f = q(".ss-from", mp);
		if (!ssAcct.ready) { if (f) f.remove(); return; }
		if (!f) {
			f = h("div", { class: "ss-from" }, h("span", { text: tr("Game artwork from") }), h("span", { class: "seg", role: "group", "aria-label": tr("Game artwork from") },
				h("button", { type: "button", text: tr("Free box art library"), "data-src": "free" }), h("button", { type: "button", text: "ScreenScraper", "data-src": "ss" })), chip(), h("span", { class: "ss-say" }));
			f.addEventListener("click", (e) => { const b = e.target.closest("[data-src]"); if (!b) return; if (b.dataset.src === "ss" && !ssAcct.user) return signIn(); setArtSrc(b.dataset.src); render(); });
			mp.append(f);
		}
		const run = state.games.art.running;
		for (const b of f.querySelectorAll("[data-src]")) { b.setAttribute("aria-pressed", String((b.dataset.src === "ss") === ssOn())); b.disabled = run; }
		const c = q(".ss-ok", f);
		c.classList.toggle("gone", !ssAcct.user);
		put(c, "✓ " + (ssAcct.user || ""));
		swap(q(".ss-say", f), run ? "" : ssOn() ? tr("The free library is used for games it does not have.") : ssAcct.user ? tr("Box art only.") : tr("ScreenScraper also has game videos and details. Needs a free account."));
	};

	// ---- Easy's line under its checkbox
	const easy = () => {
		const c = $("basic-art"), lab = c && c.closest("label");
		if (!lab) return;
		let r = q(".ss-easy");
		if (!ssAcct.ready) { if (r) r.remove(); return; }
		if (!r) { r = h("div", { class: "ss-easy" }, chip(), h("span", { class: "ss-say" }), h("button", { type: "button", class: "link", text: tr("Sign In to ScreenScraper…"), onclick: () => signIn() })); lab.after(r); }
		const k = q(".ss-ok", r);
		k.hidden = !ssOn();
		put(k, tr("✓ ScreenScraper"));
		// (signed in, the free library chosen on the Artwork tab: back to ScreenScraper with one click)
		const l = q(".link", r);
		l.hidden = ssOn();
		put(l, ssAcct.user ? tr("Use ScreenScraper") : tr("Sign In to ScreenScraper…"));
		swap(q(".ss-say", r), ssOn() ? tr("About 5 seconds a game.") : ssAcct.user ? tr("The free box art library is used.") : tr("Game videos and details need a free account."));
		swap(q("small", lab), tr("{kinds}. Can be slow with large libraries.", { kinds: cap1(artKinds()) }));
	};
	d.addEventListener("click", (e) => { if (e.target.closest(".ss-easy .link") && ssAcct.user) { e.stopPropagation(); e.preventDefault(); setArtSrc("ss"); render(); } }, true);

	// ---- the sources of one picture: a menu, "Sign In…" beside one that needs an account
	let menu = null;
	const menuShut = (back) => { if (!menu) return; const [m, b] = menu; menu = null; m.remove(); if (b.isConnected) { b.setAttribute("aria-expanded", "false"); if (back) b.focus({ preventScroll: true }); } };
	const srcMenu = (b, label, rows) => {
		if (menu) { const same = menu[1] === b; menuShut(); if (same) return; }
		const m = h("div", { class: "ss-menu", role: "menu", "aria-label": label }, ...rows.filter(Boolean).map(([name, sub, run, need]) =>
			h("button", { type: "button", role: "menuitem", onclick: () => { menuShut(true); run(); } }, h("span", null, h("b", { text: name }), h("small", { text: sub })), need ? h("i", { text: tr("Sign In…") }) : null)));
		d.body.append(m);
		menu = [m, b];
		const r = b.getBoundingClientRect(), H = m.offsetHeight, W = Math.max(270, r.width), up = r.bottom + 6 + H > innerHeight - 12;
		m.style.width = W + "px";
		m.style.left = Math.max(12, Math.min(r.left, innerWidth - W - 12)) + "px";
		m.style.top = Math.max(12, up ? r.top - H - 6 : r.bottom + 6) + "px";
		b.setAttribute("aria-expanded", "true");
		if (!still()) m.animate([{ opacity: 0, transform: `translateY(${up ? 5 : -5}px)` }, { opacity: 1, transform: "none" }], { duration: 180, easing: "ease-out" });
		q("button", m).focus({ preventScroll: true });
	};
	addEventListener("pointerdown", (e) => { if (menu && !menu[0].contains(e.target) && !menu[1].contains(e.target)) menuShut(); }, true);
	addEventListener("resize", () => menuShut());
	d.addEventListener("scroll", (e) => { if (menu && !menu[0].contains(e.target)) menuShut(); }, true);
	addEventListener("keydown", (e) => {
		if (!menu) return;
		const B = [...menu[0].querySelectorAll("button")], i = B.indexOf(d.activeElement);
		if (e.key === "Escape" || e.key === "Tab") { e.preventDefault(); menuShut(true); }
		else if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); B[(i + (e.key === "ArrowDown" ? 1 : B.length - 1)) % B.length].focus(); }
		else if (e.key !== "ArrowLeft" && e.key !== "ArrowRight") return;
		e.stopImmediatePropagation();
	}, true);
	// "Choose Source…" over the foot of a picture's box: `rows()` its menu, read as it opens
	const bar = (box, label, rows) => {
		const l = h("button", { type: "button", class: "ss-link", "aria-haspopup": "menu", "aria-expanded": "false", text: tr("Choose Source…"),
			onclick: (e) => { e.stopPropagation(); srcMenu(l, label, rows()); }, onkeydown: (e) => { if (e.key !== "Escape") e.stopPropagation(); } });
		box.append(l);
		// (a picture read later takes the box's place for its own)
		new MutationObserver(() => { if (l.parentElement !== box) box.append(l); }).observe(box, { childList: true });
		return box;
	};
	// the same menu from the Details heading (nothing to choose: no link)
	const link = (label, rows) => !rows().filter(Boolean).length ? null : h("button", { type: "button", class: "link", "aria-haspopup": "menu", "aria-expanded": "false", text: tr("Choose Source…"),
		onclick: (e) => { e.preventDefault(); e.stopPropagation(); srcMenu(e.currentTarget, label, rows()); }, onkeydown: (e) => { if (e.key !== "Escape") e.stopPropagation(); } });
	// everything one game lacks, with one click, from the match ScreenScraper has for its file; no match: searched for by hand.
	// `lack` what is missing ({ cover, video, details }), read as it is clicked; what the game has is kept
	const all = (x, file, lack, use) => {
		if (!ssAcct.ready) return null;
		const b = h("button", { type: "button", class: "ss-no", text: tr("Download All") }), say = h("small", { role: "status" }), WHAT = tr("Missing box art, video and details, from ScreenScraper");
		const draw = () => { const n = lack.cover || lack.video || lack.details; b.disabled = !n; put(say, n ? WHAT : tr("Nothing is missing")); };
		const run = async () => {
			const want = { cover: !!lack.cover, video: !!lack.video, details: !!lack.details };
			b.disabled = true; b.textContent = tr("Downloading…"); put(say, WHAT);
			try {
				const r = await invoke("ss_fetch", { tag: x.tag, file, want, prefer: ssPrefer() });
				b.textContent = tr("Download All"); draw();
				if (!r) return b.isConnected ? find(x, "ss", use) : void 0;
				const f = {};
				if (r.cover) f.art = { path: r.cover, what: "ScreenScraper" };
				if (r.video) f.vid = { path: r.video, what: "ScreenScraper" };
				if (r.details) f.det = r.details;
				if (f.art || f.vid || f.det) use(f); else put(say, tr("ScreenScraper has nothing more for this game"));
			} catch (e) { b.textContent = tr("Download All"); b.disabled = false; put(say, sentence(String(e))); }
		};
		b.addEventListener("click", () => ssAcct.user ? run() : signIn(run));
		draw();
		return Object.assign(h("div", { class: "ss-all" }, b, say), { draw });
	};
	const ssRow = (run) => !ssAcct.ready ? null : ["ScreenScraper", ssAcct.user ? tr("Signed in as {user}", { user: ssAcct.user }) : tr("Free account needed"), () => ssAcct.user ? run() : signIn(run), !ssAcct.user];

	// ---- one game's artwork, searched for: `x` its name and shelf's tag; `use(found)` given what was chosen, downloaded
	// (a clear picture until its own is there: a WebView draws a frame round an image with none)
	const CLEAR = "data:image/gif;base64,R0lGODlhAQABAAAAACH5BAEKAAEALAAAAAABAAEAAAICTAEAOw==";
	const KIND = { box: tr("Box front"), box3d: "3D box", title: tr("Title screen"), shot: tr("Screenshot"), boxart: tr("Box front"), snap: tr("Screenshot") };
	const REGION = { us: "USA", eu: tr("Europe"), jp: tr("Japan"), wor: tr("World"), ss: "ScreenScraper", au: tr("Australia"), br: tr("Brazil"), kr: tr("Korea"), fr: tr("France"), de: tr("Germany"), sp: tr("Spain"), it: tr("Italy"), uk: "UK", cn: tr("China"), tw: tr("Taiwan"), ca: tr("Canada") };
	const bare = (n) => n.replace(/\s*[([].*$/, "").trim();
	const bytes = async (cmd, args) => bytesUrl(cmd, args, "image/png");
	const find = (x, from, use) => {
		let src = from === "free" || !ssAcct.user ? "free" : "ss", ask = 0;
		const st = { l: [], at: 0, pic: 0 };
		const inp = h("input", { id: "ss-q", type: "text", value: bare(x.name), autocomplete: "off", spellcheck: "false", "aria-label": tr("Game name") });
		const list = h("div", { class: "ss-list", role: "radiogroup", "aria-label": tr("Games found") }), grid = h("div", { class: "ss-grid", role: "radiogroup", "aria-label": tr("Box art") });
		const get = h("button", { type: "button", class: "go", text: tr("Download") }), err = h("span", { class: "ss-keep", role: "status" });
		const chk = (id, t) => h("label", { class: "ss-take" }, h("input", { type: "checkbox", id, checked: true }), h("span", null, h("b", { text: t }), h("small", { id: id + "-s" })));
		const right = h("div", { class: "ss-right none" }, chk("ss-ta", tr("Box art")), grid, chk("ss-tv", tr("Video")), chk("ss-td", tr("Details")));
		const form = h("form", { class: "ss-seek" }, inp, h("button", { type: "submit", class: "ss-no", text: tr("Search") }));
		const seg = h("span", { class: "seg", role: "group", "aria-label": tr("Search in") }, h("button", { type: "button", text: tr("Free box art library"), "data-from": "free" }), ssAcct.ready ? h("button", { type: "button", text: "ScreenScraper", "data-from": "ss" }) : null);
		const w = openWin("ss-find", tr("Search for artwork"), h("div", { class: "ss-top ss-pick" }, h("div", null, h("h3", { text: tr("Search for Artwork") }), h("p", { text: tr("For {name}", { name: x.name }) })), seg),
			h("div", { class: "ss-body" }, form, h("div", { class: "ss-cols" }, list, right),
				h("div", { class: "ss-acts" }, err, h("button", { type: "button", class: "ss-no", text: tr("Cancel"), onclick: () => w.shut() }), get)));
		const on = (id) => q("#" + id, w.el).checked && !q("#" + id, w.el).disabled;
		const marks = () => {
			[...list.querySelectorAll("button")].forEach((b, i) => { b.setAttribute("aria-checked", String(i === st.at)); b.tabIndex = i === st.at ? 0 : -1; });
			const art = on("ss-ta");
			[...grid.querySelectorAll("button")].forEach((b, i) => { b.setAttribute("aria-checked", String(i === st.pic)); b.disabled = !art || b.dataset.none === "1"; b.tabIndex = i === st.pic ? 0 : -1; });
			get.disabled = !st.l.length || st.busy || !(art && (st.l[st.at].pics || []).length || on("ss-tv") || on("ss-td"));
		};
		const only = (m) => {
			for (const [id, has, sub] of [["ss-ta", m.pics.length, m.pics.length ? tr("Pick one") : tr("None")], ["ss-tv", m.video != null, src !== "ss" ? tr("ScreenScraper only") : m.video == null ? tr("None") : m.video ? size(m.video) : tr("30 seconds")],
				["ss-td", src === "ss", src !== "ss" ? tr("ScreenScraper only") : [m.details.year, m.details.genres, m.details.players && ((m.details.players === "1" ? tr("{players} player", { players: m.details.players }) : tr("{players} players", { players: m.details.players })))].filter(Boolean).join(" · ") || tr("Name only")]]) {
				const b = q("#" + id, w.el);
				if (b.disabled !== !has) { b.disabled = !has; b.checked = !!has; }
				b.closest("label").classList.toggle("no", !has);
				put(q("#" + id + "-s", w.el), sub);
			}
		};
		const cant = (img) => { img.replaceWith(h("span", { class: "ss-nopic", text: tr("None") })); };
		// a match's picture `i`, by its source: the free library's is kept as it is shown, and is what is copied
		const picOf = async (m, i) => {
			if (src === "ss") return bytes("ss_picture", { game: m.n, pic: i });
			const got = await invoke("art_one", { tag: x.tag, name: m.full, kind: m.pics[i][0] });
			if (!got) throw new Error("none");
			(m.at = m.at || [])[i] = got;
			return bytes("picked_picture", { path: got[0] });
		};
		const show = () => {
			const m = st.l[st.at], mine = ask;
			right.classList.toggle("none", !m);
			if (!m) return marks();
			st.pic = 0;
			const cells = m.pics.map(([k, r], i) => h("button", { type: "button", role: "radio", onclick: () => { st.pic = i; marks(); } }, h("img", { alt: "", src: CLEAR }), h("span", { text: KIND[k] + (r && k === "box" ? " · " + (REGION[r] || r.toUpperCase()) : "") })));
			grid.replaceChildren(...cells);
			only(m);
			marks();
			// (one at a time: a free account has one line)
			(async () => {
				for (let i = 0; i < cells.length; i++) {
					if (mine !== ask || st.l[st.at] !== m || !w.el.isConnected) return;
					const img = q("img", cells[i]);
					m.url = m.url || [];
					try { m.url[i] = m.url[i] || await picOf(m, i); img.src = m.url[i]; fadeIn(img); if (i === 0) { const l = list.querySelectorAll("img")[st.l.indexOf(m)]; if (l) l.src = m.url[0]; } }
					catch (_) { cells[i].dataset.none = "1"; cant(img); if (st.pic === i && m === st.l[st.at] && i + 1 < cells.length) st.pic = i + 1; if (m === st.l[st.at]) marks(); }
				}
			})();
		};
		const run = async () => {
			const mine = ++ask, query = inp.value.trim(), from0 = src;
			st.l = [];
			err.textContent = "";
			if (!query) { list.replaceChildren(h("p", { class: "ss-none", text: tr("Type a game's name.") })); return show(); }
			list.replaceChildren(h("p", { class: "ss-none", text: tr("Searching…") }));
			show();
			let l = [], why = null;
			try {
				l = from0 === "ss" ? (await invoke("ss_search", { tag: x.tag, query, name: x.name, prefer: ssPrefer() })).map((m, n) => ({ ...m, n }))
					: (await invoke("art_search", { tag: x.tag, query })).map((full) => ({ name: bare(full), full, sub: (/[([]([^)\]]*)[)\]]/.exec(full) || [])[1] || "", pics: [["boxart"], ["title"], ["snap"]], video: null, details: null }));
			} catch (e) { why = sentence(String(e)); }
			if (mine !== ask) return;
			st.l = l;
			st.at = 0;
			list.replaceChildren(...(l.length ? l.map((m, i) => h("button", { type: "button", role: "radio", onclick: () => { if (st.at === i) return; st.at = i; show(); } }, h("img", { alt: "", src: CLEAR }),
				h("span", null, h("b", { text: m.name }), h("small", { text: [from0 === "ss" ? m.details.year : m.sub, SHELF_NAME[x.tag]].filter(Boolean).join(" · ") })))) : [h("p", { class: "ss-none", text: why || tr("No games found. Try a shorter name.") })]));
			show();
			changed();
		};
		// ↑ ↓ through the games, ← → through the pictures
		for (const [box, dir] of [[list, ["ArrowUp", "ArrowDown"]], [grid, ["ArrowLeft", "ArrowRight"]]]) box.addEventListener("keydown", (e) => {
			const by = dir.indexOf(e.key), B = [...box.querySelectorAll("button:not(:disabled)")], i = B.indexOf(d.activeElement);
			if (by < 0 || i < 0) return;
			e.preventDefault();
			const b = B[(i + (by ? 1 : B.length - 1)) % B.length];
			b.click();
			b.focus();
		});
		form.addEventListener("submit", (e) => { e.preventDefault(); run(); });
		right.addEventListener("change", marks);
		const press = () => { for (const b of seg.children) b.setAttribute("aria-pressed", String(b.dataset.from === src)); };
		seg.addEventListener("click", (e) => {
			const b = e.target.closest("[data-from]");
			if (!b || b.dataset.from === src) return;
			const go = () => { src = b.dataset.from; press(); run(); };
			if (b.dataset.from === "ss" && !ssAcct.user) return signIn(go);
			go();
		});
		get.addEventListener("click", async () => {
			const m = st.l[st.at], art = on("ss-ta") && m.pics.length, i = st.pic, vid = on("ss-tv"), det = on("ss-td");
			st.busy = true;
			get.textContent = tr("Downloading…");
			err.textContent = "";
			marks();
			try {
				const f = {};
				const word = art ? (src === "ss" ? (m.pics[i][0] === "box" ? REGION[m.pics[i][1]] || m.pics[i][1].toUpperCase() : KIND[m.pics[i][0]]) : i ? KIND[m.pics[i][0]] : m.sub || tr("free library")) : "";
				if (src === "ss") {
					const r = await invoke("ss_take", { game: m.n, pic: art ? i : null, video: vid, details: det });
					if (r.cover) f.art = { path: r.cover, what: word };
					if (r.video) f.vid = { path: r.video, what: "ScreenScraper" };
					if (r.details) f.det = r.details;
				} else {
					const got = m.at && m.at[i] || await invoke("art_one", { tag: x.tag, name: m.full, kind: m.pics[i][0] });
					if (!got) throw new Error(tr("The free box art library has no such picture."));
					f.art = { path: got[0], what: word };
				}
				if (!w.el.classList.contains("on")) return;
				w.shut();
				use(f);
			} catch (e) {
				err.textContent = sentence(String(e.message || e));
			}
			st.busy = false;
			get.textContent = tr("Download");
			marks();
		});
		press();
		run();
		inp.focus();
		inp.select();
	};

	// ---- while copying: the artwork's own bar, and what is left once every file is on the card (artwork.rs)
	let lane = null;
	const laneEnd = () => { if (lane) { lane.remove(); lane = null; } };
	const laneSay = ({ done, total, left }, wait) => {
		q(".lane-bar > div", lane).style.width = 100 * done / Math.max(1, total) + "%";
		put(q(".bar-r", lane), tr("{done} of {total}", { done: done.toLocaleString("en-US"), total: total.toLocaleString("en-US") }));
		put(q(".lane-figs span", lane), wait ? tr("Waiting") : done >= total ? tr("Downloaded") : ssOn() ? tr("Box art, game videos and details from ScreenScraper") + " · " + tr("{long} left", { long: long((total - done) * 5) }) : tr("Box art from the free library"));
		q(".ss-held", lane).classList.toggle("on", !!left && done < total);
	};
	// up as the copy page opens, for `total` games to look up (none: no bar)
	const laneUp = (total, wait) => {
		const rows = $("copy-rows");
		if (wait) laneEnd();
		if (lane || !total || !rows) return;
		lane = h("div", { class: "ss-lane" }, h("div", { class: "lane-bars" }, h("span", { class: "bar-l", text: tr("Artwork") }), h("div", { class: "bar lane-bar", role: "progressbar", "aria-label": tr("Artwork") }, h("div")), h("span", { class: "bar-r" })),
			h("p", { class: "lane-figs" }, h("span")),
			h("div", { class: "ss-held" }, h("div", null, h("div", { class: "ss-box" }, h("div", null, h("b", { text: tr("The files are on the card") }), h("p", { text: tr("Artwork is still downloading. The handheld can download the rest later, in MENU > Downloads.") })),
				h("button", { type: "button", class: "go", text: tr("Skip the Rest"), onclick: (ev) => { ev.currentTarget.disabled = true; invoke("artwork_skip"); } })))));
		rows.before(lane);
		laneSay({ done: 0, total, left: false }, wait);
	};
	listen("artwork-step", (e) => {
		laneUp(e.payload.total);
		if (lane) laneSay(e.payload);
	});
	listen("finished", laneEnd);

	load();
	return { signIn, signOut, chip, openWin, wins, used, long, strip, easy, bar, link, all, ssRow, find, fadeIn, put, load, heard, REGION, lane: (n) => laneUp(n, true) };
})();
