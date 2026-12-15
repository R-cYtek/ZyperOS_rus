CHECKS += check-handheld-list
#@ handhelds
#| every check that reads `config/handhelds` or goes over the handhelds says `#@ handhelds` in its
#| `mk/checks` file, so `make check-handhelds` runs it (`tools/handheld-checks.py`): its recipe, what
#| it builds and its own files read for `config/handhelds`, `config/devices`, `ZY_HANDHELDS`,
#| `tools/handhelds.py`, the Makefile's `DEVICE_*` lists, a tool's `DEVICES`, a pattern over every
#| handheld's files or a listing of every device's folder; one that does and does not say so fails

check-handheld-list:
	@python3 tools/handheld-checks.py check
