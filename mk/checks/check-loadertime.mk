CHECKS += check-loadertime
#| what a log pack says about the time before the kernel: the RG35XX SP's line (`src/device/startmarks.h`,
#| run) is the one plastron's `sincereset` writes on the TrimUI handhelds; the Brick's start script prints
#| U-Boot's own times from a made-up device tree, for the Smart Pro S's script too, and what a made-up
#| Smart Pro card holds of the saved DX delays (none, this boot loader's and in use, another's, not a
#| record, a card that does not read), both only after ZyperOS's first frame; and a start with every record
#| U-Boot has room for is in the log pack's report (`src/hwreport.c`) to its last line
check-loadertime:
	@sh tools/loadertime-check.sh
