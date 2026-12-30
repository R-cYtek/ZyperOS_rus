/* SPDX-License-Identifier: MIT */
/* app.h: what the reader's screens share: the settings, the library, the
 * book that is open, and the few drawing parts every screen uses. */
#ifndef BOOKS_APP_H
#define BOOKS_APP_H

#include <SDL.h>
#include <stdbool.h>

#include <zyper/tokens.h>
#include <zyper/zyper.h>

#include "doc.h"
#include "epub.h"
#include "other.h"
#include "hyphen.h"
#include "kept.h"
#include "layout.h"

#define T(words) zy_tr(a->app, words)

/* ---- What the player chose (store.c) ---- */

#define SIZES 7
extern const int bk_sizes[SIZES];            /* the type's sizes, in units */

enum { FACE_BOOK, FACE_SYSTEM };
enum { EDGES_JUSTIFIED, EDGES_LEFT };
enum { PAPER_THEME, PAPER_LIGHT, PAPER_DARK };
enum { FOOT_QUIET, FOOT_PAGE, FOOT_CHAPTER_TIME, FOOT_BOOK_TIME, FOOT_NONE, FOOTS };
enum { VIEW_COVERS, VIEW_GRID, VIEW_LIST, VIEWS };
enum { SORT_RECENT, SORT_TITLE, SORT_AUTHOR, SORTS };

typedef struct {
	int size;       /* which of bk_sizes; -1 until the panel's size is known */
	int face, lead, margins, edges, paper, foot, view, sort;
} settings;

/* A place in a book: a file of its reading order, a block and a byte */
typedef struct {
	int file, block;
	unsigned at;
} place;

typedef struct {
	char *path;             /* the book's file, from the Books folder's top */
	place where;
	int permille;           /* how far it is read, 0 to 1000 */
	long last;              /* larger is more recent; 0 for never opened */
	place *marks;
	int n_marks;
} book_state;

#define MARKS_MOST 500      /* bookmarks a book keeps */

typedef struct {
	settings set;
	book_state **books;     /* each one its own memory: a state never moves once made */
	int n_books;
	long clock;             /* the largest `last` given */
	char *open;             /* the book the reader was in when it was left, or NULL */
	char *written;          /* what the card has: read at the start, or put there by the last save. The same again is not written. */
	size_t written_n;
	/* A card that did not give the file (store.c) */
	bool unread;            /* "state" is there and did not read: it is not written over until it does */
	bool old_unread;        /* the same for the copy beside it, "state.old" */
	bool beside_due;        /* `written` is the file as it was read: it goes beside before the first save over it */
} store;

void store_load(zy_app *app, store *s);
/* `in_book`: the reader is in a book, and the next start is in it; a reader
 * that is on the shelf starts on the shelf */
bool store_save(zy_app *app, store *s, bool in_book);
/* A book's kept state, or NULL for a book that has none yet */
book_state *store_find(const store *s, const char *path);
/* The same, made where there is none: NULL with no memory. A state stays
 * where it is for as long as the store is: the open book holds on to its
 * own while the shelf asks for others. */
book_state *store_book(store *s, const char *path);
void store_free(store *s);

/* ---- The library (shelf.c) ---- */

typedef struct {
	char *path;             /* from the Books folder's top; whole ("/...") in a folder the player picked */
	char *title, *author;   /* the file's name where the book gives none */
	int other;              /* no book: the shelf's last card, Other Folder */
	int bad;                /* it did not open: a bk_err */
	bool unread;            /* the shelf has not read the book yet: its title is the file's name, and it has no author and no cover */
	long long size, time;   /* the file's, as its folder said them */
	int has_cover;          /* a cover mark (kept.h) */
	bool cover_lost;        /* its kept cover was not there once, and the book is read again for it */
	zy_image *cover;        /* opened when it is first shown */
	int cover_tried, cover_w, cover_h;
	unsigned cover_shown;   /* larger is shown more recently */
	bool cover_wanted;      /* its cover is in its book and is shown: the shelf's thread is to read it */
	unsigned cover_id;      /* that cover's picture was started (zy_image_start) and has not come */
} shelf_book;

/* ---- The book that is open (page.c) ---- */

typedef struct {
	zy_font *font;
	unsigned style;
	int tenths, system;
	int east;               /* the pack's face for Chinese and Japanese characters, not a face of the text's */
} face;

/* (a check builds the reader with a few, so that faces are closed and opened
 * again all the time: check-walks) */
#ifndef FACES_MOST
#define FACES_MOST 28
#endif
#define PICTURES_MOST 8

/* The pack's two whole faces for Japanese and Chinese: a page's (page.c), and
 * behind the system's for every line that shows a book's own words (main.c) */
#define BOOKS_FACE_JA "data/faces/NotoSansJP-Regular.otf"
#define BOOKS_FACE_ZH "data/faces/NotoSansSC-Regular.otf"

