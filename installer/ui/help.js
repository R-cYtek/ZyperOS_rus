// ---- Help: what this page asks, step by step, and the pages still ahead ----
// (the user, 2026-12-21) The app has to be as simple as possible; pages with many choices (Advanced, Compression
// Settings) can overwhelm. 'Help', in the header, opens a panel over the page, never moving it: On this page, the
// page's steps in order, each ticked as it's done and the one to do next lit; Coming up, the pages still ahead on a
// line down to the copy, each with a line on what it asks. A button named is a chip (a click makes it glow, app.js's
// refGlow); an option, in single quotes. Like any overlay it closes on a click outside it, or Esc.
(() => {
	const panel = $("help"), btn = $("help-btn");
	const q = (s, r = document) => r.querySelector(s), qa = (s, r = document) => [...r.querySelectorAll(s)];
	const shown = (e) => !!e && e.getClientRects().length > 0 && !e.closest("[hidden], .gone");
	const nextOn = () => { const n = $("next"); return shown(n) && !n.disabled; };
	const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
	const chip = (t, ref) => `<span class="btn-ref" data-ref="${esc(ref)}">${esc(t)}</span>`;
	const NEXT = () => chip(($("next").textContent || tr("Next")).trim(), "#next");
	const adv = () => q('#add-mode [data-mode="adv"]')?.getAttribute("aria-pressed") === "true";
	const noGames = () => qa(".go[data-sx-add], .go[data-mk-add]").some(shown);
	// during a migration's Advanced page (migration.js): what the old files are, named as its view switch names them
	const migrating = () => !!(window.zMigViews && window.zMigViews());
	const oldOne = () => window.zMigViews().add === tr("Backup") ? tr("the backup") : window.zFrom();
	// the button that adds folders, by the name it has now (it's another once there are games)
	const adds = () => { const b = qa(".go[data-mk-add], #mk-folders").find(shown); return chip(b ? b.textContent.trim() : tr("Add Folders…"), ".go[data-mk-add], #mk-folders"); };
	// a migration's Cards page asks its own questions (migration.js): those it has now, in its words and its order
	const WF = {
		readers: tr("With 2, nothing has to be backed up first."),
		from: tr("Click the card, or choose a backup of it."),
		size: tr("It's printed on the card."),
		backup: tr("It's copied to this computer first, then to the card you're migrating to."),
		out: tr("Take it out once it's backed up."),
		to: tr("Click the card. It can be blank, or have ZyperOS on it."),
		keep: tr("'Keep' adds to what's on the card. 'Erase' deletes everything on it first."),
		board: tr("Choose the one that matches your handheld."),
		ver: tr("The latest release is already chosen. Most people keep it."),
	};
	const asked = () => qa(".wf-step[data-wf-step]:not(.wf-off)").filter(shown)
		.map((li) => ({ t: q(".wf-t", li).textContent, how: () => WF[li.dataset.wfStep] || "", done: () => li.classList.contains("done") }));
	// a step: its title, how it's done (words, chips), and whether it's done (true or false; null: it's optional)
	const next = { t: tr("Next page"), how: () => tr("Click {NEXT}.", { NEXT: NEXT() }), done: () => false };
	const PAGES = {
		device: () => [
			{ t: tr("Choose your handheld"), how: () => tr("Click its picture."), done: nextOn },
			next],
		setup: () => [
			{ t: tr("Games now or later"), how: () => tr("'Add games now' adds them with this install. 'Add games later' installs ZyperOS alone."), done: nextOn },
			next],
		card: () => asked().length ? [...asked(), next] : [
			{ t: tr("Insert your card"), how: () => tr("Put the SD card in this computer's reader. It shows here once it's in."), done: () => qa("#cards > *").some(shown) },
			{ t: tr("Choose your card"), how: () => tr("Click it in the list."), done: nextOn },
			next],
		action: () => [
			{ t: tr("Choose what to do"), how: () => tr("'Install' erases the card first. 'Update' and 'Add or manage games' keep the games and saves on it. 'Migrate' copies from another system's card or backup."), done: nextOn },
			next],
		source: () => { const erase = window.zAtErase && window.zAtErase(); return [{ t: tr("Choose which ZyperOS"), how: () => tr("The latest release is already chosen. Most people keep it."), done: erase ? () => true : nextOn },
			...(erase ? [{ t: tr("Erase the card"), how: () => tr("Everything on it is deleted. Select 'Erase this card'."), done: () => { const c = q("#su-erase"); return !!c && c.checked; } }] : []), next]; },
		board: () => [{ t: tr("Choose your board"), how: () => tr("Choose the one that matches your R36S."), done: nextOn }, next],
		"imp-src": () => [
			{ t: tr("Insert the card you're migrating from"), how: () => tr("Or use 'Choose a folder…' for a backup on this computer."), done: null },
			{ t: tr("Choose what you're migrating from"), how: () => tr("Click its system."), done: nextOn },
			next],
		"imp-backup": () => [{ t: tr("Back up {zFrom}", { zFrom: window.zFrom() }), how: () => tr("It's copied to this computer first, then to the card you're migrating to."), done: nextOn }, next],
		"imp-sum": () => [
			{ t: tr("Check where it's copied from"), how: () => tr("The card you're migrating from is found by itself. Click the card, then 'Change source…', for another card or a backup."), done: () => true },
			{ t: tr("Check what's copied"), how: () => tr("Each row that's on is copied. Turn off what you do not want."), done: () => true },
			{ t: tr("If it does not fit"), how: () => tr("The box beside the cards turns red. Click {chip} to see what you can do.", { chip: chip(tr("Fix It…"), ".pb.stop .pb-f") }), done: nextOn },
			next],
		// a migration's own list: what's on the card migrated from (or its backup), by kind
		games: () => migrating() ? [
			{ t: tr("Check {oldOne}'s files", { oldOne: oldOne() }), how: () => tr("They're listed and selected already. Only selected rows are copied."), done: () => true },
			{ t: tr("Choose what's copied"), how: () => tr("A system's checkbox selects all its games."), done: nextOn },
			{ t: tr("Look at the other files"), how: () => tr("'Box Art and Videos', 'Audio and Video' and 'BIOS and Saves' are above the list."), done: null },
			{ t: tr("Look for ⚠"), how: () => tr("It marks something missing, like a BIOS file. Click it to see what."), done: null },
			next] : adv() && state.games.view === "card" ? [
			{ t: tr("Delete or rename a file"), how: () => tr("Click {chip} in its row, or right-click the row.", { chip: chip("⋯", "[data-view-card] .mk-dots, .gt .mk-dots") }), done: null },
			{ t: tr("Undo a change"), how: () => tr("Until you save, every change can be undone."), done: null },
			{ t: tr("Save your changes"), how: () => tr("Nothing on the card changes until the Finish step. Click {NEXT}.", { NEXT: NEXT() }), done: () => false }] : adv() ? [
			{ t: tr("Add your games"), how: () => tr("Click {adds} and choose the folders with your games.", { adds: adds() }), done: () => !noGames() },
			{ t: tr("Choose what's copied"), how: () => tr("Only selected rows are copied. A system's checkbox selects all its games."), done: () => !noGames() && nextOn() },
			{ t: tr("Look for ⚠"), how: () => tr("It marks something missing, like a BIOS file. Click it to see what."), done: null },
			{ t: tr("Make files smaller"), how: () => tr("Optional. Turn on 'Compress files'. 'Compression Settings…' has the choices."), done: null },
			{ t: tr("Music, BIOS and box art"), how: () => tr("Each has a tab at the top: 'Audio and Video', 'BIOS', 'Artwork'."), done: null },
			next] : [
			{ t: tr("Add your games"), how: () => tr("Click {chip} and choose the folders with your games, music and videos. They're sorted for you.", { chip: chip(tr("Add Folders…"), ".go[data-sx-add]") }), done: () => !noGames() },
			{ t: tr("Make files smaller"), how: () => tr("Optional. Turn on 'Compress files', then move the slider to choose how small."), done: null },
			{ t: tr("Artwork"), how: () => tr("Optional. Select 'Download missing artwork while copying' for {artKinds}.", { artKinds: artKinds() }), done: null },
			next],
		compress: () => migrating() ? [
			{ t: tr("Off unless you turn it on"), how: () => tr("Your files are copied as they are. If they do not fit, the box at the top turns red."), done: () => true },
			{ t: tr("Choose what to compress"), how: () => tr("'Games', 'Box Art and Videos' and 'Audio and Video' each have their own 'Compress' switch."), done: null },
			next] : [
			{ t: tr("Off unless you turn it on"), how: () => tr("Your files are copied as they are. If they do not fit, the bar at the top turns red: turn compression on in a tab."), done: () => true },
			{ t: tr("Each tab compresses its own"), how: () => tr("'Games', 'Audio and Video' and 'Artwork'. Each tab says what it saves."), done: null },
			{ t: tr("Games"), how: () => tr("Turn on 'Compress' in the 'Games' tab. Games become '.chd' files, which play on most devices. MSU-1 and MSU-MD games become '.hive' files, which play only in the Beehive cores, in some versions of ZyperOS. Change one in its row if you want the other kind."), done: null },
			{ t: tr("Sound"), how: () => tr("With compression on, 'Game Audio Quality' at 'Handheld' suits the speaker. Slide it right for headphones."), done: null },
			next],
		summary: () => PAGES.review(),
		review: () => [
			{ t: tr("Check the list"), how: () => tr("What's written to the card, and the space it takes."), done: null },
			{ t: tr("Write to the card"), how: () => ($("next").classList.contains("dl") ? tr("Click 'Erase and Install' once ZyperOS is downloaded. {keepIn}", { keepIn: keepIn() }) : tr("Click {NEXT}. {keepIn}", { NEXT: NEXT(), keepIn: keepIn() })), done: () => false }],
		"imp-review": () => PAGES.review(),
		working: () => [
			{ t: window.zMig.twoIn() ? tr("Keep both cards plugged in") : tr("Keep the card plugged in"), how: () => tr("{keepIn} Taking it out now can leave it half written.", { keepIn: I18N.words ? keepIn() : keepIn().replace(/^.* until /, "Until ") }), done: () => false },
			{ t: tr("Wait for Finished"), how: () => tr("It shows when everything's on the card."), done: () => false }],
		finished: () => [
			{ t: tr("Take the card out"), how: () => tr("Click {chip}, then put the card in your handheld.", { chip: chip(tr("Eject Card"), "#fin [data-eject]") }), done: () => false }],
	};
	const ABOUT = PAGE_ASKS;
	const page = () => state.screen === "working" || state.screen === "finished" ? state.screen : state.step;
	// this page, the pages after it, then the copy: [step number, name, what it asks]
	const ahead = () => {
		if (state.screen !== "main") return [];
		const f = flow(selected()), at = f.indexOf(state.step);
		if (at < 0) return [];
		// (a New Install with games now has the erase as a step of its own, after the ZyperOS one, as the page numbers them)
		const own = state.action === "fresh" && !migrating() && f.includes("source") && f[f.indexOf("source") + 1] !== "review", l = f.map((s) => [s, trackName(s) || s, ABOUT[s] || ""]);
		if (own) l.splice(f.indexOf("source") + 1, 0, ["erase", tr("Erase and install"), tr("Everything on the card is deleted first")]);
		if (own) l[f.indexOf("source")][1] = TRACK.source;
		const from = own && at === f.indexOf("source") && atEraseNow() ? at + 1 : l.findIndex((x) => x[0] === state.step);
		return l.slice(from).map(([, name, about], i) => [from + i + 1, name, i ? about : tr("You're here")])
			.map((r) => r[1] === TRACK.games && r[2] === ABOUT.games && migrating() ? [r[0], r[1], tr("Choose what's copied from {oldOne}", { oldOne: oldOne() })] : r)
			.concat([[null, tr("Copying"), keepIn()]]);
	};
	const CARD = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M4.5 1.5h5l3 3v10h-8z M6.5 4v2.5 M8.5 4v2.5 M10.5 5v1.5"/></svg>';
	// the panel's foot, in view on every page however far its steps are scrolled: the installer's logs in a zip on the
	// Desktop (savelogs.rs), to send to whoever looks into a problem. What it says is said in its heading's place, so
	// nothing on the panel moves
	const said = h("b", { role: "status", text: tr("Something wrong?") }), save = h("button", { type: "button", id: "help-logs", text: tr("Save Logs…") }), bug = h("button", { type: "button", id: "help-bug", class: "go", text: tr("Report a Bug…") }), foot = h("div", { class: "help-out" }, said, h("div", {}, bug, save));
	const say = (t) => { if (said.textContent === t) return; said.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 130 }).finished.then(() => { said.textContent = t; said.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, easing: "ease-out" }); }); };
	const two = (n) => String(n).padStart(2, "0"), today = () => { const d = new Date(); return [d.getFullYear(), two(d.getMonth() + 1), two(d.getDate())].join("-"); };
	// what the logs do not say in one place: the handheld, the card and the page
	const facts = () => {
		const c = selected(), d = DEVICES.find((x) => x.id === state.device);
		return [[tr("Handheld"), d ? d.name : tr("none chosen")], ["SD card", c ? [c.size_bytes ? cardGB(c.size_bytes) : "", c.os ? (c.os + " " + (c.version || "")).trim() : ""].filter(Boolean).join(", ") || tr("size not known") : tr("none chosen")],
			[tr("What to do"), state.want ? WANTS[state.want] : tr("none chosen")], [tr("Page"), state.screen === "main" ? trackName(state.step) || state.step : state.screen]];
	};
	// (Settings has it too)
	window.zSaveLogs = () => invoke("save_logs", { facts: facts(), day: today() });
	// Report a Bug: what is sent first, then the logs to the ZyperOS Board and its report form in the browser (savelogs.rs)
	window.zReportBug = async (tell = () => {}) => {
		const f = facts(), b = BOARDS[state.device] ? String(state.board || "") : "";
		let list;
		try { list = await invoke("report_facts", { facts: f }); } catch (e) { tell(sentence(String(e))); return; }
		const NAME = { "Last error this time": tr("Last error"), "What to do": tr("Task") }, up = (t) => t.charAt(0).toUpperCase() + t.slice(1);
		const wrong = h("p", { class: "ex-bad", role: "alert", hidden: true });
		const go = h("button", { type: "button", class: "go", text: tr("Send Logs and Open Report") }), no = h("button", { type: "button", class: "src-btn", text: tr("Cancel") });
		const win = window.zExplain.open({ title: tr("Report a bug"), lead: tr("Sends the installer's logs to the ZyperOS Board, then opens a bug report in your browser with them attached. Requires a free account."),
			body: [h("dl", { class: "ex-sent" }, ...[[tr("Logs"), tr("The last 5 times the installer was open")], ...list.map(([k, v]) => [NAME[k] || k, k === "System" ? v : up(v)])].flatMap(([k, v]) => [h("dt", { text: k }), h("dd", { text: v })])),
				h("p", { class: "ex-small", text: tr("The report is public. Only you and the ZyperOS developers can open the logs. They include the names of your games. Folder locations and your account name are removed.") }), wrong],
			foot: [no, go] });
		if (!win) return;
		no.onclick = () => { sfx("back"); win.shut(); };
		const send = async (logs) => {
			go.disabled = no.disabled = true;
			go.textContent = logs ? tr("Sending…") : tr("Opening…");
			try {
				await invoke("report_bug", { facts: f, device: state.device || "", board: b, logs });
				win.shut();
				tell(tr("The report is open in your browser"));
			} catch (e) {
				wrong.textContent = tr("The logs were not sent. {sentence} The report can be opened without them.", { sentence: sentence(String(e)) });
				wrong.hidden = false;
				go.textContent = tr("Try Again");
				no.textContent = tr("Open Report Without Logs");
				no.onclick = () => send(false);
				go.disabled = no.disabled = false;
			}
		};
		go.onclick = () => { sfx("next"); send(true); };
	};
	bug.addEventListener("click", () => window.zReportBug(say));
	save.addEventListener("click", () => {
		save.disabled = true;
		window.zSaveLogs().then((at) => { if (at) say(tr("Logs saved to {at}", { at })); }, (e) => say(sentence(String(e)))).finally(() => { save.disabled = false; });
	});
	let open = false, drawn = "";
	function draw() {
		if (!open) return;
		const steps = (PAGES[page()] || (() => [next]))();
		const now = steps.find((s) => s.done !== null && !s.done());
		const name = state.screen === "working" ? tr("Copying") : state.screen === "finished" ? tr("Finished") : trackName(state.step) || "";
		const path = ahead();
		const html = "<div class=\"help-h\"><b>" + tr("On this page") + "</b><span>" + esc(name) + "</span><button type=\"button\" class=\"help-x\" aria-label=\"" + tr("Close") + "\">×</button></div>\n\t\t\t<ol class=\"help-steps\">" + steps.map((s, i) => { const d = s.done === null ? null : s.done();
				return `<li class="${d === true ? "ok" : s === now ? "now" : ""}${d === null ? " opt" : ""}"><span class="tick">${d === true ? "✓" : d === null ? "" : i + 1}</span><span class="t">${esc(s.t)}</span><span class="how">${s.how()}</span></li>`; }).join("") + "</ol>" + (path.length ? `<div class="help-h help-h2"><b>${tr("Coming up")}</b></div>
			<ol class="help-path">${path.map(([n, t, w], i) => `<li class="${i === 0 ? "here" : n === null ? "end" : ""}"><span class="dot">${n === null ? CARD : n}</span><span class="t">${esc(t)}</span><span class="how">${esc(w)}</span></li>`).join("")}</ol>` : "");
		if (html !== drawn) { panel.innerHTML = html; panel.append(foot); drawn = html; }
	}
	function toggle(on) {
		if (on === open) return;
		open = on;
		btn.setAttribute("aria-expanded", String(on));
		// between the step bar and the footer, whatever the window's height
		const body = q(".body").getBoundingClientRect();
		Object.assign(panel.style, { top: body.top + 8 + "px", bottom: innerHeight - body.bottom + 8 + "px" });
		if (on) {
			// (from its top each time: it kept where it was last scrolled to)
			drawn = ""; said.textContent = tr("Something wrong?"); panel.hidden = false; draw(); panel.scrollTop = 0;
			panel.animate([{ opacity: 0, translate: "24px 0" }, { opacity: 1, translate: "0 0" }], { duration: 420, easing: REF_SPRING });
		} else panel.animate([{ opacity: 1, translate: "0 0" }, { opacity: 0, translate: "24px 0" }], { duration: 240, easing: "ease-in" })
			.finished.then(() => { if (!open) panel.hidden = true; });
	}
	btn.addEventListener("click", () => toggle(!open));
	panel.addEventListener("click", (e) => { if (e.target.closest(".help-x")) toggle(false); });
	// a click outside it closes it (and still does what it does), as does Esc
	document.addEventListener("pointerdown", (e) => { if (open && !panel.contains(e.target) && !btn.contains(e.target)) toggle(false); }, true);
	document.addEventListener("keydown", (e) => { if (open && e.key === "Escape") toggle(false); });
	addEventListener("resize", () => { if (open) { const body = q(".body").getBoundingClientRect(); Object.assign(panel.style, { top: body.top + 8 + "px", bottom: innerHeight - body.bottom + 8 + "px" }); } });
	// kept up to date as the page changes (once a frame at most)
	let k = 0;
	new MutationObserver((list) => { if (open && !k && list.some((m) => !panel.contains(m.target))) k = requestAnimationFrame(() => { k = 0; draw(); }); })
		.observe(document.body, { subtree: true, childList: true, attributes: true, attributeFilter: ["hidden", "disabled", "class", "aria-pressed", "aria-checked"] });
})();

