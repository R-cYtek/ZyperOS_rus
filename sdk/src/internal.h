/* SPDX-License-Identifier: MIT */
/* libzyper's own side: what its files share and no app sees. */
#ifndef ZYPER_INTERNAL_H
#define ZYPER_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include <zyper/zyper.h>

/* ---- What the handheld is (facts.c) ----
 *
 * Read from a text file the system gives the app (the env ZY_FACTS), one
 * `key value` a line. The library links no table of handhelds and knows no
 * name: a new handheld is a new file. */

enum { ZY_HOW_NONE, ZY_HOW_KEY, ZY_HOW_AXIS };

/* A button's cap, and the mark on one that carries a mark and no word */
enum { ZY_CAP_ROUND, ZY_CAP_PILL, ZY_CAP_ROCKER, ZY_CAP_DPAD, ZY_CAP_SHOULDER, ZY_CAP_STICK,
       ZY_CAP_CRESCENT, ZY_CAPS };
enum { ZY_ICON_NONE, ZY_ICON_SQUARE, ZY_ICON_PLAY, ZY_ICON_DOTS, ZY_ICON_STICK, ZY_ICONS };

struct zy_fact_button {
	int  how;         /* ZY_HOW_KEY: an EV_KEY code. ZY_HOW_AXIS: an EV_ABS
	                   * code, down while its value has `sign`'s sign */
	int  code;
	int  sign;
	char label[16];   /* as printed */
	int  cap;         /* ZY_CAP_* */
	int  icon;        /* ZY_ICON_* */
	bool cap_colored; /* the cap has a color of its own, cap_rgb (0xRRGGBB);
	                   * not set, it is the body's dark */
	unsigned cap_rgb;
};

struct zy_fact_stick {
	bool present;
	int  axis_x, axis_y;   /* EV_ABS codes: + is right and down */
	int  dead;             /* the pad's units out of the middle */
};

struct zy_facts {
	int  screen_w, screen_h;   /* pixels, landscape */
	int  aspect_w, aspect_h;
	char pad[64];              /* the pad's name as the kernel has it, or "" */
	struct zy_fact_button button[ZY_BUTTONS];
	struct zy_fact_stick  stick[2];
	bool rumble;
	bool lights;
	unsigned light_signs;      /* the signs its LEDs have, a bit each (1u << ZY_LIGHT_DONE) */
	float mm_w, mm_h;          /* the panel's lit area, landscape; 0 where not said */
	char battery[64];          /* the battery's name under /sys/class/power_supply, or "" */
};

/* A handheld of no kind: a 4:3 screen of 1024 x 768, every button with its
 * plain name, no pad, no stick. What a computer is with no facts given. */
void zy__facts_plain(struct zy_facts *f);
/* The file at `path` over the plain ones. False with zy_error set for a
 * file that is not there or is not a facts file. */
bool zy__facts_read(struct zy_facts *f, const char *path);
/* A button's name in a facts file ("a", "l1", "select"), or NULL */
const char *zy__button_word(zy_button_id b);

/* ---- Events (input.c, life.c) ---- */

/* Button events waiting for zy_poll. A pad's node keeps 64 to 128 reports
 * for a reader, a press being two of them and a press and its release
 * four: where nobody reads, the kernel's own buffer is full first, it says
 * so, and the pad is asked what is held (input.c's read_state). 256 is
 * more than a node hands over at one read, so on a handheld this queue
 * loses nothing the kernel did not lose first. */
#define ZY_QUEUE 256
#define ZY_LIFE  8    /* and PAUSE, RESUME, QUIT, CARD, CARD_DONE, CARD_PROGRESS */

struct zy_axis {
	int  min, max, flat;   /* as the pad says them */
	int  value;
	bool known;            /* the pad said its range */
};

struct zy_input {
	int  fd;                       /* the pad's node, or -1 */
	char node[64];                 /* and its path, for the motor (rumble.c) */
	bool down[ZY_BUTTONS];
	zy_event queue[ZY_QUEUE];
	int  head, count;
	bool dropping;                 /* the queue was full and said so, until it is read empty */
	/* A button that went down inside a question or the keyboard and is
	 * still held as it closes: its release is the modal's too, never the
	 * app's, which saw no press */
	bool swallow[ZY_BUTTONS];
	struct zy_axis stick_axis[2][2];   /* [stick][x, y] */
};

/* Find the pad the facts name and open it, read only and never grabbed.
 * With none, the keyboard is the buttons. */
void zy__input_open(zy_app *app);
void zy__input_close(zy_app *app);
/* Read what the pad and SDL have, into the queue */
void zy__input_pump(zy_app *app);
/* One report of the pad, as the kernel words it (type EV_KEY or EV_ABS, a
 * code, a value): what the pad's node is read into, and what the check
 * feeds by hand */
void zy__input_report(zy_app *app, int type, int code, int value);
/* The range an axis reports, where the pad's node could not be asked */
void zy__input_range(zy_app *app, zy_stick_id stick, int min, int max, int flat);
/* A key of the keyboard down or up, by SDL's scancode */
void zy__input_key(zy_app *app, int scancode, bool down);
/* Every button up, with no event */
void zy__input_reset(zy_app *app);
/* The app runs again after a pause: the presses still waiting are dropped,
 * what the pad sent meanwhile is read past, and what is held is asked anew */
