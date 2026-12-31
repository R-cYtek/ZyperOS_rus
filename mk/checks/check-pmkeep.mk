CHECKS += check-pmkeep
#| a good PortMaster stays through a handheld that stops: launch.sh with the R36S's device.sh in a
#| scratch folder, its commands stood in for. At a start the PortMaster a cut-off reinstall had moved
#| aside is back in its place, and nothing is moved where one is there; a port's start writes none
#| of ZyperOS's own files into PortMaster's folder when they are there as they are, and puts back one
#| that differs; and after PortMaster, and no other port, what it wrote is synced to the card

check-pmkeep:
	@python3 -I tools/pmkeep-check.py
