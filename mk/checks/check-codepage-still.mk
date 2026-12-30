CHECKS += check-codepage-still
#| a page with a code makes no text again while it stands still (src/codepage.c, column_kept): Share Screen's, File
#| Transfer's, Player 2's, both sign-ins', both What You Need, Pair From Away, Report a Bug, Test This Build
#| and About's two, on the R36S in English and German and on the Smart Pro in Japanese, each drawn 160 frames more with its dots going
#| round (`--shot-still`): 8 texts measured or rendered at most in all of them, and three more for each step
#| of a send's percent (builds the host launcher)
.PHONY: check-codepage-still
check-codepage-still: native
	@python3 tools/codepage-still-check.py
