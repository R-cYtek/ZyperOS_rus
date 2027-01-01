CHECKS += check-pixel2-volume
#@ slots: 1
#| Pixel 2 speaker gain across the launcher, resident and ports. Check every step, jack uncertainty,
#| handover, USB, TV quiet and boost with a memory codec.
check-pixel2-volume:
	@CC="$(CC)" python3 tools/pixel2-volume-check.py
