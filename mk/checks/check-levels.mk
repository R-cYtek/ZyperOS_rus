CHECKS += check-levels
#| the launcher's level keys (src/levels.c) as the screens call them, the device, the database and
#| MP4 stubbed: with MP4 heard behind the home, a shelf or a menu, its boost works there as in the
#| player (the cells on the bar, the hold and the three presses that open it, VOL- emptying a cell
#| before the level moves, each cell told to MP4 and the ports' file); over a paused game (the
#| in-game menu, a port's menu) the game's the same way, VOL- emptying one cell; a running game's
#| steps told to MP4 at once (`levels_game_boost`); with neither, the menus' own; and the motor's
#| tap (the arm-tap at Rumble's level, none at Off) on the step that lands on the top and as the
#| boost opens, none for presses or a hold already there, and each volume step's pop
#| (`uisound_pop`) at the level the device has by then, none at 0, none for the brightness, +3 dB
#| a cell with MP4 heard and none in the menus with nothing heard (needs SDL2's headers)
