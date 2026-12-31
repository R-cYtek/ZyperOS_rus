// A card game's Saves section, in its info sheet (app.js, the card list's sheet), as the agreed mockup has it
// (installer notes, 2026-12-20): its save file and its states, the states as their pictures, each with its
// backups. A save on both cards when migrating keeps the newer, the older kept as a backup (<name>.bak, .bak2...,
// migcopy.rs); added here by hand, a save file takes the place of the game's (which becomes a backup), and a state
// takes the next empty slot of six, or, all used, the one chosen to be replaced (which becomes a backup, its picture
// with it). A backup restored swaps with the one in its place, so restoring again undoes it. Each is a change
// waiting for Save to Card (cardStage), in the footer's count and list with Revert there, here, or by Undo; the
// installer makes them (cardsaves.rs). The handheld reads none of the backups.
"use strict";
const SAVES_SLOTS = ["auto", "1", "2", "3", "4", "5", "6"];
// what's drawn now: the section, its game, the card's saves
let savesNow = null;
// each picture's page copy, by card and path and when it was written (a data: URL; the app's policy allows no blob:)
const savesPics = new Map();

function savesKey(x, kind, slot) { return ["saves", x.folder, x.file, kind, slot].join("\n"); }
function savesStaged(x) { return cardStage.filter((c) => c.key && c.key.startsWith(["saves", x.folder, x.file, ""].join("\n"))); }
const savesLc = (t) => I18N.lang === "de" ? t : t.charAt(0).toLowerCase() + t.slice(1);
// "at Save to Card", or the step ahead, in words: for tips and the close-up, which draw no chip
const savesAt = () => tr("at {name}", { name: saveAt.here ? saveAt.name : stepAhead() });
// a line with SAVE drawn as the chip (app.js, chipped)
const savesSm = (tag, t, cls) => h(tag, cls ? { class: cls } : null, ...chipped(t));

// A card picture's (or a picked file's) page copy, then `then` with it
function savesPic(cmd, args, at, then) {
	const k = cmd + "\n" + JSON.stringify(args) + "\n" + (at || "");
	if (savesPics.has(k)) { const v = savesPics.get(k); if (typeof v === "string") then(v); else v.then(then, () => then(null)); return; }
	const p = bytesUrl(cmd, args, "image/png");
	savesPics.set(k, p);
	p.then((u) => { savesPics.set(k, u); then(u); }, () => { savesPics.delete(k); then(null); });
}

// The section's title and its contents, for the sheet (app.js): Saves (n), n counting the backups too
function sheetSaves(x, info, cardId) {
	// (the undo state, which the handheld keeps for Undo Load, isn't one of them)
	const n = info.saves.filter((s) => s.kind !== "undo").reduce((t, s) => t + 1 + (s.backups || []).length, 0);
	const box = h("div", { class: "imp-sv" });
	savesNow = { box, x, info, cardId, choosing: null };
	savesDraw();
	return sec(tr("Saves ({n})", { n }), false, box);
}

