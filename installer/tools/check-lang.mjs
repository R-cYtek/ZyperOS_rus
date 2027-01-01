// Every text of the installer is in every language of ui/lang/: node check-lang.mjs. A text missing or left over, a value ({name}) or an
// element lost, or a count without one of its language's forms fails; and so does a text the pages show without tr(), which no language
// has, and a page that compares what the app's own side said with a translated text. The texts are what words.mjs finds
import { readFileSync, readdirSync } from "node:fs";
import { leftOut, pageWords, readBack, saidWords } from "./words.mjs";

const UI = new URL("../ui/", import.meta.url), { words, plural } = pageWords(), said = saidWords();
const names = Object.keys(new Function("return {" + /TR_NAMES = \{([^}]*)\}/.exec(readFileSync(new URL("i18n.js", UI), "utf8"))[1] + "}")()).filter((l) => l !== "en");
const files = readdirSync(new URL("lang/", UI)).filter((f) => f.endsWith(".js")).map((f) => f.slice(0, -3));
const bad = [], say = (l, what, key) => bad.push(l + ": " + what + ": " + JSON.stringify(key));
for (const l of names) if (!files.includes(l)) bad.push(l + ": i18n.js offers it, and there is no lang/" + l + ".js");
for (const l of files) if (!names.includes(l)) bad.push(l + ": lang/" + l + ".js is not in i18n.js's TR_NAMES");

// The texts that are English in every language: a sample's names and the demo's own, and the games, jokes and achievements
const ENGLISH = new Set(["Chrono Trigger", "Final Fight", "Pok\u00e9mon: Red", "Table of contents", "Disc data track", "(demo: the log opens in Finder here)",
	"(demo: the log opens in the file manager here)", "Zyper Visits", "Achievement unlocked", "Points since the installer was opened", "Points for installs, games copied, and what Zyper gets up to. Click for your achievements."]);
const out = leftOut(), plain = new Set(out.map(([, s]) => s));
for (const [f, s] of out) if (!ENGLISH.has(s)) bad.push(f + ": shown without tr(), so in English in every language: " + JSON.stringify(s));
for (const s of ENGLISH) if (!plain.has(s)) bad.push("check-lang.mjs: ENGLISH has a text that no page shows: " + JSON.stringify(s));

for (const [f, s] of readBack(said)) bad.push(f + ": compared in this language, and it comes from src-tauri in English: " + JSON.stringify(s));

