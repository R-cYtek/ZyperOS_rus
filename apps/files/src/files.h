/* SPDX-License-Identifier: MIT */
/* files.h: what Files' own parts share.
 *
 *   cards.c    where the cards are, their room, which folders are ZyperOS's
 *   kinds.c    what a file is by its name, a size and a date in words
 *   dir.c      a folder read into a list, sorted; the search; a count
 *   zip.c      a zip file read as a folder, and unpacked
 *   job.c      a copy, a move, a delete or an unpack on a thread of its own
 *   art.c      the small pictures: each kind's icon, the marks, the plates
 *   pages.c    every screen, drawn
 *   keys.c     what each button does on each screen
 *   app.c      the app: its state, its frame, the questions and the keyboard
 *
 * fops.h is the engine under all of it, and has no screen in it. */
#ifndef FILES_FILES_H
#define FILES_FILES_H

#include <zyper/zyper.h>
#include <zyper/tokens.h>

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "fops.h"
#include "edit.h"
#include "send_form.h"

#define PATH_ROOM 4096
#define NAME_ROOM (FOP_NAME_MAX + 1)
/* How deep a folder Files walks into: deeper ones are not opened */
#define DEPTH     48
/* The most cells a side the lock has */
#define LOCK_CELLS 16
/* The rows a list shows */
#define ROWS      8

/* ---- Words ---- */

typedef struct files files;

/* The app's own word for `key`, in the player's language (i18n/) */
const char *W(files *f, const char *key);
/* `form` with {1}, {2} and {3} set to `a`, `b` and `c` (NULL for none) */
void say(char *out, size_t room, const char *form, const char *a, const char *b, const char *c);

/* ---- The cards (cards.c) ---- */

enum { CARD_SYSTEM, CARD_SECOND, CARDS };

/* A card's top folder, with no slash at its end; NULL for one that is not in */
const char *cards_path(zy_app *app, int which);
/* The key of a card's name: "card.system" */
const char *cards_name(int which);
/* A card's whole size and its free room, in bytes; false where it cannot say */
bool cards_room(zy_app *app, int which, long long *total, long long *room);
/* The second card as it is when the app opens, and whether it went in or
 * came out since this was last asked: asked when the system's event says so */
void cards_open(zy_app *app);
bool cards_changed(zy_app *app);
/* Never shown, whatever Hidden Files says: ZyperOS's own folders at a card's
 * top (`top`), and the parts a job left */
bool cards_never(zy_app *app, bool top, const char *name, bool folder);
/* Shown only with Hidden Files on */
bool cards_hidden(zy_app *app, bool top, const char *name);
/* Whether the folder `top_name` at a card's top is the system's folder of
 * BIOS files: the system card's, as the system says where it is */
bool cards_bios_at(zy_app *app, int which, const char *top_name);
/* Whether the system keeps the folder `dir` from being written into: one
 * it runs files from */
bool cards_locked(const char *dir);
/* Whether a name at a card's top is ZyperOS's own, in any capitals: the
 * system says, and no list of them is here */
bool cards_own(zy_app *app, const char *name);
/* A folder's row: like any other, or with the lock (it cannot be renamed,
 * moved or deleted) */
enum { KEPT_NO, KEPT_SYSTEM };

/* What the system said of a change it was asked for on a card */
typedef enum {
	CARD_OK,
	CARD_KEPT,       /* the name is one of ZyperOS's own */
	CARD_NAME,       /* a name no card holds */
	CARD_EXISTS,     /* the name is taken: nothing is ever replaced */
	CARD_NOT_EMPTY,  /* a folder with something in it is not removed */
	CARD_FULL,
	CARD_GONE,       /* no such entry, no such card */
	CARD_UNKNOWN,    /* no BIOS file the system knows has this name */
	CARD_SOURCE,     /* the file to take cannot be read, or is no plain file */
	CARD_LARGE,      /* larger than any BIOS file is */
	CARD_CUT,        /* the app is told to leave: not asked, or not waited for */
	CARD_FAILED
} card_err;

