CHECKS += check-measure-start
#@ handhelds
#| the TrimUI Smart Pro S's power chip at a start (plastron's `make measure-start-check`): the BSP
#| driver's whole set-up of the AXP2202 with kernel patches 0013 and 0014 on it, run on a chip of
#| 256 registers with the numbers of the board's own device tree, from each state of the
#| measurements that a start can find and on both sides of the driver's own branch for a gauge over
#| 60%. The charge current and the chip's temperature are measured after it, as TrimUI's boot0 has
#| them (off, battery.log said one old number for days); the charge's voltage (4.2 V), its currents
#| (128, 1000 and 128 mA) and the thermistor's limits are the tree's; the thermistor's own
#| measurement and every other register stay as they were. The battery's and the USB driver's
#| temperature come through one pair of data registers and one select, so each is read while the
#| other runs, at each moment of it, and each has its own number (0014, one lock). Host cc, no
#| device

# The Smart Pro S's power chip at a start (plastron/buildroot/board/smartpros/measure-start-check.c)
check-measure-start:
	@$(MAKE) --no-print-directory -C plastron measure-start-check
