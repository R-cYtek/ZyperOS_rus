// A sampled curve goes to both CSS and Element.animate(). Some web
// views reject linear() in one or both parsers. Ask both once, before
// the intro or any page, so an invalid easing cannot stop a redraw.
const sampledEase = (() => {
	const sample = "linear(0, 0.5 50%, 1)";
	const glide = () => "cubic-bezier(.22, .9, .25, 1)";
	if (!CSS.supports("animation-timing-function", sample)) return glide;
	try {
		document.createElement("span").animate([], { easing: sample }).cancel();
	} catch (error) {
		if (!(error instanceof TypeError) && error.name !== "SyntaxError") throw error;
		return glide;
	}
	return (points) => "linear(" + points + ")";
})();

// His walking or running picture once he has covered `cells` of ground (a cell: one of his pictures' own): a walk's step
// is 12 cells in 12 pictures, a gallop's 26.1 in 8 (src/zyperbody.c). null: a pose that doesn't travel, or creeps
function zyStep(pose, cells) {
	if (/^(run|pose-runcarry|dash-\w+)$/.test(pose)) return Math.floor(Math.abs(cells) / 26.1 * 8) % 8;
	return /^(walk|prance|sniff|carry-\w+)$/.test(pose) ? Math.floor(Math.abs(cells)) % 12 : null;
}
