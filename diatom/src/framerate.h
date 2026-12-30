/* The PSP's Frame Rate on Auto: when a game that may draw 60 pictures a
 * second is better at an even 30, and when it may go back.
 *
 * A game that cannot keep 60 leaves pictures out under frameskip=late, 16.7
 * and 33.3 ms apart in turn, or loses its speed: God of War's first fight ran
 * at 0.75x to 0.80x on the GKD Pixel 2 and 0.65x on the R36S, and at full
 * speed with an even 30 (2026-12-24). A change is seen, so few changes matter
 * more than the most pictures: it goes down after seconds of trouble, and up
 * only after a minute of proven room. Played again from those frame logs for
 * half an hour a game (God of War, Tekken 6, GTA), this changed 0 or 1 time
 * a game; down after 2 s and up after 10 changed 24 to 50 times.
 *
 * The core does the 30, in the way the game takes (diatom_rate.h, and
 * mk/patches/ppsspp-frame-rate.patch); this only judges. Numbers in, a rate
 * out: nothing here reads a clock, a core or the GPU. */
#ifndef DIATOM_FRAMERATE_H
#define DIATOM_FRAMERATE_H

#include <stdbool.h>

/* A second is bad with this share of its pictures left out (under 48 of 60),
 * or under this speed */
#define FR_BAD_SHARE   0.20
#define FR_BAD_SPEED   0.95
/* Down: so many bad of the last so many, or so many in a row this slow */
#define FR_BAD         8
#define FR_BAD_OF      10
#define FR_SLOW        5
#define FR_SLOW_SPEED  0.85
/* A game that shows this many a second or fewer by itself (GTA's 30) is not
 * judged: a limit of 30 gives it nothing */
#define FR_OWN_FPS     35.0
/* Room for 60: nine in ten of a second's pictures inside this part of a
 * period, on the CPU and on the GPU (12.5 of 16.7 ms). The estimate from a
 * 30's step can be 15% low (God of War's paused scene: 16.3 ms where a
 * picture at 60 took 18.9) */
#define FR_ROOM        0.75
/* In a game that makes the 30 itself (own_wait), pictures lighter than this
 * part of a period are a film, a logo or a menu: they prove no room in the
 * game, and take none away. In any other the core leaves nothing out of a
 * film, so what it did leave out was the game's own, however light */
#define FR_LIGHT       0.30
/* On a still screen the core ends a turn each ten refreshes, and counts a
 * picture as left out in it if the last two came one refresh apart. There was
 * none, so a turn of this many refreshes left nothing out */
#define FR_STILL       8.5
/* The limit halves a game that shows 30 or fewer by itself when its pictures
 * are one refresh and three apart in turn: the core leaves out the one after
 * the short wait. This share of a second in such pairs, FR_OWN_FPS pictures
 * or fewer in them, for so many seconds, and the limit is let go. A second
 * of other pictures takes as many back */
#define FR_HALVED      0.80
#define FR_HALVED_S    5
/* Up: seconds of room with none short of it between them, FR_CLIMBS times a
 * play. A 60 that held for FR_HELD_S gives one of them back: the game is
 * light, and a slow load took it down */
#define FR_UP_S        60.0
#define FR_CLIMBS      2
#define FR_HELD_S      180.0
/* A fall back to 30 this soon after it went up. If it had climbed, that was
 * the last climb of this play; a let go proves no room, so it ends none. And
 * the next let go takes FR_AGAIN times the halved seconds, FR_WAIT_S at the
 * most: 5, 40, 320, 320. There is always a next one, or a slow load at the
 * wrong moment would leave a game of its own 30 at 15 */
#define FR_FAIL_S      60.0
#define FR_AGAIN       8
#define FR_WAIT_S      320
/* Seconds not judged after a start or a state */
#define FR_SETTLE_S    3.0
/* A turn this long is no picture's work: the handheld slept, or a file */
#define FR_STALL_US    250000.0

#define FR_WORKS       80

/* One turn of the frame loop at 1x: one retro_run */
typedef struct {
	double wall_us;    /* all of it, the wait for the next one too */
	double busy_us;    /* the work: less the wait for room for its sound */
	double sound_us;   /* the sound it brought, as time: the game's own */
	bool   undrawn;    /* it began with a picture the loop asked to leave out */
	int    limited;    /* pictures the core left out for the 30 */
} fr_turn;

typedef struct {
	double period_us;
	int    rate;           /* 60 or 30 */
	bool   own_wait;       /* 30 is the game's own wait, not a picture left out */
	const char *why;       /* of the last change */
	double t, up, settle;  /* seconds of play: now, the last way up, judged from */
	int    climbs;
	bool   climbed;        /* the last way up was a climb, not a let go */
	bool   stay;           /* no climb any more in this play */
	double room;           /* seconds of it so far */
	int    halved, wait;   /* seconds that the limit halved, and how many let go */
	unsigned bad, slow;    /* the last seconds, a bit each, the newest lowest */
	double pair, drawn;    /* what a drawn picture's share is learnt from */
	/* the open second */
	double wall, sound;
	double still, paired;  /* its sound on a still screen, and in `limited` turns */
	int    turns, flips, undrawn, limited, n;
	float  work[FR_WORKS];
} framerate;

/* A game starts, at `rate` (60 or 30), a refresh of its machine `period_us` */
void framerate_begin(framerate *f, int rate, double period_us, bool own_wait);

/* Only a possible climb uses GPU time. */
static inline bool framerate_can_climb(const framerate *f)
{
	return f->rate == 30 && !f->stay && f->climbs < FR_CLIMBS;
}

/* A turn at 1x. True when it closed a second: framerate_second is next */
bool framerate_turn(framerate *f, const fr_turn *t);

/* The second just closed judged. `gpu_us`: how long the GPU worked in it, or
 * less than 0 where the kernel does not say. True when the rate changed:
 * `rate` and `why` say to what. */
bool framerate_second(framerate *f, double gpu_us);

/* The game stood still or ran at another speed (the menu, fast forward,
 * sleep): the open second is dropped, what was judged stays */
void framerate_pause(framerate *f);

/* The game is somewhere else (a state loaded, a reset): what was judged is
 * dropped too, and the next FR_SETTLE_S are not */
void framerate_moved(framerate *f);

#endif /* DIATOM_FRAMERATE_H */
