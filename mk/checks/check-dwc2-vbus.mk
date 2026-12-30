CHECKS += check-dwc2-vbus
#| the RK3326 USB driver during a software role change (`tools/dwc2-vbus-check.sh`).
#| The host runs the regulator helpers, role setter, host start and resume from both sides
#| of patch 045. It checks pending interrupts, the spinlock during host reinitialization,
#| delayed host calls, concurrent regulator changes, stale connector IDs, actual mode,
#| default roles and regulator failures. The original driver must fail the named cases.

check-dwc2-vbus:
	@sh tools/dwc2-vbus-check.sh
