// The installer's texts, as the keys its translations are kept under (ui/i18n.js): the pages' from ui/*.js and ui/index.html ("words"),
// and what the app's own side says, from src-tauri/src/*.rs ("said"). node installer/tools/words.mjs prints them as JSON.
import { readFileSync, readdirSync } from "node:fs";
const ROOT = new URL("..", import.meta.url);
const read = (p) => readFileSync(new URL(p, ROOT), "utf8");

// A script cut into its strings, templates, comments, regexes and the rest: [kind, text, value]
const end = (s, j, from) => { if (j >= s.length) throw new Error("not closed: " + s.slice(from, from + 60)); return true; };
function tokens(s, rust) {
	const out = []; let i = 0, last = "";
	const push = (k, t, v) => { out.push([k, t, v]); if (k !== "ws") last = /^[+-]$/.test(t) && last === t ? ")" : t; };
	while (i < s.length) {
		const c = s[i], two = s.slice(i, i + 2);
		if (/\s/.test(c)) { const m = /^\s+/.exec(s.slice(i, i + 400))[0]; push("ws", m); i += m.length; continue; }
		if (two === "//") { const e = s.indexOf("\n", i); i = e < 0 ? s.length : e; continue; }
		if (two === "/*") { i = s.indexOf("*/", i) + 2; continue; }
		if (rust && /^b?r#*"/.test(s.slice(i, i + 8))) { const m = /^b?r(#*)"/.exec(s.slice(i, i + 8)), e = s.indexOf('"' + m[1], i + m[0].length); push("str", '"', m[0][0] === "b" ? null : s.slice(i + m[0].length, e)); i = e + 1 + m[1].length; continue; }
		if (rust && c === "'") { const m = /^'(\\u\{\w+\}|\\x..|\\.|[^\\'])'/u.exec(s.slice(i, i + 14)); if (m) { push("chr", m[0]); i += m[0].length; } else { push("p", c); i++; } continue; }
		if (c === '"' || c === "'") {
			let j = i + 1; while (end(s, j, i) && s[j] !== c) j += s[j] === "\\" ? 2 : 1;
			const raw = s.slice(i + 1, j), byte = rust && last === "b";
			const v = raw.replace(/\\(\r?\n\s*|u\{(\w+)\}|u(\w{4})|x(\w\w)|[\s\S])/g, (m, e, a, b, h) => a || b || h ? String.fromCodePoint(parseInt(a || b || h, 16)) : /^\r?\n/.test(e) ? "" : { n: "\n", t: "\t", r: "\r", 0: "\0" }[e] ?? e);
			push("str", '"', byte ? null : v); i = j + 1; continue;
		}
		if (!rust && c === "`") { const [parts, e] = template(s, i + 1); push("tpl", "`", parts); i = e; continue; }
		if (!rust && c === "/" && !/^[\w$)\]"`}]$/.test(last.slice(-1) || "(") || (!rust && c === "/" && /^(return|typeof|case)$/.test(last))) {
			let j = i + 1, set = false; while (end(s, j, i) && (s[j] !== "/" || set)) { if (s[j] === "\\") j++; else if (s[j] === "[") set = true; else if (s[j] === "]") set = false; j++; }
			j++; while (/^[a-z]$/.test(s[j])) j++; push("re", "/", s.slice(i, j)); i = j; continue;
		}
		const w = /^[\w$]+/.exec(s.slice(i, i + 200)); if (w) { push("id", w[0]); i += w[0].length; continue; }
		push("p", c); i++;
	}
	return out.filter((t) => t[0] !== "ws");
}
// the code inside a template's ${ }, each as its own tokens
function template(s, i) {
	const parts = [];
	for (;;) {
		if (s[i] === "\\") { i += 2; continue; }
		if (s[i] === "`") return [parts, i + 1];
		if (s[i] === "$" && s[i + 1] === "{") {
			let j = i + 2, d = 1;
			while (d) {
				const c = s[j];
				if (c === "`") { j = template(s, j + 1)[1]; continue; }
				if (c === '"' || c === "'") { j++; while (s[j] !== c) j += s[j] === "\\" ? 2 : 1; j++; continue; }
				if (c === "{") d++; else if (c === "}") d--;
				j++;
			}
			parts.push(s.slice(i + 2, j - 1)); i = j; continue;
		}
		i++;
	}
}
// The arguments of the call whose "(" is at `at`: each a list of tokens
function args(t, at) {
	const out = [[]]; let d = 0;
	for (let i = at; i < t.length; i++) {
		const [k, x] = t[i];
		if (k === "p" && "([{".includes(x)) { if (d++) out.at(-1).push(t[i]); continue; }
		if (k === "p" && ")]}".includes(x)) { if (!--d) return out; out.at(-1).push(t[i]); continue; }
		if (k === "p" && x === "," && d === 1) { out.push([]); continue; }
		out.at(-1).push(t[i]);
	}
	return out;
}
// The texts one argument can be: a string, a choice between strings, or a string and a word chosen beside it ("{n} " + one)
const texts = (a) => a && a.length === 1 && a[0][0] === "str" ? [a[0][2]] : a && a.some((x) => x[1] === "?") ? a.filter((x, i) => x[0] === "str" && /^[?:]$/.test((a[i - 1] || [])[1]) && !(a[i + 1] && !/^[:?]$/.test(a[i + 1][1]))).map((x) => x[2]) : [];

