CHECKS += check-spl-start
#| the committed boot loaders of the Brick and the Brick Pro, the Smart Pro and the RG35XX SP started on
#| this computer (`tools/spl-start.c`): the first stage's own machine code run on a made-up handheld (its
#| SRAM, DRAM, SD card, power chip and serial port) from a freshly written card until it hands over to
#| the trusted firmware with U-Boot in memory as on the card, twice in a row, on three kinds of DRAM;
#| none of them starting where one lane of the DRAM is wrong at every delay; 1.1.3-rc.2's first stage for the Smart Pro, which did not start on a real one, failing on all three,
#| and a card with half of U-Boot failing too. It comes before a start on a real unit from a freshly
#| written card, never in its place, and does not run the Smart Pro S's (`check-smartpros-boot` reads it)
#@ handhelds
.PHONY: check-spl-start
check-spl-start:
	@sh tools/spl-start-check.sh
