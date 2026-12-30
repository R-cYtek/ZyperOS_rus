/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RECORD_H
#define ZYPEROS_RECORD_H

/* A screen recording, the launcher's half (DESIGN.md 11.61): Diatom judges
 * the hold and hands the game to zyrec (diatom/src/rec.h). The launcher says
 * whether this handheld records this system (src/recsys.h) and where the
 * encoder is, makes the pill's words, and says what came of it over the
 * game. */
#include "app.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* RUN's part of it for a game of `s`, onto `keys` (n bytes, its keys joined
 * by tabs): rec=<the encoder>, rec=off where this handheld does not record
 * that system, or nothing where it records none; and recwhole= where the whole
 * screen can be recorded (src/sysrec_screen.h), which a hold in a game that
 * rec= does not make begins. `shots` is where the game's pictures go and its
 * name, or "" */
void record_run_keys(const system_cfg *s, const char *shots, char *keys, size_t n);
/* Behind the game, as often as the launcher looks: the whole screen's
 * recording, its end said over the game, and Diatom told whether one runs */
void record_tick(void);

/* The words of the pill's first moments, "Press MENU + L1 to stop", the keys
 * as this handheld's glyphs, as an ARGB8888 surface on the pill's color in
 * the theme that is on, a pixel a unit; the caller's to free. Drawn off the
 * panel, so while a game has it too. */
SDL_Surface *record_words(SDL_Renderer *r);
/* Its second words, for a recording made smaller for a game that has the GPU
 * full (sysrec_fewer), the same way */
SDL_Surface *record_words_half(SDL_Renderer *r);
/* Those to Diatom, whose pill opens again with them */
void record_half_over(void);

/* All into portkeys's files (PORT_REC_WORDS, PORT_REC_HALF, PORT_REC_HIDDEN), for a recording that runs
 * over a port or begins there; nothing where the screen is not recorded */
void record_words_port(SDL_Renderer *r);

/* "Hidden in the recording", as its pictures become the card */
SDL_Surface *record_words_hidden(SDL_Renderer *r);

/* One recording at a time, whoever makes it: whether one runs, the game's own
 * or the whole screen's (src/sysrec_screen.h), and its end. It is saved, and
 * said as every other. */
bool record_runs(void);
void record_stop(void);
/* The screenshot's button pressed: true where a recording runs, which it ends,
 * or is still being saved, and there is no screenshot then */
bool record_pressed(void);
/* Quick Settings' tile, with no hold (src/record_begin.c). Whether one can be made here: of the
 * paused game under it, or of the screen. And one begun, on the home at once,
 * over a paused game with its first frame after the pause, and over a port by
 * portkeys once the menu has gone, so that nothing of the menu is in it: asked
 * once the sheet has gone.
 * False with nothing begun where one runs or none can be made, or Diatom does
 * not know how, which is said. True is asked, not running: record_runs() is
 * that, over a game once Diatom has answered (HOTKEY key=rec or recwhole, or
 * ERROR code=rec_failed, said as after a hold). */
bool record_can_here(void);
bool record_begin(void);
/* Whether one just begun waits for the paused game or the port to go on: asked once */
bool record_waits(void);
/* In the menu over a port: it ends for a recording to begin (PORT_MENU_RECORD) */
bool record_port_asked(void);
/* record_runs(), and how long it has run, ms: -1 where that is not known */
bool record_now(long *ms);
/* A picture's: one can be made here, and has run `ms`; -1 for none */
void record_shot(long ms);
/* A hold while the screen is shared (src/sharesign.h): said, over the game or
 * not, with how to record */
void record_shared(bool over);
/* Whether the game's own runs, in Diatom */
bool record_games(void);
/* ...and whether it can: RUN named the encoder for it */
bool record_games_can(void);
/* The game is over, whatever came of it */
void record_game_over(void);
/* "Recording failed", over the launcher's own screen */
void record_say_failed(void);

/* What this handheld records, for the tutorial: its whole screen, else the
 * games of the systems in its list, where the card has the encoder */
typedef enum { RECORD_NONE, RECORD_GAMES, RECORD_SCREEN } record_what;
record_what record_here(void);

/* The pill in small on the tutorial's stage, `ms` into a recording: its top
 * right corner at (right, y), `k` of its size, at `op`. Its words and its
 * picture are kept from frame to frame, and made again as they change;
 * record_pill_free lets go of them */
void record_pill_draw(SDL_Renderer *r, float right, float y, float k, unsigned ms, float op);
void record_pill_free(void);

/* The pill as Diatom draws it, `ms` into a recording, at the top right of
 * the frame being drawn: for a shot. `bar`: as the launcher has it, in its
 * top bar (src/recsign.h). `which`: 0 its first words, 1 that
 * it is made smaller, 2 that a private screen is not in it */
void record_pill_shot(SDL_Renderer *r, unsigned ms, bool bar, int which);
/* The same of a screen that is shared: recpill_look's `share` */
void record_share_shot(SDL_Renderer *r, int share, bool bar);
/* "1" to "4", or "tv", as that */
int share_shot_parse(const char *s);

/* What Diatom said over the game (main.c's on_hotkey): "rec" as one starts,
 * its words sent; "recwhole", a hold that is the whole screen's; "recstop", a
 * press that ends that one; "recshared", a hold while the screen is shared;
 * "norec", a hold in a system that is not recorded, whose
 * screenshot comes next; "rec-saved" with the file, "rec-failed" with where
 * it would have been, and both with "-full" after them where the card had no
 * room, the first with "-big" where its file came to the largest there is,
 * and with "-end" where the game's end ended it: said on the home then. True
 * when it was one of them. */
bool record_said(app *a, const char *key, const char *path);
/* Whether the screenshot just said was such a hold's: asked once */
bool record_refused(void);

#endif