// ---- What's new: once, on the first launch after an update, a short list; OK, Esc or a click outside puts it away
// for good (the user, 2026-12-21). Written for each release, three or four lines; a first install shows none
const WHATS_NEW = {
	"1.0.7": { when: tr("Dec 2026"), lines: [
		tr("Migrate your games from ROCKNIX and other systems"),
		tr("Help explains each page, and what comes next"),
		tr("A pointer shows what to click next. Return clicks it."),
		tr("Questions are asked before copying, never during it"),
	] },
};
function whatsNew(v) {
	const key = "zyperos-installer.seen-version", seen = localStorage.getItem(key);
	localStorage.setItem(key, v);
	const n = WHATS_NEW[v];
	if (!seen || seen === v || !n) return;
	const box = $("whats-new");
	box.replaceChildren(
		h("div", { class: "wn-h" }, h("b", { text: tr("What's new in {v}", { v }) }), h("small", { text: n.when })),
		h("ul", null, n.lines.map((t) => h("li", { text: t }))),
		h("div", { class: "wn-foot" }, h("button", { type: "button", class: "go", id: "whats-new-ok", text: "OK" })));
	box.hidden = false;
	box.animate([{ opacity: 0, scale: "0.96" }, { opacity: 1, scale: "1" }], { duration: 420, easing: REF_SPRING });
	const close = () => {
		if (box.hidden) return;
		document.removeEventListener("pointerdown", outside, true);
		document.removeEventListener("keydown", esc, true);
		box.animate([{ opacity: 1 }, { opacity: 0, scale: "0.97" }], { duration: 200, easing: "ease-in" }).finished.then(() => { box.hidden = true; });
	};
	const outside = (e) => { if (!box.contains(e.target)) close(); };
	const esc = (e) => { if (e.key === "Escape") { e.preventDefault(); close(); } };
	$("whats-new-ok").addEventListener("click", close);
	document.addEventListener("pointerdown", outside, true);
	document.addEventListener("keydown", esc, true);
	$("whats-new-ok").focus();
}
if (TAURI) TAURI.app.getVersion().then(whatsNew);
else whatsNew(new URLSearchParams(location.search).get("ver") || $("ver").textContent || "1.0.6");
