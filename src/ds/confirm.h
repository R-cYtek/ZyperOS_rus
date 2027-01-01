/* SPDX-License-Identifier: GPL-3.0-only */
/* A question with two answers (DESIGN.md 11.3, "A question with two
 * answers"): a panel (11.3) holding a heading, its rule, the question wrapped
 * to the panel and the two answers side by side under it, each a raised slab,
 * the focused one the **accent** fill. Part of the design system (src/ds/,
 * DESIGN.md "Where each part lives"): it lays out and draws; which question,
 * which words and what each answer does are the caller's (src/confirmq.h).
 *
 * A question about an app may list what the app asks for (DESIGN.md 11.105):
 * rows between its words and its answers, each a mark, a name and the
 * maker's reason (src/ds/askrow.h), from the content's left; the question's
 * words stay centered over them, and give them their room. Under the rows,
 * one sentence where one of them is The whole card: what a yes to it means.
 *
 * The rows and that sentence are never cut and never run past the panel.
 * Where they do not all fit the room over the answers (four rows on the
 * 4:3 canvas; three and the sentence), they stand in a window that holds as
 * many whole ones as fit, from `rows_first` on, with the list's more marks
 * (11.3) over and under it while there is more. The caller moves the
 * window (Up and Down), and gives no yes before its end was shown
 * (src/panel.h, confirm_ask_rows).
 *
 * The right answer says so. While rows are still hidden under the window
 * its slab reads `more` ("Next") with the list's more mark after the word,
 * which is what A on it does then; with the window's end shown it reads its
 * own word, Install or Update (ds_confirm_reads_on). The slab is sized once,
 * for the wider of the two words, so neither its width nor its type changes
 * as the word does.
 *
 * Nothing is cut and nothing slides. The question wraps in **menu**; when its
 * lines do not fit the room over the answers it is set in **meta**, and only
 * past that does it scroll itself in its window, as a card's body does (the
 * last resort, which no question in the launcher needs: check-confirm). An
 * answer is in **menu** when each word fits its half, in **meta** (both)
 * when one does not, and the two stack only when one does not fit its half
 * even in **meta**. One answer alone (no right one) is as wide as the panel,
 * as a stacked one is.
 *
 * The two answers are a part of their own (ds_answers): a page that ends in
 * the same question's answers lays them out and draws them as the panel does
 * (Share Games' offer, DESIGN.md 11.101). */
#ifndef ZYPEROS_DS_CONFIRM_H
#define ZYPEROS_DS_CONFIRM_H

#include <SDL.h>
#include <stdbool.h>

#include "../linebreak.h"   /* LB_LINE */
#include "menumotion.h"  /* mm_pose */
#include "ds/askrow.h"   /* ds_ask_row */
#include "ds/panel.h"    /* ds_pass */

/* An answer's marks */
enum {
	DS_CONFIRM_ICON = 1u << 2,   /* keep room for the heading mark */
	DS_CONFIRM_WARN = 1u << 0,   /* it loses something: its words in **warning** at rest */
	DS_CONFIRM_B    = 1u << 1,   /* B gives it: B's glyph before its word */
};

/* The two answers side by side: a **raised** slab each, **menu-row** tall,
 * the focus fill gliding between them */
typedef struct {
	const char *word[2];      /* left, right; NULL for no right one */
	unsigned mark[2];
	float fill;               /* where the focus fill is, 0 on the left answer to 1 on the right */
	bool away;                /* the cursor is on something else: no fill on either */
	int sel;                  /* the answer under the cursor */
	int pressed;              /* the answer pressing, -1 none */
	float press;              /* how far, 0 up to 1 down (eased by the caller) */
	const char *more;         /* the right one's other word, which its slab is sized for too; NULL for none */
	bool reads_on;            /* it reads that word now, the list's more mark after it */
} ds_answers;

typedef struct {
	SDL_Rect slab[2];         /* on the screen */
	bool side;                /* side by side */
	bool small;               /* their words in **meta** */
	bool whole;               /* every word shown whole */
	int h;                    /* what they take: one row, or two stacked */
} ds_answers_lay;