/* A card's top is the system's to change: an app makes, renames and
 * removes nothing there itself, and asks the system. A folder made at the
 * top; a folder or a loose file there under another name, neither name one
 * of ZyperOS's; and an empty folder or one loose file removed. Each asks,
 * and comes back with the system's answer: the app's frames go on while it
 * waits (files_card_wait). */
/* What the system would say of a new folder called `name` at a card's top,
 * or with `from` of a rename of that entry to it, with nothing asked: its
 * own rule and its own look at the card, for the keyboard */
card_err cards_top_check(zy_app *app, int which, const char *name, const char *from);
card_err cards_top_make(files *f, int which, const char *name);
card_err cards_top_rename(files *f, int which, const char *from, const char *to);
card_err cards_top_remove(files *f, int which, const char *name);

/* The system card's Bios folder is the system's too, and takes one thing
 * from an app, through the system: a BIOS file a system's own list names.
 * `name` is the file's path under Bios: a file name, or one folder and a
 * file name. */
/* Whether the list has the name, in any capitals, and the system it is for */
bool cards_bios_known(zy_app *app, const char *name, char *system, size_t room);
/* Whether the card has that file in its Bios folder */
bool cards_bios_has(zy_app *app, const char *name);
/* The file `from` into Bios under `name`; one that is there is replaced
 * only with `replace` */
card_err cards_bios_put(files *f, const char *from, const char *name, bool replace);
card_err cards_bios_remove(files *f, const char *name);

/* ---- Kinds (kinds.c) ---- */

typedef enum {
	K_FOLDER, K_GAME, K_PIC, K_TEXT, K_MUSIC, K_VIDEO, K_ZIP, K_SAVE, K_BOOK, K_SYS, K_FILE, K_KINDS
} kind_id;

typedef struct {
	kind_id     k;
	const char *label;     /* the key of its words ("kind.gba"), NULL for "EXT file" */
	const char *art;       /* the design of ZyperOS's system art it wears (zy_image_open_art's key), NULL for none */
} kind;

/* What a file is, by its name's ending */
kind kind_of(const char *name);
/* Its label in words: "Game Boy Advance game", "TXT file", "File" */
void kind_label(files *f, const char *name, bool folder, int kept, char *out, size_t room);
/* A name's ending with its dot (".gba"), or "" where it has none */
const char *name_dot(const char *name);
/* A card's size as its box says it: whole gigabytes, "128 GB". Every
 * other size is written by the system's own call (zy_size_text), which has
 * none for this. */
void size_whole_gb(files *f, long long bytes, char *out, size_t room);
/* "22 Dec 2026", from seconds since 1970 */
void date_words(files *f, long long when, char *out, size_t room);
/* "1 item", "12 items" */
void items_words(files *f, long n, char *out, size_t room);
/* A name no longer than `most` characters for a line that cannot slide:
 * its start, a sign, and its end with its ending */
void short_name(const char *name, int most, char *out, size_t room);
/* Whether a text has `needle` in it, capitals aside (ASCII's) */
bool has_words(const char *text, const char *needle);
/* A to Z as people read names: capitals aside, a number as a number */
int name_cmp(const char *a, const char *b);

/* ---- A folder as a list (dir.c) ---- */

typedef struct {
	char      name[NAME_ROOM];
	bool      folder;
	bool      sel;        /* selected with Y */
	int       kept;       /* KEPT_* */
	long long bytes;
	long long when;       /* its time, seconds since 1970 */
	kind      what;
	char     *where;      /* a search's result: its folder under the card's top ("" for the top), malloc'd */
} entry;

typedef struct {
	entry *e;
	int    n;
} entries;

typedef struct {
	int  card;
	int  n;                        /* folders under the card's top */
	char part[DEPTH][NAME_ROOM];
	int  cur[DEPTH + 1];           /* where the cursor was in each, for the way back */
	int  top[DEPTH + 1];
	int  zip;                      /* the part that is a zip file, or -1 */
} place;

