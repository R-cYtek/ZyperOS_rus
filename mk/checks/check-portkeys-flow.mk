CHECKS += check-portkeys-flow
#| The actual portkeys reader and loop with fake syscalls: poll races, pending release, overflow,
#| removal, noise, and clocks; and over a port, the power key and an empty battery (two readings 5
#| s apart at 2%, or three under the Pixel 2's 3.45 V empty voltage at 50%, off the charger), each
#| one USR1 to launch.sh and never one to init; before that, "Battery almost empty" (DESIGN.md
#| 11.78) said over any port as over your PICO-8 at the first reading at the critical 5% off the
#| charger, once, the loop's next pass at once to put it up, before the empty battery's USR1:
#| never on the charger, at 10% or from no reading,
#| once however the gauge wobbles over the line, and again only after the charger came and went,
#| one not up yet let go of on it; every battery reading passed on for the low-battery
#| disc, the charger with it, and On-Screen Stats' vertical-blank file polled with the keys and
#| read only when ready; over your PICO-8, the joypad's events through the chord rule to one act
#| after the pass (none from another device, with no table, after the d-pad, for a SELECT a resync
#| found down, or for Quick Save), and Auto Off: its time with no key one USR1, the charger holding
#| it, a gap past IDLE_GAP_MS starting it again, the loop looking inside that gap, Never ending
#| nothing; over an app (--app), Auto Off the same, and held by an app that asks to be
#| kept awake: its file's time moving at each look is somebody there, a file that is not there,
#| one whose time stands still and one that stops moving hold nothing, its time whole from its
#| last word, the file asked of the app's own root and not looked at with Auto Off at Never or
#| over a port; and the pad PICO-8 reads, every joypad event handed to it in order and no other
#| device's, asked each pass, told of a resync and of the joypad gone, and no menu from a MENU let
#| go after MENU+START sent the port home; MENU+L2 the launcher's lock once, then the power key
#| drained and the keys resynced; and the real menu_show_fb, the menu's and the lock's stop and go:
#| the port's group stopped, its frame written for the launcher (`PORT_MENU_STILL`), the launcher
#| with `--lock` (over a port still starting too), then the
#| frame put back, the port's queues emptied and the group going on in that order, Auto Off's POWER
#| one USR1 to launch.sh after it, a killed launcher Continue; and the real menu_waiting, MENU and
#| MENU's lock over a port still starting: the launcher waited for to its end even when TERM lands
#| in that wait (launch.sh ending portkeys after the port ended under the menu), then the loading
#| screen back and the group going on. SELECT held as the MENU Button over a port: its pill up and
#| filling, the loop woken for its next segment, full at the hold, gone at once as MENU opens, let
#| go early or made a chord; none under another MENU Button. And the real app_pause, an app's pause
#| before the menu's and the lock's stop (`--app`, from launch.sh's run_app): USR1 to the app's own
#| process, never its group, only when it catches it, the stop as soon as it has stopped itself
#| and after 100 ms at the latest, the lock and a Quit the same way, over an app still starting
#| too; and without `--app`, over a port, never a USR1, its stop as before. And the motor run for
#| an app (`--rumble`, `tools/pkrumble.h`), the real rules on a clock moved by hand: a wish of 4
#| bytes a run at the wish times the player's level, Off running nothing and stopping what runs,
#| another mark, a strength over 100, a length over 5 s and a read that is no whole number of
#| records dropped, the last good wish of a read the one that counts, the pipe read once in 50 ms
#| at the most, a run ended at its length, 10 s in a row at the most and half of the time after
#| that, a halt forgetting the wish before it; and the loop's part with them: the pipe asked only
#| when it is due a read, the motor run at the level the settings have, read again after each
#| stop of the app, the motor off first of all when the app is stopped for the menu or the lock,
#| a wish from before the stop that is read only after the menu thrown away,
#| when its end of the pipe closes (the pipe then opened anew) and as portkeys ends, nothing held
#| to run on a handheld whose motor refuses, and with no pipe nothing asked, read or run. MENU
#| over an app when no launcher can be started for the menu: the app's whole group killed; over
#| a port the same failure ends nothing.
#| "Getting hot" said at the trip the
#| kernel has, an R36 Ultra's 85 C before its panel is known, and the saved or default degrees
#| only where none can be read (heat_trip_c); on a TrimUI handheld at the profile's own 85 C
#| whatever the trip (warn_c); and the holds judged here while
#| portkeys holds the joypad, over a port's copy and over your PICO-8: START+SELECT ten seconds makes
#| SELECT held the MENU Button, once a hold, at once and for the next launcher, and MENU+START goes
#| home; and how the wait for a port told to stop ends before the in-game menu
#| (portkeys-stop-check.c): it has stopped, by its own line in /proc and as soon as that says so, or
#| the time ran out, for one that still runs and for one that is gone; and, on Linux, MP4's follower
#| asked to stand for the menu (portkeys-follow-check.c), real processes: 40 times, each time stopped
#| and never in a write, going on after; one that ends as it is asked, one in a long write (the menu
#| does not wait for ever, and it is not stopped in it), and a menu gone before that write ended; and
#| the port found beside it by the real port_group and gpu_holder, never MP4's follower, which leads
#| a group of its own as the port does, and nothing found while the port is not there yet
