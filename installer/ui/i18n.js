// The installer's words in ZyperOS's languages. Loaded first: every other script says its words with these.
// A text's key is its English, as on the Board (portal/src/i18n.js): tr("Choose a card"). {name} is a value put in. A key with no translation
// shows in English, so in English a text is its key and nothing is looked up.
"use strict";
const I18N = { lang: "en", words: null, rules: null, said: [] };
const trFill = (s, v) => (v ? s.replace(/\{(\w+)\}/g, (m, k) => (k in v ? String(v[k]) : m)) : s);
function tr(key, v) {
	const t = I18N.words && I18N.words[key];
	return trFill(typeof t === "string" && t ? t : key, v);
}
// A count: English's text for one and for any other number. Its key is the second; a language has a text for each of its own forms
// ({ "one": ..., "few": ..., "other": ... }, Intl.PluralRules' names)
function trn(n, one, many, v) {
	const t = I18N.words && I18N.words[many];
	if (!t) return trFill(n === 1 ? one : many, v);
	return trFill(typeof t === "string" ? t : t[I18N.rules.select(Number(n) || 0)] || t.other || many, v);
}
// index.html's own words: the text and the spoken names of each element marked data-tr
function trPage(root = document) {
	if (!I18N.words) return;
	// (the style sheets' few)
	for (const [k, t] of [["disc", tr("Disc") + " "], ["file", tr("File")], ["fix", tr("Show how to fix it…")], ["no-hive", tr("For .hive games. None selected.")], ["options", tr("Click for options")]]) document.documentElement.style.setProperty("--say-" + k, JSON.stringify(t));
	for (const e of root.querySelectorAll("[data-tr]")) {
		for (const n of e.childNodes) if (n.nodeType === 3 && n.data.trim()) n.data = n.data.replace(/\S[\s\S]*\S|\S/, (t) => tr(t.replace(/\s+/g, " ")));
		for (const a of ["title", "aria-label", "placeholder", "alt", "data-l"]) if (e.getAttribute(a)) e.setAttribute(a, tr(e.getAttribute(a)));
	}
}
// A sentence with elements in it (a button's name, a bold word), as a list for append(): trKids("Click {b} below.", { b: chip("Open") })
function trKids(key, kids) {
	return tr(key).split(/(\{\w+\})/).filter(Boolean).map((p) => (/^\{\w+\}$/.test(p) && p.slice(1, -1) in kids ? kids[p.slice(1, -1)] : p));
}
// "PICO-8 and PortMaster", "a, b and c"
const trAnd = (l) => (l.length < 2 ? l.join("") : tr("{list} and {last}", { list: l.slice(0, -1).join(", "), last: l[l.length - 1] }));
// What the app's own side (src-tauri) says: written in English there, and read back here by its key, as the Board does with the words it stores.
// I18N.said lists those keys; each is a pattern, the one with the most fixed words tried first. Anything else stays as it came
let trPatterns = null;
function trSaid(text) {
	if (!I18N.words || !text) return text;
	if (typeof I18N.words[text] === "string") return I18N.words[text];
	trPatterns = trPatterns || I18N.said.map((key) => {
		const names = [], parts = key.split(/(\{\w+\})/), fixed = parts.filter((p) => !/^\{\w+\}$/.test(p)).join("").length;
		const re = parts.map((p) => { const m = p.match(/^\{(\w+)\}$/); if (!m) return p.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"); names.push(m[1]); return "([\\s\\S]+?)"; }).join("");
		return { key, names, fixed, re: new RegExp("^" + re + "$") };
	}).sort((a, b) => b.fixed - a.fixed);
	for (const p of trPatterns) {
		const m = text.match(p.re);
		if (m) return tr(p.key, Object.fromEntries(p.names.map((n, i) => [n, trSaid(m[i + 1])])));
	}
	return text;
}
