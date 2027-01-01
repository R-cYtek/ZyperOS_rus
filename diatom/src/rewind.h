/* The last half minute of a game, kept to go back into.
 *
 * Libretro has no rewind: it has a state, the whole machine at one moment,
 * and a core that runs forward from it. So what is kept is a tape of cells,
 * each a few frames long:
 *
 *   the state at its start, as what changed since the cell before it, packed.
 *       A state differs from the last one in a few bytes in a hundred, so a
 *       SNES's 800 KB is some 7 KB on the tape.
 *   what the core was told of the pad in each of its frames: every answer
 *       cb_input_state gave, in the order asked. The state and those answers
 *       run again are the same frames again, so any frame of the cell can be
 *       gone back to, not its start alone.
 *   every second picture, packed (each one, of a game that draws fewer). Going back shows these, so the core runs
 *       nothing backwards and a heavy game goes back as smoothly as a light
 *       one: it is asked once, as the player lets go.
 *
 * The change between two states is their exclusive or, which is the same
 * change both ways, so the tape is walked back and forward alike from the one
 * whole state it keeps, and the oldest cell is dropped without touching the
 * next.
 *
 * On the game's thread: the core's serialize, a copy of a picture and of the
 * pad's answers. The comparing and packing are a thread's of its own. Where
 * that thread is behind, a state or a picture is left out rather than waited
 * for: the cell is longer, or has a picture fewer.
 *
 * Pure of the frontend: it calls the core's three state functions, given at
 * the start, and nothing else, so test/rewind_test.c drives it with no core
 * and no port. */
#ifndef DIATOM_REWIND_H
#define DIATOM_REWIND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A moment is a count of frames run since rw_start: 0 before the first */
typedef struct {
	size_t (*size)(void *ctx);                     /* a state's bytes now, 0 for none */
	bool   (*take)(void *ctx, void *to, size_t n);
	bool   (*put)(void *ctx, const void *from, size_t n);
	void    *ctx;
	uint64_t (*now_us)(void);
} rw_core;

typedef struct { int w, h, bpp; const void *px; long at; } rw_pic;   /* rows packed, w * bpp */

/* A tape of `seconds` at `fps`, never past `room` bytes, for one game; false
 * (and said by the caller) without the memory or the thread for it. */
bool rw_start(const rw_core *core, double seconds, double fps, size_t room);
void rw_stop(void);
bool rw_on(void);

/* ---- while the game runs ---- */

/* Before a frame: takes a state when one is due. `spare_us` is what the turn
 * has left over by the last frames' cost; a state that would not fit waits,
 * for as long again as a cell lasts, for a turn that has the time. */
void rw_frame_begin(double spare_us);
/* An answer cb_input_state gave the core in this frame */
void rw_input(int16_t v);
/* After it, with the frame's picture, or NULL for none new */
void rw_frame_end(const void *px, int w, int h, size_t pitch, int bpp);
/* The game is not where it was by running (a state loaded, a reset, an option
 * changed): the next frame begins a cell */
void rw_cut(void);

/* Places on the tape that have a name. A load or a reset is a cut the player
 * can undo: the tape goes through it, and the last moment before it has the
 * name. A cut takes a moment of its own, with no frame in it, so that the
 * machine before it and the one after it are two places. */
typedef enum { RW_NONE, RW_LOAD, RW_RESET, RW_SAVE, RW_MARK } rw_what;
/* As rw_cut, for RW_LOAD or RW_RESET. True when it took a moment: what counts
 * the frames beside the tape counts one too. */
bool rw_cut_for(rw_what what);
/* The moment `at` is `what`: the newest while the game runs, any while it is
 * held. Nothing right after a cut, whose machine is not on the tape yet. */
void rw_index(long at, rw_what what);

/* ---- going back ---- */

/* The game stands still: the moment it is at is kept too. False with nothing
 * to go back to. */
bool rw_hold(void);
long rw_first(void);                       /* the oldest moment there is, held */
long rw_last(void);                        /* the newest, where the hold began */
/* The picture at a moment, or the nearest before it (after it, at the tape's
 * start); its `at` is the moment it is of. False where there is none. Good
 * until the next call. */
bool rw_show(long at, rw_pic *out);
/* The state before `at` made ready while the tape is held there, a turn's few
 * steps at a time, so that letting go waits for none of them */
void rw_follow(long at);
/* The moment of the state before `at`: landing there runs no frame first */
long rw_kept(long at);
/* The state before `at` goes to the core, which is then `*behind` frames
 * short of it: the caller runs those with rw_replay's answers. The tape goes
 * on from `at`; what came after is kept for rw_undo. */
