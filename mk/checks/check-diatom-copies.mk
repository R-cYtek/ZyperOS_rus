CHECKS += check-diatom-copies
#| Diatom's copies of the launcher's files (`diatom/port/design.h`, `osdbar.c`, `themefile.c` ...,
#| `diatom/tools/check-copies.py`'s `COPIES`) are their sources in `src/` past their own SPDX line
#| and note; the same as `check-diatom` runs inside Diatom's suite, apart so a copy left behind
#| fails in a second, not at the end of Diatom's (`make diatom-copies` writes them, `make design`
#| writes `design.h`'s)

check-diatom-copies:
	@python3 diatom/tools/check-copies.py