function savesDraw() {
	const S = savesNow;
	if (!S || !S.box.isConnected && S.drawn) return;
	S.drawn = true;
	const { box, x, info, cardId } = S;
	const st = savesStaged(x), on = (k) => st.find((c) => c.key === k);
	const btn = (t, f, tip) => { const b = h("button", { type: "button", class: "link", text: t }); if (tip) b.dataset.tip = tip; b.addEventListener("click", (e) => { e.preventDefault(); e.stopPropagation(); f(); }); return b; };
	const name = (p) => p.split("/").pop();
	const toggle = (key, line, call) => { if (on(key)) unstage(tr("Revert {savesLc}", { savesLc: savesLc(line) }), key); else stageCard(line, call, key); savesDraw(); };
	const restoreCall = (path, backup) => ["card_restore_save", { card: cardId, folder: x.folder, file: x.file, was: x.file, name: x.name, path, backup }];
	// ---- the save file
	const batt = info.saves.filter((s) => s.kind === "battery");
	const addSave = st.find((c) => c.call[0] === "card_add_save");
	// the one an added save takes the place of, as the installer finds it (cardsaves.rs, save_place): never the clock
	// (.rtc), the console's folder's first
	const real = batt.filter((s) => !/\.rtc$/i.test(s.path)), goes = real.find((s) => s.path.startsWith("Saves/" + x.folder + "/")) || real[0];
	const rows = [h("tr", null, h("th", { text: tr("Name") }), h("th", { text: tr("Kind") }), h("th", { text: tr("Date") }), h("th", { text: tr("Size") }))];
	if (addSave) rows.push(h("tr", { class: "imp-new" }, h("td", { class: "s-mono", text: goes ? name(goes.path)
		// (where the card puts it: <game>.srm flat in Saves/, a DS save's .dsv, cardsaves.rs)
		: x.file.split("/").pop().replace(/\.[^.]*$/, "") + (/\.dsv$/i.test(addSave.call[1].from) ? ".dsv" : ".srm") }),
		h("td", {}, h("span", { text: tr("Battery save") }), btn(tr("Revert"), () => { unstage(tr("Revert {savesLc}", { savesLc: savesLc(addSave.line) }), addSave.key); savesDraw(); }),
			savesSm("small", tr("Added at {SAVE}, from {name}", { SAVE, name: name(addSave.call[1].from) }))),
		h("td", { text: "—" }), h("td", { class: "num", text: addSave.bytes ? size(addSave.bytes) : "" })));
	for (const s of batt) {
		rows.push(h("tr", { class: addSave && s === goes ? "imp-goes" : "" }, h("td", { class: "s-mono", text: name(s.path) }),
			h("td", {}, h("span", { text: tr("Battery save") }), addSave && s === goes ? savesSm("small", tr("Kept as a backup at {SAVE}", { SAVE })) : null),
			h("td", { text: dateText(s.modified) }), h("td", { class: "num", text: size(s.bytes) })));
		s.backups.forEach((bk) => {
			const k = savesKey(x, "restore", bk.path), line = tr("Restore “{name}” save from its backup", { name: x.name }), r = on(k);
			rows.push(h("tr", { class: "imp-bak" + (r ? " restored" : "") }, h("td", { class: "s-mono", text: name(bk.path) }),
				h("td", {}, h("span", { text: tr("Backup save") }),
					btn(r ? tr("Revert") : tr("Restore"), () => toggle(k, line, restoreCall(s.path, bk.path)), r ? tr("Keeps the one on the card.") : tr("Swaps it with the one on the card {savesAt}.", { savesAt: savesAt() })),
					r ? savesSm("small", tr("Restored at {SAVE}", { SAVE })) : null),
				h("td", { text: dateText(bk.modified) }), h("td", { class: "num", text: size(bk.bytes) })));
		});
	}
	const saveBody = rows.length > 1 ? h("table", { class: "s-parts" }, ...rows) : h("p", { class: "s-note", text: tr("No save file.") });
	// ---- the states: Auto and the six slots, each by its picture
	const states = Object.fromEntries(info.saves.filter((s) => SAVES_SLOTS.includes(s.kind)).map((s) => [s.kind, s]));
	const adds = st.filter((c) => c.call[0] === "card_add_state");
	const tiles = SAVES_SLOTS.map((slot) => {
		const have = states[slot], add = adds.find((c) => c.call[1].slot === slot), baks = have ? have.backups : [];
		const title = slot === "auto" ? tr("Auto") : tr("State {slot}", { slot });
		const pick = S.choosing && have && slot !== "auto" && !add;
		const t = h("div", { class: "imp-st" + (have ? " used" : " vacant") + (add ? " adding" : "") + (pick ? " imp-pick" : ""), "data-slot": slot });
		const none = () => h("div", { class: "imp-st-none", text: add || have ? tr("No picture") : tr("Empty") });
		const picBox = h("div", { class: "imp-st-pic" }, none());
		const show = (u) => { if (u) picBox.firstChild.replaceWith(h("img", { src: u, alt: "" })); };
		if (add && add.call[1].picture) savesPic("picked_picture", { path: add.call[1].picture }, null, show);
		else if (!add && have && have.picture) savesPic("card_state_picture", { card: cardId, path: have.picture }, have.modified, show);
		const acts = h("div", { class: "imp-st-acts" });
		if (add) acts.append(btn(tr("Revert"), () => { unstage(tr("Revert {savesLc}", { savesLc: savesLc(add.line) }), add.key); savesDraw(); }, have ? tr("Keeps the state that's there.") : tr("Leaves the slot empty.")));
		const capBaks = [];
		baks.forEach((bk, i) => {
			const k = savesKey(x, "restore", bk.path), line = tr("Restore “{name}” {title} from its backup", { name: x.name, title: title.toLowerCase() }), r = on(k);
			const one = baks.length > 1 ? " " + (i + 1) : "";
			acts.append(btn(r ? tr("Revert") : tr("Restore Backup{one}", { one }), () => toggle(k, line, restoreCall(have.path, bk.path)),
				r ? tr("Keeps the one on the card.") : tr("Swaps it with the state in this slot {savesAt}.", { savesAt: savesAt() })));
			capBaks.push(savesSm("span", r ? tr("Restored at {SAVE}", { SAVE }) : tr("Backup{one} from {dateText}", { one, dateText: dateText(bk.modified) }), "imp-st-bk" + (r ? " restored" : "")));
		});
		if (acts.childElementCount) picBox.append(acts);
		t.append(picBox, h("div", { class: "imp-st-cap" }, h("b", { text: title }),
			savesSm("span", add ? (have ? tr("Replaced at {SAVE}", { SAVE }) : tr("Added at {SAVE}", { SAVE })) : have ? dateText(have.modified) : ""),
			add && have ? h("span", { text: tr("Current one kept as a backup") }) : null, ...capBaks));
		if (pick) t.addEventListener("click", () => savesPlace(slot, true));
		else if (add ? add.call[1].picture : have && have.picture) {
			picBox.classList.add("imp-st-open");
			picBox.tabIndex = 0;
			picBox.setAttribute("role", "button");
			picBox.setAttribute("aria-label", tr("View {title}", { title: title.toLowerCase() }));
			picBox.dataset.tip = tr("View larger");
			picBox.addEventListener("click", (e) => { if (!e.target.closest(".link")) savesView(slot); });
			picBox.addEventListener("keydown", (e) => { if (e.target === picBox && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); savesView(slot); } });
		}
		return t;
	});
	const head = (t, ...more) => h("div", { class: "imp-sv-h" }, h("b", { text: t }), ...more);
	box.replaceChildren(...[
		head(tr("Save file"), btn(tr("Add save file…"), savesAddSave, tr("Replaces this game's save {savesAt}; the old one is kept as a backup.", { savesAt: savesAt() }))),
		saveBody,
		head(tr("States"), btn(tr("Add state…"), savesAddState, tr("Copied to the card {savesAt}, to the next empty slot. Only states made on ZyperOS load.", { savesAt: savesAt() }))),
		S.choosing ? h("p", { class: "imp-choose" }, tr("All 6 slots are used. Choose the state to replace; it becomes a backup.") + " ", btn(tr("Cancel"), () => { S.choosing = null; savesDraw(); })) : null,
		h("div", { class: "imp-states" + (S.choosing ? " choosing" : "") }, ...tiles)].filter(Boolean));
	S.key = savesDrawKey();
}
const savesDrawKey = () => savesNow ? JSON.stringify([savesStaged(savesNow.x).map((c) => c.key), !!savesNow.choosing]) : "";

