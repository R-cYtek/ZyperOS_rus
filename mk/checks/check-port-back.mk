CHECKS += check-port-back
#| back into a port after a power-off (src/portstates.h): the real launcher, with a port on
#| portstates.txt and stand-ins for the helper and CRIU, goes back into a port turned off with its
#| state saved, its "playing" record without its "off" before the port is asked for, so that a power
#| cut in the load is the home at the next start; a crash, no state, a used one or a port off the
#| list are the home too; a state that did not load is said over the shelf and is the next press of
#| A's again (this half on Linux, for its /proc); and launch.sh's run_port gives the helper `--back`
#| for such a start alone, and leaves its word for the launcher after it