typedef struct reader {
	zy_app *app;
	store st;
	/* The library */
	shelf_book *shelf;
	int n_shelf;
	int *order;             /* the shelf's books as the sort has them */
	kept_list known;        /* what is known of each book, from the list on the card and from this run (kept.h) */
	bool known_read;        /* the card's list was asked for, once a run */
	bool known_changed;     /* it has what the card's list has not */
	int read_since;         /* books read since the list was written */
	bool shelf_said;        /* no book waits to be read, and the mark of it was given (zy_mark) */
	bool shelf_shown;       /* the shelf's first frame was shown: no book is opened for the shelf before it */
	int covers_coming;      /* covers that were started and have not come */
	bool shelf_touched;     /* the player pressed a button on the shelf: the cursor is on a book of the player's choice */
	int covers_open;        /* covers that are open now, COVERS_MOST at most (shelf.c) */
	unsigned cover_clock;   /* the largest `cover_shown` given */
	int cursor, grid_top, list_top;
	float glide;            /* where the cover row is drawn, easing to the cursor */
	Uint32 glide_at;
	float glide_from;
	int sorting;            /* the Sort By list is open: its cursor, or -1 */
	Uint32 busy_at;         /* when a button was last taken: a page stands still from then */
	bool ready_said;        /* since then, the mark that nothing is left to make ready was given (zy_mark) */
	bool at_end;            /* a held direction reached the shelf's end and said so once */
	bool slides;            /* a line longer than its place slides (zy_sliding): the screen is drawn again */
	/* A book's own page */
	char *about;            /* what the book says of itself, cut to the lines there are */
	long about_bytes, about_text;   /* its file's size, and its text's */
	/* The open book */
	bk_epub *book;
	char *book_path;        /* from the Books folder's top */
	book_state *state;
	bk_hyphen *hyphen;
	bk_doc *doc;
	bk_layout *pages;
	char dir[512];
	/* The next file of the book, read and set while the reader reads a
	 * page, so that the turn into it is a turn like any other */
	bk_doc *ahead_doc;
	bk_layout *ahead_pages;
	int ahead_file;
	char ahead_dir[512];
	/* The file before the open one, kept as it was when the reader read
	 * on out of it, so that a turn back into it is a turn too */
	bk_doc *behind_doc;
	bk_layout *behind_pages;
	int behind_file;
	char behind_dir[512];
	int file, page;
	bool at_place;          /* the page was found from `from`, and no page was turned since */
	place from;
	long *file_bytes;       /* each file's size, to say how far a page is */
	long all_bytes;
	float box_x, box_w, box_h, line;
	face faces[FACES_MOST];
	int n_faces;
	unsigned faces_no;      /* counts each time the faces were closed */
	/* The pack's face for East Asian characters: none in this pack (asked
	 * once a book), and whether the book is Japanese (its language, or
	 * kana in its text), which has shapes of its own for the same
	 * characters; told once a file with such text has opened */
	bool east_none, east_ja, east_told;
	/* The page whose letters are made ready ahead (zy_font_prepare), with which
	 * faces, and how many of its faces are ready: -1 once all are */
	int letters_file, letters_page, letters_step;
	unsigned letters_faces;
	/* The last pictures shown or made ready. `id` is the number of one whose
	 * opening was started and has not come yet (zy_image_start), else 0 */
	struct { int file, block; zy_image *image; unsigned id, frame; } pictures[PICTURES_MOST];
	unsigned frame_no;      /* the page's frame being drawn; a picture's `frame` is the last that drew it */
	int n_pictures;
	/* What is over the page */
	Uint32 keys_until;      /* the keys' band stays until then; 0 for hidden */
	int panel;              /* the Text panel is open: its row, or -1 */
	int panel_top;
	unsigned panel_at;      /* zy_time as it opened, which it rises from */
	bool has_back;          /* a jump was made: B goes back to it */
	place back;
	int back_page;          /* its page number in the book, for the words */
	Uint32 back_until;
	int turn_from;          /* the page a turn slides away from, or -1 */
	int turn_way;
	Uint32 turn_at;
	Uint32 pages_turned, reading_since;     /* for the time left */
	/* A note or a picture of the page in focus (Up, Down), and open (A) */
	int focus;              /* which of the page's, or -1 */
	char *note;             /* a link's place, read: its words, cut to the panel */
	int note_file;
	char *note_part;
	int viewing;            /* a picture's block, shown alone; -1 for none */
	float view_zoom, view_x, view_y;
	/* Contents, Bookmarks, Search */
	int tab;
	zy_scroll list;
	char query[64];
	struct hit { int file, block; unsigned at; char words[100]; } *hits;
	int n_hits;
	int searching;          /* the next file a search reads, or -1 while none runs */
	/* Which screen */
	int screen;
	bool leave;             /* back to the Apps shelf */
	/* A card that is pulled out. A read of the open book's file failed
	 * (the lab's rule: taken as its card pulled out), or the shelf is to
	 * be read again (the second card went in or out, a book on the shelf
	 * has no file any more): main.c's loop answers both at its next turn. */
	bool read_failed, card_moved;
	bool unsaved;           /* the last save failed: said once, not at every try */
	bool redraw;
} reader;

