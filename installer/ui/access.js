// macOS can refuse this app the SD card itself, whatever the password: Files & Folders in its Privacy & Security settings.
// The card's opening says so in words of its own (device.rs, not_opened); wherever it does, this box is shown, and its
// button opens the steps to allow it
(() => {
	const BLOCKED = tr("macOS is blocking the SD card");
	// (as it comes, and as a page that has put it in this language says it)
	const SAID = "macOS is blocking the SD card. Nothing was written to the card.";
	let win = null;
	function open1(retry) {
		if (win) return;
		const b = (s) => h("strong", { text: s }), chip = (s) => h("span", { class: "btn-ref", text: s }), li = (...x) => h("li", {}, ...x), back = document.activeElement;
		const esc = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopImmediatePropagation(); shut(); } };
		const shut = () => { if (!win) return; const x = win; win = null; removeEventListener("keydown", esc, true); x.classList.remove("on"); x.inert = true; setTimeout(() => x.remove(), 220); if (back && back.isConnected) back.focus({ preventScroll: true }); };
		const err = h("p", { class: "acc-err", role: "alert" });
		const set = h("button", { type: "button", class: "go", text: tr("Open Settings…") }), again = h("button", { type: "button", class: "mk-px-alt", text: tr("Try Again") });
		// (once Settings is open, the next thing to click is Try Again)
		set.onclick = () => { sfx("tap"); invoke("open_card_settings").then(() => { set.className = "mk-px-alt"; again.className = "go"; err.textContent = ""; }, (e) => { err.textContent = String(e); }); };
		again.onclick = () => { sfx("tap"); shut(); retry(); };
		win = h("div", { class: "mk-px acc-win" }, h("div", { class: "mk-px-card", role: "dialog", "aria-modal": "true", "aria-label": tr("Allow the SD card") },
			h("div", { class: "mk-px-top" }, h("span", { class: "mk-pxz-home" }), h("h3", { text: tr("Allow the SD card") }), h("span", { class: "mk-px-of" }), h("button", { type: "button", class: "s-nav mk-px-x", title: tr("Close (Esc)"), "aria-label": tr("Close"), text: "×", onclick: () => { sfx("tap"); shut(); } })),
			h("div", { class: "mk-px-body" }, h("p", { class: "mk-px-what", text: BLOCKED }),
				h("ol", { class: "acc-steps" }, li(...trKids("Click {button} below.", { button: chip(tr("Open Settings…")) })), li(...trKids("In System Settings, click {privacy}, then {files}.", { privacy: b(tr("Privacy & Security")), files: b(tr("Files & Folders")) })),
					li(...trKids("Under {app}, turn on {volumes}. If macOS asks, click {quit}.", { app: b("ZyperOS Installer"), volumes: b(tr("Removable Volumes")), quit: b(tr("Quit & Reopen")) })), li(...trKids("Come back here and click {button}.", { button: chip(tr("Try Again")) }))), err,
				h("div", { class: "mk-px-foot" }, h("span"), again, set))));
		win.addEventListener("click", (e) => { if (e.target === win) shut(); });
		addEventListener("keydown", esc, true);
		document.body.append(win); void win.offsetHeight; win.classList.add("on"); set.focus();
	}
	// what was said, as this box when it is macOS that refused; null when it is anything else. `retry` opens the card again
	window.zAccessHow = open1;
	window.zAccess = (said, retry) => {
		if (![SAID, trSaid(SAID)].some((s) => String(said || "").startsWith(s))) return null;
		const box = window.zProblemBox("page");
		box.say("stop", BLOCKED, tr("Nothing was written to the card."), 1, { go: tr("Fix It…"), run: () => open1(retry) });
		return box;
	};
})();