// a save file picked: it takes the game's place at Save to Card
async function savesAddSave() {
	const S = savesNow;
	const from = await invoke("pick_save_file").catch((e) => { alertSaid(e); return null; });
	if (!from || savesNow !== S) return;
	const key = savesKey(S.x, "add-save", "");
	for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1);
	stageCard(tr("Add save “{pop}” to “{name}”", { pop: from.split("/").pop(), name: S.x.name }), ["card_add_save", { card: S.cardId, folder: S.x.folder, file: S.x.file, from }], key);
	savesDraw();
}
// a state (and its picture) picked: the next empty slot, or the one chosen
async function savesAddState() {
	const S = savesNow;
	const files = await invoke("pick_state_files").catch((e) => { alertSaid(e); return []; });
	if (!files.length || savesNow !== S) return;
	const state = files.find((f) => /\.state\d*$/i.test(f)) || files.find((f) => !/\.(bmp|png|jpe?g)$/i.test(f));
	if (!state) return alertSaid(tr("Choose the state too, not only its picture."));
	const picture = files.find((f) => /\.(bmp|png|jpe?g)$/i.test(f)) || null;
	const used = new Set([...S.info.saves.filter((s) => /^[1-6]$/.test(s.kind)).map((s) => s.kind),
		...savesStaged(S.x).filter((c) => c.call[0] === "card_add_state").map((c) => c.call[1].slot)]);
	const free = SAVES_SLOTS.slice(1).find((n) => !used.has(n));
	S.choosing = { state, picture };
	if (free) savesPlace(free, false); else savesDraw();
}
function savesPlace(slot, replaces) {
	const S = savesNow, f = S.choosing;
	S.choosing = null;
	if (!f) return savesDraw();
	const what = f.state.split("/").pop();
	stageCard((replaces ? tr("Replace “{name}” state {slot} with {what}", { name: S.x.name, slot, what }) : tr("Add state {slot} to “{name}” from {what}", { slot, name: S.x.name, what })),
		["card_add_state", { card: S.cardId, folder: S.x.folder, file: S.x.file, name: S.x.name, slot, from: f.state, picture: f.picture }],
		savesKey(S.x, "add-state", slot));
	savesDraw();
}
// what went wrong, said where the sheet says things
function alertSaid(e) {
	const said = savesNow && savesNow.box.closest(".sheet") && savesNow.box.closest(".sheet").querySelector(".s-said");
	if (said) said.textContent = sentence(String(e)); else $("note").textContent = sentence(String(e));
}

