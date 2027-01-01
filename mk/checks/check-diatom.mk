#@ skips: mac
CHECKS += check-diatom
#@ slots: 1
#| Diatom's own suite (diatom/Makefile's check, less what `check-diatom-rewind` and `check-diatom-rec` run) on its desktop port with the stub core: the port
#| seam, core facts, a core's options as OPTION lines (a long list carried on in OPTMORE lines,
#| whole values only), achievements, screens, the protocol, the state plane, resident cores, a line of memory in the log after each game, save
#| states packed and read back (old ones too), a frame's buffer handed to the port in place of a second copy (test/frameswap.py),
#| a picture's rows from one color order to another as the plain loop has them (test/pixrow_test.c),
#| a zipped .bin, or a kind the core does not know, told to the core as its shelf's kind, and a
#| Genesis Plus GX state made as the other console refused (test/resident.py), Same Buttons (`SETSAME`: port 1 reads port 0's
#| buttons and stick through the same map, refused between games, while player 2's guest has
#| port 1 and on a core with one port, off at every start), the card's frame of play written once a minute in
#| and never again, Auto Off in a game played with the sticks alone (test/idlesticks.py: a stick off its dead
#| middle is somebody there, IDLE only once they rest), a screenshot felt and said as it is taken (test/shotfeel.py, `check-shotfeel`'s
#| Diatom half), a volume or brightness step felt and heard (test/levelfeel_test.c: the motor's
#| tap as a step lands on the top and as the boost opens, each volume step's pop mixed into the
#| game's own sound at the level reached, 3 dB a cell, none at 0, none for the brightness, on the
#| sides Audio Channels gives, none with UI Sounds Off, SETPOP's file read or refused), the Microphone hotkey held a blow a core with a microphone open reads every frame
#| and silence otherwise, SELECT+Y the game's before it listens (test/mic.py), SELECT under MENU
#| one pause for Quick Settings and never the game's, only where RUN says it (test/menuquick.py), MENU let go at any moment of a frame opening the menu
#| before the core's next one, with none shown first (test/menuup.py), game after
#| game in one Diatom with each one's battery save on the card and no other's touched (test/savegames_test.c), a battery save
#| written back as the core's bytes, with the end of a longer file kept, the old file or the new one whole at every step, a save the card did not take written again (a full card tried every ten seconds), one with no name yet taken at the next start before the core loads the game, and never written over while it is the only one, one beside a save kept under a hidden name when it may be newer or the save's own data, a file not read whole moved aside, every byte of it, a game with no memory or thread for the writer saved as it ends, the player told of a save not written, once, a battery that comes late saved with the file there from before kept beside it, a save made just before MENU written as the menu opens, and how long a save took in the log, with a line for a game's first, one far slower and the last, not for each (test/savetail_test.c), a game that starts
#| paused (RUN paused=1, test/startpaused.py: the launcher's lines with it all taken, then PAUSED
#| with one frame on the panel, the one it is paused at, and none of its sound; RESUME and it goes
#| on; STOP before the PAUSE ends it unseen, its state written), the lines that wait behind a RUN taken before RUNNING (test/startlines.py:
#| the display's mode, filter and strength from SETDISPLAY or from RUN itself, a notice put up only once the game goes, STOP among them ending it in its first frame, unseen), the state a game leaves as it ends on a card that does not take it (test/endstate.py: the one from before whole with its own picture, and the launcher told), a game on several discs started on the
#| one it was left on, and on its first when the player starts it over or the list has another disc there now (test/lastdisc.py); then the launcher's own Diatom link against it (tools/gamezone-check.c): the zone
#| chosen in Date & Time reaches a game's clock, a new zone the next game with no restart, and a
#| Diatom started again its first game (skips without SDL2)
