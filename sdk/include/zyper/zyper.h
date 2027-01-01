/* SPDX-License-Identifier: MIT */
/* zyper.h: what an app for ZyperOS is written against.
 *
 * One header and one library, libzyper, beside the SDL2 every ZyperOS image
 * carries. An app opens itself with zy_open, draws with SDL2 (its renderer,
 * or an OpenGL ES 2 context of its own), reads the buttons with zy_poll and
 * keeps its saves with zy_save. It asks what the handheld has (zy_has, the
 * screen's shape, a button's printed label) and never which handheld it is:
 * there is no name to test.
 *
 * The same program runs on a computer: with no handheld's pad the keyboard
 * is the buttons, and its folders are beside the program.
 *
 *     #include <SDL.h>
 *     #include <zyper/zyper.h>
 *
 *     int main(void)
 *     {
 *         zy_config cfg = { .api = 1, .title = "Mine" };
 *         zy_app *app = zy_open(&cfg);
 *         zy_event ev;
 *         bool on = app != NULL;
 *
 *         while (on) {
 *             while (zy_poll(app, &ev))
 *                 if (ev.type == ZY_EV_QUIT) on = false;
 *             SDL_SetRenderDrawColor(zy_renderer(app), 16, 16, 24, 255);
 *             SDL_RenderClear(zy_renderer(app));
 *             zy_present(app);
 *         }
 *         zy_close(app);
 *         return 0;
 *     }
 *
 * API levels. One whole number, ZY_API here and `api` in a pack's manifest.
 * A level only adds: libzyper.so.1 keeps every function it ever had, with
 * the meaning it had. An app says the level it was written for in zy_config;
 * a library of a lower level refuses it in words.
 *
 * Level 2 adds zy_sheet_draw and zy_sheet_row_box. An app that uses
 * either call sets both its manifest and zy_config to level 2.
 *
 * Level 1: the screen, the buttons and the sticks, the app's life
 * (pause, resume, quit), its folders and its saves, what it is allowed; the
 * system's look: the theme's colors and the language, text in the system's
 * typeface, round shapes, each button's glyph as this handheld prints it,
 * the key legend and the question with two answers; and what a file manager
 * and a book reader need next: a typeface of the app's own, pictures, the
 * keyboard, the clock and the battery with the status bar, the panel's size
 * in millimeters, the motor, a list's cursor, a line too long for its place
 * (cut or sliding), the system's sounds, and a pop-up line. The numbers the
 * system's screens are made of are in <zyper/tokens.h>.
 *
 * And what a first real app found missing: a clock of the library's own, a
 * script for the buttons in a run with no window, a question cut short
 * told from one answered and a notice with one answer, the legend measured
 * before it is drawn, a key drawn on the accent, the system's lift under a
 * part, lines and filled shapes, a picture with round corners, the strong
 * weight at meta's size, and every long line of a focus sliding.
 *
 * And what a file manager needs of the card: the whole card for an app the
 * player allowed it (`asks card`), the second card as it comes and goes,
 * how much room a card has, the system's folder picker, and the handheld
 * kept awake through something the player only watches; and what the
 * system changes for such an app where the app itself may not: a folder
 * made, renamed or removed at a card's top, and a BIOS file put into Bios.
 *
 * And what two real apps found once they were built on all of that: a name
 * at a card's top looked at before anything is asked, what each name there
 * is to an app, the BIOS files a system runs without, how far a long copy
 * is, the system's art for an app's own lists and which design a folder
 * wears, a script that waits for the app, types and pauses, a text wrapped
 * to a few lines, whether a line still slides, many words measured in one
 * call and none of them drawn to be measured, a picture opened without a
 * frame waiting for it, whether a folder picker is there, an answer that
 * is the player's from the press, and a size written as the system writes
 * one.
 *
 * And the one rule every screen of ZyperOS and every app keeps, with the
 * part that makes it easy to keep: A does the thing under the cursor, B
 * goes back, and X is Details, the system's short menu for the item under
 * the cursor (zy_details), with Favorite and Delete inside it where an app
 * has them. "The buttons" has the rule whole.
 *
 * These planned calls have no API level yet:
 *   - sound through a call of its own (until then: SDL's audio on its
 *     default device, which goes through the player's equalizer as a
 *     port's does)
 *   - the Turn On Wi-Fi question, for an app that asks for the internet
 *
 * Video is a header and a library of its own: zyper/video.h.
 *
 * One thread calls these functions, the one that called zy_open. One app is
 * open at a time. The library has threads of its own for what would stall
 * a frame, the output of the system's sounds and the decoding of a picture
 * that was started (zy_image_start): they call nothing of SDL's renderer
 * and nothing of the app's, and what they make reaches the app through
 * zy_poll, on the app's thread. */
#ifndef ZYPER_ZYPER_H
#define ZYPER_ZYPER_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The level this header describes */
#define ZY_API 2

#if defined(__GNUC__) || defined(__clang__)
#define ZY_PUBLIC __attribute__((visibility("default")))
#else
#define ZY_PUBLIC
#endif

/* SDL's own, named here so that this header includes none of SDL's: include
 * <SDL.h> before or after it, as your build finds it */
struct SDL_Window;
struct SDL_Renderer;

typedef struct zy_app zy_app;

/* ---- Opening ---- */

/* zy_config's flags */
enum {
	/* The app draws with an OpenGL ES 2 context of its own: zy_open makes
	 * the window for one and no renderer (zy_renderer is NULL). Then
	 *
	 *     SDL_GLContext gl = SDL_GL_CreateContext(zy_window(app));
	 *     SDL_GL_SetSwapInterval(1);
	 *
	 * and zy_present swaps the window. zy_open has already asked SDL for
	 * an ES 2.0 context, so set no attribute but the ones you add (a depth
	 * buffer: SDL_GL_SetAttribute before zy_open). Delete the context
	 * before zy_close. */
	ZY_OWN_GL = 1 << 0
};

typedef struct {
	/* The level the app was written for: ZY_API as it was compiled, or
	 * the number itself. The manifest's `api` says the same. */
	int api;
	/* The window's title on a computer, or NULL. A handheld shows none. */
	const char *title;
	/* ZY_OWN_GL, or 0 */
	unsigned flags;
} zy_config;

/* Open the app: the screen, the buttons, its folders. NULL where it cannot
 * (zy_error says why, and so does a line on stderr): a level this library
 * does not have, no screen, an app already open. */
ZY_PUBLIC zy_app *zy_open(const zy_config *config);

/* Close it: the window and the renderer are gone after this. Saves are the
 * app's to make before (zy_save). NULL does nothing. */
ZY_PUBLIC void zy_close(zy_app *app);

/* Why the last call failed, one sentence; "" when none has.
 *
 * A call says no in two ways, and the library tells them apart. A fault is
 * something broken that somebody has to see: a handheld set up wrong (no
 * typeface, no facts), no memory, a save that was not written, a call an
 * app's maker wrote wrong. Its sentence is here and on stderr. A refusal
 * is an answer: a name the card does not take, a file that is no picture,
 * a permission the app has not, a change still at work. An app handles it,
 * so its sentence is here alone, and a log stays clean; the env ZY_DEBUG
 * (any value but 0) puts every refusal on stderr too.
 *
 * ZY_DEBUG also says what made a frame long, a line a frame that had any
 * of it: the letters drawn for the first time, the textures given to the
 * GPU, and the time of each.
 *
 *     libzyper: frame 212: 61 glyphs and 0 lines drawn for the first time
 *     in 24.80 ms, 1 textures or pieces of one to the GPU in 1.90 ms
 *
 * A round of the app's loop that showed no frame has its own line, so
 * what an app makes ready between two frames (zy_font_prepare) is told
 * from what a frame paid for. */
ZY_PUBLIC const char *zy_error(void);

/* The level this library has: ZY_API of the library that is running */
ZY_PUBLIC int zy_level(void);

/* ---- The screen ----
 *
 * An app draws in pixels and lays out in units. The canvas is 768 units
 * high on every handheld and as wide as the panel's shape makes it: 1024 on
 * a 4:3 panel, 1365 on a 16:9 one, 768 on a 1:1 one. A unit is `scale`
 * pixels, so a size in units is the same share of every screen. The picture
 * is landscape, already turned where the panel is mounted turned. */
typedef struct {
	int   w, h;                /* pixels, as the app draws them */
	int   units_w, units_h;    /* the canvas: units_h is 768 */
	float scale;               /* pixels to a unit: h / 768 */
	int   safe;                /* units to keep text and marks from every edge: 24 */
	int   aspect_w, aspect_h;  /* the panel's shape: 4 and 3, 16 and 9, 1 and 1 */
	/* The panel's lit area in millimeters, as wide and as high as the
	 * picture; 0 and 0 where nothing says (a computer). Text of a size in
	 * millimeters is the same to the eye on a small panel and a large one. */
	float mm_w, mm_h;
} zy_screen;

/* The screen, the same for as long as the app is open. The struct is the
 * library's own and only ever grows at its end: an app built when it was
 * shorter reads the fields it knows where they always were. Read it through
 * this pointer; do not keep a copy made with a size of your own. */
ZY_PUBLIC const zy_screen *zy_screen_of(zy_app *app);

/* How many millimeters `units` are on this panel; 0 where its size is not
 * known. The other way: a length of m millimeters is m / zy_mm(app, 1)
 * units. */
ZY_PUBLIC float zy_mm(zy_app *app, float units);

/* The window, and SDL2's renderer on it: accelerated, on OpenGL ES 2 on a
 * handheld, in step with the panel (vsync). NULL for the renderer with
 * ZY_OWN_GL. They are the library's: do not destroy them. */
ZY_PUBLIC struct SDL_Window *zy_window(zy_app *app);
ZY_PUBLIC struct SDL_Renderer *zy_renderer(zy_app *app);

/* Show the frame: once a frame, after drawing. It waits for the panel. */
ZY_PUBLIC void zy_present(zy_app *app);

/* ---- The buttons ----
 *
 * The buttons by what they are, never by a key code. A is the handheld's
 * A cap wherever it sits and whatever it sends. MENU, the volume keys,
 * brightness and POWER are the system's: zy_poll gives an app none of them,
 * and the system acts on them outside the app.
 *
 * A player learns a button once, on ZyperOS's own screens and in every
 * app:
 *
 *   A        does the thing under the cursor
 *   B        goes back
 *   X        is Details: a short menu for the item under the cursor (zy_details),
 *            with Delete and Favorite inside it where the app has them
 *   MENU     stays the system's, and so does SELECT: an app gives neither
 *            a job. A game's own SELECT is the game's: an app that shows a
 *            game another computer runs sends that one on to it
 *
 * No app gives X, A or B another job. Its legend says so in the system's
 * own word beside X, in the player's language: zy_details_word. What takes something away or marks it is a row
 * of Details, never a button of its own. A game, whose buttons are its
 * play, keeps the rule in its menus. The keyboard is the one screen where
 * the pad types (zy_type). */
typedef enum {
	ZY_A, ZY_B, ZY_X, ZY_Y,
	ZY_L1, ZY_R1, ZY_L2, ZY_R2,
	ZY_L3, ZY_R3,              /* the sticks, pressed */
	ZY_START, ZY_SELECT,
	ZY_UP, ZY_DOWN, ZY_LEFT, ZY_RIGHT,
	ZY_BUTTONS                 /* how many there are */
} zy_button_id;

typedef enum { ZY_STICK_LEFT, ZY_STICK_RIGHT } zy_stick_id;

/* What a handheld may have and another may lack, for zy_has: a bit each */
enum {
	ZY_HAS_LSTICK = 1 << 0,
	ZY_HAS_RSTICK = 1 << 1,
	ZY_HAS_L2     = 1 << 2,
	ZY_HAS_R2     = 1 << 3,
	ZY_HAS_L3     = 1 << 4,
	ZY_HAS_R3     = 1 << 5,
	ZY_HAS_RUMBLE = 1 << 6,    /* a motor */
	ZY_HAS_LIGHTS = 1 << 7     /* LEDs */
};

typedef enum {
	ZY_EV_NONE,
	ZY_EV_DOWN,     /* `button` went down */
	ZY_EV_UP,       /* `button` came up */
	/* The system is about to stop the app: MENU opened its menu over it,
	 * or the handheld is locked. Save now, in the loop's own turn, and go
	 * on with the loop: the app does not run again until ZY_EV_RESUME. It
	 * is stopped once it has read its events to the end and shown its
	 * next frame (or come round its loop twice with nothing to show),
	 * which the library tells the system by itself, and after 100 ms at
	 * the most, whatever the app is at. So a save here should be small,
	 * and done before that frame: a save handed to a thread of the app's
	 * own must be over before the loop goes on. The other end of a
	 * connection sees an app that says nothing, and may have closed it by
	 * ZY_EV_RESUME. */
	ZY_EV_PAUSE,
	/* Running again; the buttons are read anew. An app with a connection
	 * looks whether it still has it, and connects again where not. */
	ZY_EV_RESUME,
	/* Leave: save and return from main within 2 s, after which the system
	 * ends the app. On a computer, the window's close button too. */
	ZY_EV_QUIT,
	/* The second card went into its slot or came out, for an app that has
	 * the card permission: ask zy_dir(app, ZY_DIR_CARD2) which, a path now
	 * or NULL. When it is out, close what you hold open on it: a file kept
	 * open reads until then, or fails as a card pulled out does. */
	ZY_EV_CARD,
	/* What the app asked the system to change on a card is done, or was
	 * refused ("What the system changes on a card" below): `id` is the
	 * number the call returned, `result` what became of it. */
	ZY_EV_CARD_DONE,
	/* A BIOS file's copy is further on: `id` is its request's number, and
	 * zy_card_progress says how far. A few a second at the most, and none
	 * for a copy that is over before the first would be due. */
	ZY_EV_CARD_PROGRESS,
	/* A picture that was started (zy_image_start) is decoded, or was
	 * refused: `id` is the number the call returned, and zy_image_take
	 * gives the picture, or NULL and why. */
	ZY_EV_IMAGE,
	/* What the app asked the system to send to another handheld (zy_send)
	 * is over: `id` is the number the call returned, `send` what came of
	 * it. ZY_EV_PAUSE and ZY_EV_RESUME came before it, around the system's
	 * own pages. */
	ZY_EV_SEND_DONE,
	/* A name that was looked up (zy_lookup_start) has its answer: `id` is
	 * the number the call returned, and zy_lookup_take gives the addresses,
	 * or none and why. */
	ZY_EV_LOOKUP,
	/* The network's state is another than zy_net last said, for an app
	 * that asked it once: ask zy_net again. */
	ZY_EV_NET
} zy_event_type;

