CHECKS += check-pmdevice
#@ handhelds
#| PortMaster told the handheld that runs, for each one (config/handhelds): `res/portmaster/control.txt`
#| sourced with its image's `sd/<image>/portmaster.txt` and the kernel's line as the boot writes it
#| (`zyperos.handheld=ID` for a handheld an image carries) gives its profile's name, screen as a port
#| draws on it, aspect and sticks, in DEVICE_CAPABILITIES too, over a stand-in device_info.txt's wrong
#| guesses; `$HOME/.config/.DEVICE`, where PortMaster's GUI reads a system's device, holds PortMaster's
#| own name for it where its device list (2026.06.23-0015) has a row with that screen and those
#| sticks, before device_info.txt runs, and none for a handheld its list lacks, a file left by another
#| put right; an empty, misspelt or other image's word gives the image's own; and os-release after
#| plastron's ports post-build has one `OS_NAME="ZyperOS"`, which os-release(5), PortMaster's stable GUI
#| (`^KEY="VALUE"$`) and its device_info.txt all read as ZyperOS. Host C and bash, no device

# Each handheld's facts from its profile (tools/pmdevice-facts.c), then
# PortMaster's files held to them (tools/pmdevice-check.py)
check-pmdevice: build-native/pmdevice-facts
	@python3 -I tools/pmdevice-check.py build-native/pmdevice-facts

build-native/pmdevice-facts: tools/pmdevice-facts.c src/profile.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -Isrc \
	      -DZYPEROS_PROFILE=device_profile_desktop -DZYPEROS_PROFILES_ALL \
	      -o $@ tools/pmdevice-facts.c src/profile.c $(DEVICE_PROFILES)