void zy__input_resume(zy_app *app);
/* A button down or up by its name, as the script says it (keys.c) */
void zy__input_set(zy_app *app, zy_button_id b, bool down);
/* Whether the queue has room for `n` more events */
bool zy__input_room(zy_app *app, int n);

/* A question or the keyboard takes the buttons for itself (ask.c, type.c):
 * what is held as it opens, kept for when it closes */
struct zy_modal {
	bool down[ZY_BUTTONS];
};
void zy__modal_open(zy_app *app, struct zy_modal *m);
/* It closes. The presses still waiting were made in it and go with it. A
 * button the app saw go down and that came up meanwhile comes up for the
 * app now; one that went down in it and is still held never comes up for
 * the app. zy_button is the truth all along. */
void zy__modal_close(zy_app *app, const struct zy_modal *m);
/* Whether an event the system brought ends a question or the keyboard at
 * once: a pause, a quit, the second card gone out */
bool zy__modal_cut(zy_app *app, zy_event_type type);

/* The signals the system speaks to an app with, taken and given back */
bool zy__life_open(void);
void zy__life_close(void);
/* The next of PAUSE, RESUME and QUIT a signal brought, or ZY_EV_NONE */
zy_event_type zy__life_next(void);

/* ---- A script for the buttons (keys.c) ----
 *
 * The env ZY_KEYS names a file of steps, each at a frame: a button down or
 * up, a picture of the frame, a quit. With one, the script is the buttons
 * (the pad and the keyboard are not read) and the library's clock counts
 * frames, so the same script draws the same frames. */

enum { ZY_STEP_DOWN, ZY_STEP_UP, ZY_STEP_SHOT, ZY_STEP_QUIT, ZY_STEP_CARD2, ZY_STEP_UNTIL, ZY_STEP_PAUSE,
       ZY_STEP_RESUME, ZY_STEP_TYPE };

struct zy_step {
	long frame;       /* the frame it is for, the first being 1 */
	int  what;        /* ZY_STEP_* */
	int  button;      /* for DOWN and UP; for CARD2, 1 for in and 0 for out;
	                   * for UNTIL, the most frames of a panel it waits */
	int  line;        /* the script's line it was written on */
	char name[48];    /* for SHOT, and for UNTIL the mark */
	const char *text; /* for TYPE: what is typed, in the script's own text... */
	int  text_n;      /* ...and its bytes */
	/* A `press` is a DOWN and an UP a frame later. Its UP does not wait
	 * for an `until` written between the two: `armed` once its DOWN is
	 * given, `done` once it is given itself, before its turn */
	bool of_press, armed, done;
};

/* The frames of a panel `until` waits where its line says none: a minute */
#define ZY__UNTIL_MOST 3600
/* The marks a script can wait for at once, by their names */
#define ZY__MARKS 16
/* The status a run ends with when its script cannot go on: a mark that did
 * not come in its time, a text for a keyboard that is not open */
#define ZY__KEYS_STATUS 87

struct zy_script {
	bool  on;
	struct zy_step *step;
	int   n, next;    /* the steps, and the first not yet done */
	char  shots[512]; /* the folder a shot's picture goes to */
	char  file[512];  /* the script's own path, for what is said of a line */
	char *text;       /* the script as read: a TYPE step's text is in it */
	struct {
		char     name[48];
		unsigned count;   /* how often the app marked it and no `until` took it */
	}     mark[ZY__MARKS];
	int   marks;
	bool  waiting;    /* an `until` waits for its mark: no frame is counted */
	unsigned wait_ms; /* since when, by SDL's clock */
	unsigned long wait_round;   /* the round of the app's loop it began in */
	long  held_at;    /* the frame an `until` was first held back at by a question
	                   * or the keyboard still on the screen; 0 for none */
	const struct zy_step *typing;   /* a TYPE step the keyboard is to do now */
};

/* ZY_KEYS read, where it is set: false with zy_error set for a script that
 * may not be read here or has a line that is no step */
bool zy__keys_open(zy_app *app);
void zy__keys_close(zy_app *app);
/* The steps of the frame being made, into the queue as far as it has room:
 * zy_poll's, in the pad's place */
void zy__keys_pump(zy_app *app);
/* The shots asked of the frame that is counted now: the one about to be
 * shown (zy_present's), or with `unshown` a round of the app's loop that
 * showed nothing, whose picture is the one last shown */
void zy__keys_frame(zy_app *app, bool unshown);
/* A frame was shown, under a script with a picture still to take: kept, for
 * a shot in a round that shows nothing */
void zy__keys_keep(zy_app *app);
/* Whether the round that ends now is a frame of the script: not while an
 * `until` waits for its mark, when the script's frames stand still */
bool zy__keys_counts(zy_app *app);
/* The text a TYPE step gives the keyboard that is open, its bytes into *n;
 * NULL for none now. Asked once: the step is done with it. */
const char *zy__keys_typed(zy_app *app, int *n);
/* The run ended, with the script's line and why: it cannot go on */
void zy__keys_fail(zy_app *app, const struct zy_step *step, const char *why)
#if defined(__GNUC__) || defined(__clang__)
	__attribute__((noreturn))
#endif
	;
/* The pace of a panel kept by the clock, where nothing else keeps it */
void zy__pace(zy_app *app);
/* A round of the app's loop that showed nothing, counted as a frame:
 * zy_poll's, as it is entered again after it said there was no event */