enum { SORT_NAME, SORT_SIZE, SORT_DATE, SORT_KIND, SORTS };

void entries_free(entries *l);
/* The real folder of a place (for one in a zip: the folder the zip is in),
 * and the zip file's own path where it is in one */
void place_dir(files *f, const place *p, char *out, size_t room);
bool place_zip(files *f, const place *p, char *out, size_t room);
/* The folder inside the zip, "" for its top, with no slash at its end */
void place_inner(const place *p, char *out, size_t room);
/* Read a real folder for a list of it. False with errno where it cannot be
 * read to its end: `out` then has what was read until there, for
 * entries_free all the same. It passes by what a list does not show, so it
 * is nothing to move or to remove a folder by (dir_paths). */
bool dir_read(files *f, const char *dir, const place *p, bool hidden, entries *out);
/* The entries of a folder as paths for the engine: every one, shown or
 * not, but a job's parts; each and the array to free. NULL with 0 for none.
 * *unread where the folder could not be read to its end, or an entry of it
 * could not be taken: what is given is then not all of it, and is nothing to
 * copy, move or delete as the folder. */
char **dir_paths(const char *dir, int *n, bool *unread);
void entries_sort(files *f, entries *l, int sort);
/* Every entry under `dir` whose name has `words` in it, at most `most` */
bool dir_search(files *f, const char *dir, const place *p, bool hidden, const char *words, int most, entries *out);
/* What is under `path`: entries and bytes. `stop` ends it early (false). */
bool dir_count(const char *path, long *count, long long *bytes, atomic_bool *stop, long most);

/* ---- A zip file (zip.c) ---- */

typedef struct zip zip;

/* Open a zip file and read its list. NULL where it is none Files can read. */
zip *zip_open(const char *path);
void zip_close(zip *z);
/* What is directly in the folder `inner` of it ("" for its top) */
bool zip_list(files *f, zip *z, const char *inner, entries *out);
/* The files under `inner` (a file, a folder, or "" for all) and their bytes
 * once unpacked; the entries directly at its top into *top where not NULL */
void zip_sum(zip *z, const char *inner, long *count, long long *bytes, int *top);
/* How many entries under `inner` ("" for all) are never unpacked: a name
 * that leaves the folder, a link, a file with a password */
int zip_refused(zip *z, const char *inner);
/* Unpack `inner` (a file, or a folder and all in it) into the real folder
 * `into`, which is there and empty of that name. `done` counts the bytes
 * written; `stop` ends it between two pieces; `hooks` is the engine's, for
 * the room a check says a card has (NULL: the card's own). 0, or an errno:
 * ECANCELED for a stop, EILSEQ for a zip file that is damaged or says less
 * than it unpacks to, ENOSPC where the card's room would go under what the
 * engine keeps. */
int zip_unpack(zip *z, const char *inner, const char *into, atomic_llong *done, atomic_bool *stop,
               const fop_hooks *hooks);

/* ---- A job on its own thread (job.c) ---- */

typedef enum { JOB_COPY, JOB_MOVE, JOB_DELETE, JOB_EXTRACT, JOB_UNZIP } job_kind;

/* One step of a job: what the engine does, and what is removed once that
 * is done (a folder that was emptied, a file that was copied away). Most
 * jobs are one step with nothing to remove after. A folder that goes to or
 * from a card's top goes by what is in it, a step a folder: the folder
 * itself is made and removed there by the system. */
typedef struct {
	fop  *plan;                   /* NULL where the engine has nothing to do: an empty folder, a loose file */
	char *gone;                   /* a path, or at a card's top a name, or a BIOS file's name under Bios; NULL for nothing */
	int   gone_card;              /* the card whose top it is at, or -1: the engine removes it */
	bool  gone_bios;              /* a BIOS file, which the system removes from Bios */
	/* A move whose thing the system removes from where it was, so that the
	 * engine's own list (fop_moves) does not have it whole: where it was, and
	 * where a folder is now ("" for a file: where its copy landed). NULL for
	 * none. `into_new`: that folder was made for it. */
	char *was, *now;
	bool  into_new;
	char  landed[PATH_ROOM];      /* where the first item of the plan landed */
} step;

