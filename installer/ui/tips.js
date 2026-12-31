// ---- A tooltip for every control (the user, 2026-12-21: "everything in the app needs to be explained"). Each control
// with none of its own gets one here, by what it is; one the app gives itself (data-tip, or a title) is left as it is.
// Said as what the control does, in a few plain words
(() => {
	const name = (e) => (e.getAttribute("aria-label") || "").replace(/^(Add|Copy|Download|Change) /, "");
	const TIPS = [
		// the header and the footer
		["#help-logs", tr("Saves a zip of the installer's logs on the Desktop, to send to someone who can help. Game names are in it; folder locations and your account name are not")],
		["#help-btn", tr("What this page asks, step by step, and the pages still ahead")],
		// Handheld
		["#restore-last-go", tr("Brings back your last session: its handheld, games and settings")],
		["#restore-kept-delete", tr("Deletes the games compressed in earlier sessions, freeing space on this computer")],
		["#su-mig-b", (e) => e.textContent === tr("Turn Off") ? tr("Goes back to setting up one card") : tr("Copies your games, saves and settings from another system's card, or a card backup")],
		["#su-motor-b", (e) => e.textContent === tr("Turn Off") ? tr("Sets up the handheld without a rumble motor") : tr("Asks again whether a rumble motor was added")],
		[".picks > .pick", (e) => tr("Installs ZyperOS for the {x}", { x: (e.querySelector(".pick-name > b")?.textContent || "handheld").trim() })],
		// Card and What to do
		["#cards > .card-row", tr("The card ZyperOS and your files are written to")],
		["[data-group=action] .tile", (e) => { const w = e.querySelector(":scope > b + span"); return w ? w.textContent.trim() : ""; }],
		// Add Files, Easy
		[".go[data-sx-add]", tr("Choose folders on this computer with your games, music and videos. They're sorted for you.")],
		["button[data-sx-add]:not(.go)", tr("Choose single files on this computer to add")],
		["[data-mk-add].go", tr("Choose folders on this computer with your files")],
		["button[data-mk-add]:not(.go)", tr("Choose single files on this computer to add")],
		["#basic-art", () => tr("{artKinds}, downloaded for what has none. Where there are several matches, the first is used", { artKinds: cap1(artKinds()) })],
		// Add Files, Advanced: the lists
		['input[data-tk="group"], input[data-av-ptick]', tr("Selects or clears everything in this group")],
		['input[data-av-itick], input[data-av-tick], .gt input[type=checkbox][aria-label^="Add "]', tr("Selected ones are copied to the card")],
		['[data-tk="discs"]', tr("Shows each disc of this game")],
		["#games-none-title", tr("Games for systems ZyperOS does not have")],
		["#games-left-title", tr("Files found that cannot be copied, and why")],
		['input[aria-label^="Copy "]', tr("Selected ones are copied to the card's Bios folder")],
		['button', (e) => e.textContent.trim() === tr("Find…") ? tr("Looks for this BIOS file on this computer") : ""],
		['input[aria-label^="Download "]', (e) => tr("Downloads the missing {name}", { name: name(e).toLowerCase() })],
		["#mk-art-sw, #mk-pst-sw", tr("Copies these to the card")],
		["#mk-mgo", tr("Downloads the missing artwork now")],
		["#mk-mcgo", tr("Some games matched more than one entry: choose the right ones")],
		['button', (e) => e.textContent.trim() === tr("Which files?") ? tr("Shows the files found in each folder") : e.textContent.trim() === tr("Why?") ? tr("Shows why these cannot be copied") : e.textContent.trim() === tr("Add BIOS files…") ? tr("Choose the BIOS files some systems need to start games") : ""],
		// Compression Settings
		[".src-row > .src-btn", (e) => tr("Shows the settings for {textContent}", { textContent: e.textContent.replace(/[−+].*$/, "").replace("▾", "").trim() })],
		["#compress-sw", tr("Compresses games so more fit on the card")],
		[".mk-fi", tr("What each format is, and where it plays")],
		['select[data-tk="make"]', tr("The format this game is compressed to")],
		["#keep-no", tr("Deletes the compressed copies once they're on the card")],
		["#keep-yes", tr("Keeps the compressed copies in a folder, so the next card is faster")],
		["#keep-pick", tr("Chooses the folder they're kept in")],
		["#reuse-kept", tr("Uses games compressed before and kept in the folder, rather than compressing them again")],
		// Review
		['#summary button[data-goto]', (e) => tr("Goes back to change it")],
		['#summary button[data-menu]', tr("Chooses another setting")],
		// Finished
		["#fin [data-eject]", tr("Ejects the card, so it can come out safely")],
		["#fin .fin-foot button:last-child", (e) => e.textContent.trim() === tr("Done") ? tr("Starts again, for another card") : tr("Goes back with everything still selected")],
		["#fin [data-add]", tr("Goes back to Add Files, for the same card")],
		['#fin [data-rest="removed"], #fin [data-rest="rest"], #fin [data-rest="again"]', tr("Copies the games that were not copied")],
	];
	let k = 0;
	function apply() {
		k = 0;
		const says = new Map();
		for (const [sel, tip] of TIPS) for (const e of document.querySelectorAll(sel)) {
			// (the app's own tip wins; ours is marked, so it's ours to change)
			// (the app's own tip wins: ours is the one whose words we put there)
			if ((e.dataset.tip && e.dataset.tip !== e.dataset.tipOwn) || e.title) continue;
			const t = typeof tip === "function" ? tip(e) : tip;
			if (t) says.set(e, t);
		}
		// (one that more than one line above is for has the last one's words, written once: each in turn wrote over the other)
		for (const [e, t] of says) if (e.dataset.tip !== t) { e.dataset.tip = t; e.dataset.tipOwn = t; }
	}
	apply();
	// (new elements, or new words in what is told apart by its words; a count or a time that goes on is neither)
	const news = (m) => [...m.addedNodes].some((n) => n.nodeType === 1) || !!m.target.closest("button, .pick, .tile");
	new MutationObserver((ms) => { if (!k && ms.some(news)) k = requestAnimationFrame(apply); }).observe(document.body, { subtree: true, childList: true });
})();