void zy__frame_unshown(zy_app *app);
/* The script's text into steps: false with the line's number and what is
 * wrong with it in `why`. For free(). */
bool zy__keys_parse(zy_app *app, const char *text, struct zy_step **steps, int *n, char *why, size_t room);
/* Whether a script at `path` may be read: any on a computer, and on a
 * handheld only one on a file system the app has read only that is not in
 * the app's own pack, `pack` */
bool zy__keys_allowed(const char *path, const char *pack, bool handheld, char *why, size_t room);

/* ---- Folders (dirs.c) ---- */

#define ZY__DIRS   5   /* zy_dir_id's */
/* The stand-in's cards wear the box's rules while the app is open (dirs.c):
 * what the box has read only is read only there, by its mode. `modes` sets
 * them, again after a change at a card's top; `free` gives every write bit
 * back, for a change the system would make and as the app closes. */
void zy__standin_modes(zy_app *app);
void zy__standin_free(zy_app *app);
#define ZY__PICKED 4   /* the most folders a player picks for one app */

struct zy_dirs {
	char *path[ZY__DIRS];   /* by zy_dir_id; NULL for none. ZY_DIR_CARD2's is
	                         * the second card's place whether it is in or not */
	/* The second card: its stage, whose one folder path[ZY_DIR_CARD2] names;
	 * the card is in while that folder is on another filesystem than the
	 * stage is */
	char *stage;
	bool  card2_in;
	unsigned card2_ms;      /* when it was last looked at, by SDL's clock */
	char *picked[ZY__PICKED];
	int   npicked;
	bool  whole;            /* path[ZY_DIR_CARD] is a whole card's top */
	bool  standin;          /* the cards are a computer's stand-in */
	char *art;              /* the folder of the system's art, once asked for */
	bool  art_asked;
	bool  room_said;        /* ZY_CARD_ROOM's two numbers */
	unsigned long long room_total, room_free;
};

/* How often the second card is looked for, at the most: twice a second */
#define ZY__CARD2_MS 500
/* How often an app that asked to be kept awake says so again */
#define ZY__AWAKE_MS 10000
/* The status zy_pick_folder ends the app with, and the file it leaves in
 * the app's own folder first: launch.sh's run_app knows both (APP_PICK) */
#define ZY__PICK_STATUS 86
#define ZY__PICK_FILE   ".zy-pick"

bool zy__dirs_open(zy_app *app);
void zy__dirs_close(zy_app *app);
/* The second card looked for, where the app has a place for one and it is
 * time: true when it went in or came out since the last look */
bool zy__dirs_tick(zy_app *app);
/* The stand-in's second card put in or taken out, as a script says: true
 * when that changed anything, which is one ZY_EV_CARD */
bool zy__dirs_card2(zy_app *app, bool in);
/* The app's wish to stay awake said to the system, where it has one and
 * listens, and it is time */
void zy__awake_tick(zy_app *app);
/* Where a file an app names is: `file` inside its pack (ZY_DIR_APP), with no
 * ".." in it, or, where it starts with "/", the path itself, as an app makes
 * one from zy_dir. False with zy_error set, in `what`'s name, for no name, a
 * ".." or a path longer than `room`. */
bool zy__app_file(zy_app *app, const char *file, char *path, size_t room, const char *what);

/* ---- What the system changes on a card (card.c) ----
 *
 * On a handheld a request is one record written into the pipe the env
 * ZY_CARD_ASK names, and its answer one read from the pipe ZY_CARD_SAID
 * names; the system's own words for both are its src/cardask.h, and make
 * check-sdk hands what this library wrote to the system's reader. On a
 * computer the library does the change itself in the stand-in, by the same
 * rules, and still answers on a later round of the app's loop. */

#define ZY__CARD_RECORD    1024
/* A path's most bytes in a record of a send's list or of a move, as the
 * app has it: 511 under a card, and the longer card's name with its slash */
#define ZY__CARD_PATH_MAX  525
#define ZY__CARD_MARK      0x5c
#define ZY__CARD_NAME_MAX  255
#define ZY__CARD_A         8
#define ZY__CARD_A_ROOM    256
#define ZY__CARD_B         264
#define ZY__CARD_B_ROOM    760
#define ZY__CARD_SAID      8
#define ZY__CARD_SAID_MARK 0xc5
/* How far a copy is, which the system says a few times a second while one
 * runs: the mark, three zeros, the request's number, the bytes copied and
 * the bytes there are, each four bytes with its low byte first */
#define ZY__CARD_FAR       16
#define ZY__CARD_FAR_MARK  0xc6
/* How often the stand-in says the same, by the library's clock, and how
 * much of a file it copies in one round of the app's loop: the system's own
 * numbers (its CARDASK_FAR_MS and CARDDO_PIECE) */
#define ZY__CARD_FAR_MS    250
#define ZY__CARD_PIECE     (256 * 1024)
enum { ZY__CARD_MAKE = 1, ZY__CARD_RENAME, ZY__CARD_REMOVE, ZY__CARD_BIOS_PUT, ZY__CARD_BIOS_REMOVE,
       /* A send to another handheld (send.c): one path of its list, in the
        * record's second text with "+" as its first; then the request, whose
        * first text is how many paths the list has, in digits. They go with
        * one number, the request's, and only the request is answered. */
       ZY__CARD_SEND_PATH, ZY__CARD_SEND,
       /* "This is there now" (zy_moved): where a thing was, in the second
        * text with "+" as the first; then where it is, with "f" or "d" as
        * the first. One number for the two, and neither is answered. */
       ZY__CARD_MOVED_FROM, ZY__CARD_MOVED };
