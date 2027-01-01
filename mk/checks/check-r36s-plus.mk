CHECKS += check-r36s-plus
#@ handhelds
#| the R36S Plus on the R36S's card: overlays/panel-plus.dtbo is dtc's build of its .dts and holds
#| the 720x720 ST7703's lines as its stock trees have them (mode, lanes, the 19 init commands with
#| their waits in hex), written out by hand in the check, with its size 72 x 72 mm, not the trees'
#| 153 x 85. The card carries it. The R36S boot scripts select the correct handheld for every
#| installer board in config/family-boards. A clone uses its own overlay even with stale settings.
#| On a genuine board, an explicit handheld takes precedence over the Plus or RGB20S panel and
#| the R36XX board overlay. The check also verifies a commented example in r36s-boot.txt for each
#| linked profile. Host Python and dtc, no device

# The R36S Plus's board files (plastron/scripts/r36s-plus-check.py)
check-r36s-plus:
	@python3 -I plastron/scripts/r36s-plus-check.py
