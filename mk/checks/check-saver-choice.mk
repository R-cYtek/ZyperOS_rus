CHECKS += check-saver-choice
#@ quiet
#@ slots: 1
#| MENU > Screensaver > Shows, in the launcher in desk mode with a stand-in mp4d: the cursor resting
#| on Clock shows it over the list and most of the screen, and B puts it back, the list still there; on
#| Game Videos it plays a game's clip, the shelf drawn behind the menu each frame does not stop it, and
#| B back to the list does; Album on a new card, with the tutorial's screenshot
#| alone, shows three different frames of Fetch, and its card goes and comes with each (needs Pillow)

check-saver-choice: native
	@$(PYIMG) -I tools/saver-choice-check.py