/* A send's three other ends, in the answer's place for a result (done is
 * "all were sent"): numbers of their own, far from a card's results */
enum { ZY__SEND_PART = 32, ZY__SEND_NONE, ZY__SEND_REFUSED };
#define ZY__CARD_REPLACE   1
/* The answers that wait for zy_poll: one request is at work at a time, so
 * more than one waits only where the app did not read */
#define ZY__CARD_ANSWERS   4

struct zy_card {
	int      ask, said;       /* the two pipes, -1 until asked for or with none */
	bool     opened;
	unsigned next;            /* the next request's number */
	unsigned pending;         /* the request at work; 0 for none */
	bool     here;            /* it was done here, in the stand-in: its result waits... */
	zy_card_result here_result;
	unsigned long here_round; /* ...for the round after this one */
	struct {                  /* a BIOS file the stand-in copies, a piece a round */
		bool on, replace;
		int  src, dst;
		char dir[1200], file[ZY__CARD_A_ROOM], old[ZY__CARD_A_ROOM];
	}        job;
	bool     putting;         /* the request at work is a BIOS file's copy */
	bool     sending;         /* ...or a send to another handheld (zy__card_send) */
	bool     moves_owed;      /* a move could not be said (zy__card_moved): the system is still to be told that much */
	bool     moves_void;      /* ...and so this run's list is void: no later move waits for room, to the run's end */
	unsigned long long done, total;   /* how far it is */
	unsigned far_ms;          /* when the stand-in last said so */
	bool     far_said;
	zy_card_result refused;   /* why the last call said 0 */
	struct {
		unsigned id;
		zy_card_result result;
	}        answer[ZY__CARD_ANSWERS];
	int      head, count;
	unsigned char part[ZY__CARD_FAR];    /* an answer read in two pieces */
	int      npart;
	char     bios_dir[1200];  /* zy_card_bios_dir's answer, until the next */
};

void zy__card_open(zy_app *app);
void zy__card_close(zy_app *app);
/* What the system answered, or the stand-in's result once its round is
 * over: ZY_EV_CARD_DONE or ZY_EV_CARD_PROGRESS for zy_poll to give, or
 * ZY_EV_NONE */
zy_event_type zy__card_tick(zy_app *app);
/* The number of the request at work, for ZY_EV_CARD_PROGRESS */
unsigned zy__card_pending(zy_app *app);
/* The answer that event carries, in the order they came */
void zy__card_take(zy_app *app, unsigned *id, zy_card_result *result);
/* A name for a new folder or file at a card's top: ZY_CARD_DONE for one a
 * card takes and nobody has, else ZY_CARD_BAD_NAME or ZY_CARD_OWN */
zy_card_result zy__card_name_new(const char *name);
/* The same for something already there: one name, and nobody's */
zy_card_result zy__card_name_there(const char *name);
/* The `i`th name at a card's top that is the system's own, which the box
 * gives an app as an empty folder; NULL past the last */
const char *zy__card_hidden(int i);
/* Whether a folder named `name` in a games root is its ports */
bool zy__card_ports(const char *name);
/* A folder of a games root, or at a card's top, whose games are programs */
bool zy__card_runs(const char *name);
/* The i-th folder kept read only inside the player's folder `top`; NULL
 * past the last */
const char *zy__card_runs_in(const char *top, int i);
/* A design's key as the system's art spells it, for `key` in any case of
 * its letters; NULL for none */
const char *zy__art_key(const char *key);
/* A request as the system reads it, into `record`; false for one it would
 * drop. For the pipe, and for the check. */
/* A send asked of the system (card.c): the list and the request written to
 * the system's pipe. False where it could not be asked (zy_error says why);
 * true, and zy__card_tick gives ZY_EV_SEND_DONE when the system answers,
 * with the end in app->send. */
bool zy__card_send(zy_app *app, const char *const *paths, int n);
/* A move said to the system (moved.c): its two records, with nothing to
 * wait for. True on a computer too, where there is no system to tell. */
bool zy__card_moved(zy_app *app, const char *from, const char *to, bool dir);
/* A move was made and cannot be said at all (a path the library does not
 * pass on): the system is told that one is missing */
void zy__card_move_missing(zy_app *app);
bool zy__card_record(unsigned char record[ZY__CARD_RECORD], int what, int card, bool replace, unsigned id,
                     const char *a, const char *b);

/* ---- The look (look.c) ---- */

struct zy_words;   /* a language's file of the app's words, read */

struct zy_look {
	zy_theme theme;
	char     lang[24];
	bool     words_read;
	struct zy_words *words[3];   /* the language's, its first part's, English's */
};

void zy__look_open(zy_app *app);
void zy__look_close(zy_app *app);

/* ---- Drawing (shape.c, text.c, glyph.c) ----
 *
 * Inside the library a place is in pixels, as a float, and every drawing
 * goes through the pose: a scale about a point and a share of its
 * solidness, which is how a panel opens from 96% and a pressed answer
 * shrinks with its word. */

