/* A rewind's picture: the game's, as a video tape shows it searched.
 *
 * Drawn into a picture of its own, at the game's size (a small screen's
 * twice or three times that, so the words fit), and presented as any frame
 * is: so every port shows it, under the player's display mode and filter,
 * and none has a shader for it. It costs the main chip a millisecond or two
 * while the game stands still.
 *
 * What a tape does is from sources, not made up: noise bars, color that
 * slips and drains, a darker picture on search (camcorder manuals: Sanyo
 * VM-RZ1P, JVC GR-SZ5000); a top that flags, a foot that hooks over, strips
 * torn sideways, white dropouts (AV Artifact Atlas: time base error,
 * dropout); a picture that loses its vertical hold and rolls, the dark gap
 * between two pictures (45 of 525 lines) in it (repairfaq.org).
 *
 * Pure: the picture from its arguments and the time given, so
 * test/tapelook_test.c draws it with no port. */
#ifndef DIATOM_TAPELOOK_H
#define DIATOM_TAPELOOK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
	double k;             /* 0 to 1: how much of a tape it is */
	double worn;          /* 0 to 1: how far the tracking is off */
	bool   forward;       /* the bars run the other way */
	const char *top, *under, *foot;   /* the words, NULL for none */
	/* Over a game that plays: slow motion's own look, how long it has been
	 * on, and how far it and the words have gone again, 0 to 1 */
	bool     slow;
	uint64_t slow_ms;
	double   gone, foot_gone;
	/* A picture that stands still (with `slow`): the noise a step to it makes
	 * runs down from `still_y` of the height and is gone after `still` ms,
	 * and the picture is clean. 0: slow motion's. */
	unsigned still;
	double   still_y;
	/* VHS Effect off, in a language with drawn words (tapewords.h): one
	 * small clean line at the top right, and nothing else on the picture */
	bool     plain;
	bool     recap;         /* Last Time On, including its final prompt */
	/* A clip's time bar at the foot, never bent by the tape's look: how much
	 * of it is on (0 none), the place on it, and the part set, from `from` to
	 * `to`, all 0 to 1 (`to` 0: no part) */
	double   bar, at, from, to;
	bool     lit;         /* lit as the words are: VHS Effect is on */
	/* A clip's buttons over that bar, `nkeys` of them, each a key and its word,
	 * at a place of its own; `keys_on` as `bar`. They need a picture with room
	 * for them: with any it is made that wide, for as long as the caller says
	 * so, seen or not, so it does not change its size as they fade. */
	const char *const (*keys)[2];
	int      nkeys;
	double   keys_on;
} tape_look;
#define TAPE_KEYS 9

/* A rewind begins: the hold it had on its picture is forgotten */
void tape_begin(void);
/* How often the picture has lost its hold since: each is a gap in the sound */
unsigned tape_slips(void);
/* The picture, XRGB8888, w and h its size, w * 4 a row, good until the next;
 * NULL without the memory. `px` RGB565 (bpp 2) or XRGB8888, rows
 * `pitch` bytes apart;
 * `ms` a clock. */
const uint32_t *tape_draw(const void *px, int w, int h, size_t pitch, int bpp, const tape_look *l,
                          uint64_t ms, int *ow, int *oh);
void tape_free(void);

/* The speed of a rewind held for `ms`: 1.5x for its first second, 4x at 3 s,
 * 6x from 5.5 s; and how worn it looks there, from 2.5x to 6x */
#define TAPE_FORWARD 1.5
double tape_speed(uint64_t ms);
double tape_worn(double speed);

/* A game's name as the tape's label has it: from its file, no (region) tags,
 * capitals, one line of `most` letters */
void tape_name(const char *path, char *out, size_t cap, int most);

#endif