/* What became of a change the app asked the system for on a card */
typedef enum {
	ZY_CARD_DONE,         /* done */
	ZY_CARD_OWN,          /* the name is ZyperOS's */
	ZY_CARD_BAD_NAME,     /* not a name a card takes at its top */
	ZY_CARD_EXISTS,       /* the name is taken already */
	ZY_CARD_NOT_THERE,    /* nothing there by that name */
	ZY_CARD_NOT_EMPTY,    /* a folder with something in it */
	ZY_CARD_NOT_PLAIN,    /* a link, or neither a folder nor a plain file */
	ZY_CARD_NOT_BIOS,     /* not a name a system lists as its BIOS */
	ZY_CARD_TOO_LARGE,    /* larger than any BIOS file is (64 MB) */
	ZY_CARD_NO_ROOM,      /* the card is full */
	ZY_CARD_NO_SOURCE,    /* the file to copy cannot be read */
	ZY_CARD_GONE,         /* the card went away, or is not in */
	ZY_CARD_BUSY,         /* another change is still at work */
	ZY_CARD_FAILED,       /* the card refused the change */
	ZY_CARD_NOT_ALLOWED   /* the app has no card permission */
} zy_card_result;

/* What came of a send to another handheld (zy_send) */
typedef enum {
	ZY_SEND_SENT,      /* all of it went */
	ZY_SEND_PART,      /* it stopped on the way, and a part of it went */
	ZY_SEND_NONE,      /* nothing went: the player left, or the other one said no */
	ZY_SEND_REFUSED    /* the system took none of it: too many, or a path it does not send; or it could not
	                    * show its pages at that moment (the player had just opened MENU): the player can ask
	                    * again, so say "could not be sent now", not that the files are at fault */
} zy_send_result;

typedef struct {
	zy_event_type  type;
	zy_button_id   button;     /* for ZY_EV_DOWN and ZY_EV_UP */
	unsigned       id;         /* for ZY_EV_CARD_DONE, ZY_EV_CARD_PROGRESS, ZY_EV_IMAGE, ZY_EV_SEND_DONE and ZY_EV_LOOKUP */
	zy_card_result result;     /* for ZY_EV_CARD_DONE */
	zy_send_result send;       /* for ZY_EV_SEND_DONE */
} zy_event;

/* The next event, in the order things happened; false, and ZY_EV_NONE in
 * `event`, when there is none now. It never waits. Call it until it says
 * false, once a frame at least. PAUSE, RESUME, QUIT, CARD, CARD_DONE,
 * CARD_PROGRESS and IMAGE come before any button still waiting, so a save
 * is never late for a press.
 *
 * 256 button events wait between two reads, which is more than a handheld's
 * pad keeps for a reader: an app that reads once a frame loses none, and
 * one that does not read for seconds loses to the pad's own limit first,
 * after which the library asks the pad what is held. Past 256 (a computer's
 * keyboard, an app that never reads) the oldest go, and the library says so
 * on stderr, once for as long as the queue stays full. zy_button is the
 * truth either way: it is the buttons' state and not the queue.
 *
 * zy_poll empties SDL's own event queue as it reads it. An app that wants
 * an SDL event as well takes it with SDL_AddEventWatch. */
ZY_PUBLIC bool zy_poll(zy_app *app, zy_event *event);

/* Whether `button` is down now, as of the last zy_poll: for what is held
 * (a direction to scroll by, a shoulder to run with). A press and its
 * release come as ZY_EV_DOWN and ZY_EV_UP, which miss none between two
 * frames; this says only where the button stands. False for a button the
 * handheld has not. */
ZY_PUBLIC bool zy_button(zy_app *app, zy_button_id button);

/* A stick, each way from -1 to 1: +x is right, +y is down, 0 and 0 at
 * rest and anywhere in its dead middle, the player's calibration already in
 * it. False, and 0 and 0, on a handheld with no such stick. */
ZY_PUBLIC bool zy_stick(zy_app *app, zy_stick_id stick, float *x, float *y);

/* Whether the handheld has all of `what`, one ZY_HAS_ word or several
 * joined with | (ZY_HAS_LSTICK | ZY_HAS_RSTICK: both sticks). Ask this and
 * never go by the handheld's name: an app then runs on a handheld that
 * comes later. False for no app. */
ZY_PUBLIC bool zy_has(zy_app *app, unsigned what);

/* A button as this handheld prints it: "A", "SE", "START", "L3". For words
 * an app draws itself ("Press ST"); "" for a button it does not have. */
ZY_PUBLIC const char *zy_button_label(zy_app *app, zy_button_id button);

/* ---- Time ---- */

/* Milliseconds since the app opened, by the clock the library itself moves
 * by: every motion it draws (a question opening, a line sliding, the pop-up
 * line) and every repeat it counts (a held direction in zy_scroll_hold) is
 * timed with it. Time an app's own motion with it too, and not with SDL's
 * clock: in a run driven by a script (below) it counts the frames shown, 60
 * to the second, so the app draws the same frames each time. It wraps after
 * 49 days: take the difference of two readings, as unsigned. */
ZY_PUBLIC unsigned zy_time(zy_app *app);

/* ---- A script for the buttons ----
 *
 * For a check, for pictures of an app's screens and for whoever tries an
 * app before it is listed, an app is driven with no hand on it and no
 * change to its code: the env ZY_KEYS names a file of steps, a line each.
 *
 *     30 DOWN press        at frame 30: DOWN goes down, and comes up a frame later
 *     +2 DOWN press        2 frames after the step over it
 *     +10 shot list        that frame's picture, as list.bmp
 *     +1 A down            a button held...
 *     +40 A up             ...for 40 frames
 *     +5 quit              ZY_EV_QUIT
 *
 * A step is for a frame, by its number (the first frame is 1) or by a wait
 * after the step over it; it is a button by its name here (A, L1, SELECT,
 * DOWN: zy_button_id's, in any case) with down, up or press, or `shot
 * NAME`, or `quit`, or on a computer `card2 in` and `card2 out` (the second
 * card of the stand-in below goes in or comes out: one ZY_EV_CARD), or
 * `pause` and `resume` (ZY_EV_PAUSE and ZY_EV_RESUME, as the system gives
 * them around MENU's menu), or `until NAME` (below: it waits for the app),
 * or `type TEXT` (the open keyboard's field becomes TEXT, however long it
 * was: emptied by the delete key's own rule, then typed by the keys'). zy_poll
 * gives a frame's steps as that frame is made, a question and the keyboard
 * take theirs as they take a player's presses, and a shot is the frame as
 * zy_present showed it, written as NAME.bmp into the folder ZY_SHOTS names
 * (beside the script where it names none). A line that is no step ends the
 * run before it starts: zy_open says NULL, and zy_error the line's number.
 *
 * A frame, under a script, is one round of the app's loop: reading the
 * events until zy_poll says there is none, and then whatever the app does
 * with them. A round that ends in zy_present is the frame it shows. A
 * round that shows nothing, because nothing on the screen changed, is a
 * frame all the same: the next one starts when zy_poll is called again,
 * and a `shot` in it is the picture last shown. So an app that draws only
 * when something changes is driven like one that draws every frame, needs
 * no code of its own for a script, and has no call that says whether one
 * runs.
 *
 * With a script the pad and the keyboard are not read, and zy_time counts
 * frames: the same script draws the same frames on any machine. In a run
 * with no window as well (SDL's dummy video driver) zy_present waits for no
 * panel, there being none: the frames are the same and come as fast as the
 * app makes them.
 *
 * What an app does on a thread of its own (a copy, a download, a page set)
 * still takes the time it takes, and no count of frames knows how long. So
 * the app says when it is done, with zy_mark, and the script waits for
 * that: `until copied` goes on once the app has called zy_mark(app,
 * "copied"), at once where it already had, each mark taken by one `until`.
 * While it waits the script's frames stand still (zy_time too), so the
 * step under it is at the same frame however long the work took. A number
 * after the name is the most it waits, in frames of a panel by the clock
 * (60 a second; a minute where none is given): past it the run ends there,
 * with the script's line on stderr and the exit status 87.
 *
 * An `until` may stand right under the press that answers a question or
 * says Done on the keyboard, with no frames between. A question and the
 * keyboard leave the screen by the script's clock, and the app has no
 * answer to work on before they have: so while one is open the frames go
 * on, as many as its leaving takes, the same number in every run, and the
 * wait begins once the screen is the app's again. And the release of a
 * `press` written over an `until` is not held by it: nobody holds a button
 * through a wait.
 *
 * On a computer anyone who starts the app may give a script (`zyper run
 * --keys FILE`, or `--press "A, DOWN x3, shot list"`). On a handheld a
 * script is the system's to give: it is read only from a file system the
 * app has read only, outside its pack, and an app has no folder of that
 * kind to write in, so no app drives itself with a file of its own.
 * docs/script.md has it whole. */

/* Say that something the app did on its own time is done, by a name of
 * letters, digits, "-" and "_", 40 at the most: "copied", "page-set". A
 * script's `until NAME` waits for it. With no script it does nothing at
 * all, so an app marks what a check will want to wait for and thinks no
 * more of it.
 *
 * A mark's name is the app's own: one or two short words in small
 * letters, for what ended ("copied", "found", "page-set"), not for what
 * was pressed. Names that start with "zy" are the library's to give. It
 * gives none: what it does itself, a question's or the keyboard's
 * leaving, takes a number of frames that is the same in every run, and an
 * `until` under an answer already waits for the screen to be the app's. */
ZY_PUBLIC void zy_mark(zy_app *app, const char *name);

/* ---- Folders and saves ----
 *
 * An app reads and writes these folders and no other path. */
typedef enum {
	ZY_DIR_APP,     /* its pack: read only */
	ZY_DIR_DATA,    /* its own: saves and settings. Remove App takes it. */
	ZY_DIR_CACHE,   /* what it can make again. Storage may empty it. */
	/* The card. For an app whose manifest asks for the whole card (`asks
	 * card`) and whose player said yes: the card's top. For any other, the
	 * one folder of the card its manifest names (`folder`). */
	ZY_DIR_CARD,
	/* The second card's top, on a handheld with a second slot, for an app
	 * with the card permission, while that card is in and the player uses
	 * its games; NULL at every other time. It comes and goes while the app
	 * runs: ZY_EV_CARD says when. */
	ZY_DIR_CARD2
} zy_dir_id;

/* A folder's path, with no "/" at its end, for as long as the app is open;
 * NULL where the app has none (no `folder` in its manifest, no cache).
 * ZY_DIR_CARD2 alone changes while the app is open: ask again at each
 * ZY_EV_CARD.
 *
 * The whole card is not all the app's to write. Its top is read only: an
 * app lists it and reads the files there, and makes, renames and removes
 * nothing at it. The system's own folders (ZyperOS, Apps, every folder
 * whose name starts with a dot) are empty. The folders the system runs
 * programs from (Emulators, Bios, the Ports folder of Roms) are read and
 * never written, and so is the top of Roms itself, and in Roms the folders
 * of the systems whose games are programs (zy_card_in_kind: J2ME, OpenBOR),
 * with OpenBOR's folder of saves. Every other folder at the top, and every
 * other folder of a system's games in Roms, is the app's to read and write,
 * and nothing is run from any of it. A write where it is
 * not the app's fails with the error of a read-only place (EROFS): say so
 * to the player, in the app's own words. What a file manager still has to
 * do at a card's top and in Bios it asks the system for ("What the system
 * changes on a card" below).
 *
 * On a computer an app that asks for the whole card has a stand-in beside
 * the program: `.zyper/card` is ZY_DIR_CARD, and `.zyper/card2` the second
 * card where that folder is there or the env ZY_CARD2 says `in` or `out`
 * (how it starts; a script's `card2 in` and `card2 out` move it after).
 * `zyper run` keeps both in the app's build folder, beside its own folder
 * (`build/card`, `build/card2`; `--card2 in` and `--card2 out`): the env
 * ZY_CARDS_DIR names the folder they are in, for whoever starts an app
 * with its folders said (ZY_APP_DIR). The same names are the system's
 * there as on a handheld, and the calls below do their work in the
 * stand-in by the same rules.
 *
 * And the stand-in is read only where the card is, for as long as the app
 * is open: its top, the folders the system runs programs from with what is
 * in them, a games root's own top and its ports have no write bit, and
 * each of the system's own names is there as an empty folder. A write the
 * box refuses with EROFS fails there with EACCES, so say both to the
 * player in one way. A computer has no more than modes to do it with: a
 * root user writes anywhere, and an app that was killed leaves the modes
 * until its next start (`chmod -R u+w` takes them away; zy_close gives
 * every write bit back). */
ZY_PUBLIC const char *zy_dir(zy_app *app, zy_dir_id dir);

/* Write `n` bytes as the file `name` in the app's own folder, whole or not
 * at all: the file is never a part of them. True once they are on the card
 * under that name. False where it could not (zy_error): the file is then
 * the bytes it had before, or, where only the card's last step failed, all
 * of the new ones. `name` is one plain file name of at most 64 bytes:
 * letters, digits, ".", "-" and "_", the first not a ".", and not ending in
 * ".part". It returns once the bytes are on the card, so a save made at
 * ZY_EV_PAUSE should be small. */
ZY_PUBLIC bool zy_save(zy_app *app, const char *name, const void *bytes, size_t n);

/* Read the file `name` of the app's own folder into `bytes`, `room` bytes
 * of it. True with the whole file there and its size in *n. False with its
 * size in *n where it is larger than `room` (nothing is read then). False
 * with 0 in *n where there is no such file, and also where the file is there
 * and did not read: zy_error() is "" for the first and a sentence for the
 * second, so look at it before a clean save goes over a file that only did
 * not read. `n` may be NULL.
 *
 * After a power cut in the middle of a save, a card's own check can leave
 * the file with 0 bytes and its bytes under a hidden name beside it. Where
 * the file has 0 bytes and such kept bytes are there, zy_load gives those,
 * true, and zy_error() says so: they can be an older save or one the cut
 * ended early, so check what they hold. The next zy_save writes a good file
 * again and leaves the kept one alone. A file of 0 bytes with nothing kept
 * is 0 bytes: an app may save nothing.
 *
 * The hidden names are .<name>.zyperos-kept, with or without a number
 * after it. The library makes them and never removes one. An app does not
 * remove, rename or write them either. */
