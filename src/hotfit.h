/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTFIT_H
#define ZYPEROS_HOTFIT_H

/* The places of the page with a code to scan (src/codepage.c, DESIGN.md
 * 11.16) and how its column fits: an address that a person copies by eye is
 * whole and still, never cut, faded or sliding, and so are the words. And the
 * line under the title of Share Screen's other pages (src/sharepanel.c), which
 * keeps the same rule. No drawing here and no font, so tools/hotfit-check.c
 * holds it. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "ds/layout.h"
#include "linebreak.h"

/* The page with a code to scan (codepage_draw, DESIGN.md 11.16): as far in
 * from the left as from the right, Zyper at the top left with the title and
 * its line beside him (their middles), the code's tile under them, and the
 * column from the tile's right to the page's edge, as tall as the tile */
#define HOT_LEFT     (6 * DS_GRID)
#define HOT_ZYPER_H  (25 * DS_GRID / 2)  /* 100, draw_zyper's; his cells are 14 grid steps tall */
#define HOT_ZYPER_Y  (14 * DS_GRID)
#define HOT_TITLE_Y  (10 * DS_GRID + DS_GRID / 2)
#define HOT_SUB_Y    (19 * DS_GRID)
#define HOT_CODE_Y   (26 * DS_GRID)
#define HOT_BODY_Y   (29 * DS_GRID)      /* a page's of the same flow with no code (codepage_page) */
/* From the tile's foot to the keys' middle, at least */
#define HOT_FOOT     (8 * DS_GRID + DS_GRID / 2)
#define HOT_QUIET    4                   /* modules of light round a code, as the standard asks */
#define HOT_GAP      (8 * DS_GRID)
/* The least the column has: the 4:3 block's beside a tile as tall as its body */
#define HOT_COLUMN   420
/* The least air between two of the column's parts */
#define HOT_AIR      12
/* Between two of a group's and, with room, over an address in it; how far it may pass the tile's ends, and the most
 * lines a part of it takes in the large words */
#define HOT_GROUP    (2 * DS_GRID)
#define HOT_GROUP_AT DS_SECTION
#define HOT_OVER     (2 * DS_GRID)
#define HOT_BIG_LINES 3
/* A PIN's cell, one a digit across the column, and the air between two and
 * over them */
#define HOT_CELL_H   (12 * DS_GRID)
#define HOT_CELL_LOW (9 * DS_GRID)       /* ...in a column too full for them, a panel's */
#define HOT_CELL_GAP (2 * DS_GRID)
#define HOT_CELL_TOP DS_GRID
/* A step's number on its disc, and the air after it */
#define HOT_DISC     DS_LINE_META
#define HOT_DISC_GAP (3 * DS_GRID / 2)
#define HOT_ROW_GAP   (2 * DS_GRID)  /* a row's name to its value, at the least */

/* The tile, its side the same whatever its code is and before there is one:
 * all of the body's height the column leaves it, in the middle of what is
 * over on a tall canvas. 444 on 1024 x 768, where 12 units a module (5.5 cm
 * on the Pixel 2) are read from arm's length. */
static inline int hotfit_tile(int canvas_w, int foot_y)
{
	const int tall = foot_y - HOT_FOOT - HOT_CODE_Y, wide = canvas_w - 2 * HOT_LEFT - HOT_GAP - HOT_COLUMN;

	return tall < wide ? tall : wide;
}
static inline int hotfit_tile_y(int canvas_w, int foot_y)
{
	return HOT_CODE_Y + (foot_y - HOT_FOOT - HOT_CODE_Y - hotfit_tile(canvas_w, foot_y)) / 2;
}
/* The column's width, and a module's whole units on the tile */
static inline int hotfit_room(int canvas_w, int foot_y)
{
	return canvas_w - 2 * HOT_LEFT - HOT_GAP - hotfit_tile(canvas_w, foot_y);
}
static inline int hotfit_module(int canvas_w, int foot_y, int modules)
{
	return hotfit_tile(canvas_w, foot_y) / (modules + 2 * HOT_QUIET);
}

/* A PIN's key where it stands alone (the cable's way in), one a digit, and the
 * gap between two */
#define CODEPAGE_KEY_W   (10 * DS_GRID)
#define CODEPAGE_KEY_H   (12 * DS_GRID)
#define CODEPAGE_KEY_GAP (2 * DS_GRID)

