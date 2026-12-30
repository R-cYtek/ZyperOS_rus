/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SPKTUNE_H
#define ZYPEROS_SPKTUNE_H

/* Improved Speaker (MENU > Sound, under Equalizer): the handheld's speaker
 * tuned, a chain of filters, a compressor and a limiter (src/eqtune.h) that
 * someone made by ear and by measure for this speaker and saved as a profile,
 * res/speaker/<handheld id>.tune (src/eqtune_profile.h, docs/speaker-tuning.md).
 *
 * Off until the player turns it on, on a new card and after an update, where
 * the handheld has a profile; no profile, no row, and nothing runs. It is the speaker's: headphones on the jack, a USB-C
 * adapter and a Bluetooth headset are never tuned, whatever the row says.
 * The player's own Equalizer runs first and is left as it is.
 *
 * The launcher only says what is wanted. The chain runs once, in the shared
 * output (src/mixbus.c), on the sum of the game, the song and the menu music
 * after the volume's boost. It follows one shared file (src/eqtune_follow.h):
 * the profile's settings with `on` as the row is, and a hold while the sound
 * is not on the speaker. A recording and Share Screen hold it off too, by
 * themselves (src/speakerhold.h). */

#include <stdbool.h>

/* Once, before anything plays: the profile for handheld `id` under `root`
 * (P_ROOT) read, the row's setting read, and the shared file made. */
void spktune_init(const char *root, const char *id);

/* A profile was found and is a good one: the row is shown */
bool spktune_here(void);
/* The profile's name ("TrimUI Smart Pro"), "" with none */
const char *spktune_name(void);

/* The row: off unless the player turned it on. Set, false when the card did
 * not keep it (or there is no profile), and then nothing has changed. */
bool spktune_on(void);
bool spktune_set(bool on);

/* For the programs that route the sound while the launcher is away, beside a
 * port and in its menu: the launcher's file as it is, for spktune_route to
 * write. No profile is read and no setting written. */
void spktune_join(void);

/* Whether the sound is on the speaker now, for sure: a jack that cannot be
 * read may have headphones in it, and is not. Said every pass by the one that
 * routes the sound (aout_route.c); written only on a change. */
void spktune_route(bool speaker);

#endif