ZY_PUBLIC bool zy_load(zy_app *app, const char *name, void *bytes, size_t room, size_t *n);

/* Whether the player allowed the app `what`, a word of its manifest's
 * `asks`: "rumble", "lights", "internet", "card". */
ZY_PUBLIC bool zy_allowed(zy_app *app, const char *what);

/* ---- The internet ----
 *
 * For an app whose manifest asks for it (`asks internet`) and that the
 * player allowed it (zy_allowed(app, "internet")). The sockets are the C
 * library's own (socket, connect, send, recv: TCP and UDP, IPv4 and IPv6),
 * and HTTP and HTTPS are libcurl's, which the API level promises. What
 * the SDK adds is what only the system knows, and what would stop a frame.
 */

/* The file of the certificates the system trusts, PEM, for the app's TLS:
 * with libcurl, curl_easy_setopt(c, CURLOPT_CAINFO, zy_ca_file(app)); an
 * app that carries a TLS library of its own gives it the same file as its
 * list of trusted authorities. The path is the library's and good while
 * the app is open. NULL, with zy_error saying why, where the app is not
 * allowed the internet or no such file is known. On a computer the env
 * ZY_CA_FILE names it, and else the computer's own file is found.
 *
 * A certificate is good from one date to another. So on a handheld whose
 * date is wrong (its clock was never set, or Wi-Fi came on a moment ago
 * and the time is not fetched yet) EVERY server fails its check, the right
 * ones too: libcurl says CURLE_PEER_FAILED_VERIFICATION, and a TLS library
 * says the certificate is not yet valid. That is no fault of the server
 * and none of the network. Ask zy_clock_set before the first request and
 * when a check fails: while it says false, tell the player that the date
 * and time are not set (Settings has Date & Time) and try again later.
 * Never turn the check off to get past it. */
ZY_PUBLIC const char *zy_ca_file(zy_app *app);

/* Whether the handheld's date is one somebody set, the player or the
 * system from the network: the rule the system's own clock goes by (a
 * handheld never set keeps a date years back, and the shelf shows no
 * clock until it is set). False tells an app that dates it reads or
 * writes are not now, and that no certificate will pass its check. */
ZY_PUBLIC bool zy_clock_set(zy_app *app);

/* The network, for what an app tells the player before it tries a server:
 * a request that fails is still the last word on whether a server can be
 * reached. */
typedef enum {
	ZY_NET_NOT_ALLOWED,   /* the app has not the internet permission */
	ZY_NET_OFF,           /* Wi-Fi is off: zy_net_wanted, below */
	ZY_NET_DOWN,          /* Wi-Fi is on and joined to no network yet, or has no address */
	ZY_NET_UP             /* joined, with an address */
} zy_net_state;

/* The network's state now. After the first call, ZY_EV_NET comes when it
 * changes, looked at once a second. An app turns Wi-Fi neither on nor off:
 * with ZY_NET_OFF it says so, and the player turns it on (zy_net_wanted).
 * On a computer the env ZY_NET_STATE ("off", "down",
 * "up") says the state, to try each of an app's screens. */
ZY_PUBLIC zy_net_state zy_net(zy_app *app);

/* The app wants the network now, or no longer does. While it wants it and
 * there is none, the menu MENU opens over the app has the system's own row
 * for it right under Continue: Turn On Wi-Fi, or Wi-Fi where it is on with
 * no network joined. The player's press joins the saved network, or opens
 * the list to pick one, and the app goes on with ZY_EV_NET. Say it as a
 * screen that needs the network comes up, beside a line that names MENU,
 * and take it back as the screen goes; it draws nothing and asks nothing
 * by itself, and Wi-Fi stays the player's.
 *
 * True where the system took it; false, with zy_error saying why, for an
 * app with no internet permission and where there is no such menu (on a
 * computer, or with a system from before it): the line then names no menu.
 * A handheld with no Wi-Fi in it has the row once an adapter is in. */
ZY_PUBLIC bool zy_net_wanted(zy_app *app, bool wanted);

/* An address a name was found at: `bytes` is a struct sockaddr_in or a
 * struct sockaddr_in6 with the port in it, `len` bytes of it, as connect
 * and sendto take it:
 *     connect(fd, (const struct sockaddr *)a.bytes, a.len)
 * and `v6` says which, for the socket's family (AF_INET6 or AF_INET). */
typedef struct zy_address {
	unsigned      len;
	unsigned char bytes[28];
	bool          v6;
} zy_address;

/* The most addresses one lookup gives */
#define ZY_LOOKUP_MOST 8

/* Look up the host `name` ("example.org", or an address in digits) for
 * `port`, on a thread of the library's: a lookup takes as long as the
 * network makes it, seconds where a server does not answer, and the C
 * library's own getaddrinfo would hold the frame for all of it. The call
 * returns at once with the lookup's number, never 0; its answer comes as
 * ZY_EV_LOOKUP with that number in `id`, on a later round of zy_poll. 0,
 * with nothing started and zy_error saying why, where the app is not
 * allowed the internet, the name is no name, or four lookups are under way
 * or not yet taken. */
ZY_PUBLIC unsigned zy_lookup_start(zy_app *app, const char *name, int port);

/* The addresses of the lookup `id`, once its ZY_EV_LOOKUP has come: up to
 * `room` of them into `found`, in the order to try them, and how many.
 * 0 where the name was not found (zy_error says why, in the resolver's own
 * words), and 0 for a number that was taken or cancelled or whose event
 * has not come. A lookup is taken once. */
ZY_PUBLIC int zy_lookup_take(zy_app *app, unsigned id, zy_address *found, int room);

/* Leave the lookup `id`, at any time: no event comes for it after this,
 * and its place is free at once. The lookup itself ends when the network
 * lets it, with nothing of the app's held. zy_close leaves every one. */
ZY_PUBLIC void zy_lookup_cancel(zy_app *app, unsigned id);

/* How much room a card has, in bytes: all of it into *total and what is
 * free into *free_bytes; either may be NULL. `which` is ZY_DIR_CARD or
 * ZY_DIR_CARD2. False, with 0 and 0, where the app has no such card now
 * (zy_dir says NULL), for any other folder, or where the card does not
 * say. For an app with one card folder it is the room of the card that
 * folder is on. The env ZY_CARD_ROOM, `total,free` in bytes, says both for
 * a check, of whichever card is there. */
ZY_PUBLIC bool zy_card_room(zy_app *app, zy_dir_id which, unsigned long long *total,
                            unsigned long long *free_bytes);

/* ---- What the system changes on a card ----
 *
 * A card's top and its Bios folder are read only to an app, and stay so: a
 * name made freely at the top could be one the system runs or reads, and
 * some files in Bios are programs. An app with the card permission asks,
 * and the system does the change from outside the app, after it has held
 * the name to its own rules:
 *
 *   at a card's top   a folder made; a folder or a loose file renamed; an
 *                     EMPTY folder or one loose file removed. Never under a
 *                     name that is ZyperOS's in any case of its letters
 *                     (zy_card_own), never a dot name, never a link, never
 *                     over something that is there. A new name is one every
 *                     card takes: 255 bytes at the most, none of
 *                     " * / : < > ? \ |, no space at either end, no dot at
 *                     its end. A folder made or renamed is the app's to
 *                     write at once, by its new name.
 *   in Bios           a file copied in under a name a system lists as its
 *                     BIOS (zy_card_bios_known), in any case; and one such
 *                     removed. Never a program, never a link, 64 MB at the
 *                     most. It is whole under its name or not there. The
 *                     64 MB are no file's size (the largest a system lists
 *                     a size for is 2 MB): they are what one request can
 *                     take of the card, with room for the sets a system
 *                     lists without a size.
 *
 * None of the five calls waits for the card. Each starts the change and
 * returns its number, never 0; what became of it comes later as the event
 * ZY_EV_CARD_DONE with that number and a zy_card_result. One change at a
 * time: until its event has come, another call says 0. A call also says 0,
 * with nothing asked, for what the library knows at once: no card
 * permission, no such card now, a name that is ZyperOS's or that no card
 * takes, a name that is no BIOS. zy_card_refused then says which, and
 * zy_error a sentence. `card` is ZY_DIR_CARD or ZY_DIR_CARD2.
 *
 * A result is for the app's logic, and zy_card_result_text for its log: an
 * app says each to the player in words of its own. */

/* What a name at a card's top is to an app, by the system's own table of
 * names, in any case of its letters */
typedef enum {
	/* The app's to read and write: the player's own folder, and the folders
	 * the system makes for the player's files (Saves, Music, Screenshots) */
	ZY_TOP_OPEN,
	/* A games root (Roms): read only at its own top; each folder in it the
	 * app's to write, but its Ports and the folders zy_card_in_kind says
	 * hold programs */
	ZY_TOP_GAMES,
	/* What the system runs programs from (Emulators, Bios, and at the top
	 * of a card that is its own games root the folders zy_card_in_kind
	 * names): there, read, never written */
	ZY_TOP_KEPT,
	/* The system's own (ZyperOS, Apps, every dot name): an empty folder to
	 * an app. Do not list it: there is nothing of the player's to show. */
	ZY_TOP_HIDDEN
} zy_card_top;

/* Which of those `name` is. A file manager lists a card's top by it, and
 * keeps no names of its own: it leaves out what is ZY_TOP_HIDDEN, and
 * marks what is kept. No name at all is ZY_TOP_HIDDEN. What a folder
 * deeper in a card is to the app, the folder itself says (access(), and
 * the error of a write). */
ZY_PUBLIC zy_card_top zy_card_top_kind(zy_app *app, const char *name);

/* Why a folder one level into a card is read only for an app where it is,
 * by the system's own table, in any case of its letters */
typedef enum {
	/* Nothing of its own: it is what its place makes it (the app's to
	 * write in a games root and in a folder of the player's) */
	ZY_IN_PLAIN,
	/* A games root's ports: programs the player installed. Read, never
	 * written. */
	ZY_IN_PORTS,
	/* The folder of a system whose games are programs: files the system
	 * runs with its own rights, which an app is never let write (Java
	 * games; OpenBOR's games, and its folder in Saves). Read, never
	 * written: a write fails with the error of a read-only place. Say why
	 * in words of the app's own: the player adds, renames and deletes
	 * such games with File Transfer or a card reader, not with an app. */
	ZY_IN_PROGRAMS
} zy_card_in;

/* Which of those the folder `name` is in the folder `top` of a card's top
 * ("Roms", "J2ME"; "Saves", "openbor"). With `top` NULL, `name` is at the
 * card's top itself, for a card whose top is its games root: a folder
 * that is ZY_TOP_KEPT there is so as ZY_IN_PORTS or ZY_IN_PROGRAMS, or for
 * neither reason (Emulators, Bios: ZY_IN_PLAIN). A file manager asks this
 * when a folder is read only and it wants to say why; it keeps no list of
 * systems, and a system the table gains later is answered the same way. */
ZY_PUBLIC zy_card_in zy_card_in_kind(zy_app *app, const char *top, const char *name);

/* Whether `name` at a card's top is ZyperOS's, in any case of its letters,
 * so that nothing of the player's is made, renamed or removed under it:
 * every name that is not ZY_TOP_OPEN, and of the open ones the folders the
 * system makes for the player's files (Saves, Music, Screenshots), a
 * computer's own (zy_card_litter) and the names Windows keeps for a device. True for no name. An app asks, and
 * keeps no list of its own. */
ZY_PUBLIC bool zy_card_own(zy_app *app, const char *name);

/* Whether `name` at a card's top is a computer's own, neither the system's
 * nor the player's: the folder Windows makes on every card it has seen
 * (System Volume Information), in any case of its letters. A file manager
 * shows it only where it shows hidden files, with the names that start
 * with a dot, and keeps no list of such names. It is ZY_TOP_OPEN to the
 * box, and zy_card_own is true for it. */
ZY_PUBLIC bool zy_card_litter(zy_app *app, const char *name);

/* What zy_card_top_make would say of `name`, with nothing asked and nothing
 * changed: ZY_CARD_DONE for a name that is free and that a card takes, or
 * why not (ZY_CARD_OWN, ZY_CARD_BAD_NAME, ZY_CARD_EXISTS; ZY_CARD_GONE and
 * ZY_CARD_NOT_ALLOWED where the app has no such card). The rule is the one
 * the system holds the request to, from the same table, and the look at
 * the card is the app's own, so a keyboard refuses a name as it is typed
 * (zy_typing's `check`) and the app keeps no copy of the rule. It is a
 * look, not a promise: the card may change before the request is made,
 * and the request's own result is the one that counts. */
ZY_PUBLIC zy_card_result zy_card_top_check(zy_app *app, zy_dir_id card, const char *name);

/* The same for zy_card_top_rename, whose rule is not a new folder's: the
 * new name may be the entry's own in another case of its letters, and
 * `from` must be there, a folder or a plain file, and nobody's
 * (ZY_CARD_NOT_THERE, ZY_CARD_NOT_PLAIN, ZY_CARD_OWN). */
ZY_PUBLIC zy_card_result zy_card_top_check_rename(zy_app *app, zy_dir_id card, const char *from, const char *to);

/* A folder named `name` made at the card's top, by the system and for the
 * app: the top is read only to an app, so it asks. The request's number,
 * or 0 where nothing was asked (zy_error); what became of it comes as
 * ZY_EV_CARD_DONE. The names of the system's own folders are refused. */
ZY_PUBLIC unsigned zy_card_top_make(zy_app *app, zy_dir_id card, const char *name);
/* The folder or the loose file `from` at the card's top named `to` */
ZY_PUBLIC unsigned zy_card_top_rename(zy_app *app, zy_dir_id card, const char *from, const char *to);
/* The empty folder or the loose file `name` at the card's top removed */
ZY_PUBLIC unsigned zy_card_top_remove(zy_app *app, zy_dir_id card, const char *name);

/* The file at `from` copied into the system card's Bios as `name`. `from`
 * is a path under zy_dir(app, ZY_DIR_CARD) or under ZY_DIR_CARD2's, a
 * plain file the app can read; `name` a BIOS name as zy_card_bios_list
 * gives it ("scph5501.bin", "dc/dc_boot.bin"), in any case. A file already
 * there under that name stays, and the result is ZY_CARD_EXISTS, unless
 * `replace` says it goes. */
