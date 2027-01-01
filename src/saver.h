/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SAVER_H
#define ZYPEROS_SAVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The screensaver (DESIGN.md 11.37): after a while with nothing pressed on the
 * shelf, the video snaps of random games play over the whole screen, one after
 * another, each with its game's name and system. START boots the game on
 * screen, as A on its card would; any other button goes back to the shelf as
 * it was.
 *
 * *(2026-11-12: a screensaver of random games' videos from the
 * collection, where Start on one boots that game.)*
 *
 * This file is the policy of what it shows, with no SDL and no device, so
 * tools/saver-check.c holds it: what is shown next and for how long, and how
 * each clip fades. When it comes, for how long, and what comes after it are
 * src/putdown.h's: it is one part of what the home does when nobody presses
 * a button, and a mode of the shelf's loop (src/saver_screen.c).
 *
 * ITS POWER COST IS KEPT LOW by what it does not do. It plays the snaps
 * muted (no sound thread is even opened for a muted snap), draws a frame only
 * when the daemon has put out a new picture and while a fade moves, and shows
 * a still cover as one drawn frame. It does not come under 20% on battery
 * (SAVER_MIN_BATTERY), and a battery that falls there ends it. */

/* The delay: seconds with nothing pressed on the shelf, 0 for never, stepped
 * the way Auto Off's is, with a rung more at the foot (15 and 30 s, 1, 2, 5
 * and 10 minutes). One minute to start with. */
#define SAVER_DEFAULT_S 60
int saver_step(int seconds, int dir);   /* the next rung, clamped at both ends */

/* ---- when it does not come ------------------------------------------------- */

#define SAVER_MIN_BATTERY      20          /* percent: not under it on battery */

/* Too low a battery for it: off the cable and under SAVER_MIN_BATTERY. A
 * battery that cannot be read (pct < 0) is no reason. */
bool saver_low_battery(int pct, bool charging);

/* ---- what is shown, and for how long --------------------------------------- */

/* A clip fades up from black over SAVER_IN_MS (out), is shown for
 * SAVER_VIDEO_MS (a video; it loops if it is shorter) or SAVER_STILL_MS (a
 * cover), and fades to black over SAVER_OUT_MS (linear), then the next is
 * asked for. A clip whose first picture does not come in SAVER_LOAD_MS is
 * skipped. */
#define SAVER_IN_MS     400u
#define SAVER_OUT_MS    300u
#define SAVER_VIDEO_MS  15000u
#define SAVER_STILL_MS  8000u
#define SAVER_LOAD_MS   4000u

/* What is said over it (the card, the time, the keys) comes in with it, whole
 * as it is, stays DS_MS_HOLD_TELL and goes the way it came, both ways in
 * DS_MS_TELL; then it has the whole screen until the next one. Game Videos'
 * and Album's are this one. */
typedef struct {
	bool     set;
	unsigned whole;        /* when the video or the picture is whole */
	float    at;           /* how far in it is as of the last step: 0 away, 1 in */
	bool     moved;        /* ...and that step moved it: a frame is due */
} saver_tell;

/* Another one, whole at `whole` */
void saver_tell_next(saver_tell *t, unsigned whole);
/* On the clock */
bool saver_tell_step(saver_tell *t, unsigned now_ms);

typedef enum { SHOW_LOAD, SHOW_IN, SHOW_ON, SHOW_OUT } show_phase;

typedef struct {
	show_phase phase;
	unsigned   t;          /* when the phase began */
	unsigned   on_ms;      /* how long this clip is shown */
	saver_tell tell;
} saver_show;

/* A clip is asked for: nothing is on screen until it is ready. */
void saver_show_begin(saver_show *s, unsigned now_ms, bool still);

/* One frame. `ready` says the clip's first picture (a cover's texture) is
 * there. *alpha is how far it has faded up, 0 to 1. True when it is time to
 * ask for the next clip, once. */
bool saver_show_step(saver_show *s, unsigned now_ms, bool ready, float *alpha);

/* It is looked at from now, with its first picture there: its time and what
 * is said over it start again, whole at `whole` */
void saver_show_seen(saver_show *s, unsigned now_ms, unsigned whole);

/* Whether a frame is wanted though no new picture came: a fade is moving, or
 * what is said over it. */
bool saver_show_moving(const saver_show *s);

/* ---- another had the screen ------------------------------------------------ */