typedef struct {
	job_kind   kind;
	int        n;                 /* the items the player named */
	step      *step;
	int        nsteps;
	atomic_int steps_done;        /* the steps whose plan is done */
	bool       content;           /* by what is in each folder: its steps are made as it starts */
	bool       move;
	char       made[NAME_ROOM];   /* the folder made at a card's top for an unpack, "" for none */
	int        made_card;
	char       land[NAME_ROOM];   /* where the cursor goes after, "" for where the engine says */
	/* Folders carried out of a zip to a card's top: each is unpacked into
	 * the folder the system made for it there, or with Replace into the
	 * one of its name */
	bool       to_top;
	char     (*top)[NAME_ROOM];   /* the folder at the top for each carried one; NULL until they are made */
	bool      *top_made;          /* made for this job: removed again where it was left empty */
	int        top_card;
	fop_clash  way;
	/* An unpack: out of this zip, these entries, into a part folder in `dest` */
	char       zipfile[PATH_ROOM];
	char     **inner;
	char       stage[PATH_ROOM];
	char       dest[PATH_ROOM];   /* the folder things go to ("" for a delete) */
	long long  total;             /* bytes, for an unpack */
	atomic_llong unpacked;
	atomic_bool  stop;
	atomic_bool  over;            /* the thread is done */
	pthread_t  thread;
	bool       started;
	fop_result res;
	int        left;              /* items it left out: links never followed, a zip file's refused entries */
	int        sys;               /* an unpack's errno */
	unsigned   since;             /* when it started, by the library's clock (zy_time) */
	bool       asked_stop;
	bool       from_carry;        /* put down from the tray */
	char       to_name[NAME_ROOM];   /* the place it goes to, for the panel */
	char       first[NAME_ROOM];     /* the first item's name, for the words after */
} job;

/* What a check puts in the engine's way. NULL in the app itself. */
extern const fop_hooks *files_hooks;

/* One more step: its plan (NULL for none), and what goes after it */
bool job_add(job *j, fop *plan, const char *gone, int gone_card);
/* ...and the last step moves `was` to `now` by a copy or by what is in it */
bool job_moves(job *j, const char *was, const char *now, bool into_new);
bool job_start(job *j);
/* How far it is */
void job_progress(job *j, fop_progress *out);
void job_ask_stop(job *j);
/* Wait for its thread: its result is in `res` and `sys` after */
void job_join(job *j);
void job_free(job *j);
/* Remove a folder that was emptied, as the engine removes one: only if
 * nothing is left in it. False where it cannot be said to be gone or left. */
bool job_remove_empty(const char *path);
/* A part folder a dead unpack left in `dir`: removed, with what is in it, once
 * what can be an entry of `dir` under a second name is put aside (fop_spare) */
void job_sweep(const char *dir);

/* ---- The app's state (app.c) ---- */

typedef enum { V_PLACES, V_LIST, V_SEARCH, V_INFO, V_TEXT, V_PIC, V_EDIT } view_id;
/* The app's own panels: Options (START) and its Sort By. What X opens is the
 * system's (zy_details), a question of its own kind (M_DETAILS). */
typedef enum { P_NONE, P_OPTS, P_SORT, P_EDIT } panel_id;
typedef enum {
	M_NONE, M_DETAILS, M_DELETE, M_CLASH, M_STOP, M_BIOS, M_NOTICE, M_RENAME, M_NEWFOLDER, M_SEARCH,
	/* The editor's: the keyboard on a line, Find, a line's Details, the question at
	 * leaving with changes, and Restore's */
	M_EDIT_LINE, M_EDIT_FIND, M_EDIT_DETAILS, M_EDIT_LEAVE, M_EDIT_RESTORE,
	/* ...the one at a save over a file another program wrote meanwhile, and
	 * the one about lines that were not saved the last time */
	M_EDIT_STALE, M_EDIT_LAST
} modal_id;