ZY_PUBLIC unsigned zy_card_bios_put(zy_app *app, const char *from, const char *name, bool replace);
/* Ask the system to remove the BIOS file `name` from the system card's
 * Bios. `name` is a BIOS name as zy_card_bios_list gives it
 * ("scph5501.bin", "dc/dc_boot.bin"), in any case of its letters. Returns
 * the request's number, and what became of it comes as ZY_EV_CARD_DONE:
 * ZY_CARD_DONE once the file is gone, ZY_CARD_NOT_THERE where the card has
 * no file by that name. 0, with nothing asked, for a name no system lists
 * (ZY_CARD_NOT_BIOS), without the card permission, and while another
 * change is at work (zy_card_refused says which). */
ZY_PUBLIC unsigned zy_card_bios_remove(zy_app *app, const char *name);

/* Whether `name` is a file name a system lists as its BIOS, in any case of
 * its letters; the system it is for into *system where that is not NULL
 * ("PlayStation"; NULL for a name that is none). Answered from the
 * library's own list, with nothing asked of the card. */
ZY_PUBLIC bool zy_card_bios_known(zy_app *app, const char *name, const char **system);

/* The `i`th BIOS name the systems list, from 0: its name under Bios, the
 * system it is for, and whether the card has a file by that name now; each
 * of the three may be NULL. False past the last. */
ZY_PUBLIC bool zy_card_bios_list(zy_app *app, int i, const char **name, const char **system, bool *on_card);

/* The system card's folder of BIOS files, its whole path, for an app with
 * the card permission: as the card spells it where it is there, and as the
 * system makes it at the first file put where it is not yet. So no app
 * writes the folder's name. Good until the next call; NULL without the
 * card permission. The folder is read by the app, and never written. */
ZY_PUBLIC const char *zy_card_bios_dir(zy_app *app);

/* Whether a listed name is a file its system runs without: the system has
 * a BIOS of its own, or wants this one for some games only (a disc of
 * another region), and the system's own screens ask for it under no game.
 * It is put and removed as any listed name is. Show it as there or not
 * there, and never as missing. False for a name that is no BIOS. */
ZY_PUBLIC bool zy_card_bios_optional(zy_app *app, const char *name);

/* How far the BIOS file's copy `id` is: the bytes copied into *done and
 * the bytes there are into *total; either may be NULL. True while that
 * copy is at work; false, with 0 and 0, before a request and once its
 * ZY_EV_CARD_DONE has come, and for any other request. Ask it at each
 * ZY_EV_CARD_PROGRESS, or as often as a bar is drawn: a short copy sends
 * no such event, and its numbers are right all the same on a computer; on
 * a handheld they are the last the system said. */
ZY_PUBLIC bool zy_card_progress(zy_app *app, unsigned id, unsigned long long *done, unsigned long long *total);

/* ---- This is there now ----
 *
 * The system knows a thing on a card by its path: a song's line in a
 * playlist or in the favorites, its plays, an album's picture, how far a
 * book or a video was played. An app that moves or renames a file or a
 * folder says so, and those follow it. An app that moves things and does
 * not say so leaves each of them naming a place that is empty.
 *
 * A game is not one of them. Its saves, its states, its favorite and its
 * time played go by its file's name, and they stay behind when an app
 * renames the file. Rename in the game's details, in the launcher (X on
 * the game), takes them all along.
 *
 * Say each move RIGHT AFTER IT IS MADE, with the place the thing was at and
 * the place it is at now, each a path the app has under zy_dir(app,
 * ZY_DIR_CARD) or ZY_DIR_CARD2; a move from one card to the other is one
 * pair. A folder is one pair for all that is in it. A chain and a swap are
 * said as they are made, a move a pair: the system folds them.
 *
 * True means TAKEN, not true: the call does not wait, and there is no
 * event. The system proves the whole list once, after the app has ended:
 * a pair whose new place is not there then (or is a file where a folder
 * was said, or is reached through a link), or whose old place still has
 * something that no other pair of the list put there, is left out, and
 * the rest follows. Where the system already keeps something for the new
 * place, that stays; what it kept for the old one stays there too.
 * Nothing of the player's is written over, and nothing is deleted.
 *
 * False, with zy_error saying why, and nothing said: the app is not
 * allowed the card; a path is not a place of a card that an app writes
 * (one of the system's folders, a hidden name, a step back; at a card's
 * top itself, a name that zy_card_own says is ZyperOS's); nothing is at the
 * new place. An app does nothing about these: they are faults of the call,
 * for the one who writes the app.
 *
 * False also where the system did not take a move that was made (its pipe
 * stayed full for two seconds), and where both places are ones an app
 * writes, something is at the new one, and the system cannot follow one of
 * them (a move into or out of a hidden folder such as Music/.trash, a
 * name it does not take, a path of more than 511 bytes under its card). Do not say that move again, and go on: the
 * library tells the system that a move is missing. A list of moves that
 * lacks one says nothing true of the others, so the system then follows
 * NONE of this run's moves; the files themselves are as the app left them.
 * The same where an app says more than 4096 moves in one run, and where
 * it moves a thing and does not say so: say every move, or the marks stay
 * behind for all. And where the power goes while the app runs, none of
 * that run's moves are followed: only marks are lost by it, no file.
 * On a computer there is no system to tell: the call judges the two paths
 * the same way and says so. */

/* One move that was made: `from` is where the file or the folder was, `to`
 * where it is now. True: the system took it, to follow once the app has
 * ended. False: not said, and zy_error says why (above). */
ZY_PUBLIC bool zy_moved(zy_app *app, const char *from, const char *to);

/* ---- Sent to another handheld ----
 *
 * For an app the player allowed the card. The app names files and folders
 * that it reads on a card, and the system sends them as it sends games: it
 * stops the app as MENU's menu does (ZY_EV_PAUSE), shows its own pages over
 * it (which handheld, which app asks and what would go, the page while they
 * move), and continues the app (ZY_EV_RESUME). The app draws nothing of it,
 * and learns nothing of the other handheld. The player picks the handheld,
 * and the other one says yes, on the system's pages: so this asks for no
 * permission beside the card's. */

/* The most files and folders one send names: what the system offers another
 * handheld at once */
#define ZY_SEND_MOST 48

/* Whether the system sends for this app: it has the part, and the player
 * allowed the app the card. Show the app's own word for it only then. On a
 * computer: where the env ZY_SEND says an end ("sent", "part", "none",
 * "refused"), which every send then gets, to try each of the app's ways. */
ZY_PUBLIC bool zy_send_can(zy_app *app);

/* Ask the system to send the `n` files and folders `paths` names, each a
 * path the app has under zy_dir(app, ZY_DIR_CARD) or ZY_DIR_CARD2. A folder
 * goes with what is in it, but for hidden names (a dot first) and links,
 * which the system leaves out and says nothing of. The request's number, never 0; what came of it
 * is ZY_EV_SEND_DONE with that number in `id` and the end in `send`, on a
 * later round of zy_poll, never inside this call. One at a time: until its
 * event has come, another call says 0. 0 also, with nothing asked and
 * zy_error saying why, where zy_send_can says no, n is under 1, a change
 * of the card that the app asked for is still at work (its
 * ZY_EV_CARD_DONE has not come), or the system did not take the list.
 *
 * The system shows its pages at most once in 3 seconds, as a guard against
 * an app that sends without the player: a send asked sooner after the last
 * one's end waits for that time, and its pages come then. An app does
 * nothing about it.
 *
 * More than ZY_SEND_MOST, or a path the system does not send, ends as
 * ZY_SEND_REFUSED with no page shown: say so in the app. The system sends
 * no path that is not there, none with a hidden name or a link on the way,
 * none of its own folders at a card's top (zy_card_top_kind says hidden),
 * no file it wrote there itself (zyperos-logs.tar.gz), nothing of
 * Emulators or Save States, no name with a backslash or with a space or a
 * dot at its end, no name of more than 255 bytes (a card may hold longer
 * ones: 255 characters of Japanese are more) and no path of more than 511
 * under the card. On a handheld also none that its mode closes to the app. After
 * every other end say nothing: the system's pages said it to the player. */
ZY_PUBLIC unsigned zy_send(zy_app *app, const char *const *paths, int n);

/* An end as a log says it ("nothing went: ..."). Not for the player. */
ZY_PUBLIC const char *zy_send_result_text(zy_send_result end);

/* Why the last of the five calls said 0; ZY_CARD_DONE when it did not */
ZY_PUBLIC zy_card_result zy_card_refused(zy_app *app);

/* A result as a log says it ("the name is taken"). Not for the player. */
ZY_PUBLIC const char *zy_card_result_text(zy_card_result result);

/* ---- The folder picker ----
 *
 * For files kept somewhere else on the card than the app's own places: the
 * player chooses a folder in the system's own list, and the app has it from
 * then on, at every start, until Remove App. Four at most; a fifth takes
 * the oldest one's place. The system's own folders are not in the list. */

/* Ask for the picker. The system draws it, and it cannot while the app has
 * the screen: so this ends the app, and the system starts it again once the
 * player has chosen or pressed B. Save where the player is first, as at
 * ZY_EV_QUIT, and look at zy_picked as the app opens. It does not return
 * where the system has a picker. False, with nothing done, where there is
 * none (zy_error): a computer, an app started by hand.
 *
 * Call it for a press of the player's, never by itself. The system shows
 * the list four times in one run at the most, and an app that asks again
 * after the player pressed B in it is ended. It is not an answer to
 * ZY_EV_QUIT: an app told to leave is ended whatever it asks. Where the
 * card has no folder to choose, the app is not started again. */
ZY_PUBLIC bool zy_pick_folder(zy_app *app);

/* Whether zy_pick_folder has a picker to ask for where the app runs: true
 * where the system started it from its shelf, false on a computer and for
 * an app started by hand. Ask before offering the player "Other Folder":
 * where it is false, leave the row out. */
ZY_PUBLIC bool zy_can_pick(zy_app *app);

/* The `i`th folder the player picked, from 0, the newest last: its path,
 * for as long as the app is open; NULL past the last. A folder that is no
 * longer on the card is not among them. */
ZY_PUBLIC const char *zy_picked(zy_app *app, int i);

/* ---- The system's look ----
 *
 * Everything from here draws with zy_renderer, so an app that opened with
 * ZY_OWN_GL has the theme, the language and the sizes, and none of the
 * drawing: those calls do nothing and say so (zy_error).
 *
 * Places and sizes are in the canvas's units (zy_screen_of: 768 high), whole
 * numbers; the library turns them into pixels and keeps text and straight
 * edges on whole pixels. */

/* Units to pixels and back, to the nearest whole one. A place and a size
 * in this header are in units, which every handheld's panel scales by its
 * own share; these two are for what must sit on a whole pixel or come from
 * a picture's own size. */
ZY_PUBLIC int zy_px(zy_app *app, int units);
ZY_PUBLIC int zy_units(zy_app *app, int pixels);

/* A color: red, green, blue, and how solid it is (255 is solid) */
typedef struct {
	unsigned char r, g, b, a;
} zy_color;

/* The theme that is on, with the player's own accent and background. Each
 * role has one meaning; draw by role and never by a typed color, and the
 * app follows the player's theme.
 *
 *   ground      clears the screen
 *   surface     a panel
 *   raised      a key, a chip, a button's slab
 *   edge        the line around a surface
 *   track       the empty part of a bar
 *   text, text_soft, text_dim
 *               the three steps of text: what is read first, the rows, and
 *               what a row only adds
 *   accent      the focus, as a fill; on_accent is the text on it
 *   accent_ink  the accent as a mark on the ground: a bar's filled part
 *   light       brightness
 *   favorite    the heart
 *   warning     an error, low battery, an answer that cannot be undone
 *   ink         the black a scrim is made of
 *   scrim       ink as solid as the system lays it under a panel */
typedef struct {
	bool     dark;             /* the dark theme is on */
	zy_color ground, surface, raised, edge, track;
	zy_color text, text_soft, text_dim;
	zy_color accent, on_accent, accent_ink;
	zy_color light, favorite, warning;
	zy_color ink, scrim;
} zy_theme;

/* The theme, the same for as long as the app is open */
ZY_PUBLIC const zy_theme *zy_theme_of(zy_app *app);

/* The player's language as the system names it: "en", "es", "pt-BR", "fr",
 * "de", "it", "vi", "zh-Hans", "ja", "ko", "ru". "en" where nothing says. */
ZY_PUBLIC const char *zy_lang(zy_app *app);

/* The app's own words in the player's language. The pack carries a file a
 * language, i18n/<language>.txt in ZY_DIR_APP, UTF-8, a line each:
 *
 *     reset.heading = Reset Count
 *     # a line that starts with # is a comment
 *
 * The text for `key` from the player's language's file; from i18n/en.txt
 * where that file has no such key or is not there; and `key` itself where
 * English has none either, so a key may be the English text. A language
 * with no file of its own reads its first part's: "pt-BR" reads i18n/pt.txt. The text is the library's, good for as
 * long as the app is open. */
ZY_PUBLIC const char *zy_tr(zy_app *app, const char *key);

/* ---- Text ----
 *
 * The system's typeface, Lexend, in the sizes the system writes in
 * (<zyper/tokens.h>'s ZY_TYPE_*): the title's and the game title's are
 * SemiBold and the rest Regular. Nothing on a handheld's screen is written smaller than chrome. A
 * line in Chinese, Japanese, Korean or Cyrillic is drawn in the system's faces for
 * them; a character no face has is left out, never drawn as a box. */
typedef enum {
	ZY_TEXT_TITLE,     /* 60 units: a screen's title, the name under the cursor */
	ZY_TEXT_LABEL,     /* 55: a panel's heading */
	ZY_TEXT_MENU,      /* 49: rows, what is read */
	ZY_TEXT_META,      /* 37: captions and second lines */
	ZY_TEXT_SUPPORT,   /* 28: counts, small facts */
	ZY_TEXT_CHROME,    /* 24: a key's word in the legend, a header */
	/* 37, SemiBold: meta's size in the title's weight, its lines meta's 40
	 * apart. The system's own use gives it its name, a game's whole name
	 * under its cover; an app sets with it a name that must stand out among
	 * lines in meta: the file under the cursor, a row's heading. */
	ZY_TEXT_GAME_TITLE,
	ZY_TEXT_ROLES
} zy_text_role;

