CHECKS += check-axp2202-full-soc
#@ handhelds
#| a full battery reads 100% on the handhelds with an AXP2202 (TrimUI's). Its gauge counts to the
#| top voltage of the model in the device tree, and the charger stops at `pmu_init_chgvol`: each
#| board tree's own values say what the gauge reads at the end of a charge, and a tree where that
#| is under 100 names it in `pmu_bat_full_soc`, the others name none. The Smart Pro S's model,
#| TrimUI's, ends at 4.30 V and its charge at 4.2 V, 88% there: it stayed at 88% on the charger.
#| Then plastron's `make battery-level-check`: the BSP driver's own functions with the Smart Pro
#| S's kernel patch 0012 on them, run on a unit's battery log: 100% and Full on the charger at 4.2
#| V, still 100% as the cable comes out, no fall of 10% in the first minutes after a charge, no
#| step back, empty still 0, a wrong gauge still reset at a start, and a tree with no line as the
#| BSP has it. Host Python and cc, no device

# A full battery at 100% (plastron/scripts/axp2202-full-soc-check.py, board/smartpros/battery-level-check.c)
check-axp2202-full-soc:
	@python3 -I plastron/scripts/axp2202-full-soc-check.py
	@$(MAKE) --no-print-directory -C plastron battery-level-check
