CHECKS += check-putdown-walk
#| the screensaver ending by itself in the launcher's own loop: the real launcher in desk mode's
#| dummy window as the R36S, the screensaver at 3 s, its gauge fallen to 15% and then its chip at
#| 90 C while it plays. It ends once, the home is lit, a hot chip is said on it, and it comes again
#| only after a press. And on a home left still, whose memory runs slow, Game Videos has it at full,
#| the clock leaves it, and the dark after either has it slow. A volume key held over the clock
#| changes the memory's clock once, and once more when it is let go

check-putdown-walk: native
	@python3 tools/putdown-walk-check.py