/* One line of `utf8`, its left end at x and the top of its line at y. A
 * line is as tall as its role's size, and its capitals' middle is two
 * fifths of that under y: for words in the middle of a row,
 * y = middle - size * 2 / 5. Returns how wide it drew, in units; 0 where it
 * drew nothing (an empty line, or no typeface: zy_error). */
ZY_PUBLIC int zy_text(zy_app *app, zy_text_role role, int x, int y, zy_color color, const char *utf8);

/* How wide that line is, and how tall its role's line is, in units, with
 * nothing drawn; either of `w` and `h` may be NULL. False with 0 and 0
 * where there is no typeface. */
ZY_PUBLIC bool zy_text_size(zy_app *app, zy_text_role role, const char *utf8, int *w, int *h);

/* A face of the app's own behind the system's, for an app that shows words
 * from elsewhere: a book's title, a song's name. The system's Chinese,
 * Japanese and Korean faces hold the characters its own words use and not
 * every one those languages have, and a line with a character none of them
 * has loses it. After this call such a line is looked for in `file` too (a
 * font of the pack, named as zy_font_open names one): the first face that
 * has every character of a line draws it whole, the system's before the
 * app's, the app's in the order they were given; a title in it is made
 * thicker from its outlines. It holds for every line the system draws for
 * the app: zy_text and its kin, a row of Details, a question, a notice. Up
 * to 4 files; a file given twice counts once. Call it before the first
 * frame.
 *
 * A line that no face has whole, the app's neither, is drawn as before: in
 * the face that has the most of it, with what that face lacks left out.
 *
 * The call opens the file once, to see that it is a font. After it a face
 * of the file is opened at a size the first time a line needs it there, and
 * kept as the system's are; a line the system's faces have whole costs
 * nothing more than before, and no line costs more a frame.
 *
 * False where it cannot (zy_error): no such file, not a font, a fifth, an
 * app with ZY_OWN_GL. */
ZY_PUBLIC bool zy_text_behind(zy_app *app, const char *file);

/* zy_text_box's flags: where each line stands in the box's width, and
 * ZY_TEXT_MEASURE to draw nothing */
enum {
	ZY_TEXT_LEFT    = 0,
	ZY_TEXT_CENTER  = 1,
	ZY_TEXT_RIGHT   = 2,
	ZY_TEXT_MEASURE = 4
};

/* `utf8` wrapped to `w` units from (x, y), its lines the role's line apart
 * (ZY_LINE_*): each as full as it goes, broken at spaces and, as
 * zy_font_break has it, at Chinese and Japanese characters, a "\n" a new
 * line, a word wider than the box broken where it must be. Nothing is cut. Returns the height it
 * took, in units. */
ZY_PUBLIC int zy_text_box(zy_app *app, zy_text_role role, int x, int y, int w, unsigned flags,
                          zy_color color, const char *utf8);

/* The same with `most_lines` lines at the most, for a name or a caption
 * that has room for two or three: where the text has more, the last line
 * drawn is cut at a whole character with "..." as one sign after it, as a
 * row too long for its place is (ZY_FIT_ELLIPSIS). Returns the height it
 * took, in units: the lines it drew, the role's line apart. With
 * ZY_TEXT_MEASURE nothing is drawn. 0 for no lines asked. */
ZY_PUBLIC int zy_text_lines(zy_app *app, zy_text_role role, int x, int y, int w, int most_lines, unsigned flags,
                            zy_color color, const char *utf8);

/* How many lines `utf8` takes wrapped to `w` units in that role, all of
 * it, with nothing drawn: 0 for no text or no typeface. A card's name on
 * two lines where it needs them and one where it does not is laid out by
 * this, with no measuring of the app's own. */
ZY_PUBLIC int zy_text_line_count(zy_app *app, zy_text_role role, int w, const char *utf8);

/* zy_text_fit's and zy_font_fit's ways with a line longer than its place */
enum {
	/* Cut at a whole character, with "..." as one sign after it: a row
	 * that is not under the cursor */
	ZY_FIT_ELLIPSIS = 0,
	/* The row under the cursor: it stands still for ZY_MS_SLIDE_HOLD,
	 * slides to its end at 70 units a second, stands for ZY_MS_SLIDE_END
	 * and slides back, its cut ends fading out over 36 units, as a long
	 * name does on the system's screens.
	 *
	 * Every line drawn this way slides, each by a clock of its own that
	 * starts the frame the line is first drawn at its place: the long
	 * lines of one focus (a row's name and the line under it) start
	 * together, and each goes its own length, as the system's do. A line
	 * drawn again after 15 frames without it, or at another place, starts
	 * from its hold. Eight lines slide at once at the most; a ninth takes
	 * the clock of the one drawn longest ago. Slide what the cursor is on,
	 * and cut the rest. */
	ZY_FIT_SLIDE = 1
};

/* One line of `utf8` as zy_text draws it, in a place `w` units wide: whole
 * where it fits, and by `mode` where it does not. Nothing is drawn outside
 * the place. Returns how wide it drew, in units, never more than `w`. */
ZY_PUBLIC int zy_text_fit(zy_app *app, zy_text_role role, int x, int y, int w, zy_color color,
                          const char *utf8, int mode);

/* Whether a line slides: true when one drawn with ZY_FIT_SLIDE in the frame
 * last shown, or in the one being made, was longer than its place (by
 * zy_text_fit or zy_font_fit). A sliding line moves only as the app draws
 * it again, so an app that draws when something changes asks this after
 * zy_present: while it is true, draw the next frame too; once it is false,
 * the screen can stand still. A line that fits never slides. True too while
 * a bottom sheet rises (zy_sheet_draw). */
ZY_PUBLIC bool zy_sliding(zy_app *app);

/* ---- Shapes ---- */

/* A filled box with round corners, `radius` units each; a radius of half
 * its height makes a pill, and of half a square's side a disc. Its straight
 * edges are on whole pixels and its corners are smooth. */
ZY_PUBLIC void zy_fill_round(zy_app *app, int x, int y, int w, int h, int radius, zy_color color);

/* A part of a ring round (cx, cy): `r` to its outer edge, `width` thick,
 * from the angle `from` to the angle `to` in degrees, 0 at the top and
 * going clockwise, its ends round. 0 to 360 is the whole ring. The wait
 * ring is this with `from` moving. */
ZY_PUBLIC void zy_ring(zy_app *app, int cx, int cy, int r, int width, float from, float to, zy_color color);

/* A filled shape with no dent (a triangle, an arrow, a card with a corner
 * cut): `n` corners going round, 3 to 64, each an x and a y in `xy`. Like a
 * typeface of the app's own, and unlike the boxes, a corner is in units as
 * a float and is put where it is said, not on a whole pixel: a mark has
 * corners between pixels. Its edges are smooth, by the same rim a round
 * box's corners have. A shape with a dent is two of these. */
ZY_PUBLIC void zy_fill_poly(zy_app *app, const float *xy, int n, zy_color color);

/* A line from (x0, y0) to (x1, y1), `width` thick, its ends round, in units
 * as floats: a tick is two of them, a cross two, a chart's line many. A
 * color that is not solid shows where two lines lie over each other. */
ZY_PUBLIC void zy_line(zy_app *app, float x0, float y0, float x1, float y1, float width, zy_color color);

/* The kinds of zy_lift, the system's own (<zyper/tokens.h>'s ZY_GLOW_* and
 * ZY_SHADOW_*) */
enum {
	ZY_LIFT_FOCUS,         /* what the cursor is on, when it is a card */
	ZY_LIFT_FOCUS_SMALL,   /* a thumbnail, a small cover */
	ZY_LIFT_PANEL          /* a panel over the screen */
};

/* What lifts a part off the ground, as the system lifts its own: draw it
 * first, then the part over it at the same box, which covers its middle.
 * In the light theme it is a soft shadow of ink that falls under the box,
 * its corners `radius`; in the dark theme, where a shadow is not seen, it
 * is light added around the box. The theme chooses, never the app.
 *
 * How far it reaches past the box, to keep clear or to clip: the shadow its
 * kind's ZY_SHADOW_*_BLUR on every side and ZY_SHADOW_*_Y more under it;
 * the light (ZY_GLOW_*_SPREAD - 100) / 2 hundredths of the box's width at
 * each side and of its height over and under it. */
ZY_PUBLIC void zy_lift(zy_app *app, int x, int y, int w, int h, int radius, int kind);

/* Where a motion is at `t` of its time, 0 to 1, on one of the system's
 * curves (<zyper/tokens.h>'s ZY_CURVE_*, and which each ZY_MS_* moves on):
 * 0 at the start and 1 at the end. */
ZY_PUBLIC float zy_ease(int curve, float t);

/* ---- Button glyphs ----
 *
 * A button drawn as this handheld prints it: A as a round key with its
 * letter, a shoulder as a pill with its word, a key with a mark as that
 * mark, a direction as the d-pad with that arm marked. The same call draws
 * another picture on another handheld, and an app never asks which. */

/* What zy_glyph draws besides a zy_button_id: the d-pad whole, and its two
 * pairs of arms */
enum {
	ZY_GLYPH_DPAD       = 64,
	ZY_GLYPH_LEFT_RIGHT = 65,
	ZY_GLYPH_UP_DOWN    = 66
};

/* The glyph of `button` (a zy_button_id or a ZY_GLYPH_*), its box's top
 * left corner at (x, y), a round key `size` units tall: 32 beside a word in
 * the legend, 40 in a row, 96 where a screen teaches the button. `lit` draws
 * it pressed: a key a little smaller in the accent's ring, a d-pad's arm
 * filled. Returns its box's width, 0 for a button this handheld does not
 * have. */
ZY_PUBLIC int zy_glyph(zy_app *app, int button, int x, int y, int size, bool lit);

/* The box that glyph takes, in units: as tall as `size` but for the d-pad,
 * which is a quarter larger each way so that it reads as large as a round
 * key. False with 0 and 0 for a button this handheld does not have. */
ZY_PUBLIC bool zy_glyph_size(zy_app *app, int button, int size, int *w, int *h);

/* A button's glyph for a place on the accent's fill: the row under the
 * cursor, a focused answer, the list's "A Open" on its plate. The key is
 * the accent itself inside a ring of the color that is read on it, with
 * its letter in that color, as the system draws a key on its focus. Its
 * box is zy_glyph_size's, and the fill under it is the app's to draw. The
 * d-pad has no such drawing and is drawn as zy_glyph draws it. Returns its
 * box's width, 0 for a button this handheld does not have. */
ZY_PUBLIC int zy_glyph_on_accent(zy_app *app, int button, int x, int y, int size);

/* ---- The key legend ----
 *
 * What the buttons do on this screen, at the screen's foot as the system
 * writes it: each button's glyph and a word, spread across the foot. */
typedef struct {
	int         button;        /* a zy_button_id or a ZY_GLYPH_* */
	const char *word;          /* what it does, a capital first: "Close" */
} zy_hint;

/* Draw `n` hints in their order (8 at most), as many in a row as fit, a
 * hint never cut; a second row stands over the first. A hint for a button
 * this handheld does not have is left out. Returns the top of what it
 * drew, in units: keep the screen's content ZY_FOOT_GAP over it. */
ZY_PUBLIC int zy_legend(zy_app *app, const zy_hint *hints, int n);

/* The top zy_legend would return for these hints, with nothing drawn: for a
 * page that lays itself out before it draws. One row on most screens and
 * two where the hints do not fit one (a square screen), so ask, and never
 * count on one row. The legend is as wide as the screen less ZY_MARGIN at
 * each side, and takes the screen from its top to the screen's foot. */
ZY_PUBLIC int zy_legend_measure(zy_app *app, const zy_hint *hints, int n);

/* ---- The question with two answers, and the notice with one ----
 *
 * Before something that stays or cannot be undone, ask as the system asks:
 * a panel over the screen with the action as its heading, the question in
 * whole sentences, and two answers side by side. To tell what the player
 * must know before going on ("The card is full."), the same panel with one
 * answer. */
typedef struct {
	const char *heading;       /* the action, in Title Case, never a question: "Reset Count" */
	const char *words;         /* the question: "Set the count back to 0? This cannot be undone." */
	const char *safe;          /* the answer that changes nothing: "Cancel"; a notice's one word: "OK" */
	const char *other;         /* the answer that does it: "Reset". NULL or "" makes
	                            * it a notice, with `safe` its one answer */
	bool        loses;         /* `other` loses what no press brings back: its
	                            * words are in the warning's color */
	bool        back;          /* B is neither answer: for a question whose two
	                            * answers BOTH do something ("Keep Both" and
	                            * "Replace"). B never starts work, so here it
	                            * closes the panel with ZY_ANSWER_BACK, and the
	                            * safe answer's word carries no glyph. A notice
	                            * takes no heed of it. */
} zy_question;

/* This header has zy_question's `back` and ZY_ANSWER_BACK: for an app's
 * source that is also built with a header from before them */
#define ZY_ASK_BACK 1

enum {
	ZY_ANSWER_SAFE  = 0,
	ZY_ANSWER_OTHER = 1,
	/* No answer: the system took the app's turn before the player chose,
	 * or the question could not be asked. Do nothing the question was
	 * about, not what the safe answer does either. */
	ZY_ANSWER_CUT   = 2,
	/* The player left with B, in a question with `back`: do nothing the
	 * question was about, and stay where it was asked. */
	ZY_ANSWER_BACK  = 3
};