struct zy_pose {
	float k;          /* the scale: 1 is as laid out */
	float ox, oy;     /* a pixel at p is drawn at p * k + o */
	float alpha;      /* 0 to 1, over each color's own */
};

/* The pose with one more step in it: scaled by `k` about (cx, cy), and
 * `alpha` of what it was. Put back what it returns. */
struct zy_pose zy__pose_push(zy_app *app, float cx, float cy, float k, float alpha);
void zy__pose_pop(zy_app *app, struct zy_pose was);

/* Units to pixels as a float, for a part smaller than a unit matters to */
float zy__pxf(zy_app *app, float units);
/* False, with zy_error set, for an app with no renderer */
bool zy__can_draw(zy_app *app, const char *what);

/* A box with round corners, in pixels: its straight edges as given and its
 * corners smooth. `soft` pixels of its edge fade to nothing outward (a
 * glow), 0 for a plain shape. */
void zy__round(zy_app *app, float x, float y, float w, float h, float r, float soft, zy_color c);
/* A filled shape with no dent (a triangle, an arrow), its corners in order,
 * smooth at its edges: `n` pairs of x and y, ZY__CORNERS at most */
#define ZY__CORNERS 64
void zy__poly(zy_app *app, const float *xy, int n, zy_color c);
/* The triangle that says a list goes on over its window (`up`) or under it,
 * in text-dim: its middle and its box's top in units (details.c, sheet.c) */
void zy__more(zy_app *app, int cx, int top, bool up);
/* A box with round corners filled with a picture: `tex` over the whole box,
 * tinted with `c` (zy_image_draw_round) */
struct SDL_Texture;
void zy__round_tex(zy_app *app, struct SDL_Texture *tex, float x, float y, float w, float h, float r, zy_color c);
/* A part of a ring, in pixels and degrees (zy_ring) */
void zy__arc(zy_app *app, float cx, float cy, float r, float width, float from, float to, zy_color c);

/* A line of text as it is drawn: a texture in white, tinted as it is put */
struct zy_line {
	int w, h;         /* pixels */
	int base;         /* its baseline under its top */
	int cap;          /* a capital's height */
};

/* The line `utf8` at `px` pixels an em, SemiBold or Regular, from the cache
 * or drawn into it; NULL for an empty line or with no typeface. `marks`
 * keeps it in Lexend whatever its characters: a button's letters. The line
 * is good until the next call. */
const struct zy_line *zy__line(zy_app *app, int px, bool semibold, bool marks, const char *utf8);
/* Put it with its top left corner at (x, y) pixels */
void zy__line_put(zy_app *app, const struct zy_line *line, float x, float y, zy_color c);
/* Put it with its left end at x and its capitals' middle at `mid` */
void zy__line_put_mid(zy_app *app, const struct zy_line *line, float x, float mid, zy_color c);
/* Where a line too long for `room` pixels is `ms` after it began to slide:
 * how far left of its place, 0 to its width less the room */
float zy__slide_at(zy_app *app, float over, unsigned ms);
/* How long the line of this text at this place has been sliding. Each line
 * has a clock of its own, started the frame it was first asked for, so the
 * lines of one focus start together; a line not asked for is forgotten. */
unsigned zy__slide_ms(zy_app *app, const char *utf8, size_t n, float x, float y);
/* How solid a sliding line is at `x` in its place from x0 to x1: fading to
 * nothing over the design's 36 units at an end it is cut at */
float zy__slide_fade(zy_app *app, float x, float x0, float x1, bool cut_left, bool cut_right);
/* How wide `utf8` is at that size, with nothing drawn; a capital's height
 * into *cap where it is not NULL. -1 with no typeface. */
int zy__line_width(zy_app *app, int px, bool semibold, bool marks, const char *utf8, int *cap);
/* How wide the first `n` bytes of `utf8` are where the whole of it is
 * drawn (zy__line): in the face the whole line has, which a part of it
 * measured alone may not have. For a place inside a line, as a field's
 * caret is. -1 with no typeface. */
int zy__prefix_width(zy_app *app, int px, bool semibold, const char *utf8, size_t n);
/* Which characters of `utf8` the face it is drawn in has not, and so
 * leaves out of the line: true into lacks[i] for its i-th character, `most`
 * of them at the most. Returns how many characters were looked at. For a
 * field that must show that a character is there, drawn or not. */
int zy__line_lacks(zy_app *app, int px, bool semibold, const char *utf8, bool *lacks, int most);
/* Whether a line may end between these two characters with no space there:
 * where one of them is Chinese or Japanese, but not before a mark that
 * closes (。 ？ 」) or a small kana, nor after a mark that opens (「 （).
 * The launcher's own rule (src/linebreak.c). */
bool zy__may_break(unsigned before, unsigned after);
/* `utf8` in lines no wider than `maxw` pixels: each line's start and length
 * in bytes into `at` and `len`, `most` of them at most. Returns how many
 * there are in all, which may be more than `most`. */
int zy__wrap(zy_app *app, int px, bool semibold, const char *utf8, int maxw,
             const char **at, int *len, int most);
/* A role's size in pixels on this screen, and whether it is SemiBold */
int zy__role_px(zy_app *app, zy_text_role role, bool *semibold);
void zy__text_close(zy_app *app);

/* The system's faces, for a typeface an app opens (font.c): Lexend first,
 * then the cuts for Chinese, Japanese and Korean, and Cyrillic's (Inter) */