/* A panel's row */
typedef struct {
	const char *id;
	char        label[96];
	char        value[48];
	bool        dead, tick;
	char        why[160];
} prow;

/* What X, Details works on, and what is carried: entries named whole */
typedef struct {
	int     n;
	entry  *e;                    /* copies: their `where` is not kept */
	place   from;
	long long bytes;              /* what a copy of them writes */
	bool    counted;
} picked;

/* A button that repeats while held, where no list does it */
typedef struct {
	int      button;              /* a zy_button_id + 1, 0 for none */
	unsigned since, last;
} hold;

typedef struct {
	char   *bytes;                /* the whole file, as it is drawn */
	int    *off, *len;            /* each line of the screen: where it starts, its bytes */
	int     n, at;                /* its lines, and the first one shown */
	int     rows;                 /* the lines the page shows */
	char    why[200];             /* why there is nothing to read, or "" */
	char    no_edit[200];         /* why the file is read and not edited, "" where it can be */
	entry   e;
} reading;

/* The copy of unsaved lines on its way to the app's own folder (edit.h), on
 * a thread of its own: the bytes are made before it starts */
typedef struct {
	pthread_t   thread;
	atomic_bool over;             /* the thread is done */
	bool        on;               /* it was started, and is not joined yet */
	char        path[PATH_ROOM];
	char       *bytes;
	size_t      n;
	unsigned    rev;              /* the text's state it is of */
	edit_err    err;
} keeping;

/* The text editor (editor.c): the file as lines, and where the cursor is */
typedef struct {
	edit_doc *doc;                /* NULL: no file is edited */
	char      path[PATH_ROOM];
	entry     e;
	int       cur, top;           /* the cursor's line, and the first line shown */
	int       rows;               /* the rows the page has (pages.c says) */
	char      find[64];           /* what Find looks for, "" for nothing */
	char     *clip;               /* the line that was copied, or NULL */
	bool      game;               /* a game reads this file */
	bool      fresh, fresh_above; /* the keyboard opens on a line just added, over or under the cursor's */
	bool      leaving;            /* the save that is asked about is the one at leaving */
	keeping   keep;
	bool      kept;               /* a copy of this opening's lines is there... */
	unsigned  kept_rev;           /* ...of this state of the text */
	bool      tried;              /* ...and the last state one was tried for */
	unsigned  tried_rev;
	bool      not_kept, told;     /* the last try failed; and that was said */
	edit_doc *last;               /* lines not saved the last time, while they are asked about */
	int       last_cur;
	bool      last_changed;       /* the file is another than the one they came from */
	const char *notice;           /* the key of what is said as the lines are open, NULL for nothing */
} editing;

typedef struct {
	entries   list;               /* the pictures of the folder */
	int       i;
	zy_image *image;
	int       w, h;               /* the file's own size */
	int       zoom;               /* 1 or 2 */
	int       x, y;               /* where it is moved to when zoomed, in units */
	unsigned  touched;            /* the last press, for the card that goes down */
	int       slide;              /* -1, 1: the side the next one came from */
	unsigned  slide_ms;
	bool      failed;
} viewing;

typedef struct {
	entry       e;
	place       at;               /* the folder it is in */
	bool        counting, counted;
	long        count;
	long long   bytes;
	pthread_t   thread;
	atomic_bool stop, over;
	char        path[PATH_ROOM];
	/* A picture's size, a zip's insides */
	int         pw, ph;
	long        zip_n;
	long long   zip_bytes;
	bool        zip_read;
} details;

/* The item under the cursor, as the box beside the list shows it */
typedef struct {
	char      path[PATH_ROOM];    /* what it was read for, "" for nothing */
	unsigned  moved;              /* when the cursor came to it */
	bool      read;
	zy_image *image;
	int       pw, ph;             /* a picture's own size */
	char      text[7][160];       /* a text file's first lines */
	int       lines;              /* how many it has; -1 where not counted */
	long      inside;             /* a zip's entries at its top, a folder's entries; -1 where not read */
} glance;