/* How wide `s` is with its digits tabular, in **menu** or, `small`, in **meta** */
typedef int (*hotfit_width)(void *ctx, bool small, const char *s);

typedef struct {
	bool small;                  /* in **meta** */
	int  lines;                  /* 1 or 2 */
	char line[2][64];
} hotfit;

/* An address "host:port" in `room`: one line in **menu**; else two there,
 * the host and then ":port"; else the same two in **meta**, the smallest a
 * value is. One with no port is on one line in **meta** before it is broken
 * after its slash, the site and the page. */
static inline hotfit hotfit_address(const char *s, int room, hotfit_width width, void *ctx)
{
	const char *port = strrchr(s, ':');
	hotfit f = { .lines = 1 };

	snprintf(f.line[0], sizeof f.line[0], "%s", s);
	if (width(ctx, false, s) <= room) return f;
	if (!port || port == s) {
		const char *slash = strrchr(s, '/');

		if (width(ctx, true, s) > room && slash && slash[1]) {
			snprintf(f.line[0], sizeof f.line[0], "%.*s", (int)(slash + 1 - s), s);
			snprintf(f.line[1], sizeof f.line[1], "%s", slash + 1);
			if (width(ctx, false, f.line[0]) <= room && width(ctx, false, f.line[1]) <= room) {
				f.lines = 2;
				return f;
			}
			snprintf(f.line[0], sizeof f.line[0], "%s", s);
		}
		f.small = true;
		return f;
	}
	f.lines = 2;
	snprintf(f.line[0], sizeof f.line[0], "%.*s", (int)(port - s), s);
	snprintf(f.line[1], sizeof f.line[1], "%s", port);
	f.small = width(ctx, false, f.line[0]) > room || width(ctx, false, f.line[1]) > room;
	return f;
}

/* The height those lines take */
static inline int hotfit_height(const hotfit *f)
{
	return f->small ? f->lines * DS_LINE_META : f->lines == 1 ? DS_TYPE_MENU : f->lines * DS_LINE_MENU;
}

/* No text here takes more lines than this */
#define HOT_LINES 2

/* Whether `lines` hold all of `text`: lb_fill puts dots where a word or the
 * last line did not fit. Spaces are not compared, a break takes one. */
static inline bool hotfit_all(const char *text, char lines[][LB_LINE], int n)
{
	for (int i = 0; i < n; i++)
		for (const char *p = lines[i]; *p; p++) {
			if (*p == ' ') continue;
			while (*text == ' ') text++;
			if (*text++ != *p) return false;
		}
	while (*text == ' ') text++;
	return !*text;
}

/* ---- the column beside a code ---- */

/* The column's parts, top to bottom */
typedef enum {
	CODEPAGE_NAME,      /* `name` over `value` in **menu**: a network, a password; one too long slides */
	CODEPAGE_ADDRESS,   /* the same for an address a person types: whole and still (hotfit_address),
	                     * and `more`, the other way there, in words under it */
	CODEPAGE_CELLS,     /* `name` over a PIN, a cell a digit across the column; "" for empty cells */
	CODEPAGE_STEP,      /* `value` beside its number on a disc; the steps count themselves. `more`, what
	                     * else stands there on the flow's other page, so both have one size */
	CODEPAGE_WORDS,     /* `value` as words, on as many lines as they need */
	CODEPAGE_LINK,      /* `name` as words, and under it `value`, a page's address, whole
	                     * (hotfit_link); neither where it is too long for anybody to type */
	CODEPAGE_ROW,       /* `name` at the left and `value` at the right margin; rows one after another
	                     * stand close, as a list */
} codepage_kind;

typedef struct {
	codepage_kind kind;
	const char *name, *value, *more;
} codepage_part;

#define CODEPAGE_PARTS 6
#define PART_LINES 8

/* The words' sizes: **support**, **meta**, and **menu**, a value's */
typedef enum { HOT_SUPPORT, HOT_META, HOT_MENU } hotfit_size;

static inline int hotfit_line(hotfit_size size)
{
	return size == HOT_MENU ? DS_LINE_MENU : size == HOT_META ? DS_LINE_META : DS_LINE_SUPPORT;
}

/* The fonts, of whoever asks: an address's width; and words in a size, a
 * text's width and its lines, `cap` at most */