// (the values a text holds: a count's "one" with others than its "many" is a text of its own, i18n.js's trn)
const held = (s) => (s.match(/\{\w+\}/g) || []).sort().join();

export function pageWords(files = readdirSync(new URL("ui/", ROOT)).filter((f) => f.endsWith(".js"))) {
	const words = new Map(), plural = new Map(), where = (k, f) => { if (!words.has(k)) words.set(k, f); };
	const walk = (src, f) => {
		const t = tokens(src);
		t.forEach(([k, x, v], i) => {
			if (k === "tpl") return v.forEach((p) => walk(p, f));
			if (k !== "id" || (t[i + 1] || [])[1] !== "(" || (t[i - 1] || [])[1] === "function") return;
			const a = () => args(t, i + 1);
			if (x === "tr" || x === "trKids") texts(a()[0]).forEach((s) => where(s, f));
			else if (x === "trn") { const [, one, many] = a(); texts(many).forEach((s) => { where(s, f); plural.set(s, texts(one)[0]); if (texts(one)[0] && held(s) !== held(texts(one)[0])) where(texts(one)[0], f); }); }
			// a page's own count of things: many(n, "game"), unit(n, "file", "files")
			else if ((x === "many" && f === "migration.js") || (x === "unit" && f === "addfiles.js")) { const [, one, more] = a(); texts(one).forEach((s) => { const m = texts(more)[0] || s + "s", key = "{n} " + m; where(key, f); plural.set(key, "{n} " + s); }); }
		});
	};
	for (const f of files) walk(read("ui/" + f), f);
	const html = read("ui/index.html"), NAMED = { amp: "&", lt: "<", gt: ">", quot: '"', nbsp: "\u00a0" };
	// in one pass, as a browser does: what one gives is not read again (&amp;lt; is the text &lt;)
	const un = (s) => s.replace(/&(?:#(\d+)|(amp|lt|gt|quot|nbsp));/g, (m, n, name) => name ? NAMED[name] : String.fromCodePoint(n));
	for (const m of html.matchAll(/<([\w-]+) data-tr(?:="([^"]*)")?((?:\s+[\w-]+(?:="[^"]*")?)*)\s*\/?>/g)) {
		for (const a of m[3].matchAll(/\s(title|aria-label|placeholder|alt|data-l)="([^"]+)"/g)) where(un(a[2]), "index.html");
		if (/^(input|img)$/.test(m[1])) continue;
		// its own text: what is not inside another element
		let i = m.index + m[0].length, d = 0;
		while (i < html.length) {
			if (html.startsWith("<!--", i)) { i = html.indexOf("-->", i) + 3; continue; }
			if (html[i] === "<") { const g = /^<(\/?)([\w-]+)[^>]*?(\/?)>/.exec(html.slice(i, i + 3000)); if (g[1] && !d) break; if (g[1]) d--; else if (!g[3] && !/^(img|br|input|meta|link|path|circle|rect|hr)$/.test(g[2])) d++; i += g[0].length; continue; }
			let j = html.indexOf("<", i); const s = un(html.slice(i, j)).replace(/[ \t\r\n]+/g, " ").trim(); if (s && !d) where(s + (m[2] ? "||" + m[2] : ""), "index.html"); i = j;
		}
	}
	return { words, plural };
}