struct files {
	zy_app  *app;
	zy_font *page;                /* meta's size, for a text file's lines */
	bool     here_kept;           /* the folder the list shows is one the system keeps */
	view_id  view, back[8];       /* the screen, and the ones B goes back to */
	int      nback;
	place    at;
	entries  list;                /* the folder's entries, or the search's */
	zy_scroll scroll;
	int      nsel;
	int      sort;
	bool     hidden;
	int      pc;                  /* the card under the cursor on the cards page */
	zip     *zip;                 /* the zip file the place is in */

	panel_id panel;
	int      prow;
	picked   target;              /* Details' items */
	char     menu_ids[64];        /* the rows Details last had, by their ids, a space between: for a check */
	char     menu_note[240];      /* ...and the note under them, "" for none */
	char     why_line[240];       /* files_why_kept's line, where it names a folder */
	bool     carrying, carry_move;
	picked   carry;
	bool     carry_zip;
	char     carry_zipfile[PATH_ROOM];
	char     carry_why[200];      /* why they cannot be put down here, "" where they can */
	bool     carry_warn;
	char     carry_for[PATH_ROOM];   /* the folder `carry_why` was worked out for */

	char     query[96];           /* the search's words */
	place    query_from;          /* where it was asked */
	bool     found;               /* `list` is the search's results, also under a page opened from one */
	int      found_cur, found_top;   /* where the cursor was in them as that page opened */

	modal_id modal;
	job     *job;                 /* the one running, or the one a question is asked for */
	char     typed[NAME_ROOM];    /* the keyboard's text, kept for another try */
	char     typed_why[96];       /* why the keyboard did not take what was typed at the last Done, "" where it did */

	details  info;
	reading  text;
	editing  ed;
	viewing  pic;
	glance   glance;
	struct {
		const char *key;         /* a design, by its name's own address or text */
		zy_image   *image;       /* NULL: it did not open, and is not asked for again */
	} art[64];                    /* the designs drawn so far (art.c) */
	int      narts;
	zy_image *card_art[CARDS];    /* the cards of the first page's tiles (art_card_name), NULL where one did not open */
	bool     card_asked[CARDS];
	/* The lock's cells (data/lock.txt), 0 wide where it did not open */
	char     lock[LOCK_CELLS][LOCK_CELLS];
	int      lock_w, lock_h;
	bool     lock_asked;
	hold     held;
	bool     edged;               /* the end's sound was played for this hold */
	unsigned moved_ms;            /* when the list's cursor last moved */

	/* The plate between two rows, and the window between two tops */
	float    plate_from;
	unsigned plate_ms;
	int      plate_row;
	float    win_from;
	unsigned win_ms;
	int      win_top;
	char     resume[400];         /* a pop-up kept for when the app runs again after a pause */
	char     notice[400];         /* what did not work, for the notice with one answer */
	char     notice_action[32];   /* ...and the key of what was asked for, its heading */
	char     said[400];           /* the last pop-up's or notice's words, for a check */
	char     foot[200];           /* the keys the foot names, "|A=Open|B=Back", for a check */
	int      sounded;             /* the sound of the last press, -1 for none, for a check */
	unsigned dones;               /* how often the card's work was over (the mark "done"), for a check */
	bool     cards_event;         /* the system said the second card went in or came out */
	unsigned asking;              /* when the system was asked for a change on a card that is not done yet, 0 for none */
	unsigned asking_id;           /* ...and that change's number, for how far a BIOS file's copy is */
#ifdef FILES_SEND
	unsigned sending;             /* the send the system was asked for and has not answered, 0 for none */
	int      sending_n;           /* ...and how many items it has */
#endif
	bool     leave;
};

/* ---- The app, for main.c and for a check ---- */

files *files_open(void);
/* One frame: the buttons, the screen. False when the app is to leave. */
bool files_frame(files *f);
void files_close(files *f);

