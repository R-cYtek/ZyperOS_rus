// The installer's words in ZyperOS's languages. Loaded first: every other script says its words with these.
// A text's key is its English, as on the Board (portal/src/i18n.js): tr("Choose a card"). {name} is a value put in. A key with no translation
// shows in English, so in English a text is its key and nothing is looked up. Two uses of one English word that another language has two
// words for say which after ||, never shown: tr("Light") a theme, tr("Light||quality") a video's.
"use strict";
const I18N = { lang: "en", words: null, rules: null, said: [], joins: [] };
const trFill = (s, v) => (v ? trJoin(s.replace(/\{(\w+)\}/g, (m, k) => (k in v ? String(v[k]) : m))) : s);
// (two words a language writes as one, where a value met the text: Spanish's "de" and "el R36S" are "del R36S")
const trJoin = (s) => I18N.joins.reduce((t, [re, to]) => t.replace(re, to), s);
function tr(key, v) {
	let t = I18N.words && I18N.words[key];
	if (t && typeof t === "object") t = t.other;	// (also a count's text: trn)
	return trFill(typeof t === "string" && t ? t : key.replace(/\|\|.*$/, ""), v);
}
// A count: English's text for one and for any other number. Its key is the second; a language has a text for each of its own forms
// ({ "one": ..., "few": ..., "other": ... }, Intl.PluralRules' names)
function trn(n, one, many, v) {
	const t = I18N.words && I18N.words[many], own = I18N.words && I18N.words[one];
	// (one that holds other values, "“{name}”" beside "{n} games", is a text of its own: a language may have no form for one, or use it for 21)
	if (n === 1 && typeof own === "string") return trFill(own, v);
	if (!t) return trFill(n === 1 ? one : many, v);
	return trFill(typeof t === "string" ? t : t[I18N.rules.select(Number(n) || 0)] || t.other || many, v);
}
// The languages there are (ui/lang/), as the handheld has them; the page's is the one chosen in Settings, or this computer's.
// Its file, no other, is read here, before every other script: lang/es.js calls trLoad. English reads none
const TR_NAMES = { en: "English", "zh-Hans": "简体中文", es: "Español", "pt-BR": "Português (Brasil)", fr: "Français", de: "Deutsch", ja: "日本語", it: "Italiano", vi: "Tiếng Việt", ko: "한국어", ru: "Русский" }, TR_LANGS = Object.keys(TR_NAMES);
const trPick = (wanted) => {
	for (const w of wanted) {
		const l = String(w || "").toLowerCase(), all = TR_LANGS.map((x) => x.toLowerCase());
		// (zh-CN is zh-Hans's; pt-PT is nearer to pt-BR than to English)
		const at = all.indexOf(l) >= 0 ? all.indexOf(l) : all.findIndex((x) => x.split("-")[0] === l.split("-")[0]);
		if (at >= 0) return TR_LANGS[at];
	}
	return "en";
};
// `words`: the pages' texts; `said`: what the app's own side says (trSaid)
function trLoad(lang, words, said, joins = []) {
	Object.assign(I18N, { lang, words: { ...said, ...words }, rules: new Intl.PluralRules(lang), said: Object.keys(said), joins });
}
{
	let kept = null;
	try { kept = localStorage.getItem("zyperos-installer.lang"); } catch { /* (no storage: this computer's) */ }
	const lang = trPick(TR_LANGS.includes(kept) ? [kept] : typeof navigator === "object" ? navigator.languages || [navigator.language] : []);
	if (lang !== "en") { document.documentElement.lang = lang; document.write('<script src="lang/' + lang + '.js"></scr' + "ipt>"); }
}
// index.html's own words: the text and the spoken names of each element marked data-tr (data-tr="column": its text's key is "Saves||column")
function trPage(root = document) {
	if (!I18N.words) return;
	// (the style sheets' few)
	for (const [k, t] of [["disc", tr("Disc") + " "], ["file", tr("File")], ["fix", tr("Show how to fix it…")], ["no-hive", tr("For .hive games. None selected.")], ["options", tr("Click for options")]]) document.documentElement.style.setProperty("--say-" + k, JSON.stringify(t));
	for (const e of root.querySelectorAll("[data-tr]")) {
		for (const n of e.childNodes) if (n.nodeType === 3 && n.data.trim()) n.data = n.data.replace(/\S[\s\S]*\S|\S/, (t) => tr(t.replace(/\s+/g, " ") + (e.dataset.tr ? "||" + e.dataset.tr : "")));
		for (const a of ["title", "aria-label", "placeholder", "alt", "data-l"]) if (e.getAttribute(a)) e.setAttribute(a, tr(e.getAttribute(a)));
	}
}
// A sentence with elements in it (a button's name, a bold word), as a list for append(): trKids("Click {b} below.", { b: chip("Open") })
function trKids(key, kids) {
	return tr(key).split(/(\{\w+\})/).filter(Boolean).map((p) => (/^\{\w+\}$/.test(p) && p.slice(1, -1) in kids ? kids[p.slice(1, -1)] : p));
}
// A name inside a sentence: small letters, but a German noun keeps its capital
const trLow = (t) => (I18N.lang === "de" ? t : t.toLowerCase());
// "a, b, c", as the language separates a list
const trList = (l) => l.join(/^(zh|ja)/.test(I18N.lang) ? "、" : ", ");
// "PICO-8 and PortMaster", "a, b and c"
function trAnd(l) {
	if (l.length < 2) return l.join("");
	const last = String(l[l.length - 1]), s = tr("{list} and {last}", { list: trList(l.slice(0, -1)), last });
	// (Spanish's "y" is "e" before the sound i: "videos e imágenes", but "y hielo")
	return I18N.lang === "es" && /^h?[ií](?![aeo])/i.test(last) ? s.slice(0, -last.length - 2) + "e " + last : s;
}
// Whether a text on the page is, or holds, what the key says in this language, its values aside: for code that looks for a control by its words
const trHas = (text, key) => { const part = tr(key).split(/\{\w+\}/).sort((a, b) => b.length - a.length)[0].trim(); return !!part && String(text).includes(part); };
// What the app's own side (src-tauri) says: written in English there, and read back here by its key, as the Board does with the words it stores.
// I18N.said lists those keys; each is a pattern, the one with the most fixed words tried first. Anything else stays as it came
let trPatterns = null;
// "the R36S", as the app's side puts a handheld in a sentence: only a handheld's own name, never a game's ("The Legend of ...")
function trDevice(said) {
	const [, the, name] = said.match(/^([Tt]he) (.+)$/) || [];
	if (!name || typeof DEVICES === "undefined" || !DEVICES.some((d) => d.name === name)) return "";
	const t = tr("the {device}", { device: name });
	return the === "The" ? t[0].toUpperCase() + t.slice(1) : t;
}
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
		if (m) return tr(p.key, Object.fromEntries(p.names.map((n, i) => [n, trDevice(m[i + 1]) || trSaid(m[i + 1])])));
	}
	return text;
}