enum { ZY_FACE_LEXEND, ZY_FACE_ZH, ZY_FACE_JA, ZY_FACE_KO, ZY_FACE_RU, ZY_FACE_SETS };
/* A Cyrillic letter: Lexend has none, and only these are looked for in
 * Cyrillic's face, so no other line changes its own */
static inline bool zy__cyrillic(unsigned c) { return c >= 0x0400 && c <= 0x04FF; }
/* SDL2_ttf, started the first time anything needs it and for as long as the
 * app is open; false where it does not start */
bool zy__ttf(zy_app *app);
/* The folder of the system's faces; NULL where Lexend is not in it */
const char *zy__faces_dir(zy_app *app);
/* A face's file in that folder, its Regular or its bold */
const char *zy__face_file(int set, bool bold);
/* Every typeface the app still has open, closed: before the renderer goes */
void zy__fonts_close(zy_app *app);
/* What a typeface cost so far: the glyphs it drew into its atlas, the
 * kernings it asked of a face, and the pieces of the atlas it gave the GPU
 * (`uploads` may be NULL). For the check. */
void zy__font_counts(zy_font *font, unsigned long *drawn, unsigned long *asked, unsigned long *uploads);

/* ---- Pictures (decode.c, image.c) ---- */

/* A PNG's or a JPEG's `n` bytes as pixels of red, green, blue and alpha, no
 * side over `most` (0: as it is), for free(); its size into *w and *h, and
 * whether every pixel is solid into *opaque where that is not NULL. NULL
 * with zy_error set for bytes that are no picture, a damaged one, or one over
 * the sizes image.c says. It touches no renderer. */
unsigned char *zy__image_pixels(const void *bytes, size_t n, int most, int *w, int *h, bool *opaque);
/* The same from an open file, read as it is decoded and never whole */
unsigned char *zy__image_file_pixels(FILE *file, int most, int *w, int *h, bool *opaque);
/* A picture file's size as its header says it, nothing decoded; and the
 * same for a picture's bytes in memory */
bool zy__image_file_size(FILE *file, int *w, int *h);
bool zy__image_bytes_size(const void *bytes, size_t n, int *w, int *h);
/* The decoder's memory for the last picture: the most it was allowed, the
 * most it held, and what it still holds (0 after any picture, opened or
 * not) */
void zy__image_memory(size_t *most, size_t *peak, size_t *held);
void zy__images_close(zy_app *app);
/* A picture opened on the library's thread is decoded: true for each
 * ZY_EV_IMAGE zy_poll is to give */
bool zy__image_tick(zy_app *app);
/* The number that event carries; 0 for one whose picture was cancelled */
unsigned zy__image_said(zy_app *app);

/* ---- The battery, the clock and the motor (status.c, rumble.c) ---- */

/* The battery of the folder `root` (/sys/class/power_supply on a handheld):
 * the one called `name`, or with "" or none of that name the first by name
 * that is a battery of the handheld's own. Its charge in percent, and
 * whether a charger is in. False where there is none. */
bool zy__battery_read(const char *root, const char *name, int *percent, bool *charging);
/* The time of day `hour`:`minute` as the corner writes it */
void zy__clock_text(int hour, int minute, bool twelve, char *out, size_t n);

/* A wish for the motor as the system reads it from the pipe the env
 * ZY_RUMBLE names (rumble.c): the mark, a strength 0 to 100, a length in
 * milliseconds, its low byte first, ZY__RUMBLE_MS_MOST at the most. The
 * system's own words for the same are src/zyrun.h's ZYRUN_RUMBLE_*, and
 * make check-sdk hands what this library wrote to the system's reader. */
#define ZY__RUMBLE_RECORD  4
#define ZY__RUMBLE_MARK    0x5a
#define ZY__RUMBLE_MS_MOST 5000
/* A second record on that pipe, which every app has (the env ZY_PAUSED
 * names it): "the pause is taken", this mark and three zero bytes. The
 * system tells an app of a pause and then stops it, after 100 ms at the
 * most; with this word it stops it at once, so MENU does not wait longer
 * than the app needs. The library says it, never the app's own code, once
 * for a pause, with the library's own sound at rest, and only when the
 * app has acted on the pause:
 *   - The app's OWN loop took the event. One that a question, Details or
 *     the keyboard took while it was open does not count: that screen is
 *     cut and hands the event on, and the app has saved nothing yet.
 *   - After it, zy_poll said "no event" at least once, so the app is past
 *     what it does for a pause, and then showed a frame; or said it twice
 *     with nothing shown. A frame shown from inside the app's handling of
 *     the pause ("Saving...") is not the sign.
 *   - No resume waits. An app that was stopped at the 100 ms before it
 *     came this far finds the resume first when it runs again, and says
 *     nothing for a pause that is over, which a second pause right after
 *     could take for its own.
 * Where any of this does not hold, nothing is said and the 100 ms count.
 * The word carries no number of its pause: a signal brings none to the
 * app, and two counts kept apart would part for good when two signals
 * come as one. */
#define ZY__PAUSED_MARK    0x5b

/* A sign for the LEDs, as it goes into the system's pipe (ZY_LIGHTS): the
 * mark, the sign (ZY_LIGHT_DONE, ZY_LIGHT_CHEER), and two bytes of 0. The
 * system's own words for the same are src/zyrun.h's ZYRUN_LIGHTS_*. */
