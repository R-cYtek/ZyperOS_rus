/* The sound of a rewind, and of slow motion: the game's own, played off a
 * tape at the tape's speed, so its pitch is its speed and backwards is
 * backwards; and the faults of a worn tape over it.
 *
 * What a game sounded is kept beside what it showed (rewind.h), a frame at a
 * time, for as long: at 48 kHz some 190 KB a second. A frame's samples are
 * where the core put them, few or many: they are read one after another, so
 * a core that hands two frames' over at once sounds no different.
 *
 * The faults are from sources, not made up: a dull sound with hiss, and a
 * pitch that wavers, slowly and fast (a recorder's linear track, the one
 * heard at other speeds: repairfaq.org 13.1 and 13.3; wow and flutter, the
 * AV Artifact Atlas); a buzz at the rate the heads change over, 60 a second
 * whatever the speed (repairfaq.org 13.9); crackle and short gaps where the
 * tape is off its track (digitalfaq.com); a belt that slips, a squeal, in
 * fast rewind (repairfaq.org 13.11).
 *
 * Pure: no port, no lock and no clock (audio.c has them), so
 * test/tapesound_test.c listens to it. Samples are stereo pairs. */
#ifndef DIATOM_TAPESOUND_H
#define DIATOM_TAPESOUND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- the tape ---- */

/* A tape of `seconds` for a game's sound at `rate`, `fps` frames a second;
 * false without the memory, and there is no sound from it then */
bool ts_open(double seconds, double fps, double rate);
void ts_close(void);
/* The samples of the frame that runs now, and its end */
void ts_put(const int16_t *f, size_t n);
void ts_frame(void);
/* A rewind begins: what is on the tape now can be put back (ts_undo) */
void ts_keep(void);
/* It ended `back` frames before the newest: the tape goes on from there */
void ts_land(long back);
void ts_undo(void);

/* The playing head, `back` frames before the end of the newest */
void ts_cue(double back);
/* How many frames before the end of the newest it is */
double ts_behind(void);
/* `n` samples as a count of the newest frames, and a frame's samples, the
 * mean of the last ones (a core may hand two frames' over at once) */
double ts_frames_of(double n);
double ts_frame_samples(void);
/* The newest `n` pairs, silence before the first */
void ts_last(int16_t (*out)[2], size_t n);
/* `n` pairs at `rate`, at `speed` times the game's own, under 0 backwards:
 * silence past either end. */
void ts_play(int16_t *out, size_t n, double speed, double rate);

/* ---- its faults, over any sound ---- */

typedef struct {
	double much;       /* 0 to 1: how much of a worn tape it is */
	double worn;       /* 0 to 1: how far the tracking is off */
	double speed;      /* the tape's, for its hiss */
	bool   slow;       /* slow motion: duller, and it wavers more */
	bool   back;       /* rewinding: the belt can squeal */
	unsigned slips;    /* tapelook.h's count: a gap in the sound at each */
} ts_worn;

/* What it is from now on; a moment is taken to get there */
void ts_wear(const ts_worn *w);
/* The recorder's keys going down, once, over the sound */
void ts_clunk(void);
/* Whether ts_fault would change anything */
bool ts_faulty(void);
void ts_fault(int16_t *f, size_t n, double rate);
void ts_fault_reset(void);

#endif
