CHECKS += check-vidkeys
#@ slots: 1
#| A video's own keys (src/video_player.h) on the real launcher in desk mode's dummy window, against a stand-in daemon
#| (`ZYPEROS_MP4_SOCKET`): L2 and R2 held wind it at 4x, 8x, 16x and 32x and let go it plays on, Left and Right on a film
#| that stands are seconds, and Loop's Section is set in Details, refused when shorter than a second, and goes round, with VHS
#| Effect on and off. Every wait is for an event
.PHONY: check-vidkeys
check-vidkeys: native
	@python3 tools/vidkeys-walk.py
