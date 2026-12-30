CHECKS += check-fan-steps
#| the TrimUI Smart Pro S's fan near one of its steps (`tools/fan-steps-check.sh`): each of the
#| device tree's ten trips, by the kernel patch's own rule (`linux/patches/0011`'s
#| `step_wise_throttled`), over an hour of readings that move a degree either way around it. The fan
#| starts at the trip's temperature as before, starts once and not each second, and goes off over
#| the 38 C of a handheld at rest
check-fan-steps:
	@sh tools/fan-steps-check.sh