// What the app's own side can say: its strings that are sentences or the start of one, outside its tests and its log
export function saidWords(files = readdirSync(new URL("src-tauri/src/", ROOT)).filter((f) => f.endsWith(".rs") && !/^(behindtest|realcard)\./.test(f))) {
	const said = new Map();
	for (const f of files) {
		let t = tokens(read("src-tauri/src/" + f), true);
		// tests: what #[cfg(test)] stands before, up to its closing brace or semicolon
		const keep = []; for (let i = 0; i < t.length; i++) {
			if (t[i][1] === "#" && t.slice(i, i + 7).map((x) => x[1]).join("") === "#[cfg(test)]") {
				let d = 0; for (i += 7; i < t.length; i++) { const x = t[i][0] === "p" ? t[i][1] : ""; if ("([{".includes(x) && x) d++; else if (")]}".includes(x) && x) { d--; if (!d && x === "}") break; } else if (x === ";" && !d) break; }
				continue;
			}
			keep.push(t[i]);
		}
		t = keep;
		const stack = [];
		t.forEach(([k, x, v], i) => {
			if (k === "p" && "([{".includes(x)) return stack.push((t[i - 1] || [])[1] === "!" ? (t[i - 2] || [])[1] + "!" : (t[i - 1] || [])[0] === "id" ? t[i - 1][1] : x);
			if (k === "p" && ")]}".includes(x)) return stack.pop();
			if (k !== "str" || v == null) return;
			// (what it shows itself: say.rs)
			if (/^(say|say_name)$/.test(stack.at(-1)) && (t[i - 1] || [])[1] === "(") { said.set(v, f); return; }
			if (stack.some((s) => /^(assert|debug_assert|osstr|osascript|powershell|eprintln|println|panic|unreachable|log|line|note|expect|cfg|serde|derive|cfg_attr|info|warn|arg|args|env|var|join|var_os|log_line|say_log)\w*!?$/.test(s))) return;
			// a sentence: a capital, a space and three words; or the start of one that goes on
			const key = v.replace(/\{\{/g, "\u0001").replace(/\}\}/g, "\u0002").replace(/\{(\w*)(:[^}]*)?\}/g, (m, n) => "{" + n + "}");
			let n = 0; const key2 = key.replace(/\{\}/g, () => "{" + ++n + "}").replace(/\u0001/g, "{").replace(/\u0002/g, "}");
			// (a reason it gives, and what a BIOS is for, begin small)
			const small = /^(games|bios|art|artwork|closed|convert|device|esmedia|main|migsource)\.rs$/.test(f) && /^[a-z]+ .*[a-z{]/.test(key2) && (/[a-z]+ [a-z]+ [a-z{]/.test(key2) || /^(must|may)$/.test(stack.at(-1)));
			if (!small && !/^(\{\w+\}|["“‘]|[A-Z])/.test(key2) || !/[a-z]{2,} [a-z{“"]|[A-Z][a-z]+ [a-z{“]/.test(key2) || /^[\w./-]+$/.test(key2) || /[<>=;|]|\\|\n|errAuthorization|^AuthorizationCopy|^(Resource busy|Operation not permitted)$/.test(key2) || key2.replace(/\{\w+\}/g, "").replace(/[^A-Za-z]/g, "").length < 6) return;
			if (!said.has(key2)) said.set(key2, f);
		});
	}
	return said;
}
if (process.argv[1] && import.meta.url.endsWith(process.argv[1].split("/").pop())) {
	const { words, plural } = pageWords();
	console.log(JSON.stringify({ words: Object.fromEntries(words), plural: Object.fromEntries(plural), said: Object.fromEntries(saidWords()) }, null, 1));
}