// a state's picture, larger: the app's own close-up, with the state's links under it
function savesView(slot) {
	const S = savesNow, x = S.x;
	const have = S.info.saves.find((s) => s.kind === slot);
	const add = savesStaged(x).find((c) => c.call[0] === "card_add_state" && c.call[1].slot === slot);
	if (!have && !add) return;
	const title = slot === "auto" ? tr("Auto state") : tr("State {slot}", { slot });
	const again = () => { closeUpShut(); savesDraw(); savesView(slot); };
	const live = (k) => cardStage.find((c) => c.key === k);
	const acts = [];
	if (add) acts.push([tr("Revert"), () => { const c = live(add.key); if (c) unstage(tr("Revert {savesLc}", { savesLc: savesLc(c.line) }), c.key); closeUpShut(); savesDraw(); }]);
	const baks = have ? have.backups : [];
	baks.forEach((bk, i) => {
		const k = savesKey(x, "restore", bk.path), line = tr("Restore “{name}” {title} from its backup", { name: x.name, title: title.toLowerCase() }), r = live(k);
		const one = baks.length > 1 ? " " + (i + 1) : "";
		acts.push([r ? tr("Revert Backup{one}", { one }) : tr("Restore Backup{one}", { one }), () => {
			if (live(k)) unstage(tr("Revert {savesLc}", { savesLc: savesLc(line) }), k);
			else stageCard(line, ["card_restore_save", { card: S.cardId, folder: x.folder, file: x.file, was: x.file, name: x.name, path: have.path, backup: bk.path }], k);
			again();
		}]);
	});
	const notes = [add ? (have ? tr("Replaced {savesAt}, from {pop}. Current one kept as a backup.", { savesAt: savesAt(), pop: add.call[1].from.split("/").pop() }) : tr("Added {savesAt}, from {pop}.", { savesAt: savesAt(), pop: add.call[1].from.split("/").pop() })) : tr("Saved {dateText}.", { dateText: dateText(have.modified) })];
	baks.forEach((bk, i) => { const name = baks.length > 1 ? tr("Backup {n}", { n: i + 1 }) : tr("Backup"); notes.push(live(savesKey(x, "restore", bk.path)) ? tr("{backup}: restored {when}.", { backup: name, when: savesAt() }) : tr("{backup} from {date}.", { backup: name, date: dateText(bk.modified) })); });
	const open = (url) => closeUpOpen({ title, bytes: add ? 0 : have.bytes, url: url || "", where: add ? add.call[1].from : have.path, acts, note: notes.join(" ") });
	if (add && add.call[1].picture) savesPic("picked_picture", { path: add.call[1].picture }, null, open);
	else if (!add && have.picture) savesPic("card_state_picture", { card: S.cardId, path: have.picture }, have.modified, open);
	else open(null);
}

// drawn again when its changes change elsewhere: Revert in the footer's list, Undo, Redo
{
	const rn = renderNow;
	renderNow = function () {
		rn();
		if (savesNow && savesNow.box.isConnected && savesDrawKey() !== savesNow.key) savesDraw();
	};
}
