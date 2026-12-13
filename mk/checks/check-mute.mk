CHECKS += check-mute
#| the Brick's mute switch (#482), its FN switch on Mute, on the host, forced down and up
#| (`ZYPEROS_FN_SWITCH=on`, `--device brick`), both themes: the log says "brick: mute switch on" or
#| "off" once, the top bar's corner has the crossed speaker only muted, and the volume bar writes
#| Muted where its steps were; a profile with no switch says and shows nothing; the switch down on
#| another job (Night Mode) and the Smart Pro's down on its own (Nothing) mute nothing, and the log
#| says the job held (builds the host launcher; skips without SDL2)
check-mute:
	@if pkg-config --exists sdl2 SDL2_ttf SDL2_image; then \
		$(MAKE) --no-print-directory native || exit 1; \
	fi
	@python3 tools/mute-shot-check.py