/* What a check asks: the folder the list shows, the name under the cursor
 * ("" for none), whether something still runs or waits to be asked, the
 * list's names, and why the tray's button or the panel's row is dead */
void files_where(files *f, char *out, size_t room);
const char *files_cursor(files *f);
bool files_busy(files *f);
int files_count(files *f);
const char *files_name(files *f, int i);
bool files_locked(files *f, int i);
/* The design of the system's art the row `i` wears, "" for none */
const char *files_art(files *f, int i);
/* What the page says in the place of a list with nothing in it, and the size
 * it says it in, for a box `w` units wide */
const char *files_none(files *f);
zy_text_role files_none_role(files *f, int w);
const char *files_why(files *f);
/* The rows Details had the last time X opened it, by their ids in the
 * panel's order with a space between ("copy move rename info send delete"), and
 * the note under them, "" for none */
const char *files_menu(files *f);
const char *files_note(files *f);
/* The line the editor's cursor is on, from 1, and how many lines its file
 * has: 0 where no file is edited */
int files_edit_line(files *f);
int files_edit_lines(files *f);
/* The words of the last pop-up line or notice, "" for none yet */
const char *files_said(files *f);
/* How often what the player asked for on the card was over: each time the
 * app set its mark "done" */
unsigned files_dones(files *f);

/* ---- Doing (app.c) ---- */

/* The list read again for the place, the cursor on `name` where it is there */
void files_list(files *f, const char *name);
void files_enter(files *f, const entry *e);
zy_sound_id files_up(files *f);
/* B where nothing is above: what is carried put back, else the app closes */
zy_sound_id files_out(files *f);
void files_search(files *f);
/* Back to the folder the search was asked in */
void files_search_end(files *f);
/* The place is the folder of the result `e`: what is done with it is done
 * there. The list stays the results. */
void files_at_found(files *f, const entry *e);
void files_show_found(files *f);
void files_sound(files *f, int sound);
void files_start(files *f, job *j);
/* How many cards are in */
int files_cards(files *f);
/* The room a job may use in the card the place is on: what is free less
 * what the engine keeps; -1 where the card cannot say */
long long files_room(files *f);
void files_pop(files *f, const char *words);
/* What became of the change the system was asked for as `id` (cards.c):
 * the app's frames go on until its answer comes. *cut where the app was
 * told to leave first. */
zy_card_result files_card_wait(files *f, unsigned id, bool *cut);
#ifdef FILES_SEND
/* The system's answer to the send it was asked for as `id` (Send to a
 * Handheld): an answer to any other number changes nothing */
void files_send_done(files *f, unsigned id, zy_send_result r);
#endif
void files_go(files *f, view_id v);
zy_sound_id files_back(files *f);
/* To the first card's top from whatever page is open: the second card is out,
 * and nothing of it is left to show */
void files_off_card(files *f);
/* The folder the place shows: a real one, or a zip file's inside */
bool files_in_zip(files *f);
void files_here(files *f, char *out, size_t room);
/* The place's name: its last folder's, or its card's */
const char *place_name(files *f, const place *p);
void place_words(files *f, const place *p, char *out, size_t room);
void picked_free(picked *p);
/* What Details works on: `one`, or with NULL the selected entries, or with
 * none selected the entry under the cursor */
void picked_set(files *f, picked *p, const entry *one);
void picked_path(files *f, const picked *p, int i, char *out, size_t room);
void carry_check(files *f);
zy_sound_id carry_put(files *f);
void carry_drop(files *f);
zy_sound_id files_open_entry(files *f, const entry *e);
zy_sound_id files_details(files *f, const entry *e, const place *at);
void files_save(files *f);
/* A panel's rows for what is open, into `rows`: how many */
int panel_rows(files *f, prow *rows);
void panel_title(files *f, char *out, size_t room);
zy_sound_id panel_take(files *f, const prow *row);
const char *a_word(files *f, const entry *e);
/* Why a folder the system keeps takes no change, in the line that says
 * what to do where there is one. With `name` NULL the folder is `p`
 * itself, for what is in it; with a name it is the folder `name` that `p`
 * lists, as an item. Ask it of a folder that is kept, and of no other. */