typedef struct {
	hotfit_width address;
	int (*words)(void *ctx, hotfit_size size, const char *s);
	int (*lines)(void *ctx, hotfit_size size, const char *text, int room, int cap, char lines[][LB_LINE]);
	void *ctx;
} hotfit_face;

/* A part as it stands: its words on their lines, its place and its height */
typedef struct {
	char line[PART_LINES][LB_LINE];
	int  n, y, h;
	int  low;                    /* how many of the lines, the last, are in **support**: a link's address */
	hotfit at;
} hotfit_part;

typedef struct {
	hotfit_part part[CODEPAGE_PARTS];
	int  n;                      /* the parts that stand; the last is left out where it is a link too long */
	hotfit_size size;            /* the words' */
	int  cell;                   /* a PIN's cells' height */
	bool whole;                  /* nothing is cut, and no two parts closer than HOT_AIR */
} hotfit_column;

/* An address of a page, "host/path/name", in `room`: whole on one line, else
 * broken after a slash, both halves whole. Its lines, 0 where neither fits,
 * one nobody would type. */
static inline int hotfit_link(const char *s, int room, hotfit_size size, const hotfit_face *f, char line[2][LB_LINE])
{
	const char *cut = NULL;

	snprintf(line[0], LB_LINE, "%s", s);
	if (f->words(f->ctx, size, s) <= room) return 1;
	for (const char *p = s; (p = strchr(p, '/')); p++) {
		snprintf(line[0], LB_LINE, "%.*s", (int)(p + 1 - s), s);
		if (f->words(f->ctx, size, line[0]) > room) break;
		cut = p + 1;
	}
	if (!cut) return 0;
	snprintf(line[0], LB_LINE, "%.*s", (int)(cut - s), s);
	snprintf(line[1], LB_LINE, "%s", cut);
	return f->words(f->ctx, size, line[1]) <= room ? 2 : 0;
}

/* `text` on the part's lines: whether they hold all of it */
static inline bool hotfit_words(hotfit_part *p, const char *text, int room, hotfit_size size, const hotfit_face *f)
{
	p->n = text && *text ? f->lines(f->ctx, size, text, room, PART_LINES, p->line) : 0;
	return !p->n || hotfit_all(text, p->line, p->n);
}

/* The parts' heights in one size of words; their sum */
static inline int hotfit_parts(const codepage_part *q, int n, int room, hotfit_size size, int cell, const hotfit_face *f, hotfit_column *c)
{
	const int lh = hotfit_line(size);
	char at[2][LB_LINE];
	int i, k, sum = 0;
	bool low;

	c->n = n;
	c->size = size;
	c->cell = cell;
	c->whole = true;
	for (i = 0; i < n; i++, q++) {
		hotfit_part *p = &c->part[i];

		p->n = p->h = p->low = 0;
		switch (q->kind) {
		case CODEPAGE_NAME:
			p->h = DS_LINE_META + DS_LINE_MENU;
			break;
		case CODEPAGE_ADDRESS:
			p->at = hotfit_address(q->value, room, f->address, f->ctx);
			/* a column too full: whole on one line in **meta** */
			if (size == HOT_SUPPORT && p->at.lines == 2 && f->address(f->ctx, true, q->value) <= room) {
				p->at = (hotfit){ .small = true, .lines = 1 };
				snprintf(p->at.line[0], sizeof p->at.line[0], "%s", q->value);
			}
			if (!hotfit_words(p, q->more, room, size, f) || f->words(f->ctx, HOT_META, q->name) > room) c->whole = false;
			p->h = DS_LINE_META + p->at.lines * (p->at.small ? DS_LINE_META : DS_LINE_MENU) + p->n * lh;
			break;
		case CODEPAGE_CELLS:
			p->h = DS_LINE_META + HOT_CELL_TOP + cell;
			break;
		case CODEPAGE_STEP:
			if (!hotfit_words(p, q->value, room - HOT_DISC - HOT_DISC_GAP, size, f)) c->whole = false;
			p->h = p->n * lh < HOT_DISC ? HOT_DISC : p->n * lh;
			break;
		case CODEPAGE_WORDS:
			if (!hotfit_words(p, q->value, room, size, f)) c->whole = false;
			p->h = p->n * lh;
			break;
		case CODEPAGE_LINK:
			/* its address on one line, smaller than the words where that
			 * makes it one; else broken, in the words' size or smaller */
			low = false;
			k = hotfit_link(q->value, room, size, f, at);
			if (k != 1 && size != HOT_SUPPORT) {
				char less[2][LB_LINE];
				const int l = hotfit_link(q->value, room, HOT_SUPPORT, f, less);

				if (l && (!k || l < k)) {
					k = l;
					low = true;
					memcpy(at, less, sizeof at);
				}
			}
			if (!k || !hotfit_words(p, q->name, room, size, f) || p->n + k > PART_LINES) {
				p->n = 0;
				c->whole = false;
				break;
			}
			for (int l = 0; l < k; l++) snprintf(p->line[p->n++], LB_LINE, "%s", at[l]);
			p->low = low ? k : 0;
			p->h = (p->n - p->low) * lh + p->low * DS_LINE_SUPPORT;
			break;
		case CODEPAGE_ROW:
			/* A long network label beside the value can require support
			 * text even when the column has enough vertical room. */
			if (size != HOT_SUPPORT && f->words(f->ctx, size, q->name) + HOT_ROW_GAP +
			    f->words(f->ctx, size, q->value) > room) c->whole = false;
			p->h = lh;
			break;
		}
		sum += p->h;
	}
	return sum;
}