/* The screensaver is a mode of the shelf's loop (saver_screen.c), and a gap
 * between two of its passes means something else had the screen in between
 * (a menu, a game, a message): what it drew is not there any more, so it
 * ends. The gap is from the END of its last pass to the start of this one:
 * a pass of its own can be long, the first of a clip opening its snap in
 * mp4d (half a second and more on a Pixel 2), and measured from the pass's
 * start, the next pass took its own opening for a gap and ended itself, 213
 * times in 40 minutes, a clip never shown (2026-11-21). */
#define SAVER_GAP_MS 500u
typedef struct { unsigned end; bool set; } saver_beat;

/* At a pass's start: whether something else had the screen since the last
 * pass ended. Never at the first pass. */
bool saver_beat_lost(const saver_beat *b, unsigned now_ms);

/* At a pass's end, whatever it did and however long it took */
void saver_beat_done(saver_beat *b, unsigned now_ms);

/* Forgotten: the screensaver ended, and the next one starts fresh */
void saver_beat_clear(saver_beat *b);

/* How long a pass with nothing to draw waits for a button, which ends the
 * wait at once: until the picture is `due` where it says when (the clock),
 * and SAVER_POLL_MS where only a look tells (a video, a slideshow), or where
 * something behind it is followed by looking (`busy`: music, files on their
 * way). The clock moves ten times a second, and a look every 16 ms was about
 * sixty wake-ups for them. */
#define SAVER_POLL_MS 16u
#define SAVER_REST_MS 100u
unsigned saver_rest(bool says, unsigned due, bool busy, unsigned now_ms);

/* ---- its frames, for the log ------------------------------------------------ */

/* What its frames took, said as it ends: how far apart they came, and each
 * one's time in two parts, making it and putting it up (plat_present: the
 * GPU's work and the wait for the panel). A run that looked slow and one of
 * the same that did not are told apart by these. All in ms. */
typedef struct {
	unsigned n, last;
	unsigned gap, draw, up;
	unsigned gap_most, draw_most, up_most;
} saver_frames;

/* A frame begun at `began`, made at `drawn` and on the panel at `up` */
void saver_frame_was(saver_frames *f, unsigned began, unsigned drawn, unsigned up);
/* "2990 frames, 100 ms apart (134 at most), made in 6 ms (21), put up in 4 ms (17),
 * the memory slow": `memory` its clock's word, NULL where it has only one */
void saver_frames_say(const saver_frames *f, const char *memory, char *out, size_t n);

/* ---- which one ------------------------------------------------------------- */

/* The last few shown, so the next is another: indexes into the pool. */
#define SAVER_RECENT 12
typedef struct { int ring[SAVER_RECENT]; int n; } saver_recent;

void saver_recent_clear(saver_recent *r);
void saver_recent_add(saver_recent *r, int idx);

/* One of `n` pool entries for the random number `r`, not one of the last
 * SAVER_RECENT shown while there is another to give (and never the very last
 * when n > 1). -1 when n <= 0. */
int saver_pick(int n, uint32_t r, const saver_recent *recent);

/* ---- where the picture goes (2026-11-23) -------------------------------------
 *
 * A snap plays over the whole screen, as large as it takes it, the boxes
 * over it (saver_fit on the screen, at most 8 times its size). A cover never
 * goes under the boxes, the game's at the foot, the keys' and the time's (none, 0 wide) at the top:
 * a tall one ran under "Play / Any other button goes back". Its place is in
 * the middle of the screen's width, as large as it fits clear of them all
 * by `gap` (`game` and `keys`, on a `sw` by `sh` screen): in the band
 * between them, the whole width, in its middle; or in the column between
 * them, the whole height, when the boxes leave one there and it is larger.
 * The picture, `w` by `h`, in its own shape, at most `most` times its size.
 * Pure, for tools/saver-check.c. */
typedef struct { float x, y, w, h; } saver_rect;

/* `w` by `h` as large as `box` takes it, at most `most` times, centered in
 * it; nothing (0 by 0) when either has no size */
saver_rect saver_fit(saver_rect box, int w, int h, float most);

saver_rect saver_art_place(float sw, float sh, saver_rect game, saver_rect keys, saver_rect time, float gap,
                           int w, int h, float most);

/* Whether two rectangles share any point of area */
bool saver_rect_meet(saver_rect a, saver_rect b);

#endif
