CHECKS += check-pmhelper
#| the PortMaster installer (res/portmaster/pm-install.py) against a made-up release in a folder:
#| an install, a second run, a lost PortMaster.sh put back, an MD5, SHA-256 or size that does not
#| match, members outside PortMaster/, a release list that makes no sense, runtimes kept, a second
#| run at once turned away; the handheld stopped at every step of an install and of a reinstall, which
#| leaves the PortMaster that was there or the new one, whole; a card that gives an error at any step of
#| a reinstall, which loses nothing of the player's; and with no network from PortMaster's own release file in
#| Roms/Ports/PortMaster-offline: the full and plain makeself archives and PortMaster.zip, runtimes into
#| libs/, a file cut short or damaged refused with nothing installed