const char *files_why_kept(files *f, const place *p, const char *name);
/* Whether the file `e` in the place `at` is a BIOS file the system knows,
 * and the system it is for */
bool files_bios(files *f, const place *at, const entry *e, char *system, size_t room);
void glance_drop(files *f);
void text_close(files *f);
/* The text page reads `e` again, as the card has it now */
void files_reread(files *f, const entry *e);
/* What the player asked for on the card is over: the mark a script waits for */
void files_done(files *f);
/* What did not work, or must not be missed, as a notice to read and answer:
 * `action` is its heading's key */
void files_fail(files *f, const char *action, const char *words);

/* ---- The text editor (editor.c) ---- */

/* Whether the text file at `path`, which the text page shows, can be edited:
 * f->text.no_edit has why not, or "" */
void editor_check(files *f, const char *path);
/* Whether the text page's file is one the editor takes */
bool editor_can(files *f);
zy_sound_id editor_open(files *f);
void editor_close(files *f);
/* Whether the lines have changes and are of a file on a card that is not in
 * now: they are nowhere else, and stay open for when it is */
bool editor_holds(files *f);
/* Lines with changes are kept in the app's own folder, for the next opening
 * of the file: each frame, once they are others than the ones that are there,
 * on a thread; and `now`, before the system stops the app, at once. What was
 * taken back or saved is no longer kept. */
void editor_keep(files *f, bool now);
/* B: Find's matches cleared first, then out, with a question where there are changes */
zy_sound_id editor_leave(files *f);
/* A: the cursor's value turned, or the keyboard on its line */
zy_sound_id editor_change(files *f);
zy_sound_id editor_undo(files *f);
/* The cursor `by` lines on; a page (L1, R1, L2, R2) stops at the ends */
zy_sound_id editor_step(files *f, int by, bool page, bool again);
/* To the match before (-1) or after (1) the cursor's line */
zy_sound_id editor_match(files *f, int dir);
int editor_hits(files *f);
/* Whether the cursor's line is a value with two states; *on: the first of its pair */
bool editor_quick(files *f, bool *on);
bool editor_has_old(files *f);
void editor_modal(files *f, modal_id what);
zy_sound_id editor_take(files *f, const char *id);
void pic_close(files *f);
void pic_show(files *f);
void info_close(files *f);
/* A question whose two answers both do something: B is neither of them
 * (ZY_ANSWER_BACK), and nothing starts */
int files_ask_back(files *f, zy_question *q);

/* ---- Keys (keys.c) ---- */

void keys_event(files *f, const zy_event *ev);
void keys_tick(files *f);

/* ---- Drawing (art.c, pages.c) ---- */

void art_icon(files *f, const entry *e, int x, int y, int size);
void art_lock(files *f, int cx, int cy, zy_color c);
void art_tick(files *f, int cx, int cy);
void art_more(files *f, int cx, int y, bool down);
/* The card `which` (CARD_SYSTEM, CARD_SECOND), and the file of its picture in
 * the pack */
void art_card(files *f, int which, int x, int y, int size, zy_color c, zy_color back);
const char *art_card_name(int which);
/* The design `e` wears, set as it is listed: a folder by what the system
 * says of its whole path on its card (NULL: in a zip, and then the plain
 * folder's), a file by its kind */
void art_wear(zy_app *app, entry *e, int card, const char *path);
/* The pictures opened so far are closed */
void art_close(files *f);
void art_check(files *f, int cx, int cy, int size, zy_color c);
void art_fade(files *f, int x, int y, int w, int h, zy_color c, bool left_solid);
void art_fade_down(files *f, int x, int y, int w, int h, zy_color c, int from, int to);
void art_box(files *f, int x, int y, int w, int h, int r, zy_color fill, zy_color edge, int line);
zy_color art_mix(zy_color a, zy_color b, int percent_of_a);
void pages_draw(files *f);

#endif