#define ZY__LIGHTS_RECORD 4
#define ZY__LIGHTS_MARK   0x4c
void zy__lights_close(zy_app *app);

struct zy_rumble {
	int      pipe;     /* the system's pipe, open for writing, or -1 */
	int      fd;       /* the pad's node, open for writing, or -1 */
	int      effect;   /* the one effect, as the kernel numbers it; -1 before */
	bool     tried;    /* the node was asked, and has no motor */
	bool     on;
	unsigned until;    /* when it is to stop, by SDL's clock */
};

/* A record into a pipe the system reads, whole or not at all, and no
 * SIGPIPE for the app where the pipe's reader has gone (rumble.c) */
bool zy__pipe_put(int fd, const unsigned char *record, size_t n);

/* The motor stopped now, where it runs: a pause, the app's end */
void zy__rumble_stop(zy_app *app);
/* The pause's word (ZY__PAUSED_MARK). zy__paused_event: an event goes to
 * the app (a pause begins the wait for its answer, a resume ends it).
 * zy__paused_round: the app came round its loop with no event left.
 * zy__paused_shown: it showed a frame. */
void zy__paused_event(zy_app *app, zy_event_type type);
/* Whether an event of this type waits for the app, with what the system
 * said since the last look taken in first (input.c) */
bool zy__life_waits(zy_app *app, zy_event_type type);
void zy__paused_round(zy_app *app);
void zy__paused_shown(zy_app *app);
/* The library's own sound held still (a pause) or let go again (a resume) */
void zy__sound_rest(bool rest);
/* ...and where its time is over */
void zy__rumble_tick(zy_app *app);
void zy__rumble_close(zy_app *app);

/* ---- The system's sounds (sound.c) ---- */

void zy__sound_close(zy_app *app);
/* Where the output is: 0 not asked for, 1 opening, 2 open, 3 none */
int zy__sound_state(void);
/* What sounds now, mixed into `frames` frames of two channels, as the
 * output's own thread does; how many sounds are still playing after it */
int zy__sound_mix(short *out, int frames);

/* ---- The pop-up line (popup.c) ---- */

/* Drawn over the frame, where one is showing: zy_present's */
void zy__popup_draw(zy_app *app);

/* A button's glyph in pixels: its box's size, and the drawing with its box's
 * left end at x and its middle at `mid`. `on_accent` draws it for a place on
 * the accent's fill. False for a button the handheld does not have. */
bool zy__glyph_box(zy_app *app, int button, float size, float *w, float *h);
void zy__glyph_put(zy_app *app, int button, float x, float mid, float size, bool lit, bool on_accent);

/* The screen as the system's own canvas has it, for a panel made for that
 * canvas (the keyboard): never under 1024 units wide, a unit smaller where
 * the screen is narrower. Put back what it returns before a frame is shown. */
zy_screen zy__canvas_system(zy_app *app);

/* How long a motion that follows a list's cursor takes (the fill, the rows
 * of a window): `ms`, and as much shorter as a held direction's repeats
 * come sooner than its first ones, so it is in place before the next
 * repeat (scroll.c) */
unsigned zy__scroll_glide(zy_app *app, const zy_scroll *list, unsigned ms);

/* A word of the library's own (words.h: the keyboard's, the Details menu's) in
 * the player's language, a ZY_WORD_*; English's for a language the table
 * does not have (type.c) */
const char *zy__word(zy_app *app, int word);

/* ---- A picture of a frame (shot.c) ---- */

/* The env ZY_SHOT, read once; and the frame about to be shown, written
 * where that says when it is the one it names */
void zy__shot_open(zy_app *app);
/* `unshown`: the frame counted now is a round of a script's run that showed
 * nothing, and its picture the one last shown */
void zy__shot_frame(zy_app *app, bool unshown);
/* The frame last shown, as zy__keys_keep kept it, written as a BMP */
bool zy__shot_write_kept(zy_app *app, const char *file);

/* ---- The app ---- */

struct zy_text;
struct zy_later;

/* The lines that can slide at once: a focused row's name and its second
 * line, a heading, a detail or two */
#define ZY__SLIDES 8

