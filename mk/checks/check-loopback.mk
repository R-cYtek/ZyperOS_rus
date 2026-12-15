CHECKS += check-loopback
#@ handhelds
#| every handheld's image brings the loopback (127.0.0.1) up at its start, where Sync's Syncthing
#| serves its API to ZyperOS alone: the inittab its overlays end with runs rcS (Buildroot's
#| S40network with it), or runs `/etc/init.d/S40network start` itself before ZyperOS starts (the
#| Brick's, the Smart Pro's and the Smart Pro S's, which run no rcS), and no defconfig turns
#| ifupdown-scripts off; without it lo stayed down and Syncthing quit at every start

check-loopback:
	@sh tools/loopback-check.sh
