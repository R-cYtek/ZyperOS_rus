CHECKS += check-padart
#| the Player 2 page's controller in pixel art is what `design/tools/genpad.py` makes: every sprite
#| of `design/pixel/pad` and the page's `res/web/play/art.js`, none stale and none that no shape
#| makes

check-padart:
	@python3 design/tools/genpad.py --check