struct zy_app {
	int                  api;       /* the level the app asked for */
	unsigned             flags;
	struct zy_facts      facts;
	zy_screen            screen;
	struct SDL_Window   *window;
	struct SDL_Renderer *renderer;
	bool                 paced;     /* the renderer waits for the panel itself */
	bool                 headless;  /* there is no window: SDL's dummy video driver */
	unsigned             frame_ms;  /* when the last frame was shown, where it does not */
	struct zy_input      input;
	zy_event_type        life[ZY_LIFE];
	int                  life_head, life_count;
	struct zy_dirs       dirs;
	struct zy_look       look;
	struct zy_pose       pose;
	struct zy_text      *text;      /* the faces and the lines drawn, once text is */
	struct zy_font      *fonts;     /* the typefaces the app has open */
	struct zy_image     *images;    /* and its pictures */
	struct zy_later     *later;     /* ...and the ones being opened on a thread of the library's */
	struct {                        /* the one send that is asked (send.c) */
		unsigned next, id;          /* the last number given; the one asked, 0 for none */
		zy_send_result end;
		bool told;                  /* its event is pushed */
		bool asked;                 /* it is with the system, whose answer is its end */
	} send;
	struct zy_net       *net;       /* the names being looked up (net.c) */
	bool                 net_wanted; /* zy_net_wanted's wish */
	int                  lights_pipe; /* the LEDs' pipe, open for writing, plus 1; 0 for none */
	struct zy_rumble     rumble;
	/* A pause handed to the app and not yet answered with "the pause is
	 * taken": `rounds` counts the app's turns of its loop since, with
	 * nothing shown */
	struct {
		bool told;
		int  rounds;
	} paused;
	struct {                        /* the lines that slide (zy_text_fit) */
		unsigned key;               /* the line and its place; 0 for none */
		unsigned since;             /* when it began, by the library's clock */
		long     seen;              /* the last frame it was asked for in */
	}                    slide[ZY__SLIDES];
	char                 popup[256]; /* the pop-up line showing, "" for none */
	unsigned             popup_ms;   /* and since when */
	struct zy_card       card;      /* what the app asked the system to change on a card */
	struct {                        /* what the round being made cost so far: ZY_DEBUG's line */
		int glyphs;                 /* glyphs drawn into a face's atlas */
		int lines;                  /* lines of a role drawn anew (text.c) */
		int uploads;                /* textures, or pieces of one, given to the GPU */
		unsigned long long drawing, uploading;   /* their time, in the counter's ticks */
	}                    cost;
	int                  modals;    /* questions and keyboards open */
	int                  keyboards; /* ...and the keyboards among them */
	bool                 slide_drawn; /* a line slid, or a sheet rose, in the frame being made */
	bool                 slid;      /* ...and in the frame last shown */
	bool                 drained;   /* zy_poll said there was no event, and no frame was shown since */
	unsigned long        rounds;    /* how often it said so: the rounds of the app's loop */
	struct SDL_Surface  *kept;      /* the frame last shown, under a script that has a picture to take */
	bool                 awake;     /* zy_keep_awake's wish */
	bool                 awake_said; /* said to the system, at awake_ms */
	unsigned             awake_ms;
	bool                 batt_read; /* the battery, as read at batt_ms */
	bool                 batt_there, batt_charging;
	int                  batt_percent;
	unsigned             batt_ms;
	char                 shot[512]; /* ZY_SHOT's file, "" for none */
	long                 shot_at;   /* and its frame, the first shown being 1 */
	long                 frames;    /* frames shown so far */
	unsigned             t0;        /* SDL's clock as the app opened */
	struct zy_script     script;    /* ZY_KEYS's steps */
};

/* Whether this is a handheld: the image's own facts are where every image
 * keeps them, which no app can take away */
bool zy__on_handheld(void);
/* The library's clock, in milliseconds since the app opened: SDL's, or with
 * a script the frames shown so far at 60 a second. Every motion the library
 * draws and every repeat it counts is by this clock. */
unsigned zy__ms(zy_app *app);
/* The frame as the renderer holds it, written as a BMP; false with SDL's
 * error where it cannot be */
bool zy__shot_write(zy_app *app, const char *file);

/* PAUSE, RESUME or QUIT for zy_poll to give, after the ones waiting */
void zy__life_push(zy_app *app, zy_event_type type);
/* One zy_poll gave, given back: the next it gives, before the ones waiting */
void zy__life_unpoll(zy_app *app, zy_event_type type);

/* What the round that ends now cost in glyphs drawn and textures given to
 * the GPU, said on stderr where the env ZY_DEBUG says so and there was any,
 * and counted from nothing again. `shown`: the round showed a frame. */
void zy__cost_say(zy_app *app, bool shown);

/* Set zy_error's sentence, printf's way, and say it on stderr: a fault,
 * which somebody has to see (a handheld set up wrong, no memory, a write
 * that failed, a call an app's maker wrote wrong) */
void zy__fail(const char *format, ...)
#if defined(__GNUC__) || defined(__clang__)
	__attribute__((format(printf, 1, 2)))
#endif
	;
/* The same for a refusal: a call that says no for what it was asked (a
 * name the card does not take, a file that is no picture, a permission the
 * app has not), which an app handles and is no fault. zy_error has the
 * sentence; stderr has it only where the env ZY_DEBUG says so. */
void zy__refuse(const char *format, ...)
#if defined(__GNUC__) || defined(__clang__)
	__attribute__((format(printf, 1, 2)))
#endif
	;
void zy__fail_clear(void);

/* Whether the question's safe answer has a button's glyph before its word
 * (sdk/src/ask.c): B's, and none where the question has `back`. For the
 * library's check. */
bool zy__ask_safe_glyph(zy_app *app, const zy_question *question);

/* send.c: a send's end is to be told (once), and the event's number and
 * end as it is given */
bool zy__send_tick(zy_app *app);
bool zy__send_take(zy_app *app, unsigned *id, zy_send_result *end);

/* The year from which a date is one somebody set: src/clock.c's
 * clock_is_set, whose rule this is (tools/sdk-check.sh holds the two
 * together) */
#define ZY_CLOCK_SET_YEAR 2026
bool zy__clock_set_at(long long seconds);

/* net.c: a lookup's answer is there and not yet said (once for each), the
 * number of the one whose event is given now (0: cancelled since), and
 * every lookup left as the app closes */
bool zy__net_tick(zy_app *app);
bool zy__lookup_tick(zy_app *app);
unsigned zy__lookup_said(zy_app *app);
void zy__net_close(zy_app *app);

#endif
