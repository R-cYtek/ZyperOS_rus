CHECKS += check-measure-start
#@ handhelds
#| the TrimUI Smart Pro S's power chip at a start (plastron's `make measure-start-check`): the BSP
#| driver's whole set-up of the AXP2202 with kernel patches 0013 to 0016 on it, run on a chip of 256
#| registers with the numbers of the board's own device tree, from each state of the measurements
#| that a start can find and on both sides of the driver's own branch for a gauge over 60%. The
#| charge current and the chip's temperature are measured after it, as TrimUI's boot0 has them (off,
#| battery.log said one old number for days). A thermistor's pin that is found measured, as after a
#| loss of all power, and is open or on ground gets the state TrimUI's U-Boot leaves (`ntc_status` 0
#| in the tree): not measured, and a fixed 25.4 C for the limits, as a unit with none fitted would
#| not charge. A thermistor from -15 to 80 C stays measured and watched, and a read that fails, two
#| readings that do not agree, a converter that has not run yet, a chip with no battery, TrimUI's
#| own state and a tree without that line change nothing. The log has one line with the numbers and
#| what was done. The battery's temp file has a number only where the thermistor is measured, and
#| none where it is off, where it said the 25.4 C. The charge's voltage (4.2 V), its currents (128,
#| 1000 and 128 mA) and the thermistor's limits are the tree's, and every other register stays as it
#| was. The battery's and the USB driver's temperature come through one pair of data registers and
#| one select, so each is read while the other runs, at each moment of it, and the USB driver's at
#| each moment of the look at the pin: each has its own number, and no thermistor is turned off by
#| the other's (0014, one lock). Host cc, no device

# The Smart Pro S's power chip at a start (plastron/buildroot/board/smartpros/measure-start-check.c)
check-measure-start:
	@$(MAKE) --no-print-directory -C plastron measure-start-check