/* Whether there is air between part `i` and the one over it */
static inline bool hotfit_apart(const codepage_part *q, int n, int i)
{
	/* The local name and the alternate address are consecutive lines
	 * of the same address group. Keep the full gap before the PIN. */
	if (n > 2 && i == 1 && q[2].kind == CODEPAGE_CELLS && q[0].kind == CODEPAGE_ADDRESS && q[0].more && *q[0].more && q[i].kind == CODEPAGE_WORDS)
		return false;
	return i > 0 && !(q[i].kind == CODEPAGE_ROW && q[i - 1].kind == CODEPAGE_ROW);
}

/* A column that begins with what a person types (an address, a network) goes
 * from the tile's top to its foot. One that begins with words or steps is a
 * group: its parts HOT_GROUP apart, in the middle of the tile. */
static inline bool hotfit_group(const codepage_part *q, int n)
{
	return n > 0 && (q[0].kind == CODEPAGE_WORDS || q[0].kind == CODEPAGE_STEP);
}

/* `n` parts in a column `room` wide beside a tile `tall`: the words in
 * **meta**, or in **support** where they are too many or one is too wide, and
 * a PIN's cells lower where that is still too much; what is over is shared out
 * between the parts. A group's words are in **menu** where that holds them on
 * HOT_BIG_LINES at most, and it may pass the tile by HOT_OVER at each end
 * before they are smaller. */