enum { SCREEN_SHELF, SCREEN_PAGE, SCREEN_CONTENTS, SCREEN_END, SCREEN_PROBLEM, SCREEN_INFO };

/* shelf.c */
bool shelf_scan(reader *a);
/* The shelf's work for later: one book that is not known is read, or, once
 * none is left, the list of them is written. True while there was some. */
bool shelf_more(reader *a);
bool shelf_image(reader *a, unsigned id);        /* a picture that came (ZY_EV_IMAGE): true where it is a cover of the shelf's */
void shelf_rest(void);                  /* a page opens, or the system pauses the app: a cover that is read from its book now is not wanted */
bool shelf_reading(void);               /* a book is read for the shelf now, on its thread */
void shelf_keep(reader *a);             /* what the shelf found of its books goes on the card, where the card has not all of it */
/* Books the shelf's own code opened, how many of them before the shelf's
 * first frame, and covers it read from a book: for a check to read */
extern long shelf_opened, shelf_opened_early, shelf_covers_read;
/* A book's file did not give its bytes: the words for it, and the shelf is read again */
void shelf_unread(reader *a, const char *path);
void shelf_sort(reader *a);
void shelf_free(reader *a);
bool shelf_close(reader *a);            /* the same, and what is known of the books */
void shelf_key(reader *a, zy_button_id button, bool held);
void shelf_draw(reader *a);
int shelf_books(const reader *a);       /* how many books: the shelf without its Other Folder card */
/* A book's file: its path on the shelf, as a path to open */
void book_file(const reader *a, const char *path, char *out, size_t room);
void info_key(reader *a, zy_button_id button);
void info_draw(reader *a);
void info_say(reader *a);       /* for the checks: how its four facts stand */
bool shelf_moving(const reader *a);

/* page.c */
bool book_open(reader *a, const char *path, bk_err *why);
void book_close(reader *a);
void book_keep(reader *a);          /* note the place, in memory */
void page_key(reader *a, zy_button_id button, bool held);
void page_draw(reader *a);
bool page_tick(reader *a);               /* the keys' band or the way back left the page */
bool page_more(reader *a);               /* set a few more pages of the open file: true while some were left */
void page_image(reader *a, unsigned id); /* a picture that was started has come */
bool page_images_owed(const reader *a);  /* one that was started has not come yet */
void contents_key(reader *a, const zy_event *ev);
extern long page_widths_asked;
extern long page_set_most, page_set_all;
extern long page_pictures_came, page_pictures_refused, page_pictures_lone;
extern long page_letters;
extern double page_picture_ms, page_read_ms, page_first_ms, page_face_ms;
extern long page_faces;
/* Pictures opened and files set: as a page was turned to, and ahead of it */
extern long page_pictures_late, page_pictures_ahead, page_files_late, page_files_ahead;
/* What a still page gives time for: the next page's pictures opened and the
 * next file set, a piece a call. True while there was one to do. */
bool page_ahead(reader *a);
bool page_turning(const reader *a);     /* a page is on its way in */
bool contents_tick(reader *a);  /* a running search reads on: true while it does */
void contents_draw(reader *a);
void end_draw(reader *a);
void problem_draw(reader *a, const char *heading, const char *line1, const char *line2);

/* ui.c */
zy_color ui_mix(zy_color a, zy_color b, float t);
zy_color ui_fade(zy_color c, float alpha);
void ui_lift(reader *a, int x, int y, int w, int h, int radius);
void ui_heading(reader *a, const char *left, const char *right);
void ui_action(reader *a, int y, const char *word);
void ui_panel(reader *a, int x, int y, int w, int h, const char *heading);
int ui_panel_w(reader *a);
void ui_row(reader *a, int x, int y, int w, const char *label, const char *value, bool focus);
int ui_centered(reader *a, zy_text_role role, int y, zy_color color, const char *words);
zy_font *ui_name_face(reader *a);
char *ui_fit_lines(reader *a, zy_text_role role, const char *text, int w, int lines);
void ui_slide(reader *a, zy_text_role role, int x, int y, int w, zy_color color, const char *text);
void ui_slide_face(reader *a, zy_font *face, float x, float y, float w, zy_color color, const char *text);
void ui_key_word(reader *a, int *x, int y, int button, const char *word);
/* The words for `key` in the player's language with `one` where they say
 * {1} and `two` where they say {2}: each language puts them where it does */
/* X, Y or START where the screen has nothing for it: a button with nothing
 * to do says no, and is never silent (the system's button map) */
bool ui_no_job(reader *a, zy_button_id button);
void ui_words(reader *a, const char *key, const char *one, const char *two, char *out, size_t room);

#endif