// The forms a count has in each language, for whole numbers. Said here and not asked of Intl.PluralRules alone: the installer runs on the
// language data of whatever computer it is on, and that differs (Vietnamese has "one" for 0 and 1 in newer data, only "other" in older).
// A language has here every form that one of them asks for. (The form French and Spanish have for millions is left out: "other" says those)
const FORMS = { de: "one,other", es: "one,other", fr: "one,other", it: "one,other", ja: "other", ko: "other", "pt-BR": "one,other", ru: "few,many,one,other", vi: "one,other", "zh-Hans": "other" };
const held = (s) => (s.match(/\{\w+\}|<[^>]+>/g) || []).sort().join(" ");
for (const l of files) {
	let got = null;
	new Function("trLoad", readFileSync(new URL("lang/" + l + ".js", UI), "utf8"))((lang, page, app) => { got = { lang, page, app }; });
	if (got.lang !== l) bad.push(l + ": its file loads " + got.lang);
	if (!FORMS[l]) { bad.push(l + ": check-lang.mjs has no plural forms for it (FORMS)"); continue; }
	const rules = new Intl.PluralRules(l), forms = FORMS[l].split(",");
	for (const f of new Set(Array.from({ length: 200 }, (_, n) => rules.select(n)))) if (!forms.includes(f)) bad.push(l + ": this computer's language data has a form that FORMS does not: " + f);
	for (const [keys, has] of [[words, got.page], [said, got.app]]) {
		for (const k of keys.keys()) if (!(k in has)) say(l, "no translation", k);
		for (const [k, t] of Object.entries(has)) {
			if (!keys.has(k)) { say(l, "not a text of the installer anymore", k); continue; }
			const count = keys === words && plural.has(k), all = typeof t === "string" ? [t] : Object.values(t);
			if (typeof t !== "string" && Object.keys(t).sort().join() !== forms.join()) say(l, "a count's forms are " + forms.join(", "), k);
			if (count && typeof t === "string" && t !== k) say(l, "a count has one text for every number", k);
			const fit = [held(k)];	// (a count's "one" may be for 21 too: the values of its "many")
			for (const s of all) { if (!s.trim()) say(l, "an empty text", k); else if (!fit.includes(held(s))) say(l, "its values or elements are not the English's", k); }
		}
	}
}
// The screen of a TrimUI card without its closed files sends people to a button here, by the name it has in their language (res/strings,
// boot.closed_step2). It is a picture: design/tools/genclosed.py draws it, and is run again after a change of either
const step2 = Object.fromEntries((/^\[boot\.closed_step2\]\n([^[]*)/m.exec(readFileSync(new URL("../../res/strings/boot.txt", import.meta.url), "utf8")) || ["", ""])[1]
	.split("\n").map((x) => x.split(" = ")).filter((x) => x.length === 2));
for (const l of files) {
	const name = (/^\t"Update ZyperOS": (".*"),?$/m.exec(readFileSync(new URL("lang/" + l + ".js", UI), "utf8")) || [])[1];
	if (!name || !(step2[l] || "").includes(JSON.parse(name))) bad.push(l + ": the missing-files screen (res/strings/boot.txt, boot.closed_step2) has not the button's name " + name + ": change it there, then run make genclosed");
}
// The Android app has its own texts. Its names for the same things are the installer's, in each language: the guides of zyperos.com have one
// name for both. The two sentences on its board step that send people to such a name have it too
const ANDROID = { zy_install_zyperos: "Install ZyperOS", zy_update_zyperos: "Update ZyperOS", zy_update_card: "Update Card", zy_erase_install: "Erase and install",
	zy_board_group_clone: "Clone boards", zy_board_not_sure: "Not sure", zy_motor_title: "Has a rumble motor" }, IN = { zy_need_board: "Not sure", zy_board_sub: "Clone boards" };
// Russian's own are changed with the Russian texts being proofread now; then this line goes
const LATER = { ru: ["zy_board_not_sure", "zy_motor_title", "zy_need_board"] };
const low = (s) => s.toLowerCase(), RES = new URL("../../android/app/src/main/res/", import.meta.url);
for (const l of ["en", ...files]) {
	const dir = { en: "values", "pt-BR": "values-pt-rBR", "zh-Hans": "values-zh-rCN" }[l] || "values-" + l;
	const app = Object.fromEntries([...readFileSync(new URL(dir + "/zyper_strings.xml", RES), "utf8").matchAll(/<string name="(\w+)">([^<]*)</g)].map((m) => [m[1], m[2].replace(/\\(.)/g, "$1")]));
	const own = l === "en" ? (k) => k : (k) => JSON.parse((new RegExp("^\\t" + JSON.stringify(k) + ": (\".*\"),?$", "m").exec(readFileSync(new URL("lang/" + l + ".js", UI), "utf8")) || [, '""'])[1]);
	for (const [id, k] of [...Object.entries(ANDROID), ...Object.entries(IN)]) {
		const want = own(k), has = app[id] || "", same = id in IN ? low(has).includes(low(want)) : low(has) === low(want), later = (LATER[l] || []).includes(id);
		if (want && !same && !later) bad.push(l + ": the Android app's " + id + " is not the installer's " + JSON.stringify(want) + ": " + JSON.stringify(has));
		if (same && later && !(id in IN)) bad.push("check-lang.mjs: LATER has " + id + " of " + l + ", and it is the installer's now: take it out");
	}
}
if (bad.length) { console.error(bad.slice(0, 60).join("\n") + (bad.length > 60 ? "\n… " + (bad.length - 60) + " more" : "")); process.exit(1); }
console.log("check-lang: " + words.size + " texts of the pages and " + said.size + " of the app's own are in " + files.join(", "));
