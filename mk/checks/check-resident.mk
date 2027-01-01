#@ skips: mac
CHECKS += check-resident
#| the launcher's reader of Diatom's answers (`src/resident.c`), the device stubbed, against a
#| made-up Diatom on a socket of its own: SETPLAYER2's answer read while paused with the picture on
#| the way noted, a resume the core refused (REFUSED) on the way kept for the launcher, once, in a
#| reader or the wait loop, and said over the running game once, the game's first frame on the panel (SHOWN) the same but never past a pause, a game's EXIT before the answer left for the wait loop (which then ends the game)
#| rather than eaten, and no answer after the time given (needs SDL2); the lid's
#| save flush answered (FLUSH / FLUSHED, so a close can sleep knowing the SRAM is on the card); MP4 behind a running game
#| told each step of its volume boost as its LEVEL line is read, before the pause or the end, and
#| never a line from before Diatom took the launcher's cells; two screenshots in a running game
#| each heard as it is taken (HOTKEY key=shot, for its shutter, once a shot) and the first again as
#| its file is said (SHOT path=); the game's own save that the card did not take
#| (ERROR code=srm_failed) heard in play and as the game ends, apart from a state's, and the state it could not leave (code=state_failed) as it ends; a load's ERROR after its LOADING stopping the loading picture's
#| drawing (`plat_resident_load_over`) as a RUNNING does, before it begins or at its next step; and
#| the pid file a resident the launcher started again goes in
#| (`plat_resident_note_pid`): launch.sh's own format, written over the crashed one's through a
#| renamed file; and a core's options (`plat_resident_options`), the last option's OPTMORE lines
#| (its more=) waited for though they come later, none left behind for the next answer; and what
#| each PAUSED is for (`plat_resident_paused_for`) read whole, every reason Diatom sets and the
#| longest its own buffer holds, a longer one taken as MENU's rather than cut into another reason;
#| and when its MENU was let go (`up=`, `plat_input_from`), 0 where it says no time;
#| and the last line of a Diatom whose core died as its game loaded, read though a send to it had
#| failed or the loading picture had seen the socket's end, its connection let go so a new one is
#| started; and a new one started for a game (`plat_resident_start`) waited for while it starts, by
#| that and by a game asked for right after a restart, and not when it is gone or could not start;
#| and a game that POWER ends: a Diatom that says it writes to the card (WRITING on=1) for 12 s is
#| let finish, one that says nothing is ended 5 s after STOP or after WRITING on=0, one that writes
#| and never ends after 30 s (a clock of the check's own);
#| and never two: the process in the pid file is a Diatom from its fork on (`src/diatompid.c`),
#| while its exec waits for the card too, waited for by a game and ended by a restart (on Linux,
#| with an exec held for 2 s), and another process that has the number is neither
