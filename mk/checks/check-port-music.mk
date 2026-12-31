CHECKS += check-port-music
#@ slots: 1
#| MP4 and Quick Settings over an ordinary port and a game. Synthetic launcher requests, shared
#| output and fallback, queue changes through Continue, and return to the port shelf.
check-port-music: native
	@python3 tools/pico8-mp4-check.py --ordinary
