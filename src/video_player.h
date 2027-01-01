/* SPDX-License-Identifier: GPL-3.0-only */
/* What MP4's player has over a video beside its controls (DESIGN.md 11.93):
 * the card that names the next episode, what the pill says of where a video
 * goes on from, and X's Details. The player itself, its keys, its picture and
 * its controls, is src/nowplaying_screen.c. */
#ifndef ZYPEROS_VIDEO_PLAYER_H
#define ZYPEROS_VIDEO_PLAYER_H

#include "app.h"
#include "mp4c.h"

/* A queue of videos started, its first at second `at` */
void vplay_from(double at);
/* The player's screen opens, or stands still (locked): no card on it */
void vplay_still(void);
/* Each pass of the player with a video on it: true to draw a frame */
bool vplay_step(unsigned now);
/* The next card is up: A plays the next, B hides it */
bool vplay_card(void);
void vplay_card_hide(void);
/* The card, over the controls whose top is at `band`, `k` of the way up, with
 * A's and B's hints on it where the controls that name them are away; and
 * the pill */
void vplay_draw(app *a, int band, float k);
/* The queue has played to its end: says what is next, or that it is finished */
void vplay_ended(void);
/* Up: the Subtitles panel over `under`, or, for a video with none, the pill
 * that says so */
void vplay_subs(app *a, void (*under)(app *a, void *ctx));
/* What is said, over the picture `pic` that has the controls' top at `band`,
 * `k` of the way up; over the next card while it is up */
void vplay_said(app *a, const SDL_Rect *pic, int band, float k);
/* What Up and Down open, in pills at the top right of a picture whose top is
 * `top`; Down's with `episodes` alone */
void vplay_ways(SDL_Renderer *r, int top, Uint8 al, bool episodes);
/* Down: the season's episodes in a panel over `under`; A plays one */
void vplay_episodes(app *a, void (*under)(app *a, void *ctx));

/* Fit or Fill, kept for every video: which it is, turned at `now`, and how far
 * the picture is on its way from Fit to Fill, 0 to 1 */
bool  vplay_filled(void);
void  vplay_fill_turn(unsigned now);
float vplay_fill(void);

/* How fast video `track` plays: kept for its show, or for the film, as a
 * book's is */
double vplay_speed_of(const char *track);
/* The video that plays is a clip of a game: Left and Right step a picture when
 * it stands, Y is slow motion, and L2 and R2 stay at 4x */
bool vplay_clip(void);
/* Y on a clip: half its speed, or its own again */
void vplay_slow_turn(void);
/* L2 or R2 held (`d` below 0 back), 0 for neither: how fast it winds at `now`.
 * 4x, and on a film twice that every second and a half, to 32x. Never one of a
 * server's, of which only a part is here: vplay_jumps, and the word of the two. */
double vplay_wind(int d, unsigned now);
bool vplay_jumps(void);
const char *vplay_way_word(void);
/* It plays, or goes on by itself as soon as it can (mp4c_to_play, farplay.h) */
bool vplay_plays(void);
/* A picture was stepped to: until the next key, or it plays */
void vplay_stepped(bool on);
bool vplay_is_stepped(void);
/* The part that loops. While one is being chosen A sets each end, B leaves it,
 * and the rest of the keys but those that move are nobody's: true for one it took. */
bool vplay_choosing(void);
bool vplay_choosing_end(void);
bool vplay_choose_key(in_button key);
/* One frame of the player with VHS Effect on, over the whole screen, `k` of
 * its controls, the picture's part `src` at `pic`, NULL while there is none;
 * false with it off */
bool vplay_tape(SDL_Renderer *r, const mu_now *mn, float k, const SDL_Rect *pic, const SDL_Rect *src);
/* How fast it winds, in a pill at the picture's top, without the effect */
void vplay_wind_said(SDL_Renderer *r, int top);
void vplay_wind_pill(SDL_Renderer *r, double x, int top);   /* the same, `x` times, back below 0 */

/* ---- one video, from Album ----
 * It plays beside MP4's queue (mp4c_aside), on the player films have: a game's
 * recording with a clip's keys, and it stays at its end. L1 and R1 are the
 * ones beside it. */
