CHECKS += check-udc-locks
#| the Brick's and the Smart Pro's 4.9 kernel takes upstream's locks between the gadget's bind and unbind
#| and what runs beside them (kernel patches 0053 to 0055): `soft_connect` under `udc_lock` (c28095bc9907),
#| so a connect written while ZyperOS binds the gadget can no longer start the controller under a bind
#| that then fails; and configfs's gadget lock and unbind flag (1a1c851bbd70, 093edc2baad2), in
#| `android_setup()` and `android_disconnect()` too, so a setup or a disconnect during an unbind does
#| nothing. Read from the patches as `scripts/build-brick-kernel.sh` applies them: each change as the
#| ordered lines of its hunks, in its function; no later patch, the Smart Pro's included, touches those
#| functions or takes a lock line out; and both defconfigs, as their patches leave them, build the UEVENT
#| template and restart 10 s after a panic (`CONFIG_PANIC_TIMEOUT`, 0056 and the Smart Pro's 0009)

check-udc-locks:
	@sh tools/udc-locks-check.sh
