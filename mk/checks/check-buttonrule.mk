CHECKS += check-buttonrule
#| a button is one thing on every screen (DESIGN.md 11.4): every function of the launcher that reads
#| X or Y is in the check's table as Details, its close, the screen's one second action or one of the
#| named exceptions (the keyboard, a lesson, Quit in a menu over a game, a player), every hint by X
#| says one of its words, and no hint makes Favorite, Forget, Remove, Delete or Sign Out a button, but Y, Favorite on a
#| game's details and an app's, which has to be named at their foot; a
#| new screen that reads one and is not in the table fails; SELECT is one function's (page_select): each
#| function that takes the input asks it, or is in the check's second table with why SELECT waits there

check-buttonrule:
	@python3 tools/buttonrule-check.py
