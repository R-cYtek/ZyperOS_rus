// Settings: a gear beside Help, and one dialog with tabs (the user, 2026-12-25). Each change is kept at once
// (app.js, prefs; appset.rs for the theme, the TMDB key and the caches); there is nothing to save.
"use strict";

(() => {
	const d = document, q = (s, r = d) => r.querySelector(s), { fadeIn, put } = zSrc;
	const svg = (p) => { const b = d.createElement("span"); b.innerHTML = `<svg viewBox="0 0 24 24" aria-hidden="true">${p}</svg>`; return b.firstChild; };
	const TRI = '<path d="M12 3 22 20H2z" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linejoin="round"/><path d="M12 9.5v5M12 17v.6" stroke="currentColor" stroke-width="2.4" stroke-linecap="round"/>';
	// what the back end keeps: the theme, and whether there is a TMDB key
	const kept = { theme: "auto", tmdb_own: false, tmdb: false };
	const load = () => invoke("settings_load").then((s) => Object.assign(kept, s), (e) => logPage("settings: " + e));
	let win = null, tab = "General", ask = null, askKey = false;

	const btn = (text, onclick, cls = "ss-no", more) => h("button", { type: "button", class: cls, text, onclick, ...more });
	const row = (name, sub, ...right) => h("div", { class: "st-row" }, h("div", null, h("b", { text: name }), sub ? h("small", { text: sub }) : null), ...right);
	const tog = (on, label, go) => { const b = h("button", { type: "button", class: "sw", role: "switch", "aria-checked": String(on), "aria-label": label, onclick: () => { const y = b.getAttribute("aria-checked") !== "true"; b.setAttribute("aria-checked", String(y)); go(y); } }); return b; };
	const seg = (label, opts, now, go) => {
		const s = h("span", { class: "seg", role: "group", "aria-label": label }, ...opts.map(([k, n]) => h("button", { type: "button", text: n, "aria-pressed": String(now === k), onclick: (e) => { for (const b of s.children) b.setAttribute("aria-pressed", String(b === e.currentTarget)); go(k); } })));
		return s;
	};
	const fail = (e) => { if (window.zToast) window.zToast(sentence(String(e))); logPage("settings: " + e); };
	// a question in a row's or the foot's own place: Cancel and its answer, one at a time, Esc for Cancel
	const foot = (rest, text, yes, go) => {
		const f = h("div", { class: "st-foot" }), draw = (y) => {
			ask = y ? () => { draw(false); return true; } : null;
			f.replaceChildren(...(y ? [h("span", { text }), btn(tr("Cancel"), () => draw(false)), btn(yes, () => { ask = null; go(); draw(false); }, "go")] : rest(() => { if (ask) ask(); draw(true); f.children[1].focus(); })));
			fadeIn(f);
		};
		draw(false);
		return f;
	};

	// ---- light or dark: the window's own theme, which its page is drawn in (appset.rs)
	const theme = (t) => { kept.theme = t; return invoke("settings_theme", { theme: t }).catch(fail); };

	// ---- the installer's language (i18n.js), read as the page opens: at once on the first page, else the next time. A handheld
	// alone keeps nothing back: the last one is chosen as the installer opens, and again by the page opened anew. Files
	// added, changes to the card not saved yet, a job or a card's backup under way do: they would be lost
	const nothingYet = () => state.screen === "main" && state.step === "action" && !state.job && !state.install
		&& !state.games.paths.length && !(window.__mkPending ? window.__mkPending() : cardStage.length) && !AV_KINDS.some((k) => state.av.paths[k].length) && !(window.zMig && window.zMig.M.backup === "running");
	// (the downloads begun for the choices so far stop: what came is kept)
	const openAnew = () => Promise.all([invoke("prefetch_stop"), invoke("pm_prefetch_stop")]).then(() => location.reload(), fail);
	const langSel = () => {
		let now = "auto";
		try { now = localStorage.getItem("zyperos-installer.lang") || "auto"; } catch { /* (no storage: Automatic) */ }
		return h("select", { class: "st-sel", id: "st-lang", "aria-label": tr("Installer language"), onchange: (e) => {
			const v = e.target.value;
			try { if (v === "auto") localStorage.removeItem("zyperos-installer.lang"); else localStorage.setItem("zyperos-installer.lang", v); } catch (x) { fail(x); return; }
			if (nothingYet()) openAnew();
			else window.zToast(tr("The language changes the next time the installer opens."));
		} }, ...[["auto", tr("Automatic")], ...TR_LANGS.map((l) => [l, TR_NAMES[l]])].map(([k, n]) => h("option", { value: k, text: n, selected: now === k })));
	};

	const region = (r) => invoke("art_region", { region: r }).catch((e) => logPage("settings: " + e));
	// (the games added are looked at again, their systems by the new choice)
	const color = (c) => { if (prefs.color === c) return; setPref("color", c); invoke("color_games", { sort: c === "sort" }).then(() => { if (state.games.paths.length && state.screen === "main") scanGames(); }, (e) => logPage("settings: " + e)); };
	const view = (v) => { setPref("view", v); };
	const verify = (y) => { setPref("verify", y ? "on" : "off"); state.games.checkCopies = y; render(); };

	const General = () => {
		const sfx = $("tg-sfx"), am = $("auto-music"), on = (b, a) => b.getAttribute(a) === "true";
		return [h("h4", { text: tr("Appearance") }), row(tr("Theme"), tr("Automatic matches this computer's theme"), seg(tr("Theme"), [["auto", tr("Automatic")], ["light", tr("Light")], ["dark", tr("Dark")]], kept.theme, theme)),
			row(tr("Installer language"), tr("Automatic matches this computer's language"), langSel()),
			h("h4", { text: tr("Sound") }), row(tr("Sound"), tr("Plays music and sound effects"), tog(on($("tg-sfx"), "aria-pressed"), tr("Sound"), () => $("tg-sfx").click())), row(tr("Auto-play music"), tr("While copying, plays the music of games compressed to .hive"), tog(on(am, "aria-checked"), tr("Auto-play music"), () => am.click())),
			h("h4", { text: tr("Notifications") }), row(tr("Completion notification"), tr("Shows a notification when copying or installing is complete"), tog(prefs.notify === "on", tr("Completion notification"), (y) => { setPref("notify", y ? "on" : "off"); if (y) invoke("notify_allow"); })),
			foot((again) => [btn(tr("Reset Settings"), again)], tr("Reset all settings? Accounts and caches are not changed."), tr("Reset"), () => {
				if (!on($("tg-sfx"), "aria-pressed")) $("tg-sfx").click();
				if (!on(am, "aria-checked")) am.click();
				for (const k of ["notify", "view", "verify", "region", "language", "color"]) setPref(k, PREFS[k]);
				state.games.checkCopies = false;
				region(PREFS.region);
				color(PREFS.color);
				if (kept.theme !== "auto") theme("auto");
				render();
				fill();
			})];
	};

	// (each in its own language, as the handheld's list has them)
	const LANGS = [["auto", tr("Automatic")], ["en", "English"], ["zh", "简体中文"], ["es", "Español"], ["pt", "Português (Brasil)"], ["fr", "Français"], ["de", "Deutsch"], ["ja", "日本語"], ["it", "Italiano"], ["vi", "Tiếng Việt"], ["ko", "한국어"]];
	const Files = () => {
		const lang = h("select", { class: "st-sel", "aria-label": tr("Language"), onchange: () => setPref("language", lang.value) }, ...LANGS.map(([k, n]) => h("option", { value: k, text: n, selected: prefs.language === k })));
		return [h("h4", { text: tr("Add Files") }), row(tr("Default view"), tr("Sets the view Add Files opens in"), seg(tr("Default view"), [["easy", tr("Easy")], ["advanced", tr("Advanced")]], prefs.view, view)),
			row(tr("Verify copied files"), tr("Checks every file after it is copied (slower)"), tog(prefs.verify === "on", tr("Verify copied files"), verify)),
			row(tr("Color and non-color games"), tr("Game Boy, Neo Geo Pocket and WonderSwan. Sort by System looks inside zip files."), seg(tr("Color and non-color games"), [["keep", tr("Keep Together")], ["sort", tr("Sort by System")]], prefs.color, color)),
			h("h4", { text: tr("Artwork and Details") }), row(tr("Default region"), tr("Sets the box art region for games with no region in the file name"), seg(tr("Default region"), [["us", "USA"], ["eu", tr("Europe")], ["jp", tr("Japan")]], prefs.region, (r) => { setPref("region", r); region(r); })),
			ssAcct.ready ? row(tr("Language"), tr("Sets the language of downloaded game details"), lang) : null];
	};

	const Accounts = () => {
		const l = [], u = zSrc.used();
		if (ssAcct.ready) l.push(row("ScreenScraper", ssAcct.user ? tr("Signed in as {user}", { user: ssAcct.user }) + (u ? " · " + u : "") : tr("Downloads box art, videos and details for games. Requires a free account."),
			ssAcct.user ? btn(tr("Sign Out"), () => zSrc.signOut()) : btn(tr("Sign In…"), () => zSrc.signIn())));
		if (tmdbOn()) l.push(row("TMDB", kept.tmdb_own ? tr("Using a personal key") : kept.tmdb ? tr("Downloads posters and details for movies and TV shows") : tr("Downloads posters and details for movies and TV shows. Requires a free key."),
			kept.tmdb_own ? btn(tr("Remove Key"), () => invoke("settings_tmdb_key", { key: null }).then(() => { kept.tmdb_own = false; fill(); }, fail)) : btn(tr("Add Key…"), () => { askKey = !askKey; fill(); if (askKey) q(".st-key input", win.el).focus(); })));
		if (tmdbOn() && askKey && !kept.tmdb_own) {
			const i = h("input", { type: "password", "aria-label": tr("TMDB key"), placeholder: tr("TMDB key"), autocomplete: "off", spellcheck: "false" }), ok = h("button", { type: "submit", class: "ss-no", text: tr("Save") }), err = h("p", { class: "ss-err", role: "alert" });
			const f = h("form", { class: "st-key" }, i, ok, btn(tr("Get a Key…"), () => invoke("open_page", { page: "tmdb" }), "link"));
			f.addEventListener("submit", (e) => {
				e.preventDefault();
				if (!i.value.trim()) return i.focus();
				ok.disabled = true;
				err.textContent = "";
				invoke("settings_tmdb_key", { key: i.value.trim() }).then(() => { kept.tmdb_own = true; askKey = false; fill(); }, (x) => { ok.disabled = false; err.textContent = sentence(String(x)); i.select(); });
			});
			l.push(f, err);
		}
		l.push(h("p", { class: "st-note", text: tr("MusicBrainz, Open Library and the free box art library do not require an account.") }));
		return l;
	};

	// ---- the caches (appset.rs): [its id, name, what it is, what clearing it costs, whether it is asked first]
	const BOX = [["index", tr("Folder and card indexes"), tr("Lists of the files in folders and on cards"), tr("If cleared, folders and cards open much more slowly."), true],
		["art", tr("Artwork"), tr("Downloaded box art, game videos and album art"), tr("If cleared, artwork must be downloaded again.")],
		["made", tr("Compressed games"), tr("Compressed games that are not copied to a card yet"), tr("If cleared, games must be compressed again (slow)."), true],
		["migration", tr("Migration files"), tr("Temporary copies of files from the card you're migrating from"), ""],
		["system", tr("ZyperOS and PortMaster"), tr("Downloaded installation files"), tr("If cleared, these files must be downloaded again.")]];
	// one that what is on screen reads from now: said in its place, and left out of Clear All Caches
	const inUse = (id) => {
		if (state.screen === "working") return tr("In use while copying");
		if (state.install && !state.install.over) return id === "index" ? "" : tr("In use while installing");
		if (id === "art" && state.games.art.running) return tr("In use while downloading");
		if (id === "made" && ([state.ahead, state.aheadAv].some((a) => a && !a.error && a.done < a.total) || state.lanes)) return tr("In use while compressing");
		if (id === "migration" && window.zMigViews && window.zMigViews()) return tr("In use by this migration");
		if (id === "index" && (state.games.scanning || state.games.mediaLooking)) return tr("In use while indexing");
		return "";
	};
	const Cache = () => {
		const n = Object.fromEntries(BOX.map((b) => [b[0], null])), rows = new Map(), sum = h("b");
		const mb = (v) => v == null ? "…" : v ? size(v) : tr("Empty");
		let all;
		const tell = () => {
			const v = Object.values(n), t = v.some((x) => x == null) ? null : v.reduce((a, b) => a + b, 0);
			sum.textContent = t == null ? "…" : t ? size(t) : tr("Empty");
			if (all) all.disabled = !BOX.some(([id]) => n[id] && !inUse(id));
			for (const [id, r] of rows) { put(r.mb, mb(n[id])); r.b.disabled = !n[id] || !!inUse(id); put(r.use, inUse(id)); r.use.hidden = !inUse(id); }
		};
		const empty = async (id) => {
			const r = rows.get(id), was = n[id];
			r.b.disabled = true;
			try { await invoke("cache_clear", { id }); } catch (e) { fail(e); return measure(); }
			if (id === "art") { artGone(); artKept(); render(); }
			n[id] = 0;
			// (the size runs down to nothing)
			const t0 = performance.now(), f = (t) => { const p = Math.min(1, (t - t0) / 450), v = Math.round(was * (1 - p) ** 2); r.mb.textContent = p < 1 && v ? size(v) : tr("Empty"); if (p < 1) requestAnimationFrame(f); else tell(); };
			requestAnimationFrame(f);
		};
		const measure = () => invoke("cache_sizes").then((l) => { for (const [id, v] of l) n[id] = v; tell(); }, fail);
		for (const [id, name, what, cost, first] of BOX) {
			const m = h("span", { class: "st-mb" }), use = h("small", { class: "st-use" }), r = { mb: m, use };
			r.b = btn(tr("Clear"), () => {
				if (ask) ask();
				if (!first) return empty(id);
				const back = () => { ask = null; no.replaceWith(m); yes.replaceWith(r.b); r.b.focus({ preventScroll: true }); return true; };
				const no = btn(tr("Cancel"), back), yes = btn(tr("Clear"), () => { back(); empty(id); }, "go");
				m.replaceWith(no);
				r.b.replaceWith(yes);
				ask = back;
				fadeIn(no); fadeIn(yes);
				no.focus({ preventScroll: true });
			}, "ss-no", { "aria-label": tr("Clear {name}", { name }) });
			const x = row(name, what, m, r.b);
			if (cost) { const w = h("small", { class: "st-warn" + (first ? " st-big" : ""), text: cost }); w.prepend(svg(TRI)); x.firstChild.append(w); }
			x.firstChild.append(use);
			rows.set(id, r);
			r.el = x;
		}
		const f = foot((again) => { all = btn(tr("Clear All Caches"), again); tell(); return [h("span", null, tr("Total cache size:") + " ", sum), all]; }, tr("Clear all caches? This slows down the next run."), tr("Clear All Caches"), async () => { for (const [id] of BOX) if (n[id] && !inUse(id)) await empty(id); });
		tell();
		measure();
		return [h("p", { class: "st-note", text: tr("Clearing a cache does not change games, cards or settings.") }), ...[...rows.values()].map((r) => r.el), f];
	};

	const About = () => {
		const say = (t) => put(q("small", top), t);
		const up = btn(tr("Check for Updates"), async () => {
			up.disabled = true;
			say(tr("Checking…"));
			const r = await findUpdate();
			up.disabled = false;
			say(r === "error" ? tr("Could not check for updates. Try again later.") : update.state ? tr("Version {version} is available", { version: update.version }) : tr("The latest version is installed"));
		});
		const top = row(tr("ZyperOS Installer {textContent}", { textContent: $("ver").textContent }), tr("Checks for updates when the installer opens"), up);
		q("small", top).setAttribute("role", "status");
		if (update.state) say(tr("Version {version} is available", { version: update.version }));
		const logs = btn(tr("Save Logs…"), () => {
			logs.disabled = true;
			window.zSaveLogs().then((at) => { if (at) put(q("small", lr), tr("Logs saved to {at}", { at })); }, (e) => put(q("small", lr), sentence(String(e)))).finally(() => { logs.disabled = false; });
		}), lr = row(tr("Logs"), tr("Saves the installer's logs in one zip file"), logs);
		q("small", lr).setAttribute("role", "status");
		return [top, h("h4", { text: tr("Support") }), row(tr("Report a bug"), tr("Opens a bug report on the ZyperOS Board with the logs attached. Requires a free account."), btn(tr("Report a Bug…"), () => window.zReportBug())), row(tr("Suggest an idea"), tr("Opens an idea form on the ZyperOS Board. Requires a free account."), btn(tr("Suggest an Idea…"), () => invoke("open_page", { page: "idea" }).catch(fail))), lr,
			h("h4", { text: tr("Credits") }), tmdbOn() && h("div", { class: "st-row st-tm" }, h("span", { class: "mk-tmdb", text: "TMDB" }), h("div", null, h("small", { text: tr("This product uses the TMDB API but is not endorsed or certified by TMDB.") }))),
			h("dl", { class: "st-cred" }, ...[[tr("Game artwork and details"), (ssAcct.ready ? tr("ScreenScraper and the free box art library") : tr("The free box art library"))], [tr("Album art and book covers"), tr("MusicBrainz, Cover Art Archive and Open Library")], [tr("Compression"), tr("Beehive and FFmpeg")]].map(([a, b]) => h("div", null, h("dt", { text: a }), h("dd", { text: b }))))];
	};
	const PAGES = { General, Files, Accounts, Cache, About }, NAMES = { General: tr("General"), Files: tr("Files"), Accounts: tr("Accounts"), Cache: tr("Cache"), About: tr("About") };

	const fill = () => {
		if (!win) return;
		ask = null;
		for (const b of win.el.querySelectorAll(".st-tabs button")) { const y = b.dataset.tab === tab; b.setAttribute("aria-selected", String(y)); b.tabIndex = y ? 0 : -1; }
		q(".st-page", win.el).replaceChildren(...PAGES[tab]().filter(Boolean));
	};
	const open = async () => {
		if (win) return;
		await load();
		if (win) return;
		askKey = false;
		const tabs = h("div", { class: "st-tabs", role: "tablist" }, ...Object.keys(PAGES).map((n) => h("button", { type: "button", role: "tab", "data-tab": n, text: NAMES[n], onclick: () => { if (tab === n) return; tab = n; fill(); q(".st-page", win.el).scrollTop = 0; fadeIn(q(".st-page", win.el)); } })));
		tabs.addEventListener("keydown", (e) => {
			const B = [...tabs.children], i = B.indexOf(d.activeElement), n = e.key === "ArrowRight" ? 1 : e.key === "ArrowLeft" ? B.length - 1 : 0;
			if (n) { e.preventDefault(); const b = B[(i + n) % B.length]; b.click(); b.focus(); }
		});
		win = zSrc.openWin("st-win", tr("Settings"), h("div", { class: "ss-top ss-pick" }, h("h3", { text: tr("Settings") }), h("button", { type: "button", class: "s-nav", "aria-label": tr("Close"), text: "×", onclick: () => win.shut() })), tabs, h("div", { class: "st-page", role: "tabpanel" }));
		win.back = () => ask ? ask() : false;
		win.onshut = () => { win = null; ask = null; gear.setAttribute("aria-expanded", "false"); };
		gear.setAttribute("aria-expanded", "true");
		fill();
		q('[aria-selected="true"]', win.el).focus({ preventScroll: true });
	};
	// (a sign-in, from here or anywhere, changes the row)
	zSrc.heard.push(() => { if (win && (tab === "Accounts" || tab === "Files")) fill(); });

	const gear = h("button", { type: "button", class: "tg st-gear", id: "settings-btn", "aria-label": tr("Settings"), "aria-haspopup": "dialog", "aria-expanded": "false", "data-tip": tr("Settings"), onclick: open });
	gear.append(svg('<path fill="none" stroke="currentColor" stroke-width="2" stroke-linejoin="round" d="M10.2 3h3.6l.6 2.7 1.9.8 2.3-1.5 2.5 2.5-1.5 2.3.8 1.9 2.6.6v3.4l-2.6.6-.8 1.9 1.5 2.3-2.5 2.5-2.3-1.5-1.9.8-.6 2.7h-3.6l-.6-2.7-1.9-.8-2.3 1.5-2.5-2.5 1.5-2.3-.8-1.9L1 15.7v-3.4l2.6-.6.8-1.9L2.9 7.5 5.4 5l2.3 1.5 1.9-.8z" transform="translate(12 12) scale(.92) translate(-12 -12.7)"/><circle cx="12" cy="12" r="3" fill="none" stroke="currentColor" stroke-width="2"/>'));
	$("help-btn").after(gear);
	load();
	region(prefs.region);
	invoke("color_games", { sort: prefs.color === "sort" }).catch((e) => logPage("settings: " + e));
})();