/* Ask, and return the answer. The cursor starts on the safe answer, at the
 * left; Left and Right move it, A takes the answer under it and B the safe
 * one, whose word carries B's glyph. A notice has its one answer under the
 * cursor, with A's glyph; A and B both give it, as ZY_ANSWER_SAFE.
 *
 * B never starts work. In most questions the safe answer changes nothing
 * ("Cancel"), so B can give it. Where both answers do something, set
 * `back`: B then gives neither, the panel leaves, and the answer is
 * ZY_ANSWER_BACK. The cursor still starts on the safe answer, and A takes
 * the answer under it.
 *
 * The panel stands over the picture the renderer holds when this is called:
 * draw the frame, then ask, in the place of that frame's zy_present. It
 * runs its own loop on zy_poll and zy_present until the answer.
 *
 * What happens to the events that come while it is open:
 *
 *   - The presses are its own, none is the app's: those still waiting when
 *     it opens (pressed after the press that opened it), and every one
 *     made in it. A button the app saw go down before it and that comes up
 *     in it comes up for the app after it, as ZY_EV_UP, so no button stays
 *     down in the app's count; one that goes down in it and is still held
 *     as it closes never reaches the app, not its release either.
 *     zy_button is right all along.
 *   - ZY_EV_PAUSE, ZY_EV_QUIT and a ZY_EV_CARD that says the second card
 *     went out end it at once, and are the first events the app's next
 *     zy_poll gives, so a save is as early as without a question. Before
 *     the player has answered that is ZY_ANSWER_CUT. An answer is the
 *     player's from the press that took it: one of these that comes while
 *     the answer presses in and the panel leaves (about 13 frames) ends
 *     those motions at once, and the answer stands.
 *   - ZY_EV_RESUME, and a ZY_EV_CARD for a card that went in, are kept for
 *     the app in their order, and the question goes on.
 *
 * So after it the app acts on ZY_ANSWER_SAFE and ZY_ANSWER_OTHER in the
 * same frame, with no frame's wait to see whether the system cut in. It
 * says ZY_ANSWER_CUT too where it cannot ask: no question, no app, an app
 * with ZY_OWN_GL. */
ZY_PUBLIC int zy_ask(zy_app *app, const zy_question *question);

/* ---- The Details menu ----
 *
 * What X opens, on every screen that has something under the cursor: a
 * short menu for that item, drawn as the system draws a menu. A panel over
 * the screen with the item's name as its heading, and what can be done
 * with the item as rows: the app's own first, then the two the system
 * names itself, in the player's language, so every app says them the same
 * way: Favorite, with On or Off at its row's end, and Delete, last, in the
 * warning's color. Nothing is deleted or marked by a button of its own;
 * it is a row here.
 *
 * A row of the app's own may have a value at its right end, as Favorite
 * has its On or Off: "Bookmark" and "On". And under the rows the menu may
 * say one thing in a note, which is no row and takes no cursor: why a row
 * the player looks for is not there ("ZyperOS keeps this folder."). */

/* The most rows of the app's own. With Favorite and Delete that is eight,
 * more than a panel shows at once: the panel then shows a window of the
 * list (six rows, fewer over a note), and the list goes round in it as the
 * system's long menus do, a small triangle over and under the window. A
 * thing with more to it than this is a page. */
#define ZY_DETAILS_ROWS 6

/* zy_details_menu's flags */
enum {
	ZY_DETAILS_WITH_FAVORITE = 1 << 0,   /* a Favorite row, its value Off */
	ZY_DETAILS_IS_FAVORITE   = 1 << 1,   /* a Favorite row, its value On: the item is one */
	ZY_DETAILS_WITH_DELETE   = 1 << 2    /* a Delete row, the last */
};

/* A menu. Name the fields it has and leave the rest out, and a plain menu
 * is one line:
 *
 *     const char *const rows[] = { "Rename", "Information" };
 *     const zy_details_menu menu = { .heading = name, .rows = rows, .n = 2 };
 */
typedef struct {
	const char        *heading;   /* the item, by its name as the list shows it: "Sencha" */
	const char *const *rows;      /* the app's own rows, in Title Case: "Rename", "Reset Count" */
	int                n;         /* how many of them: 0 to ZY_DETAILS_ROWS */
	unsigned           flags;     /* ZY_DETAILS_WITH_FAVORITE or ZY_DETAILS_IS_FAVORITE, ZY_DETAILS_WITH_DELETE, or 0 */
	/* A value for each of the app's rows, beside `rows` and as long: what
	 * the row is set to now, a capital first ("On", "Off", "By Name"),
	 * drawn at the row's right end as Favorite's is; NULL or "" for a row
	 * with none. NULL for a menu whose rows have no values. A row's words
	 * have the room its value leaves; too long for it they are set
	 * smaller, and past that they slide under the cursor and are cut on
	 * the other rows. */
	const char *const *values;
	/* One thing said under the rows, in whole sentences, or NULL: it is
	 * wrapped to the panel on as many lines as it needs, and nothing of it
	 * is cut. It is for what the rows cannot say, never for what a row
	 * does. Keep it to a sentence or two: the panel grows by its lines,
	 * the window on a long list gets shorter for them, and a note that
	 * would leave no row in sight is refused (ZY_DETAILS_CUT, zy_error). */
	const char        *note;
} zy_details_menu;

/* What zy_details returns, besides the number of one of the app's own rows,
 * from 0 */
enum {
	ZY_DETAILS_CLOSED   = -1,   /* closed with B or X: nothing chosen */
	/* No choice: the system took the app's turn before the player chose,
	 * or the menu could not be shown. Do nothing. */
	ZY_DETAILS_CUT      = -2,
	ZY_DETAILS_FAVORITE = -3,   /* the Favorite row: make the item one, or no longer one */
	ZY_DETAILS_DELETE   = -4    /* the Delete row: ask (zy_ask), then delete */
};

/* Open the menu and return the row the player took: the number of one of
 * the app's own rows, ZY_DETAILS_FAVORITE or ZY_DETAILS_DELETE; or
 * ZY_DETAILS_CLOSED. The cursor starts on the first row, so never on Delete
 * where there is another; Up and Down move it as a list's cursor moves
 * (round on a press, to the end when held), A takes the row under it, and
 * B closes the menu, as X does: the button that opened it. It plays the
 * system's sounds.
 *
 * Call it for a press of X, with the item under the cursor. Taking a row
 * closes the menu and does nothing else: what the row does is the app's,
 * in the same frame. A row with a value is taken as any row is; the app
 * turns the value, and shows the new one the next time the menu opens.
 * Delete has not deleted: ask first, as the system does (zy_ask, with
 * `loses`), and act on its answer. A menu with no row at all (no row of
 * the app's, no flag) is not shown, with a note or without one: the press
 * plays the deny sound and the call returns ZY_DETAILS_CLOSED, so an item
 * with nothing more needs no code of its own, and a screen's legend names
 * X only where Details has a row. What an app only has to say is a notice
 * (zy_ask with one answer), not a menu.
 *
 * It stands over the picture the renderer holds, as zy_ask does, and runs
 * its own loop: draw the frame, then call it in the place of that frame's
 * zy_present. The panel takes about a quarter of a second to leave once a
 * row is taken, and a press made in that time ends the motion and is not
 * given to the app: a script waits that long before its next press. The
 * events that come while it is open go as zy_ask's do:
 * the presses are its own; ZY_EV_PAUSE, ZY_EV_QUIT and the second card
 * going out end it at once and are the first events the app's next
 * zy_poll gives, with ZY_DETAILS_CUT where the player had not taken a row,
 * and with the row where they come while the panel leaves; the rest are
 * kept for the app. It says ZY_DETAILS_CUT too where it cannot be shown
 * (zy_error): no menu, more rows than ZY_DETAILS_ROWS, a row with no words, a
 * note too long for the panel, an app with ZY_OWN_GL. */
ZY_PUBLIC int zy_details(zy_app *app, const zy_details_menu *menu);

/* The word by X, "Details", as the system says it on every page of its own
 * in the player's language: the word an app's legend has beside X, so no
 * app writes it for itself.
 *
 *     const zy_hint hints[] = { { ZY_A, zy_tr(app, "open") }, { ZY_X, zy_details_word(app) } };
 *
 * The library's own, good until zy_close. */
ZY_PUBLIC const char *zy_details_word(zy_app *app);

/* ---- The bottom sheet ----
 *
 * What the thing on the screen is set to, with that thing still in sight: a
 * panel risen from the screen's foot over the app's own page, as the system
 * has over a song, a picture and a video. A title, up to three lines of
 * facts, a rule and the rows, six in sight; where there are more, a small
 * triangle says on which side and a bar at the panel's right side how far.
 *
 * It is a drawing and no loop: the page under it is the app's, which draws
 * it first and the sheet over it each frame, so a row that changes the page
 * shows at once what it changed. The cursor and the buttons are the app's
 * too, and they are the system's: Up and Down go from row to row, Left,
 * Right and A turn the row's value, B closes the sheet. For what can be
 * done with an item of a list the menu is zy_details. */

/* The most lines under a sheet's title */
#define ZY_SHEET_LINES 3

typedef struct {
	const char *word;    /* in Title Case: "Line Space" */
	const char *value;   /* what it is set to, at its right end: "Normal"; NULL for none */
	bool        dead;    /* it does nothing here: dim, and the cursor still stops on it */
} zy_sheet_row;

typedef struct {
	const char         *title;                 /* one line, cut with its sign where it is too long */
	const char         *line[ZY_SHEET_LINES];  /* facts under it */
	int                 n_lines;               /* how many of them, 0 to ZY_SHEET_LINES */
	const zy_sheet_row *rows;
	int                 n, cursor;             /* all the rows, and the one under the cursor */
	int                 top;                   /* the first in sight: what the last zy_sheet_draw returned, 0 as it opens */
	unsigned            at;                    /* zy_time as it opened, which it rises from; 0 for a sheet at rest */
	unsigned            now;                   /* zy_time as the frame began, for every call of the frame; 0 to read it at each */
} zy_sheet;

/* Draw the scrim over the page and the sheet on it. API level 2.
 * Returns the first row
 * in sight: `top`, or as little past it as brings the cursor's row in; the
 * app keeps it for the next frame. While the sheet rises zy_sliding is
 * true, so an app that draws when something changes draws the next frame
 * too. A line or a row's words too long for their place are cut with their
 * sign, and slide on the row under the cursor. -1 with nothing drawn
 * (zy_error) for a sheet with no rows, a cursor on none of them, or an app
 * with ZY_OWN_GL. */
ZY_PUBLIC int zy_sheet_draw(zy_app *app, const zy_sheet *sheet);

/* Where row `row` of that sheet is drawn, in units, between the panel's
 * paddings: for a value that is no word, which the app draws itself over
 * the sheet (a scale of dots), its right end at x + w. Any of the four may
 * be NULL. API level 2. False for a row that is not in sight. While the sheet rises its
 * place is the clock's: put zy_time in the sheet's `now` once a frame, and
 * the value stands on its row. */
ZY_PUBLIC bool zy_sheet_row_box(zy_app *app, const zy_sheet *sheet, int row, int *x, int *y, int *w, int *h);

/* ---- A typeface of the app's own ----
 *
 * For a page of a book, a file's name in a face of its own, a line in
 * italics: a face the app opens at a size, measures with and draws in. The
 * glyphs are drawn once each into one texture a face and put from there, so
 * a whole page of text is one draw.
 *
 * Unlike the rest of this header, a place and a size here are in units as a
 * float, since a line of text is laid out to the pixel: a letter stands on
 * whole pixels, and a width is as many units as its pixels are. */
typedef struct zy_font zy_font;

/* zy_font_open's styles */
enum {
	ZY_FONT_REGULAR = 0,
	ZY_FONT_BOLD    = 1 << 0,
	ZY_FONT_ITALIC  = 1 << 1
};

/* For `n_bytes`: the string to its end, a 0 byte */
#define ZY_TO_END ((size_t)-1)

/* Open a face `size` units an em: a TrueType or OpenType file of the pack
 * (`file` is its path inside ZY_DIR_APP, with no ".."; or a whole path made
 * from zy_dir, starting with "/"), or the system's own with NULL. `style` is
 * ZY_FONT_BOLD, ZY_FONT_ITALIC, both or 0. The system's bold is its
 * SemiBold; it has no italic cut, so its italic is the Regular slanted. A
 * file is one cut: a style asked of it is made from its outlines, thicker
 * or slanted, and an app that has the cut opens that file with no style.
 *
 * A character the face lacks is drawn in the system's faces where they have
 * it (Lexend, and its faces for Chinese, Japanese, Korean and Cyrillic), on the same
 * baseline; one no face has is left out. A size over 400 pixels an em is
 * opened at 400. NULL where it cannot (zy_error): no such file, not a font,
 * an app with ZY_OWN_GL. */
ZY_PUBLIC zy_font *zy_font_open(zy_app *app, const char *file, float size, unsigned style);

/* Close it. zy_close closes the ones still open: use none after it. */
ZY_PUBLIC void zy_font_close(zy_font *font);

/* A face's line, in units: `ascent` over the baseline and `descent` under
 * it, both positive, and `line_gap` between one line's descent and the
 * next's ascent. Lines set solid are ascent + descent + line_gap apart. */
typedef struct {
	float ascent, descent, line_gap;
} zy_metrics;

/* The line of `font` at the size it was opened at, into *metrics: where a
 * page puts its first baseline (`ascent` under the top of its room) and
 * how far apart it sets its lines. The numbers are the face's own, the
 * same for every line, whatever characters a line has; a character drawn
 * from one of the system's faces stands on the same baseline. False, with
 * 0 in all three, for no font. */
ZY_PUBLIC bool zy_font_metrics(zy_font *font, zy_metrics *metrics);

/* How wide `n_bytes` of `utf8` are as one line, in units, into *w, with the
 * face's kerning between its letters; exactly what zy_font_draw draws and
 * returns. False with 0 for no font or no string. */
ZY_PUBLIC bool zy_font_measure(zy_font *font, const char *utf8, size_t n_bytes, float *w);

/* Where each character of `utf8` starts in its line, in units, for a whole
 * run of text in one call: into at[i], for each byte i of the text, the
 * width of the bytes before it as zy_font_measure gives it (every byte of
 * a character has the place its character starts at), and into
 * at[n_bytes] the width of all of it. `most` is the room `at` has; what
 * does not fit is not written. Returns the entries the text has, its
 * bytes and one; 0 for no font or no string. `at` may be NULL.
 *
 * A piece of the run from byte a to byte b is at[b] - at[a] wide where it
 * stands in the run. That has in it the kerning between the piece's first
 * letter and the one before it, which a piece drawn alone does not have:
 * a word after a space is the same either way in most faces, and where a
 * width must be the word's own, measure the word.
 *
 * Measuring draws nothing and is made to be asked much. A width is the
 * face's own numbers: no letter is drawn to be measured, on its first
 * measure or any other, and a letter is drawn into the face's texture the
 * first time it is drawn. The plain letters of a face are kept in a table,
 * so a book's file of 65,000 words is measured word by word in a few
 * milliseconds and an app keeps no widths of its own. This call is for what needs every place in
 * a run at once: where a word may be broken, where a search's find is
 * drawn, a line set to both edges. */