static inline void hotfit_column_of(const codepage_part *q, int n, int room, int tall, const hotfit_face *f, hotfit_column *c)
{
	const bool group = hotfit_group(q, n);
	int meta, sum, over, i, gaps = 0, k = 0, y = 0;
	bool big = group;

	for (i = 0; i < n; i++) gaps += hotfit_apart(q, n, i);
	if (group) {
		const int most = tall + 2 * HOT_OVER;

		sum = hotfit_parts(q, n, room, HOT_MENU, HOT_CELL_H, f, c);
		for (i = 0, k = sum; i < n; i++) {
			int lines = c->part[i].n;

			if (q[i].kind == CODEPAGE_STEP && q[i].more) {
				static hotfit_part other;

				if (!hotfit_words(&other, q[i].more, room - HOT_DISC - HOT_DISC_GAP, HOT_MENU, f)) big = false;
				if (other.n > lines) {
					k += (other.n - lines) * DS_LINE_MENU;
					lines = other.n;
				}
			}
			big = big && lines <= HOT_BIG_LINES;
		}
		if (!big || !c->whole || k + gaps * HOT_GROUP > tall) {
			sum = hotfit_parts(q, n, room, HOT_META, HOT_CELL_H, f, c);
			/* a last link too long to type is left out, and its words */
			if (!c->part[n - 1].h && n > 1) {
				sum = hotfit_parts(q, --n, room, HOT_META, HOT_CELL_H, f, c);
				gaps--;
			}
			if (!c->whole || sum + gaps * HOT_AIR > most) sum = hotfit_parts(q, n, room, HOT_SUPPORT, HOT_CELL_H, f, c);
		}
		over = gaps ? (most - sum) / gaps : 0;
		if (gaps && over < HOT_AIR) c->whole = false;
		if (sum > most) c->whole = false;
		if (over > HOT_GROUP) over = HOT_GROUP;
		if (over < 0) over = 0;
		for (i = 1, k = 0; i < n; i++) k += q[i].kind == CODEPAGE_ADDRESS;
		big = sum + gaps * over + k * (HOT_GROUP_AT - over) <= tall;
		y = (tall - sum - gaps * over - (big ? k * (HOT_GROUP_AT - over) : 0)) / 2;
		for (i = 0; i < n; y += c->part[i++].h)
			c->part[i].y = y += !hotfit_apart(q, n, i) ? 0 : big && q[i].kind == CODEPAGE_ADDRESS ? HOT_GROUP_AT : over;
		return;
	}
	/* The last line of words stands on the tile's edge with its letters and
	 * not its box; a cell with its frame */
	if (n > 0 && q[n - 1].kind != CODEPAGE_CELLS) tall += DS_GRID;
	meta = sum = hotfit_parts(q, n, room, HOT_META, HOT_CELL_H, f, c);
	if (!c->whole || sum + gaps * HOT_AIR > tall) {
		sum = hotfit_parts(q, n, room, HOT_SUPPORT, HOT_CELL_H, f, c);
		if (sum + gaps * HOT_AIR > tall) sum = hotfit_parts(q, n, room, HOT_SUPPORT, HOT_CELL_LOW, f, c);
		/* smaller words did not make it whole: an address that is left out */
		if (!c->whole && meta + gaps * HOT_AIR <= tall) sum = hotfit_parts(q, n, room, HOT_META, HOT_CELL_H, f, c);
	}
	if (n > 0 && !c->part[n - 1].h) {
		gaps -= hotfit_apart(q, n, n - 1);
		c->n = --n;
	}
	over = tall - sum;
	if (over < gaps * HOT_AIR) c->whole = false;
	if (over < 0) over = 0;
	for (i = 0; i < n; y += c->part[i++].h) {
		k += hotfit_apart(q, n, i);
		c->part[i].y = y + (gaps ? over * k / gaps : 0);
	}
}

/* A panel's column `c` that is too full: its first name and value stand on one
 * line, as a row, where that is what makes it whole */
static inline void hotfit_close_up(codepage_part *q, int n, const hotfit_column *c)
{
	if (n > 0 && !c->whole && q[0].kind == CODEPAGE_NAME) q[0].kind = CODEPAGE_ROW;
}

/* `say`, a sentence with a TV's `name` at its %s, into `out`, for `most` lines
 * `room` wide: the name whole where all of it fits, else the name alone
 * shortened, with dots at its end, by as little as makes it fit. The sentence
 * round it is never cut. The name's start stays, and with it the tag that
 * marks the frame (src/private.h). True when all of `out` fits. */
static inline bool hotfit_named(char *out, size_t size, const char *say, const char *name, int room, int most,
                                lb_width_fn width, void *ctx)
{
	char lines[LB_MAX_LINES][LB_LINE], cut[LB_LINE];
	const char *slot;
	size_t n, before, after;

	/* One literal name slot in a translated sentence. Neither the text
	 * supplied by the panel nor the name is a printf format. */
	if (!out || !size) return false;
	out[0] = 0;
	if (!say || !name || !(slot = strchr(say, '%')) || slot[1] != 's' || strchr(slot + 2, '%')) return false;
	before = (size_t)(slot - say);
	after = strlen(slot + 2);
	if (before >= size || after >= size - before || strlen(name) >= sizeof cut) return false;
	snprintf(cut, sizeof cut, "%s", name);
	n = strlen(cut);
	for (;;) {
		const size_t count = strlen(cut);

		if (count >= size - before - after) return false;
		memcpy(out, say, before);
		memcpy(out + before, cut, count);
		memcpy(out + before + count, slot + 2, after + 1);
		if (hotfit_all(out, lines, lb_fill(out, room, most, width, ctx, lines))) return true;
		/* A character less, and no space or mark before the dots, as lb_fit has them */
		if (n) n--;
		while (n && ((unsigned char)name[n] & 0xC0) == 0x80) n--;
		while (n && strchr(" ,;:-", name[n - 1])) n--;
		if (n < 2) return false;
		snprintf(cut, sizeof cut, "%.*s...", (int)(n < sizeof cut - 4 ? n : sizeof cut - 4), name);
	}
}

#endif
