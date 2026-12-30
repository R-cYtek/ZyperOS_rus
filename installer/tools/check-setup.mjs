// The header is drawn before Setup opens the new step. If its animation
// rejects the easing, the footer advances but the handhelds stay hidden.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";

const ui = (name) => readFileSync(new URL("../ui/" + name, import.meta.url), "utf8");
const page = ui("app.js");
const scripts = [...ui("index.html").matchAll(/<script src="([^"]+)"/g)].map((m) => m[1]);
const motion = scripts.slice(0, scripts.indexOf("intro.js")).includes("motion.js") ? ui("motion.js") : "";
const spring = page.match(/^const REF_SPRING = .*;$/m)[0];
const header = page.match(/^function whereSay\(.*?^}/ms)[0];
const makeHeader = new Function("CSS", "document", "matchMedia", "$", [motion, spring, header, "return whereSay;"].join("\n"));

function checkHeader(css, animations, still) {
	const applied = [];
	const span = () => ({
		textContent: "",
		getBoundingClientRect: () => ({ left: 0 }),
		animate(frames, { easing }) {
			if (!animations && easing.startsWith("linear(")) throw new TypeError("Unsupported linear() easing");
			if (frames.length) applied.push(easing);
			return { cancel() {} };
		},
	});
	const box = { replaceChildren(...els) { this.children = els; this.firstElementChild = els[0]; } };
	const whereSay = makeHeader({ supports: () => css }, { createElement: span }, () => ({ matches: still }), () => box);
	for (const [job, step] of [["", "What to do"], ["Update", "Handheld"], ["Update", "Card"], ["", "What to do"]]) {
		whereSay(job, step);
		assert.equal(box.children[0].textContent, job);
		assert.equal(box.children.at(-1).textContent, step);
	}
	assert.equal(applied.length === 0, still);
	for (const easing of applied) assert.equal(easing.startsWith("linear("), css && animations);
}

checkHeader(true, true, false);
checkHeader(false, false, false);
checkHeader(true, false, false);
checkHeader(false, false, true);
console.log("check-setup: the header follows Setup with and without linear() and with reduced motion");