ZY_PUBLIC size_t zy_font_advances(zy_font *font, const char *utf8, size_t n_bytes, float *at, size_t most);

/* Make the letters of `utf8` ready in this face: the ones that were never
 * drawn in it are drawn into the face's texture now and given to the GPU,
 * with nothing shown. For an app that sets its pages ahead: a letter's
 * first draw is its outline made into pixels, a third of a millisecond on
 * a handheld, and a page that shows a face for the first time has sixty of
 * them in the one frame of its turn. Called for the next page's text while
 * a page stands, that work is done before the turn, and the page draws
 * with nothing left to make. Measuring does not do it: a measure draws
 * nothing.
 *
 * It makes 8 new letters a call at the most, so that a call is short
 * enough for a round of the app's loop that shows nothing (two or three
 * milliseconds on a handheld), and returns true while more of the run's
 * letters are left: call it again in a later round. False once all are
 * ready, and at once, with nothing done, for a run whose letters all are:
 * it costs a look at each letter to call again. False too for no font or
 * no string. A face has its own letters: prepare each face a page uses. */
ZY_PUBLIC bool zy_font_prepare(zy_font *font, const char *utf8, size_t n_bytes);

/* One line of a longer text: how much of `utf8` a line `width` units wide
 * holds, broken at a space, at a Chinese or Japanese character (never so
 * that a line starts with a mark that closes, a full stop or a closing
 * bracket, or ends with one that opens), or at a "\n", which always ends
 * the line. Into *fit the bytes to draw, without the spaces at the break,
 * and into *w their width; either may be NULL. Returns the bytes the line
 * takes of the text, the break's spaces or its "\n" with them: the next
 * line starts that many bytes on. A word wider than the line is broken
 * where it must be, so a line of some text is never 0 bytes; 0 only for no
 * text.
 *
 *     while (n) {
 *         size_t fit, took = zy_font_break(font, text, n, width, &fit, NULL);
 *         zy_font_draw(font, x, y, color, text, fit);
 *         text += took, n -= took, y += line;
 *     }
 */
ZY_PUBLIC size_t zy_font_break(zy_font *font, const char *utf8, size_t n_bytes, float width,
                               size_t *fit, float *w);

/* Draw `n_bytes` of `utf8` as one line, its left end at x on the baseline
 * y. Returns how wide it drew, in units. A "\n" in it is not drawn. */
ZY_PUBLIC float zy_font_draw(zy_font *font, float x, float y, zy_color color, const char *utf8,
                             size_t n_bytes);

/* The same in a place `w` units wide, as zy_text_fit does it for a role:
 * `mode` is ZY_FIT_ELLIPSIS or ZY_FIT_SLIDE. Returns how wide it drew. */
ZY_PUBLIC float zy_font_fit(zy_font *font, float x, float y, float w, zy_color color, const char *utf8,
                            size_t n_bytes, int mode);

/* ---- Pictures ----
 *
 * A PNG, a JPEG (baseline or progressive) or a BMP as a texture: a cover,
 * a photo, a sprite sheet. It is decoded once, when it is opened, and made
 * smaller there where it is larger than asked, so a photo of 12 megapixels
 * is kept as a thumbnail's memory. No picture over 8192 pixels a side or
 * over 64 megapixels is opened, and a damaged file is an answer, never a
 * crash: one whose data asks for more memory than a picture of its size
 * can need is refused as it asks.
 *
 * Opening takes memory of its own for a moment, by the kind of file. A
 * baseline JPEG, what a camera writes, is decoded by rows: a photo of 4000 x
 * 3000 takes 18 MB while it is opened. A progressive JPEG of that size takes
 * 54 MB, a PNG about 72 MB and a BMP 36 MB, since their decoder holds the
 * whole picture. Open large pictures one at a time. */
typedef struct zy_image zy_image;

/* zy_image_draw's flags: how it is drawn at another size than its own */
enum {
	ZY_IMAGE_SMOOTH  = 0,      /* a photo, a cover */
	ZY_IMAGE_NEAREST = 1 << 0  /* pixel art: each pixel a sharp square */
};

/* Open the picture in `bytes`, with no side over `most_side_px` pixels (0:
 * as large as it is, to what the renderer takes as one texture). It keeps
 * its shape. NULL where it cannot (zy_error): not such a picture, damaged,
 * too large, no memory, an app with ZY_OWN_GL. The bytes are not needed
 * after the call. */
ZY_PUBLIC zy_image *zy_image_open(zy_app *app, const void *bytes, size_t n, int most_side_px);

/* The same from a file: a path inside the pack, or a whole path made from
 * zy_dir, as zy_font_open's. The file is read as it is decoded, never
 * whole into memory. */
ZY_PUBLIC zy_image *zy_image_open_file(zy_app *app, const char *file, int most_side_px);

/* A picture file's size in pixels as the file has it, from its header
 * alone: nothing is decoded and no texture is made, so a folder of photos
 * is laid out before one is opened. False with 0 and 0 where the file is
 * not there or is no such picture. */
ZY_PUBLIC bool zy_image_probe(zy_app *app, const char *file, int *w, int *h);

/* The same for a picture that is in memory: one inside a book's archive,
 * whose page is laid out before any of its pictures is opened */
ZY_PUBLIC bool zy_image_probe_bytes(zy_app *app, const void *bytes, size_t n, int *w, int *h);

/* Its size in pixels as it is kept, after it was made smaller: its shape */
ZY_PUBLIC bool zy_image_size(zy_image *image, int *w, int *h);

/* Draw it into the box at (x, y), w wide and h high, in units, filling the
 * box: keeping its shape is the app's, from zy_image_size. `flags` is
 * ZY_IMAGE_SMOOTH or ZY_IMAGE_NEAREST. */
ZY_PUBLIC void zy_image_draw(zy_image *image, int x, int y, int w, int h, unsigned flags);

/* The same with round corners, `radius` units each, their edges smooth: a
 * cover or a thumbnail as the system shows one (ZY_RADIUS_CARD for a cover,
 * ZY_RADIUS_CHIP for a small one). The picture is cut, not made smaller: it
 * fills the box as zy_image_draw's does. A radius of half the box's side
 * makes a disc. */
ZY_PUBLIC void zy_image_draw_round(zy_image *image, int x, int y, int w, int h, int radius, unsigned flags);

/* Close it. zy_close closes the ones still open: use none after it. */
ZY_PUBLIC void zy_image_close(zy_image *image);

/* ---- A picture opened without a frame waiting for it ----
 *
 * Opening a picture is its decoding, and a decoding is long: 50 to 160 ms
 * for a book's picture on a handheld, the time of several frames, inside
 * whatever the app was doing (a page's turn). A picture that is started
 * is decoded on a thread of the library's own while the app's loop goes
 * on, and comes as an event. The header's rule stands: the app calls
 * every function here from its one thread. The library's thread reads the
 * file or the bytes and decodes them to pixels, and touches neither SDL
 * nor the app; the texture is made on the app's thread, by zy_image_take.
 *
 * One picture is decoded at a time, in the order they were started, with
 * the memory one opening takes ("Pictures" above) and the same refusals;
 * eight may be started and not yet taken, and a ninth zy_image_start says
 * 0 with nothing started.
 *
 * Keep the pictures of the frame you draw. An app that shows more
 * pictures at once than it keeps open (a page of twelve covers and room
 * for eight) must not make room for a picture that came by closing or
 * cancelling one the same frame still shows: that one is then started
 * again, pushes out the next, and the page starts its pictures over
 * without end, each decoded again and none ever drawn. Start what the
 * frame shows, as far as eight go; take each as its event comes and keep
 * it for as long as the frame shows it; and start the rest as those are
 * taken. Cancel only what no frame shows any more (the page was turned). */

/* Start opening the picture in `bytes`, as zy_image_open opens it. The
 * bytes are copied: they are the app's again as this returns. Returns the
 * picture's number, never 0; what became of it comes as ZY_EV_IMAGE with
 * that number on a later round of the loop, also for a picture that is
 * refused (damaged, too large, no picture at all). 0, with nothing
 * started, for what is known at once (zy_error): no bytes, eight pictures
 * started and not taken, no memory, an app with ZY_OWN_GL. */
ZY_PUBLIC unsigned zy_image_start(zy_app *app, const void *bytes, size_t n, int most_side_px);

/* The same from a file, as zy_image_open_file's: read on the library's
 * thread as it is decoded. A file that is not there is said by the event. */
ZY_PUBLIC unsigned zy_image_start_file(zy_app *app, const char *file, int most_side_px);

/* The picture `id`, once its ZY_EV_IMAGE has come: the app's from here, to
 * draw and to close as any picture. NULL where it was refused (zy_error
 * says why, in the decoder's own words; it is a refusal, and stderr is
 * quiet), and NULL for a number that is not decoded yet, was taken, was
 * cancelled or was never given. Its texture is made here: a few
 * milliseconds for a page's picture, on the app's thread. A picture that
 * is never taken is closed by zy_close. */
ZY_PUBLIC zy_image *zy_image_take(zy_app *app, unsigned id);

/* Stop caring for the picture `id`: the page it was for was turned. One
 * that waits is not decoded, one that is decoded is freed, and one at work
 * is decoded to its end and thrown away there (a decoding is not broken
 * off half way). No event comes for it after this, and zy_image_take says
 * NULL. Nothing for a number that is none. */
ZY_PUBLIC void zy_image_cancel(zy_app *app, unsigned id);

/* ---- The system's art ----
 *
 * The pixel pictures ZyperOS draws its systems and its card's folders
 * with, for an app whose lists are to wear them: a file manager's row for
 * Roms/Game Boy shows the Game Boy the home screen shows. They are the
 * system's own files and are opened from the system, read only: an app
 * carries no copy of them in its pack, and one that draws them through
 * these calls needs no notice for them. */

/* The design `key`, as a picture: a system's by its tag as the art names
 * it (GB, SNES, GENESIS, PS1), a card folder's (ROMS, BIOS, SAVES, STATES,
 * MUSIC, BOOKS, VIDEOS, BGM), and the system's other marks (APPS, PORTS,
 * FOLDER, FAVORITES, RECENTS, COLLECTIONS, SCREENSHOTS), in any case of
 * its letters. zy_card_art gives a folder's key. It is 128 pixels square
 * with nothing around its drawing, the same picture in both themes, and
 * the app's to close as any picture is. NULL where it cannot (zy_error):
 * no such design, an app with ZY_OWN_GL, a system with no art where the
 * library looks.
 *
 * It is pixel art: draw it with ZY_IMAGE_NEAREST, square, at a size whose
 * pixels are a whole number of times its 128 (or 64, 32, 16: a half, a
 * quarter, an eighth), so every one of its pixels is as large as the
 * next. On a screen whose unit is not a whole pixel, choose the size in
 * pixels and turn it into units (zy_units). */
ZY_PUBLIC zy_image *zy_image_open_art(zy_app *app, const char *key);

/* The key of the design a folder of a card wears, for zy_image_open_art;
 * NULL for a folder that wears none, which is drawn as any folder is
 * (the key FOLDER is the system's plain one). `path` is the folder's whole
 * path, under zy_dir(app, card): one of the card's own folders at its top
 * (Roms, Bios, Saves, Save States, Music, Audiobooks, Videos, Menu
 * Music), or a system's folder in the games root or in Save States, under
 * the system's own name (Roms/Game Boy, Save States/Game Boy) or one
 * EmulationStation has for it (Roms/gb), in any case of their letters. On the second card the games root is its
 * folder named roms, or its top where it has none, as the shelves read
 * it. The table is the one the system's own screens draw from. NULL too
 * for a path that is not under that card, for a folder deeper in, and for
 * an app without the card permission. */
ZY_PUBLIC const char *zy_card_art(zy_app *app, zy_dir_id card, const char *path);

/* ---- The keyboard ----
 *
 * Text typed as the system types it: a panel over the screen with the
 * heading, the field, four rows of ten keys and a row of action keys under
 * them. The digits are on every layer; X goes to the capitals and back, Y to
 * the symbols and back; A types the key under the cursor, which goes round
 * at every edge; B deletes, and held it goes on deleting; L1 and R1 move
 * the place in the text; START is done. It types the letters, digits and
 * signs of ASCII, as the system's own keyboard does in every language. A
 * text it opens on may hold the letters of any writing: they stay, and the
 * place and delete take each of them whole.
 *
 * It is the same keyboard on every screen, made for a canvas 1024 units
 * wide: on a screen narrower than that (a square one) it is drawn whole in
 * a smaller unit, its keys, glyphs and words together, in the screen's
 * middle, and nothing in it is squeezed. */

/* zy_typing's flags */
enum {
	/* A name: of a file, a folder, a save. None of \ / : * ? " < > | is
	 * typed, the signs no card takes in a name, and an empty field opens
	 * with the capitals on for its first letter. */
	ZY_TYPE_NAME = 1 << 0,
	/* A line of a text file, to change and to put back as it was but for
	 * the change. Every character of `start` stays, also one that no key
	 * types and that a plain text leaves out: a tab, any control
	 * character. Each is one step for L1 and R1 and one press of delete,
	 * and the field shows it as a mark (a tab as the double angle quote
	 * U+00BB, another as the sign U+00A4), so that it is seen and has a
	 * place. A letter that no face of the system draws, an emoji, is
	 * shown as that second mark as well. The text may be long: up to ZY_TYPE_LINE_ROOM bytes, and the
	 * field shows the part of it the place is in. On such a line, and on
	 * no other text, L2 and R2 take the place to the line's start and its
	 * end, and the line under the keys names them beside L1 and R1.
	 * A `start` with more than the room is never cut: zy_type
	 * opens nothing, returns false and says so (zy_error), since a line
	 * put back without its end is a line lost. Not with ZY_TYPE_NAME, and
	 * with no `suffix`. */
	ZY_TYPE_LINE = 1 << 1
};

/* The most bytes a line typed with ZY_TYPE_LINE has, its 0 among them: 512
 * characters of four bytes each. A plain text has 512 bytes at the most,
 * whatever its `room`. */
#define ZY_TYPE_LINE_ROOM 2049