bool rw_land(long at, int *behind);
/* The frame `i` of those: its answers come from rw_replay_input until the
 * next call. After the last, rw_replay_end. */
void rw_replay(int i);
bool rw_replaying(void);
int16_t rw_replay_input(void);
void rw_replay_end(void);

/* A landing that came to nothing: the machine the hold began with goes to the
 * core again. False when that is refused too. */
bool rw_return(void);
/* The same while the tape is held, for a state of it: the tape stays */
bool rw_began(void);

/* Whether there is a rewind to undo: one landed no more than RW_UNDO_SECONDS
 * of play ago, and not played past where it began (a return to the mark is
 * for all of them). Two of them that close are one. */
#define RW_UNDO_SECONDS 10
bool rw_can_undo(void);
/* Back to where that rewind began, the tape as it was */
bool rw_undo(void);

/* What `at` is, and the next place with a name before it (`dir` -1) or after
 * it (1): -1 with none that way */
rw_what rw_index_at(long at);
long rw_index_from(long at, int dir);
/* Going back from `from` to `to`: the last moment before a load or a reset
 * that lies on the way, or -1; and which of them comes first after `at` */
long rw_cut_between(long from, long to);
rw_what rw_cut_after(long at);

/* The practice mark: a place on the tape like the others, one at a time, set
 * while it is held. It goes with the tape: past its start, with a rewind to
 * before it (an undo brings it back), and as the game ends, as a saved tape
 * has no marks. So it is always one that a rewind shows. */
bool rw_mark(long at);
bool rw_marked(long *at);                  /* one there is, and its moment */
/* As rw_land, to the mark: the tape goes on from it, and rw_undo is back to
 * where this hold began, whatever was rewound before. */
bool rw_land_mark(int *behind);
/* The rewinds until now are not to be undone */
void rw_forget_undo(void);

/* The machine at `at` for a look at it, the game held still: as rw_land's
 * `behind` and replay, and the tape stays as it is */
bool rw_peek(long at, int *behind);

/* The newest `seconds` of the tape in one piece (rewsave.h), up to the machine
 * as it is now: the states' changes and the answers, no pictures. malloc'd;
 * NULL without a tape. And a tape just started given one back: its newest
 * moment is the machine's now. False, and the tape untouched, where the
 * piece is not whole. */
uint8_t *rw_pack(double seconds, size_t *n);
bool rw_unpack(const uint8_t *p, size_t n);
/* The same for a clip (clipfile.h), while the tape is held too: it says where
 * the tape was cut, which rw_thin does not join across */
uint8_t *rw_pack_clip(double seconds, size_t *n);
/* A piece with a state every `every` seconds in place of one every few
 * frames: the frames between are run again from it. Of the piece alone, on
 * any thread. malloc'd; NULL for one that is not whole. */
uint8_t *rw_thin(const uint8_t *p, size_t len, double every, size_t *n);
/* How many frames a piece has */
long rw_piece(const uint8_t *p, size_t n);
/* A part of a tape that is held, from the state before `from` to the machine
 * as it is now, which the caller has run to `to` */
uint8_t *rw_cut_out(long from, long to, size_t *n);
/* As rw_peek, for a picture of `at`: `*behind` is never 0, so the frame that
 * draws it is run */
bool rw_peek_to(long at, int *behind);
/* No picture was kept of the frames around `at` (rw_unpack's): the moment of
 * the first of them, or -1. rw_paste gives it one, the caller having run the
 * frame (rw_peek); with no `px` it is not asked for again. */
long rw_bare(long at);
/* The cell a moment begins: its state goes to the core, and `*frames` are to
 * be run with rw_replay's answers; false where none begins there */
bool rw_cell(long at, int *frames);
/* A picture for a moment of the tape as its frames are run again */
void rw_picture(long at, const void *px, int w, int h, size_t pitch, int bpp);
void rw_paste(long at, const void *px, int w, int h, size_t pitch, int bpp);

/* For the log: what is kept and what it cost the game's thread */
typedef struct {
	long   cells, moments;
	size_t bytes, state;                   /* on the tape; one state whole */
	long   states, pics, states_late, pics_left;
	double take_ms, take_max_ms;           /* a state, on the game's thread */
	double pack_ms;                        /* a state, on the tape's */
	long   walked;                         /* states gone through on the way to others */
} rw_stats;
void rw_figures(rw_stats *out);

#endif