typedef enum { VSIDE_BACK, VSIDE_PREV, VSIDE_NEXT, VSIDE_AWAY } vplay_side_end;
/* One that its server gives as it plays (farplay.h), and the card never has */
typedef struct {
	const char *who;            /* the server, as the screen calls it */
	double len;                 /* as the server says, 0 where it does not */
	/* Asks for it from the start, a second time too: what MP4 plays it by.
	 * False for none. And the end of that, after the player has let go of it. */
	bool (*open)(void *ctx, char *path, size_t n);
	void (*close)(void);
	const char *(*stalled)(void);    /* over "Video stalled": whose, or why there is no network */
} vplay_far;
typedef struct {
	const char *path;           /* from the card's root; NULL for a server's */
	const char *name, *facts;   /* its words in Album */
	const vplay_far *far;       /* NULL for one of the card's */
	bool clip;                  /* a game's recording, not a film */
	bool secret;                /* its picture is for nobody's copy of the screen (private.h) */
	SDL_Texture *still;         /* its own picture, up until the video's first; NULL for none */
	bool prev, next;            /* there are some before it and after */
	/* What can be done with it: Save This Frame and Trim, both NULL for one
	 * that is no recording on the card and Trim alone where this handheld
	 * makes no videos; and Name, after which `name` is the new one */
	void (*frame)(void *ctx);
	void (*trim)(void *ctx, double from, double to);
	void (*rename)(void *ctx);
	void *ctx;
} vplay_side;
vplay_side_end vplay_side_open(app *a, const vplay_side *s);
/* One is open; and it is secret */
bool vplay_side_on(void);
bool vplay_side_secret(void);
/* L1 or R1 on it: true when the player closes for another */
bool vplay_side_step(int d);
/* It played out, and stands at its end; false when it would not open, or the
 * card or the server stopped giving it, which is said, and the player closes */
bool vplay_side_ended(void);
/* Its server went quiet: asked over `under` whether to try it again, from
 * where it was. 0 where it did not, 1 where it plays again, -1 to close. */
int vplay_side_stalled(app *a, void (*under)(app *a, void *ctx));
/* A: from the start again when it stands at its end */
void vplay_side_press(void);
/* Until its first picture is here: its own in `box`, and, under the ring whose
 * middle is (cx, cy), whom it waits for */
void vplay_side_still(SDL_Renderer *r, const SDL_Rect *box);
void vplay_side_waits(SDL_Renderer *r, int cx, int cy);
/* What the player calls the video */
const char *vplay_title(const mu_now *mn);

/* The speeds a clip has: the one `d` after `x` (0: x's own), and its word */
double vplay_speed_after(double x, int d);
void vplay_speed_word(double x, char *out, size_t n);

/* X: the video's Details over `under`, which draws the player. True to lock. */
bool vplay_more(app *a, void (*under)(app *a, void *ctx));

/* The player on episode `ep` of show `al`, for a shot: `what` 0 the card
 * alone, 1 the card over the controls, 2 Details, 3 Details with the Sleep Timer at
 * the end, 4 the pill of a video that goes on from where it was left, 5 the
 * Subtitles panel, 6 to 8 the subtitles in each size, the controls away, 9
 * with them, 10 under the next card, 11 to 14 in Japanese, Korean, Chinese
 * and Russian, 15 with no subtitles, 16 the season's episodes, 17 and 18 the
 * picture filling the screen at 1.5x, with the controls and without; with VHS
 * Effect, 19 playing, 20 its Details, 21 rewound, 22 held, 23 the start of a
 * part chosen; and without it 24 run forward, 25 that start; from VSHOT_REC a
 * game's recording, which has a clip's keys: playing, held, slow, slow and
 * held, a part's start and its end being set, wound back and on, and with VHS
 * Effect playing and held; and a film in the same two, without it and with it,
 * and wound back and on */
#define VSHOT_REC 40
void vplay_shot(app *a, int al, int ep, int what);

/* One of Album's on it, for a shot: "playing" without the controls,
 * "controls", "details"; and a server's that is on its way ("wait"), has no
 * answer ("waits-away") or went quiet ("timeout") */
void vplay_side_shot(app *a, const vplay_side *s, const char *what);

#endif
