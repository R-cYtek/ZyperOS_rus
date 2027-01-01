/* The disc a game on several discs was left on.
 *
 * A core starts such a game on its first disc, unless the frontend names
 * another before the load (libretro's set_initial_image), as RetroArch does
 * (disk_control_interface.c, disk_index_file.c). A save state brings its own
 * disc back; a start from the battery save alone has only this to go by, and
 * until 1.1.3 a PlayStation game saved on disc 2 met disc 1 at every such
 * start. Named before the load, the disc is also in as the state goes in, so
 * the core has no lid to open and shut for it.
 *
 * Kept as <game>.disc beside the battery save, two lines: the disc's place in
 * the list, from 1, and its file, none for a .pbp with its discs inside.
 * Written only once a game has another disc in than the file says, no file
 * saying the first, so a game that never leaves disc 1 has none. The core
 * takes the disc only where that file is still at that place: a list with
 * fewer discs, other ones or another order starts on disc 1, and so does a
 * disc whose file is gone or that the core refuses.
 *
 * Theirs too: Delete Game and Rename take it along (src/gamedel.c, src/gamern.c),
 * and Sync leaves it on this handheld (src/syncfolders.c).
 *
 * Only for a core that has all of the tray before the load and can be told:
 * the PlayStation's, flycast2021, YabaSanshiro Beehive, PicoDrive and
 * Gearcoleco. blueMSX hands its tray over as it loads, and Genesis Plus GX
 * has no such call; both start on the first disc, and nothing is kept. */
#ifndef DIATOM_LASTDISC_H
#define DIATOM_LASTDISC_H

#include "diatom.h"

/* A game is about to load: what was kept for it in `dir`, its battery save's
 * folder. `first`: the player starts it over (RUN firstdisc=1), so its first
 * disc whatever was kept, as a console started with that disc in */
void diatom_lastdisc_find(const char *dir, const char *rom, bool first);
/* The disc named to `c`, after its retro_init and before each load. A core
 * that stays open remembers the last one it was told, so after another disc
 * the first one is named too; a core that never had one gets no call. */
void diatom_lastdisc_name(diatom_core *c);
/* The core refused the load. True when it was told another disc than the
 * first: that disc cannot be read any more, and the next load has the first
 * one. `closing`: that load is another start's, since this core is closed
 * now, so what was kept goes. */
bool diatom_lastdisc_refused(bool closing);
/* The disc that is in now, kept if it is not the one the file has: after the
 * load, a change of discs, a state loaded and as the game ends */
void diatom_lastdisc_seen(diatom_core *c);

#endif