/* Where they go in `w` from (x, y) */
void ds_answers_layout(const ds_answers *c, int x, int y, int w, ds_answers_lay *l);
void ds_answers_draw(SDL_Renderer *r, const ds_answers *c, const ds_answers_lay *l);

#define DS_CONFIRM_LINES 16
/* Rows of what an app asks for, between the question and its answers
 * (DESIGN.md 11.105): rumble, the LEDs, the internet, and The whole
 * card or a card folder. Never both: the folder is inside the card, and a
 * question asks for the card once (src/store_model.h, stm_question_of). */
#define DS_CONFIRM_ROWS 4

typedef struct {
	const char *heading;
	const char *text;         /* the question, whole: wrapped here */
	const char *answer[2];    /* left, right; NULL for no right one */
	unsigned mark[2];
	int width;                /* the content's width: menu_std_width */
	int sel;                  /* the answer under the cursor */
	float fill;               /* where the focus fill is, 0 on the left answer to 1 on the right */
	int pressed;              /* the answer pressing, -1 none */
	float press;              /* how far, 0 up to 1 down (eased by the caller) */
	unsigned phase;           /* ms since it opened: a question that scrolls (the last resort) */
	const ds_ask_row *rows;   /* what it asks for (src/ds/askrow.h), under the question; NULL for none */
	int nrows;
	const char *note;         /* a sentence under the rows (ds_ask_note_draw); NULL for none */
	int rows_first;           /* the first row in the rows' window, when they do not all fit (0 at the top) */
	const char *more;         /* the right answer's word while rows are hidden under the window; NULL: its own, always */
	void (*icon)(SDL_Renderer *r, int x, int y);
} ds_confirm;

typedef struct {
	SDL_Rect panel;
	int content_x, content_w;
	char head[2][LB_LINE];
	int head_lines;           /* 1 or 2: a heading too wide is broken, never slid */
	int head_h;               /* the heading's band, the panel's top to its rule */
	bool meta;                /* the question in **meta** */
	char lines[DS_CONFIRM_LINES][LB_LINE];
	int nlines, step;         /* its lines and how far apart */
	int q_y;                  /* its top, from the panel's top */
	int window;               /* the room it has over the answers */
	bool scroll;              /* it scrolls itself in the room (the last resort) */
	int rows_y;               /* the rows of what it asks for: their top, from the panel's top */
	int row_h[DS_CONFIRM_ROWS];
	int note_h;               /* the sentence under them */
	int rows_h;               /* all of them, the gap over the first, and the sentence; or their window's room */
	int rows_win;             /* the window's height: the rows and the sentence, where they all fit */
	int rows_most;            /* the last place the window has (rows_first at its most); 0 where they all fit */
	int rows_from, rows_to;   /* what is in the window: rows rows_from to rows_to - 1, the sentence being row nrows */
	bool rule;                /* a rule between it and the answers */
	bool side;                /* the answers side by side */
	bool small;               /* the answers in **meta** */
	SDL_Rect ans[2];          /* the answers' slabs, on the screen */
	bool whole;               /* every word shown whole, without a scroll */
} ds_confirm_lay;

/* Where everything goes; the panel centered on the screen `screen_w` wide,
 * never above `top`, at most `avail` tall */
void ds_confirm_layout(const ds_confirm *c, int screen_w, int screen_h, int top, int avail,
                       ds_confirm_lay *l);

/* Whether the right answer reads on with the rows' window at `first`: rows
 * are still hidden under it, so A on that answer shows the next and gives
 * no answer yet. The one rule of the word on the slab (ds_confirm_draw) and
 * of what A does (src/main.c, confirm_ask_ex). Stacked answers have Up and
 * Down for themselves, and no window to move. */
static inline bool ds_confirm_reads_on(const ds_confirm_lay *l, int first)
{
	return l->side && first < l->rows_most;
}

/* Drawn at `pose`, as every panel is (src/ds/panel.h) */
void ds_confirm_draw(SDL_Renderer *r, const ds_confirm *c, int screen_w, int screen_h, int top,
                     int avail, mm_pose pose, const ds_pass *pass);

#endif