typedef struct {
	const char *heading;       /* what is typed, in Title Case: "Rename" */
	char       *text;          /* where the text goes when it is done */
	size_t      room;          /* its bytes, the 0 at its end among them */
	const char *start;         /* the text the field opens on, or NULL for none */
	unsigned    flags;         /* ZY_TYPE_NAME, or 0 */
	/* What stands after the text in the field, dim, and is not typed or
	 * deleted: a file's ".txt". It is not put in `text`. NULL for none. */
	const char *suffix;
	/* More characters that are not typed, as a string of them (ASCII), or
	 * NULL. Their keys are dim. No control character is ever typed. */
	const char *refuse;
	/* The most characters the text may have; 0 for as many as `room`
	 * holds */
	int         most;
	/* The app's word on the text, asked each time the player says Done,
	 * with `with` as it is here; NULL for none. It returns NULL to take
	 * the text, or one short line that says why not ("That name is
	 * taken."), in the player's language: the keyboard stays, the line
	 * stands under the keys in the warning's color with the deny sound,
	 * the text is as typed, and the next press takes the line away. The
	 * text it is given is without the suffix.
	 *
	 * This is the one place the library calls an app back. It calls on
	 * the thread zy_type was called on, inside zy_type, between two
	 * frames: look and answer (is there such a file, is this a number),
	 * and call nothing of this header that draws, asks or reads the
	 * buttons. The line is copied, so it may be a buffer of the check's
	 * own. */
	const char *(*check)(const char *text, void *with);
	void       *with;
	/* The three fields under this are zero for none, and a zy_typing with
	 * all three zero is the keyboard as it is without them: the same
	 * panel, at the same place.
	 *
	 * What stands around the text where it comes from, for a line of a
	 * list or of a file: the line over it and the line under it, each one
	 * dim line over and under the field, cut at its end where it is
	 * longer, and never typed in. NULL for none; with one of them the
	 * other's row is there and empty, as at a file's first line. */
	const char *above, *below;
	/* The text's own number in that list (a line's number in its file),
	 * from 1: it stands dim before the text in the field, and the lines
	 * over and under have the numbers before and after it. 0 for none. */
	int         number;
} zy_typing;

/* Open the keyboard and return once the player is done: true with the text
 * in `text`, false with `text` as it was where the player left without it.
 * SELECT leaves, and so does B pressed on an empty field; MENU is the
 * system's, as everywhere. `start` may be `text` itself. Of `start`, the
 * control characters, a name's signs in a name, the app's `refuse` and
 * what is past the most or the room are left out; with ZY_TYPE_LINE
 * nothing is left out, and a `start` with no room is refused whole. It
 * plays the system's sounds as the system's keyboard does (zy_sound).
 * With a `check`, Done returns only with a text the check took.
 *
 * It stands over the picture the renderer holds, as zy_ask does, and runs
 * its own loop: draw the frame, then call it in the place of that frame's
 * zy_present. The events that come while it is open go as zy_ask's do: the
 * presses are its own; ZY_EV_PAUSE, ZY_EV_QUIT and the second card going
 * out end it at once and are the first events the app's next zy_poll
 * gives, with false where the player had not said Done, and with true and
 * the text where they come while the keyboard leaves after Done; the rest
 * are kept for the app. */
ZY_PUBLIC bool zy_type(zy_app *app, const zy_typing *typing);

/* ---- The battery, the clock and the status bar ---- */

/* The battery's charge, 0 to 100, into *percent, and whether a charger is
 * in into *charging; either may be NULL. False, with 0 and false, where
 * there is no battery to read: a computer. Call it as often as you draw: it
 * reads the battery once a second at the most. */
ZY_PUBLIC bool zy_battery(zy_app *app, int *percent, bool *charging);

/* The time of day as the player set the system to write it, into `out` of
 * `n` bytes: "10:08" with a 12-hour clock, which has no AM or PM, "22:08"
 * and "09:05" with a 24-hour one. False with "" while the clock was never
 * set (a year before 2026): write no time then. */
ZY_PUBLIC bool zy_clock(zy_app *app, char *out, size_t n);

/* The system's status bar, drawn over the frame: the clock at the top left
 * and the battery, with its charge in it, at the top right, in the theme's
 * colors, where the system's own screens have them. It takes the row from
 * 49 to 79 units under the top, ZY_MARGIN in from each side: keep that row
 * clear between them or put a title there, and draw it on the theme's
 * ground. A part the handheld cannot give (no battery, a clock never set)
 * is left out. */
ZY_PUBLIC void zy_statusbar(zy_app *app);

/* ---- The motor ----
 *
 * For an app whose manifest asks for `rumble` and whose player said yes. */

/* Run the motor at `strength`, 0 to 1, for `ms` milliseconds (5 s at the
 * most); a new call takes the place of the one running, and 0 of either
 * stops it. The player's own level (MENU > Sound > Rumble) is over the
 * app's. False, with nothing done, where the app is not allowed (zy_allowed
 * "rumble") or the handheld has no motor (zy_has ZY_HAS_RUMBLE). It stops
 * by itself at the end of its time, when the app is paused and when it
 * closes.
 *
 * On a handheld the system runs the motor for the app, and true says the
 * system has the wish. What it makes of it is the system's: the player's
 * level, with Rumble Off nothing; 20 wishes a second at the most, the last
 * of them the one that counts, so call it when the shake changes and not
 * every frame; and 10 s in a row at the most, then half of the time. False
 * there when the system has not come to the wishes before this one. On a
 * computer, where a pad's motor is run directly, true is the motor running,
 * and false also the player's level at Off. */
ZY_PUBLIC bool zy_rumble(zy_app *app, float strength, int ms);

/* ---- The LEDs ----
 *
 * For an app whose manifest asks for them (`asks lights`) and that the
 * player allowed them (zy_allowed(app, "lights")), on a handheld that has
 * LEDs (zy_has(app, ZY_HAS_LIGHTS)). An app drives no LED: it says what
 * happened, and the system shows it as it shows its own signs, by what
 * the player set in LED Lights. So the color, the brightness and the
 * length are the system's and the same in every app; a sign the player
 * turned off does not show; a battery warning always comes first; and the
 * system shows one sign of an app a second at the most. */
typedef enum {
	ZY_LIGHT_DONE = 1,   /* a thing the player waited for is done: a download, a save, a level */
	ZY_LIGHT_CHEER = 2   /* a thing to cheer: a record, a prize, a win */
} zy_light_sign;

/* Whether this handheld's LEDs have the sign `what`: not every handheld
 * with LEDs has every one, and a later API level may add signs. Ask this
 * and never go by the handheld's name. */
ZY_PUBLIC bool zy_light_has(zy_app *app, zy_light_sign what);

/* Give the sign `what`. True where the wish went to the system; whether
 * and when it shows is the system's. False, with zy_error saying why,
 * where the handheld has no such sign, the app is not allowed the LEDs, or
 * no LEDs are run here (a computer). */
ZY_PUBLIC bool zy_light(zy_app *app, zy_light_sign what);

/* ---- A list's cursor ----
 *
 * The moves of a list as the system's lists make them, for rows the app
 * draws itself: Up and Down a row at a time, L1 and R1 a window at a time.
 * A press on the last row goes round to the first, and on the first to the
 * last. Held, a direction repeats, faster the longer it is held, and stops
 * at the end; the next press goes round. The window follows the cursor. */
typedef struct {
	int count;                 /* the rows there are: the app's to set */
	int rows;                  /* the rows the window shows: the app's to set */
	int cursor;                /* the row the cursor is on, from 0 */
	int top;                   /* the first row in the window */
	/* The library's own: the direction held and its clock */
	int      held;
	unsigned since, last;
} zy_scroll;

/* Give it every event zy_poll gives: true when it moved the cursor. */
ZY_PUBLIC bool zy_scroll_press(zy_app *app, zy_scroll *list, const zy_event *event);

/* Once a frame, after the events: true when a held direction moved the
 * cursor this frame. It also brings a cursor or a window the app set, or a
 * list that got shorter, back inside the list. */
ZY_PUBLIC bool zy_scroll_hold(zy_app *app, zy_scroll *list);

/* ---- The system's sounds ----
 *
 * The short sounds of the system's own screens, in the voice the player
 * chose (MENU > UI Sounds) and silent where the player turned them off: an
 * app that moves a cursor of its own sounds as the system does. They are
 * mixed over whatever the app plays itself, on an output of their own, and
 * a call never waits: the first one opens the output on another thread and
 * is heard a moment later. */
typedef enum {
	ZY_SOUND_MOVE,     /* a step that moved: the cursor, a value */
	ZY_SOUND_ACCEPT,   /* A: a choice taken, a menu opening */
	ZY_SOUND_BACK,     /* B: out of a screen, a letter deleted */
	ZY_SOUND_DENY,     /* a press that does nothing here */
	ZY_SOUND_EDGE,     /* a step that cannot: the end of a list */
	ZY_SOUND_REWARD,   /* something good: a thing finished, a favorite */
	ZY_SOUNDS
} zy_sound_id;

/* Play one. Nothing where the system gave no sounds (a computer, UI Sounds
 * Off). */
ZY_PUBLIC void zy_sound(zy_app *app, zy_sound_id sound);

/* ---- A pop-up line ----
 *
 * A few words that come and go by themselves, over whatever the app draws:
 * "Copied", "3 files moved". A pill at the top of the screen, under where
 * the status bar is: its top 96 units under the screen's, in the screen's
 * middle, 72 units high with one line and 112 with two, and never wider
 * than the screen less ZY_MARGIN at each side. */

/* Show `utf8`, one line or two: it stands for ZY_MS_HOLD_SHORT (two lines,
 * ZY_MS_HOLD_LONG) and fades out. zy_present draws it, so this is the only
 * call. A new one takes the place of the one showing; NULL or "" takes it
 * away. */
ZY_PUBLIC void zy_popup(zy_app *app, const char *utf8);

/* ---- A size in words ---- */

/* `bytes` as the system writes a size, in the player's language, into
 * `out` of `n` bytes (32 hold any): "212 KB", "37 MB", "1.4 GB", "2.0 TB",
 * and "1,4 Go" in French, which writes octets and a comma. Whole kilobytes
 * under a megabyte, rounded up; whole megabytes under a gigabyte; from
 * there gigabytes, and from 1000 GB terabytes, with one decimal; a unit is
 * 1000 of the one under it, as a card's size is printed on it. The units and the decimal mark are the system's
 * own words, so an app has none of its own. False with "" where `out` has
 * no room. */
ZY_PUBLIC bool zy_size_text(zy_app *app, unsigned long long bytes, char *out, size_t n);

/* ---- Staying awake ---- */

/* Say that the app is doing something the player watches without pressing
 * (a timer, a slide show, a long copy), so the handheld is not to turn
 * itself off meanwhile; false ends it. Over an app, MENU > Auto Off counts
 * the time with no button pressed, as it does on the system's own screens,
 * and then tells the app to leave (ZY_EV_QUIT) and turns the handheld off.
 * While this is on and the app goes on showing frames (zy_present), that
 * time does not count; it starts whole once the app says false, stops
 * showing frames, or is paused. POWER and a battery run flat are never
 * held. Say true only for as long as the thing lasts. */
ZY_PUBLIC void zy_keep_awake(zy_app *app, bool on);

/* ---- What the library reads from the environment ----
 *
 * An app reads none of these: it asks the calls above. They are how
 * whoever starts an app says what it has: the system on a handheld
 * (sdk/README.md has each one's words and what not set means), `zyper run`
 * on a computer, a check anywhere. Every name the library reads is here.
 *
 *   ZY_FACTS            the handheld it runs on, as a facts file
 *   ZY_APP_DIR          the pack (ZY_DIR_APP); set, the folders are as the
 *                       system says them, and not set, beside the program
 *   ZY_DATA_DIR         the app's own folder (ZY_DIR_DATA)
 *   ZY_CACHE_DIR        its cache (ZY_DIR_CACHE)
 *   ZY_MEDIA_DIR        another folder than /media for the card's folders
 *   ZY_ALLOWED          what the player allowed it (zy_allowed)
 *   ZY_PICKED           the folders the player picked for it (zy_picked)
 *   ZY_PICKER           1 where the starter shows the folder picker
 *   ZY_AWAKE            the file zy_keep_awake moves the time of
 *   ZY_SEND             on a computer: sent, part, none or refused, the end
 *                       every zy_send gets; unset, zy_send_can says no
 *   ZY_CA_FILE          the certificates file zy_ca_file gives
 *   ZY_LIGHTS           the pipe zy_light writes its signs into
 *   ZY_NET_STATE        off, down or up: the network's state as zy_net
 *                       says it, for a run on a computer
 *   ZY_NET_WANTED       the file zy_net_wanted makes and takes away
 *   ZY_RUMBLE           the pipe zy_rumble writes its wishes into
 *   ZY_RUMBLE_LEVEL     the player's level for the motor
 *   ZY_PAUSED           the same pipe, for every app: where a pause that was
 *                       taken is said
 *   ZY_CARD_ASK         the pipe a change on a card is asked by...
 *   ZY_CARD_SAID        ...and the one it is answered by
 *   ZY_CARDS_DIR        on a computer, with ZY_APP_DIR: the folder the
 *                       stand-in's `card` and `card2` are in
 *   ZY_CARD2            on a computer: `in` or `out`, how the stand-in's
 *                       second card starts
 *   ZY_CARD_ROOM        `total,free` in bytes: what zy_card_room says
 *   ZY_THEME            light or dark
 *   ZY_TONE             that theme's background
 *   ZY_ACCENT           the player's accent
 *   ZY_LANG             the player's language (zy_lang)
 *   ZY_CLOCK            12 or 24 (zy_clock)
 *   ZY_SOUNDS           the folder of the system's sounds (zy_sound)
 *   ZY_SOUND_LEVEL      how loud they are
 *   ZY_BATTERY_ICON     `bars`: the battery drawn with no number in it
 *   ZY_FONTS            the folder of the system's faces
 *   ZY_ART              the folder of the system's art (zy_image_open_art)
 *   ZY_SHOT             `FILE.bmp:N`: a picture of the Nth frame
 *   ZY_KEYS             a script for the buttons
 *   ZY_SHOTS            the folder a script's pictures go to
 *   ZY_BATTERY          for a picture on a computer: the battery (`82+`)
 *   ZY_TIME             ...and the time of day (`10:08`)
 *   ZY_DEBUG            any value but 0: each refusal on stderr, and what
 *                       a frame drew for the first time (zy_error)
 */

#ifdef __cplusplus
}
#endif

#endif
