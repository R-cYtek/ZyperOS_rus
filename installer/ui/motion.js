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
