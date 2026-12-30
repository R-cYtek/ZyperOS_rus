/* SPDX-License-Identifier: MIT */
/* page.c: a book open: its pages, the keys that turn them, the foot that
 * says where the reader is, the bookmark, the Text panel, and Contents
 * (the lab's picks, 2026-12-22). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "app.h"
#include "find.h"

#define TOP 44
#define COLUMN_MOST 1040
#define KEYS_MS 3000        /* the keys' band after a book opens: hold-controls */
#define BACK_MS 5000        /* the way back after a jump */

static const float leads[3] = { 1.3f, 1.45f, 1.6f };
static const int sides[3] = { 48, 72, 104 };

static const char *const cuts[4] = { "data/faces/Literata-Regular.ttf", "data/faces/Literata-Bold.ttf",
	"data/faces/Literata-Italic.ttf", "data/faces/Literata-BoldItalic.ttf" };

/* ---- The page's colors: the theme's, or the other one's for the reader alone ---- */

static zy_color hex(unsigned v)
{
	zy_color c = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255 };

	return c;
}

static zy_theme paper(reader *a)
{
	zy_theme th = *zy_theme_of(a->app);
	int want_dark = a->st.set.paper == PAPER_DARK || (a->st.set.paper == PAPER_THEME && th.dark);

	if (want_dark == th.dark)
		return th;
	th.dark = want_dark;
	th.ground = hex(want_dark ? ZY_DARK_GROUND : ZY_LIGHT_GROUND);
	th.surface = hex(want_dark ? ZY_DARK_SURFACE : ZY_LIGHT_SURFACE);
	th.raised = hex(want_dark ? ZY_DARK_RAISED : ZY_LIGHT_RAISED);
	th.edge = hex(want_dark ? ZY_DARK_EDGE : ZY_LIGHT_EDGE);
	th.track = hex(want_dark ? ZY_DARK_TRACK : ZY_LIGHT_TRACK);
	th.text = hex(want_dark ? ZY_DARK_TEXT : ZY_LIGHT_TEXT);
	th.text_soft = hex(want_dark ? ZY_DARK_TEXT_SOFT : ZY_LIGHT_TEXT_SOFT);
	th.text_dim = hex(want_dark ? ZY_DARK_TEXT_DIM : ZY_LIGHT_TEXT_DIM);
	th.accent_ink = hex(want_dark ? ZY_DARK_ACCENT_INK : ZY_LIGHT_ACCENT_INK);
	return th;
}

/* ---- Faces ---- */

long page_widths_asked;         /* for a run that says its numbers (BOOKS_SAY) */
long page_pictures_late, page_pictures_ahead, page_files_late, page_files_ahead;
long page_pictures_came, page_pictures_refused;         /* of those started: come as pictures, and refused */
long page_pictures_lone;        /* opened for one frame alone: a page with more pictures than are kept */
static bool ahead_now;  /* page_ahead is at work: what is opened now is opened ahead */

/* The longest of each thing a turn may wait for, in ms (BOOKS_SAY) */
double page_picture_ms, page_read_ms, page_first_ms, page_face_ms;
long page_faces;        /* typefaces opened */

static Uint64 clock_now(void)
{
	return SDL_GetPerformanceCounter();
}

static void clock_most(double *most, Uint64 since)
{
	double ms = (double)(SDL_GetPerformanceCounter() - since) * 1000.0 / (double)SDL_GetPerformanceFrequency();

	if (ms > *most)
		*most = ms;
}

static void faces_close(reader *a)
{
	for (int i = 0; i < a->n_faces; i++)
		zy_font_close(a->faces[i].font);
	a->n_faces = 0;
	/* (and with them the letters that were made ready in them) */
	a->faces_no++;
}

/* Which face words with these marks are set in: its cut, and its size in
 * tenths of a unit */
static void face_is(const reader *a, unsigned marks, int heading, unsigned *style, int *tenths)
{
	float size = (float)bk_sizes[a->st.set.size] * bk_heading_scale(heading)
	             * ((marks & (BK_RUN_SMALL | BK_RUN_SUPER | BK_RUN_SUB | BK_RUN_CAPS)) ? 0.75f : (marks & BK_RUN_LARGE) ? 1.2f : 1.0f);

	*style = ((marks & BK_RUN_BOLD) || heading ? ZY_FONT_BOLD : 0) | ((marks & BK_RUN_ITALIC) ? ZY_FONT_ITALIC : 0);
	*tenths = (int)(size * 10 + 0.5f);
}

/* The same as one number, to tell two faces apart with none of them opened */
static unsigned face_key(const reader *a, unsigned marks, int heading)
{
	unsigned style;
	int tenths;

	face_is(a, marks, heading, &style, &tenths);
	return (unsigned)tenths << 2 | (style & 3);
}

/* The face itself, opened where it is not open. No more than FACES_MOST are
 * kept: one more closes them all, so a face got here is used at once and
 * never kept over another call of this. */
static zy_font *face_of(reader *a, unsigned marks, int heading)
{
	unsigned style;
	int tenths, system = a->st.set.face == FACE_SYSTEM;
	face *f;
	Uint64 began;

	face_is(a, marks, heading, &style, &tenths);

	for (int i = 0; i < a->n_faces; i++)
		if (!a->faces[i].east && a->faces[i].style == style && a->faces[i].tenths == tenths && a->faces[i].system == system)
			return a->faces[i].font;
	if (a->n_faces == FACES_MOST)
		faces_close(a);
	f = &a->faces[a->n_faces++];
	began = clock_now();
	/* The cut itself where the pack has it: a real italic, a real bold */
	f->font = system ? NULL : zy_font_open(a->app, cuts[style & 3], (float)tenths / 10, 0);
	if (!f->font)
		f->font = zy_font_open(a->app, NULL, (float)tenths / 10, style);
	clock_most(&page_face_ms, began);
	page_faces++;
	f->style = style;
	f->tenths = tenths;
	f->system = system;
	f->east = 0;
	return f->font;
}

/* ---- The pack's faces for Chinese and Japanese ----
 *
 * Literata has no East Asian character, and the system's cuts, with which
 * the SDK draws what a face lacks, hold a menu's characters: some 3,000 for
 * Japanese and the 3,756 most common of Simplified Chinese. A novel uses
 * more, and a book in Traditional Chinese has one character in eight in
 * neither. So a book's East Asian characters are set in a face of the
 * pack: Noto Sans JP for a Japanese book, and Noto Sans SC, which has the
 * Traditional characters too, for any other. The two draw the same
 * characters in their own country's shapes, so the book's language picks
 * the face, never the character. Korean stays the system's cut, which has
 * every syllable. A pack without the files reads as before. */
static const char EAST_JA[] = BOOKS_FACE_JA, EAST_ZH[] = BOOKS_FACE_ZH;

/* The character at `s` (n > 0 bytes are there), and its bytes */
static size_t utf8_one(const char *s, size_t n, unsigned long *c)
{
	const unsigned char *p = (const unsigned char *)s;

	if (p[0] >= 0xF0 && n >= 4) {
		*c = (unsigned long)(p[0] & 0x07) << 18 | (unsigned long)(p[1] & 0x3F) << 12 | (unsigned long)(p[2] & 0x3F) << 6 | (p[3] & 0x3F);
		return 4;
	}
	if (p[0] >= 0xE0 && p[0] < 0xF0 && n >= 3) {
		*c = (unsigned long)(p[0] & 0x0F) << 12 | (unsigned long)(p[1] & 0x3F) << 6 | (p[2] & 0x3F);
		return 3;
	}
	if (p[0] >= 0xC0 && p[0] < 0xE0 && n >= 2) {
		*c = (unsigned long)(p[0] & 0x1F) << 6 | (p[1] & 0x3F);
		return 2;
	}
	*c = p[0];
	return 1;
}

/* Whether a character is the East Asian face's: Han, kana, their signs,
 * the full-width forms. Not Hangul. */
static bool east_char(unsigned long c)
{
	return (c >= 0x2E80 && c <= 0x9FFF && !(c >= 0x3130 && c <= 0x318F)) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F)
	       || (c >= 0xFF00 && c <= 0xFF9F) || (c >= 0x20000 && c <= 0x2FFFF);
}

static bool east_in(const char *text, size_t n)
{
	unsigned long c;

	/* (the first of them is U+2E80: three bytes from 0xE2 on) */
	for (size_t i = 0; i < n; i++)
		if ((unsigned char)text[i] >= 0xE2) {
			size_t len = utf8_one(text + i, n - i, &c);

			if (east_char(c))
				return true;
			i += len - 1;
		}
	return false;
}

/* The first run of `text` (n > 0) that is all of one kind: its bytes */
static size_t east_run(const char *text, size_t n, bool *east)
{
	unsigned long c;
	size_t at = utf8_one(text, n, &c);

	*east = east_char(c);
	while (at < n) {
		size_t len = utf8_one(text + at, n - at, &c);

		if (east_char(c) != *east)
			break;
		at += len;
	}
	return at;
}

/* Which of the two faces the open book's characters are set in: by the
 * language it names, and where it names neither Japanese nor Chinese, by
 * its text, since kana are in every Japanese text and in no Chinese one.
 * Told once, from the first file read that has enough such text to tell,
 * and before a page of that file is set. */
static void east_tell(reader *a, const bk_doc *doc)
{
	const char *lang = a->book->language;
	long seen = 0, kana = 0;
	bool ja;

	if (a->east_told)
		return;
	if (strncasecmp(lang, "ja", 2) == 0 || strncasecmp(lang, "zh", 2) == 0) {
		ja = (lang[0] | 0x20) == 'j';
	} else {
		for (int b = 0; b < doc->n_blocks && seen < 2000; b++) {
			const char *t = doc->blocks[b].text;
			size_t n = doc->blocks[b].text_n;
			unsigned long c;

			for (size_t i = 0; i < n;) {
				i += utf8_one(t + i, n - i, &c);
				seen += east_char(c);
				kana += c >= 0x3040 && c <= 0x30FF;
			}
		}
		/* (a cover, a title: too little to tell yet) */
		if (seen < 40)
			return;
		ja = kana > 0;
	}
	a->east_told = true;
	if (ja != a->east_ja) {
		a->east_ja = ja;
		faces_close(a);
	}
}

/* The East Asian face beside the one face_of gives for the same marks;
 * NULL where the pack has none. As face_of's, it is used at once. */
static zy_font *east_of(reader *a, unsigned marks, int heading)
{
	unsigned style;
	int tenths;
	zy_font *font;

	if (a->east_none)
		return NULL;
	face_is(a, marks, heading, &style, &tenths);
	/* (one cut: its bold is made from its outlines, and it is never slanted) */
	style &= ZY_FONT_BOLD;
	for (int i = 0; i < a->n_faces; i++)
		if (a->faces[i].east && a->faces[i].style == style && a->faces[i].tenths == tenths)
			return a->faces[i].font;
	if (a->n_faces == FACES_MOST)
		faces_close(a);
	if (!(font = zy_font_open(a->app, a->east_ja ? EAST_JA : EAST_ZH, (float)tenths / 10, style))) {
		a->east_none = true;
		return NULL;
	}
	page_faces++;
	a->faces[a->n_faces++] = (face){ .font = font, .style = style, .tenths = tenths, .east = 1 };
	return font;
}

/* Both faces of a run, open at the same time: the text's, and the East
 * Asian one into *east (NULL for none) */
static zy_font *faces_two(reader *a, unsigned marks, int heading, zy_font **east)
{
	zy_font *font;
	unsigned was;

	*east = east_of(a, marks, heading);
	was = a->faces_no;
	font = face_of(a, marks, heading);
	/* (the one face more that closes them all closed the first of the two: it is opened again, beside the second) */
	if (*east && a->faces_no != was)
		*east = east_of(a, marks, heading);
	return font;
}

/* A text's width, its drawing and its letters made ready, each run of it in
 * its own face */
static float text_width(reader *a, unsigned marks, int heading, const char *text, size_t n)
{
	zy_font *font, *east = NULL;
	float w = 0, all = 0;
	bool is_east;

	if (!n || !east_in(text, n) || !(font = faces_two(a, marks, heading, &east), east)) {
		zy_font_measure(face_of(a, marks, heading), text, n, &w);
		return w;
	}
	for (size_t at = 0, len; at < n; at += len) {
		len = east_run(text + at, n - at, &is_east);
		w = 0;
		zy_font_measure(is_east ? east : font, text + at, len, &w);
		all += w;
	}
	return all;
}

static float text_draw(reader *a, unsigned marks, int heading, float x, float y, zy_color color, const char *text, size_t n)
{
	zy_font *font, *east = NULL;
	float drew = 0;
	bool is_east;

	if (!n || !east_in(text, n) || !(font = faces_two(a, marks, heading, &east), east))
		return zy_font_draw(face_of(a, marks, heading), x, y, color, text, n);
	for (size_t at = 0, len; at < n; at += len) {
		len = east_run(text + at, n - at, &is_east);
		drew += zy_font_draw(is_east ? east : font, x + drew, y, color, text + at, len);
	}
	return drew;
}

/* (true while letters of the run are left to make ready, as zy_font_prepare) */
static bool text_prepare(reader *a, unsigned marks, int heading, const char *text, size_t n)
{
	zy_font *font, *east = NULL;
	bool is_east;

	if (!n || !east_in(text, n) || !(font = faces_two(a, marks, heading, &east), east))
		return zy_font_prepare(face_of(a, marks, heading), text, n);
	for (size_t at = 0, len; at < n; at += len) {
		len = east_run(text + at, n - at, &is_east);
		if (zy_font_prepare(is_east ? east : font, text + at, len))
			return true;
	}
	return false;
}

/* A width is the typeface's own numbers (the SDK keeps a face's plain
 * letters in a table), so a file's words are asked one by one and none is
 * kept here */
static float measure(void *ctx, unsigned marks, int heading, const char *text, size_t n)
{
	char caps[512];
	float w = 0;

	page_widths_asked++;
	/* Small capitals are capitals at the small size, measured and drawn alike */
	w = text_width(ctx, marks, heading, marks & BK_RUN_CAPS ? bk_caps(text, n, caps, sizeof(caps)) : text, n);
	return w;
}

static void hyphens(void *ctx, const char *word, size_t n, unsigned char *can)
{
	bk_hyphen_word(((reader *)ctx)->hyphen, word, n, can);
}

/* How much of a picture's file is read for its size: every kind of picture
 * has it in its first bytes, but for a JPEG with a long note before it */
#define PICTURE_HEAD (64u << 10)

static int picture_size(void *ctx, const char *src, int *w, int *h)
{
	reader *a = ctx;
	int at = bk_zip_find(a->book->zip, src), ok;
	size_t n;
	void *bytes;

	if (at < 0)
		return 0;
	/* From the file's first bytes: nothing is decoded, and a large
	 * picture is not read for it (a cover took a Pixel 2 20 ms to read) */
	bytes = bk_zip_read_head(a->book->zip, at, PICTURE_HEAD, &n);
	ok = bytes && zy_image_probe_bytes(a->app, bytes, n, w, h);
	free(bytes);
	if (!ok && bk_zip_size(a->book->zip, at) > PICTURE_HEAD) {
		bytes = bk_zip_read(a->book->zip, at, 32u << 20, &n, NULL);
		ok = bytes && zy_image_probe_bytes(a->app, bytes, n, w, h);
		free(bytes);
	}
	return ok;
}

static char *sheet(void *ctx, const char *path, size_t *n)
{
	reader *a = ctx;
	int at = bk_zip_find(a->book->zip, path);

	return at < 0 ? NULL : bk_zip_read(a->book->zip, at, 2u << 20, n, NULL);
}

/* ---- A file of the book, set as pages ---- */

static int foot_room(const reader *a)
{
	return a->st.set.foot == FOOT_NONE ? 36 : 76;
}

/* A page's measures with what the player chose */
static void page_style(reader *a, bk_page_style *st_out)
{
	const zy_screen *sc = zy_screen_of(a->app);
	zy_metrics m = { 0 };
	bk_page_style st = { 0 };
	int side = sides[a->st.set.margins];

	st.size = (float)bk_sizes[a->st.set.size];
	st.width = (float)(sc->units_w - 2 * side > COLUMN_MOST + 2 * (72 - side) ? COLUMN_MOST + 2 * (72 - side) : sc->units_w - 2 * side);
	st.line = (float)(int)(st.size * leads[a->st.set.lead] + 0.5f);
	st.height = (float)((int)((float)(sc->units_h - TOP - foot_room(a)) / st.line)) * st.line;
	zy_font_metrics(face_of(a, 0, 0), &m);
	st.ascent = m.ascent + (st.line - m.ascent - m.descent) / 2;
	st.indent = 1.3f;
	/* The three largest sizes leave too short a line to justify */
	st.justify = a->st.set.edges == EDGES_JUSTIFIED && a->st.set.size < 4;
	st.measure = measure;
	st.hyphens = a->hyphen ? hyphens : NULL;
	st.picture = picture_size;
	st.ctx = a;
	*st_out = st;
}

/* A file is not set all at once: a long one took a Pixel 2 a third of a
 * second, the time of twenty frames. Its pages are started, set as far as
 * the page that is asked for, and set on a few at a time while the reader
 * reads (page_more). The pages that are set are final. */
#define SLICE_PAGES 8   /* set in one turn of the loop: about 3 ms of a long file on a Pixel 2 */

long page_set_most, page_set_all;       /* pages set in one go at the most, and in all (BOOKS_SAY) */

/* bk_layout_more, counted */
static int set_on(bk_layout *l, int pages, int blocks)
{
	int had = l->whole, ok = bk_layout_more(l, pages, blocks);

	page_set_all += l->whole - had;
	if (l->whole - had > page_set_most)
		page_set_most = l->whole - had;
	return ok;
}

/* The pages of `doc` with what the player chose, none of them set yet */
static bk_layout *pages_of(reader *a, const bk_doc *doc, bk_page_style *st)
{
	page_style(a, st);
	return bk_layout_start(doc, st);
}

/* Set the open file on until `page` and the one after it are whole: a page
 * is drawn, and where it ends is told, from what is final */
static void pages_to(reader *a, int page)
{
	set_on(a->pages, page + 2, 0);
}

/* The page of a place in the open file, which is set on as far as it */
static int page_at(reader *a, int block, unsigned at)
{
	int page;

	set_on(a->pages, 0, block + 1);
	page = bk_layout_page_of(a->pages, block, at);
	pages_to(a, page);
	return page;
}

/* `pages` are the open file's from now on */
static void pages_take(reader *a, bk_layout *pages, const bk_page_style *st)
{
	bk_layout_free(a->pages);
	a->pages = pages;
	a->box_w = st->width;
	a->box_x = ((float)zy_screen_of(a->app)->units_w - st->width) / 2;
	a->box_h = st->height;
	a->line = st->line;
}

static bool set_pages(reader *a, bk_doc *doc)
{
	bk_page_style st;
	bk_layout *pages = pages_of(a, doc, &st);

	/* Its first page, and where that ends */
	if (!pages || !set_on(pages, 2, 0)) {
		bk_layout_free(pages);
		return false;
	}
	pages_take(a, pages, &st);
	return true;
}

static void ahead_drop(reader *a)
{
	bk_layout_free(a->ahead_pages);
	bk_doc_free(a->ahead_doc);
	a->ahead_pages = NULL;
	a->ahead_doc = NULL;
	a->ahead_file = -1;
}

static void behind_drop(reader *a)
{
	bk_layout_free(a->behind_pages);
	bk_doc_free(a->behind_doc);
	a->behind_pages = NULL;
	a->behind_doc = NULL;
	a->behind_file = -1;
}

static void pictures_close(reader *a)
{
	for (int i = 0; i < a->n_pictures; i++) {
		if (a->pictures[i].id)
			zy_image_cancel(a->app, a->pictures[i].id);
		zy_image_close(a->pictures[i].image);
	}
	a->n_pictures = 0;
}

/* File `i` of the reading order as blocks, its folder into `dir` (which is
 * as long as a->dir); NULL where it does not open */
static bk_doc *doc_of(reader *a, int i, char *dir)
{
	const char *path, *slash;
	bk_doc *doc;
	size_t n;
	char *text;
	Uint64 began = clock_now();

	bk_err why = BK_OK;
	const char *fails = getenv("BOOKS_READ_FAILS");

	if (i < 0 || i >= a->book->n_spine)
		return NULL;
	/* (a check's stand-in for a card pulled out: main.c) */
	text = fails && i >= atoi(fails) ? NULL : bk_epub_text(a->book, i, &n, &why);
	if (!text) {
		/* The card gave no bytes: not a damaged file to step over, a card that is out */
		if (why == BK_READ || (fails && i >= atoi(fails)))
			a->read_failed = true;
		return NULL;
	}
	path = a->book->items[a->book->spine[i]].path;
	slash = strrchr(path, '/');
	snprintf(dir, sizeof(a->dir), "%.*s", slash ? (int)(slash + 1 - path) : 0, path);
	doc = bk_doc_read(text, n, dir, sheet, a);
	free(text);
	if (doc)
		east_tell(a, doc);
	clock_most(&page_read_ms, began);
	return doc;
}

static bool file_open(reader *a, int i)
{
	bk_doc *doc, *was = a->doc;
	bk_layout *pages, *were = a->pages;
	int was_file = a->file;
	char dir[sizeof(a->dir)], was_dir[sizeof(a->dir)];
	bk_page_style st;
	Uint64 began;

	page_style(a, &st);
	if (a->ahead_doc && a->ahead_pages && a->ahead_file == i) {
		/* It was read and its pages started while the reader read: it is
		 * taken as far as it is set. (One that is read with no pages
		 * yet is not: it is read again below, and the half that was
		 * made is let go.) */
		doc = a->ahead_doc;
		pages = a->ahead_pages;
		memcpy(dir, a->ahead_dir, sizeof(dir));
		a->ahead_doc = NULL;
		a->ahead_pages = NULL;
		a->ahead_file = -1;
		page_files_ahead++;
	} else if (a->behind_doc && a->behind_pages && a->behind_file == i) {
		/* The reader came out of it a moment ago: it is as it was */
		doc = a->behind_doc;
		pages = a->behind_pages;
		memcpy(dir, a->behind_dir, sizeof(dir));
		a->behind_doc = NULL;
		a->behind_pages = NULL;
		a->behind_file = -1;
		page_files_ahead++;
	} else {
		if (!(doc = doc_of(a, i, dir)))
			return false;
		if (!(pages = pages_of(a, doc, &st))) {
			bk_doc_free(doc);
			return false;
		}
		page_files_late++;
	}
	/* Its first page, and where that ends */
	began = clock_now();
	if (!set_on(pages, 2, 0)) {
		bk_layout_free(pages);
		bk_doc_free(doc);
		return false;
	}
	clock_most(&page_first_ms, began);
	/* The file that was open stays where it is the one before or the one
	 * after the file that is open now; no other file is kept */
	memcpy(was_dir, a->dir, sizeof(was_dir));
	a->pages = NULL;
	if (a->ahead_file != i + 1)
		ahead_drop(a);
	if (a->behind_file != i - 1)
		behind_drop(a);
	if (was && were && was_file == i - 1) {
		behind_drop(a);
		a->behind_doc = was;
		a->behind_pages = were;
		a->behind_file = was_file;
		memcpy(a->behind_dir, was_dir, sizeof(was_dir));
	} else if (was && were && was_file == i + 1) {
		ahead_drop(a);
		a->ahead_doc = was;
		a->ahead_pages = were;
		a->ahead_file = was_file;
		memcpy(a->ahead_dir, was_dir, sizeof(was_dir));
	} else {
		bk_layout_free(were);
		bk_doc_free(was);
	}
	pages_take(a, pages, &st);
	memcpy(a->dir, dir, sizeof(dir));
	a->doc = doc;
	a->file = i;
	a->page = 0;
	a->turn_from = -1;
	a->focus = -1;
	return true;
}

/* The same file again with another size, face, space or side: the page is
 * the one that holds the place the reader was at */
static void set_again(reader *a)
{
	place at = a->at_place ? a->from : (place){ a->file, a->pages->pages[a->page].block, a->pages->pages[a->page].at };

	faces_close(a);
	/* (what was set ahead, and what is kept from before, were set with the old choices) */
	ahead_drop(a);
	behind_drop(a);
	if (set_pages(a, a->doc))
		a->page = page_at(a, at.block, at.at);
	a->at_place = true;
	a->from = at;
	a->turn_from = -1;
	a->focus = -1;
}

/* ---- Where a page is in the book ---- */

static long bytes_before(const reader *a, int file)
{
	long sum = 0;

	for (int i = 0; i < file && i < a->book->n_spine; i++)
		sum += a->file_bytes[i];
	return sum;
}

static int permille_here(const reader *a)
{
	long at = bytes_before(a, a->file) + a->file_bytes[a->file] * (a->page + 1) / bk_layout_pages_near(a->pages);

	return a->all_bytes > 0 ? (int)(at * 1000 / a->all_bytes) : 0;
}

/* Pages of the whole book, as many as its bytes make at this file's rate:
 * exact for this file once it is all set, near for the rest, and there at
 * once */
static void book_pages(const reader *a, int *here, int *all)
{
	double per = (double)a->file_bytes[a->file] / (double)bk_layout_pages_near(a->pages);

	if (per < 1)
		per = 1;
	*here = (int)((double)bytes_before(a, a->file) / per) + a->page + 1;
	*all = (int)((double)a->all_bytes / per + 0.5);
	if (*all < *here)
		*all = *here;
}

/* The file of the reading order a contents entry is in, or -1 */
static int entry_file(const reader *a, int entry)
{
	for (int i = 0; i < a->book->n_spine; i++)
		if (strcmp(a->book->items[a->book->spine[i]].path, a->book->toc[entry].path) == 0)
			return i;
	return -1;
}

/* Whether a contents entry is at or before the page that is open */
static bool entry_before(const reader *a, int entry)
{
	int file = entry_file(a, entry);
	const bk_anchor *an;
	const bk_page *pg = &a->pages->pages[a->page], *next = a->page + 1 < a->pages->n_pages ? pg + 1 : NULL;

	if (file != a->file)
		return file >= 0 && file < a->file;
	an = a->book->toc[entry].part[0] ? bk_doc_anchor(a->doc, a->book->toc[entry].part) : NULL;
	if (!an)
		return true;
	/* Before the next page starts: on this page or an earlier one */
	return !next || an->block < next->block || (an->block == next->block && an->at < next->at);
}

/* The contents entry the open page is in, or -1 before the first */
static int chapter_here(const reader *a)
{
	int here = -1;

	for (int i = 0; i < a->book->n_toc; i++)
		if (entry_before(a, i))
			here = i;
	return here;
}

void book_keep(reader *a)
{
	if (!a->book || !a->state || !a->pages)
		return;
	/* The place the page was found from, while no page was turned: a
	 * place read on another panel, or at another size, is inside the page
	 * and not at its start, and must not creep back a little each time */
	a->state->where = a->at_place ? a->from : (place){ a->file, a->pages->pages[a->page].block, a->pages->pages[a->page].at };
	if (a->state->permille < 1000)
		a->state->permille = permille_here(a) > 999 ? 999 : permille_here(a);
}

/* Go to a place: its file opened where it is another, its page found */
static bool go_to(reader *a, int file, const char *part, int block, unsigned at)
{
	if (file < 0 || file >= a->book->n_spine || (file != a->file && !file_open(a, file)))
		return false;
	if (part && part[0]) {
		const bk_anchor *an = bk_doc_anchor(a->doc, part);

		block = an ? an->block : 0;
		at = an ? an->at : 0;
		/* A mark after a file's last words is the start of the next
		 * file: a page number set where the page ends */
		if (an && an->block >= a->doc->n_blocks && file + 1 < a->book->n_spine && file_open(a, file + 1))
			block = 0, at = 0;
	}
	a->page = page_at(a, block, at);
	a->at_place = true;
	a->from = (place){ a->file, block, at };
	a->turn_from = -1;
	a->focus = -1;
	return true;
}

/* A jump leaves a way back: where the reader was, for B, for a while */
static void jump_from_here(reader *a)
{
	int all;

	a->back = (place){ a->file, a->pages->pages[a->page].block, a->pages->pages[a->page].at };
	book_pages(a, &a->back_page, &all);
	a->has_back = true;
	a->back_until = zy_time(a->app) + BACK_MS;
}

/* ---- Opening and closing ---- */

static char *pack_file(zy_app *app, const char *name, size_t *n)
{
	char path[1024];
	FILE *f;
	char *bytes = NULL;
	long len;

	snprintf(path, sizeof(path), "%s/%s", zy_dir(app, ZY_DIR_APP), name);
	if (!(f = fopen(path, "rb")))
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len < (4 << 20) && fseek(f, 0, SEEK_SET) == 0
	    && (bytes = malloc((size_t)len)) != NULL && fread(bytes, 1, (size_t)len, f) != (size_t)len) {
		free(bytes);
		bytes = NULL;
	}
	fclose(f);
	*n = bytes ? (size_t)len : 0;
	return bytes;
}

static bk_hyphen *hyphen_for(zy_app *app, const char *language)
{
	char name[40], lang[3] = { 0 };
	size_t n;
	char *text;
	bk_hyphen *h;

	for (int i = 0; i < 2 && language[i]; i++)
		lang[i] = (char)(language[i] >= 'A' && language[i] <= 'Z' ? language[i] + 32 : language[i]);
	if (lang[0] < 'a' || lang[0] > 'z' || lang[1] < 'a' || lang[1] > 'z')
		return NULL;
	snprintf(name, sizeof(name), "data/hyph/%s.txt", lang);
	if (!(text = pack_file(app, name, &n)))
		return NULL;
	h = bk_hyphen_load(text, n);
	free(text);
	return h;
}

void book_close(reader *a)
{
	book_keep(a);
	pictures_close(a);
	faces_close(a);
	ahead_drop(a);
	behind_drop(a);
	bk_layout_free(a->pages);
	bk_doc_free(a->doc);
	bk_hyphen_free(a->hyphen);
	bk_epub_close(a->book);
	free(a->file_bytes);
	free(a->book_path);
	free(a->note);
	free(a->note_part);
	free(a->hits);
	a->note = a->note_part = NULL;
	a->hits = NULL;
	a->n_hits = 0;
	a->searching = -1;
	a->query[0] = 0;
	a->viewing = -1;
	a->focus = -1;
	a->pages = NULL;
	a->doc = NULL;
	a->hyphen = NULL;
	a->book = NULL;
	a->file_bytes = NULL;
	a->book_path = NULL;
	a->state = NULL;
	a->east_none = a->east_ja = a->east_told = false;
}

/* Whether the book is in a script the reader cannot set. Arabic and Hebrew
 * run from right to left, and Arabic and the Indic scripts join and stack
 * their letters as they are written: both need a shaper, and the SDK's
 * first level has none. Such a book would show letters apart and in the
 * wrong order. By the letters of the
 * file that opened; where that has too few to tell (a cover, a title), by
 * the language the book names. */
static bool script_waits(const reader *a)
{
	static const char *const langs[] = { "ar", "he", "iw", "fa", "ur", "ps", "yi", "sd", "ug", "ckb", "hi", "bn", "mr", "ne", "sa",
		"gu", "pa", "ta", "te", "kn", "ml", "or", "as", "si" };
	const char *lang = a->book->language;
	long such = 0, letters = 0;

	for (int b = 0; b < a->doc->n_blocks && letters < 4000; b++) {
		const unsigned char *t = (const unsigned char *)a->doc->blocks[b].text;
		unsigned n = a->doc->blocks[b].text_n;

		for (unsigned i = 0; i < n; i++) {
			unsigned long c = t[i];

			if (c < 0x80) {
				letters += (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
				continue;
			}
			if (c >= 0xE0 && c < 0xF0 && i + 2 < n) {
				c = ((c & 0x0F) << 12) | ((unsigned long)(t[i + 1] & 0x3F) << 6) | (t[i + 2] & 0x3F);
				i += 2;
			} else if (c >= 0xC0 && c < 0xE0 && i + 1 < n) {
				c = ((c & 0x1F) << 6) | (t[i + 1] & 0x3F);
				i += 1;
			} else {
				continue;
			}
			if (c < 0xC0)
				continue;
			letters++;
			/* Hebrew and Arabic with their later blocks and old forms, and Devanagari to Sinhala */
			such += (c >= 0x0590 && c <= 0x08FF && !(c >= 0x0780 && c <= 0x089F)) || (c >= 0x0900 && c <= 0x0DFF)
			        || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF);
		}
	}
	if (such >= 20 && such * 2 > letters)
		return true;
	if (letters >= 200)
		return false;
	for (size_t i = 0; i < sizeof(langs) / sizeof(langs[0]); i++) {
		size_t n = strlen(langs[i]);

		if (strncasecmp(lang, langs[i], n) == 0 && (lang[n] == 0 || lang[n] == '-' || lang[n] == '_'))
			return true;
	}
	return false;
}

bool book_open(reader *a, const char *name, bk_err *why)
{
	char whole[1200], path[1024];
	bk_err e = BK_OK;
	bk_epub *book;
	int first;

	/* The name may be the reader's own copy of it (the book it was left
	 * in), which this call puts aside: it works on a copy of its own */
	snprintf(path, sizeof(path), "%s", name);
	book_file(a, path, whole, sizeof(whole));
	if (!(book = bk_book_open(whole, &e))) {
		if (why)
			*why = e;
		return false;
	}
	book_close(a);
	a->book = book;
	a->book_path = malloc(strlen(path) + 1);
	a->file_bytes = calloc((size_t)book->n_spine + 1, sizeof(long));
	a->state = store_book(&a->st, path);
	if (!a->book_path || !a->file_bytes || !a->state) {
		book_close(a);
		if (why)
			*why = BK_NO_MEMORY;
		return false;
	}
	strcpy(a->book_path, path);
	a->all_bytes = 0;
	for (int i = 0; i < book->n_spine; i++) {
		int at = bk_zip_find(book->zip, book->items[book->spine[i]].path);

		a->file_bytes[i] = at < 0 ? 0 : (long)bk_zip_size(book->zip, at) + 1;
		a->all_bytes += a->file_bytes[i];
	}
	a->hyphen = hyphen_for(a->app, book->language);
	/* The file it was left in, or the first after it that opens, or the
	 * first of all that does */
	first = a->state->last ? a->state->where.file : 0;
	if (first < 0 || first >= book->n_spine)
		first = 0;
	for (int i = first; i < book->n_spine && !a->pages; i++)
		file_open(a, i);
	for (int i = 0; i < first && !a->pages; i++)
		file_open(a, i);
	if (!a->pages) {
		/* (a book whose first read failed is not open, and is no book read: nothing for main.c to close) */
		e = a->read_failed ? BK_READ : BK_DAMAGED;
		a->read_failed = false;
		book_close(a);
		if (why)
			*why = e;
		return false;
	}
	if (script_waits(a)) {
		/* Not read, so nothing of it is kept */
		bk_layout_free(a->pages);
		a->pages = NULL;
		book_close(a);
		if (why)
			*why = BK_SCRIPT;
		return false;
	}
	a->at_place = false;
	if (a->state->last && a->file == a->state->where.file) {
		a->page = page_at(a, a->state->where.block, a->state->where.at);
		a->at_place = true;
		a->from = a->state->where;
	}
	a->state->last = ++a->st.clock;
	free(a->st.open);
	a->st.open = malloc(strlen(path) + 1);
	if (a->st.open)
		strcpy(a->st.open, path);
	a->keys_until = getenv("BOOKS_QUIET") ? 0 : zy_time(a->app) + KEYS_MS;
	a->panel = -1;
	a->has_back = false;
	a->turn_from = -1;
	a->pages_turned = 0;
	a->reading_since = zy_time(a->app);
	return true;
}

/* ---- Drawing a page ---- */

static void draw_note(reader *a);
static void draw_viewer(reader *a);

/* The picture of a block of a file of the book, opened once and kept among
 * the last few. Opening one is its decoding, which a handheld takes 50 to
 * 160 ms for: it is started here and done on the SDK's own thread, and the
 * picture comes as an event (page_image). Until then this says NULL, the
 * page is drawn with a plate in the picture's place, and is drawn again as
 * it comes. NULL too for a picture that cannot be opened.
 *
 * A frame keeps what it draws: with `lone` (a frame's own call), a picture
 * that would push out one this same frame drew is not kept at all. It is
 * opened here into *lone, for the caller to draw and close. So a page with
 * more pictures than are kept (PICTURES_MOST) shows them all, the ones over
 * that opened at each frame, and none of its pictures is started twice. */
static zy_image *picture_in(reader *a, const bk_doc *doc, int file, int block, zy_image **lone)
{
	const bk_block *b = &doc->blocks[block];
	int at;
	size_t n;
	void *bytes;
	Uint64 began = clock_now();

	for (int i = 0; i < a->n_pictures; i++)
		if (a->pictures[i].file == file && a->pictures[i].block == block) {
			/* The one used last is the last to go */
			__typeof__(a->pictures[0]) used = a->pictures[i];

			if (lone)
				used.frame = a->frame_no;
			memmove(a->pictures + i, a->pictures + i + 1, sizeof(used) * (size_t)(a->n_pictures - 1 - i));
			a->pictures[a->n_pictures - 1] = used;
			return used.image;
		}
	if (lone && a->n_pictures == PICTURES_MOST && a->pictures[0].frame == a->frame_no) {
		/* Every one that is kept is this frame's own */
		at = bk_zip_find(a->book->zip, b->src);
		bytes = at < 0 ? NULL : bk_zip_read(a->book->zip, at, 32u << 20, &n, NULL);
		*lone = bytes ? zy_image_open(a->app, bytes, n, zy_screen_of(a->app)->w) : NULL;
		free(bytes);
		page_pictures_lone++;
		return NULL;
	}
	if (a->n_pictures == PICTURES_MOST) {
		/* (one that has not come yet is for a page the reader left) */
		if (a->pictures[0].id)
			zy_image_cancel(a->app, a->pictures[0].id);
		zy_image_close(a->pictures[0].image);
		memmove(a->pictures, a->pictures + 1, sizeof(a->pictures[0]) * (PICTURES_MOST - 1));
		a->n_pictures--;
	}
	at = bk_zip_find(a->book->zip, b->src);
	bytes = at < 0 ? NULL : bk_zip_read(a->book->zip, at, 32u << 20, &n, NULL);
	*(ahead_now ? &page_pictures_ahead : &page_pictures_late) += 1;
	a->pictures[a->n_pictures].file = file;
	a->pictures[a->n_pictures].block = block;
	a->pictures[a->n_pictures].frame = lone ? a->frame_no : 0;
	a->pictures[a->n_pictures].image = NULL;
	a->pictures[a->n_pictures].id = bytes ? zy_image_start(a->app, bytes, n, zy_screen_of(a->app)->w) : 0;
	/* Where none can be started (eight wait already), it is opened here */
	if (bytes && !a->pictures[a->n_pictures].id)
		a->pictures[a->n_pictures].image = zy_image_open(a->app, bytes, n, zy_screen_of(a->app)->w);
	free(bytes);
	clock_most(&page_picture_ms, began);
	return a->pictures[a->n_pictures++].image;
}

/* Whether a block of the open file has a piece on the page that is shown */
static bool on_page(const reader *a, int block)
{
	const bk_page *pg = &a->pages->pages[a->page];

	for (int i = pg->first; i < pg->first + pg->count; i++)
		if (a->pages->pieces[i].block == block)
			return true;
	return false;
}

/* A picture that was started has come (ZY_EV_IMAGE), or was refused: it is
 * its place's, and the page is drawn with it */
void page_image(reader *a, unsigned id)
{
	Uint64 began = clock_now();
	zy_image *image = zy_image_take(a->app, id);

	clock_most(&page_picture_ms, began);
	*(image ? &page_pictures_came : &page_pictures_refused) += 1;
	for (int i = 0; i < a->n_pictures; i++)
		if (a->pictures[i].id == id) {
			a->pictures[i].image = image;
			a->pictures[i].id = 0;
			/* Drawn again where it is one the reader sees: not for one made ready ahead */
			if (a->pages && a->pictures[i].file == a->file && (a->viewing == a->pictures[i].block || on_page(a, a->pictures[i].block)))
				a->redraw = true;
			return;
		}
	/* (not asked for any more) */
	zy_image_close(image);
}

/* Whether a picture that was started has not come yet */
bool page_images_owed(const reader *a)
{
	for (int i = 0; i < a->n_pictures; i++)
		if (a->pictures[i].id)
			return true;
	return false;
}

/* What Up and Down step through on a page: each link (a note's mark, an
 * entry of a list of contents) and each picture */
typedef struct {
	int link;               /* the page's link, or -1 for a picture */
	int first, last;        /* its pieces */
	int block;
	bool note;              /* a note's mark: A reads it here; any other link, A goes there */
} target;

#define TARGETS_MOST 64

static int targets_of(const reader *a, target *t)
{
	const bk_page *pg = &a->pages->pages[a->page];
	int n = 0;

	for (int i = pg->first; i < pg->first + pg->count && n < TARGETS_MOST; i++) {
		const bk_piece *p = &a->pages->pieces[i];

		if (p->kind == BK_PIECE_PICTURE) {
			t[n++] = (target){ -1, i, i, p->block, false };
		} else if (p->kind == BK_PIECE_TEXT && p->link >= 0) {
			/* What the book marks as a note, and a raised mark, which is one */
			bool note = a->doc->links[p->link].note || (p->marks & BK_RUN_SUPER);

			if (n && t[n - 1].link == p->link && t[n - 1].last == i - 1)
				t[n - 1].last = i;
			else
				t[n++] = (target){ p->link, i, i, p->block, note };
		}
	}
	return n;
}

/* One page's pieces, `dx` units to the side (a page on its way in or out);
 * `focus` is the note or picture in focus, or NULL */
static void draw_pieces(reader *a, const zy_theme *th, int page, float dx, const target *focus)
{
	const bk_page *pg = &a->pages->pages[page];
	zy_color ink = th->dark ? th->text_soft : th->text;
	char words[16];
	float size = (float)bk_sizes[a->st.set.size];

	for (int i = pg->first; i < pg->first + pg->count; i++) {
		const bk_piece *p = &a->pages->pieces[i];
		const bk_block *b = &a->doc->blocks[p->block];
		float x = a->box_x + p->x + dx, y = (float)TOP + p->y;

		bool lit = focus && i >= focus->first && i <= focus->last;

		if (p->kind == BK_PIECE_TEXT) {
			zy_color c = lit ? th->on_accent : p->heading ? th->text : p->link >= 0 ? th->accent_ink : ink;
			char caps[512];

			/* The link in focus: the accent under its words */
			if (lit)
				zy_fill_round(a->app, (int)x - 6, (int)(y - size * 0.82f), (int)p->w + 12, (int)(size * 1.12f), ZY_RADIUS_CHIP, th->accent);
			float drew = text_draw(a, p->marks, p->heading, x, y, c,
			                       p->marks & BK_RUN_CAPS ? bk_caps(b->text + p->from, p->len, caps, sizeof(caps)) : b->text + p->from, p->len);

			if (p->hyphen)
				zy_font_draw(face_of(a, p->marks, p->heading), x + drew, y, c, "-", 1);
		} else if (p->kind == BK_PIECE_MARK) {
			if (p->number)
				snprintf(words, sizeof(words), "%d.", p->number);
			zy_font_draw(face_of(a, 0, 0), x, y, th->text_dim, p->number ? words : "\xE2\x80\xA2", ZY_TO_END);
		} else if (p->kind == BK_PIECE_RULE) {
			zy_fill_round(a->app, (int)x, (int)y, (int)p->w, 2, 1, th->edge);
		} else {
			zy_image *lone = NULL, *im = picture_in(a, a->doc, a->file, p->block, &lone);

			if (!im)
				im = lone;
			if (lit)
				zy_fill_round(a->app, (int)x - 6, (int)y - 6, (int)p->w + 12, (int)p->h + 12, ZY_RADIUS_CHIP, th->accent);
			/* A picture that has not come yet, or cannot be shown: a plate in its place */
			if (im)
				zy_image_draw(im, (int)x, (int)y, (int)p->w, (int)p->h, ZY_IMAGE_SMOOTH);
			else
				zy_fill_round(a->app, (int)x, (int)y, (int)p->w, (int)p->h, ZY_RADIUS_CHIP, th->raised);
			zy_image_close(lone);
		}
	}
}

/* Whether one of the book's marks is on the open page; which, or -1 */
static int mark_here(const reader *a)
{
	const bk_page *pg = &a->pages->pages[a->page], *next = a->page + 1 < a->pages->n_pages ? pg + 1 : NULL;

	for (int i = 0; i < a->state->n_marks; i++) {
		const place *m = &a->state->marks[i];

		if (m->file != a->file || m->block < pg->block || (m->block == pg->block && m->at < pg->at))
			continue;
		if (!next || m->block < next->block || (m->block == next->block && m->at < next->at))
			return i;
	}
	return -1;
}

/* How long a page takes this reader: the turns made since the book opened,
 * and a common pace until there are a few */
static float page_seconds(const reader *a)
{
	float took = (float)(zy_time(a->app) - a->reading_since) / 1000.0f;

	return a->pages_turned >= 4 && took / (float)a->pages_turned > 4 ? took / (float)a->pages_turned : 28;
}

static void minutes(reader *a, char *out, size_t room, float pages, bool of_book)
{
	int min = (int)(pages * page_seconds(a) / 60 + 0.5f);
	char one[16], two[16];

	if (min < 1)
		min = 1;
	snprintf(one, sizeof(one), "%d", min >= 60 ? min / 60 : min);
	snprintf(two, sizeof(two), "%d", min % 60);
	if (min >= 60)
		ui_words(a, of_book ? "{1} h {2} min left in book" : "{1} h {2} min left in chapter", one, two, out, room);
	else
		ui_words(a, of_book ? "{1} min left in book" : "{1} min left in chapter", one, NULL, out, room);
}

/* The foot: the one thing on a page that is not the book. SELECT steps its
 * forms, as a tap on a Kindle's corner does. */
static void draw_foot(reader *a, const zy_theme *th)
{
	const zy_screen *sc = zy_screen_of(a->app);
	int x = (int)a->box_x, w = (int)a->box_w, y = sc->units_h - 62, here, all, rw = 0, form = a->st.set.foot;
	int chapter = chapter_here(a);
	const char *name = chapter >= 0 ? a->book->toc[chapter].title : a->book->title;
	char right[64] = "";

	if (form == FOOT_NONE)
		return;
	book_pages(a, &here, &all);
	if (form == FOOT_PAGE) {
		snprintf(right, sizeof(right), "%d / %d", here, all);
		zy_text_size(a->app, ZY_TEXT_CHROME, right, &rw, NULL);
		zy_text(a->app, ZY_TEXT_CHROME, x + (w - rw) / 2, y, th->text_dim, right);
		return;
	}
	if (form == FOOT_QUIET) {
		int permille = permille_here(a);

		snprintf(right, sizeof(right), "%d%%", permille < 10 ? 1 : (permille + 5) / 10);
		zy_fill_round(a->app, x, sc->units_h - 22, w, 4, 2, th->track);
		zy_fill_round(a->app, x, sc->units_h - 22, 4 + (w - 4) * permille / 1000, 4, 2, th->accent_ink);
	} else if (form == FOOT_BOOK_TIME) {
		minutes(a, right, sizeof(right), (float)(all - here), true);
	} else {
		/* To the next entry of the contents where it is in this file,
		 * else to the file's end */
		int to = bk_layout_pages_near(a->pages);

		if (chapter + 1 < a->book->n_toc && entry_file(a, chapter + 1) == a->file) {
			const bk_anchor *an = bk_doc_anchor(a->doc, a->book->toc[chapter + 1].part);

			if (an)
				to = bk_layout_page_near(a->pages, an->block, an->at);
		}
		minutes(a, right, sizeof(right), (float)(to > a->page ? to - a->page : 1), false);
	}
	zy_text_size(a->app, ZY_TEXT_CHROME, right, &rw, NULL);
	zy_text_fit(a->app, ZY_TEXT_CHROME, x, y, w - rw - 32, th->text_dim, name, ZY_FIT_ELLIPSIS);
	zy_text(a->app, ZY_TEXT_CHROME, x + w - rw, y, th->text_dim, right);
}

/* The Text panel's rows */
enum { ROW_SIZE, ROW_FACE, ROW_LEAD, ROW_MARGINS, ROW_EDGES, ROW_PAPER, ROW_FOOT, ROWS };

/* The system's bottom sheet over the page (zy_sheet_draw): the page is drawn
 * first, so what a row changes is seen as it changes. The size is no word
 * but a scale, which is drawn here in the row's place. */
static void draw_panel(reader *a)
{
	static const char *const labels[ROWS] = { "Size", "Typeface", "Line Space", "Margins", "Text Edges", "Page", "Page Foot" };
	/* (in the order of FOOT_*) */
	static const char *const foot_names[FOOTS] = { "Progress", "Page Number", "Time Left in Chapter", "Time Left in Book", "Nothing" };
	static const char *const lead_names[3] = { "Tight", "Normal", "Loose" }, *const side_names[3] = { "Narrow", "Normal", "Wide" };
	static const char *const paper_names[3] = { "As ZyperOS", "Light", "Dark" };
	const settings *s = &a->st.set;
	zy_sheet_row rows[ROWS];
	zy_sheet sheet = { .title = T("Text"), .rows = rows, .n = ROWS, .cursor = a->panel, .top = a->panel_top, .at = a->panel_at,
	                   /* (once: the scale is put on its row as the sheet rises) */
	                   .now = zy_time(a->app) };
	int x, y, w, h;

	for (int row = 0; row < ROWS; row++) {
		const char *value = row == ROW_FACE ? (s->face == FACE_BOOK ? "Literata" : "Lexend")
		                  : row == ROW_LEAD ? T(lead_names[s->lead]) : row == ROW_MARGINS ? T(side_names[s->margins])
		                  : row == ROW_EDGES ? (s->edges == EDGES_LEFT ? T("Left") : s->size < 4 ? T("Justified") : T("Left at this size"))
		                  : row == ROW_PAPER ? T(paper_names[s->paper]) : row == ROW_FOOT ? T(foot_names[s->foot]) : NULL;

		rows[row] = (zy_sheet_row){ .word = T(labels[row]), .value = value };
	}
	a->panel_top = zy_sheet_draw(a->app, &sheet);
	if (a->panel_top < 0)
		a->panel_top = 0;
	if (zy_sheet_row_box(a->app, &sheet, ROW_SIZE, &x, &y, &w, &h)) {
		/* A small A, a dot a size with the chosen one large, a large A */
		const zy_theme *th = zy_theme_of(a->app);
		const zy_color ink = a->panel == ROW_SIZE ? th->on_accent : th->text_dim;
		const int mid = y + h / 2;
		int rx = x + w, wa = 0;

		zy_text_size(a->app, ZY_TEXT_META, "A", &wa, NULL);
		rx -= wa;
		zy_text(a->app, ZY_TEXT_META, rx, mid - ZY_TYPE_META * 2 / 5, ink, "A");
		for (int i = SIZES - 1; i >= 0; i--) {
			const int dot = i == s->size ? 24 : 10;

			rx -= 14 + dot;
			zy_fill_round(a->app, rx, mid - dot / 2, dot, dot, dot / 2, dot > 10 ? ink : ui_fade(ink, 0.45f));
		}
		zy_text_size(a->app, ZY_TEXT_CHROME, "A", &wa, NULL);
		zy_text(a->app, ZY_TEXT_CHROME, rx - 14 - wa, mid - ZY_TYPE_CHROME * 2 / 5, ink, "A");
	}
}

/* A link's place, read without going there: its words in a panel over the
 * page's foot, A to go, B to close */
static void draw_note(reader *a)
{
	const zy_theme *th = zy_theme_of(a->app);
	const zy_screen *sc = zy_screen_of(a->app);
	int w = ui_panel_w(a), x = (sc->units_w - w) / 2, tw = w - 112;
	int th_units = zy_text_box(a->app, ZY_TEXT_META, 0, 0, tw, ZY_TEXT_MEASURE, th->text, a->note), h = 40 + th_units + 28 + 32 + 28;
	int y = sc->units_h - 24 - h, kx = x + 56;

	ui_lift(a, x, y, w, h, ZY_RADIUS_PANEL);
	zy_fill_round(a->app, x, y, w, h, ZY_RADIUS_PANEL, th->edge);
	zy_fill_round(a->app, x + 3, y + 3, w - 6, h - 6, ZY_RADIUS_PANEL - 3, th->surface);
	zy_text_box(a->app, ZY_TEXT_META, x + 56, y + 40, tw, ZY_TEXT_LEFT, th->text, a->note);
	ui_key_word(a, &kx, y + h - 28 - 16, ZY_B, T("Close"));
	ui_key_word(a, &kx, y + h - 28 - 16, ZY_A, T("Go There"));
}

/* A picture alone on the screen, whole or large */
static void draw_viewer(reader *a)
{
	const zy_screen *sc = zy_screen_of(a->app);
	zy_image *im = picture_in(a, a->doc, a->file, a->viewing, NULL);
	zy_hint hints[3] = { { ZY_B, T("Back") }, { ZY_A, a->view_zoom > 1 ? T("Whole Picture") : T("Zoom In") }, { ZY_GLYPH_DPAD, T("Move") } };
	int top = zy_legend(a->app, hints, 0), iw = 0, ih = 0;
	float room_h, fit, w, h;

	(void)top;
	room_h = (float)sc->units_h - 96;
	if (im && zy_image_size(im, &iw, &ih) && iw > 0 && ih > 0) {
		fit = (float)sc->units_w / (float)iw < room_h / (float)ih ? (float)sc->units_w / (float)iw : room_h / (float)ih;
		w = (float)iw * fit * a->view_zoom;
		h = (float)ih * fit * a->view_zoom;
		zy_image_draw(im, (int)(((float)sc->units_w - w) / 2 + a->view_x), (int)((room_h - h) / 2 + a->view_y), (int)w, (int)h, ZY_IMAGE_SMOOTH);
	}
	/* The keys on the ground under the picture, which may reach there when large */
	zy_fill_round(a->app, 0, sc->units_h - 96, sc->units_w, 96, 0, zy_theme_of(a->app)->ground);
	zy_legend(a->app, hints, a->view_zoom > 1 ? 3 : 2);
}

/* The file of the reading order a link leads to, or -1 */
static int link_file(const reader *a, const bk_link *l)
{
	if (!l->path[0])
		return a->file;
	for (int i = 0; i < a->book->n_spine; i++)
		if (strcmp(a->book->items[a->book->spine[i]].path, l->path) == 0)
			return i;
	return -1;
}

/* Read a note: the words at its place, from this file or another */
static bool note_open(reader *a, int link)
{
	const bk_link *l = &a->doc->links[link];
	const bk_doc *d = a->doc;
	bk_doc *other = NULL;
	const bk_anchor *an;
	char dir[sizeof(a->dir)], words[900];
	int file = link_file(a, l), block;
	unsigned at;
	size_t w = 0;

	if (file < 0)
		return false;
	if (file != a->file) {
		if (!(other = doc_of(a, file, dir)))
			return false;
		d = other;
	}
	an = l->part[0] ? bk_doc_anchor(d, l->part) : NULL;
	block = an ? an->block : 0;
	at = an ? an->at : 0;
	/* The words from that place on, into the next blocks while they are few */
	words[0] = 0;
	for (; block < d->n_blocks && w < 400; block++, at = 0) {
		const bk_block *b = &d->blocks[block];

		if (b->kind != BK_BLOCK_TEXT || at >= b->text_n)
			continue;
		w += (size_t)snprintf(words + w, sizeof(words) - w, "%s%.*s", w ? " " : "", (int)(sizeof(words) - w - 2), b->text + at);
		if (w >= sizeof(words))
			w = sizeof(words) - 1;
	}
	for (size_t i = 0; i < w; i++)
		if (words[i] == '\n' || words[i] == '\t')
			words[i] = ' ';
	/* Not cut inside a character */
	w = bk_utf8_whole(words, w);
	words[w] = 0;
	bk_doc_free(other);
	if (!w)
		return false;
	free(a->note);
	free(a->note_part);
	a->note = ui_fit_lines(a, ZY_TEXT_META, words, ui_panel_w(a) - 112, 5);
	a->note_part = malloc(strlen(l->part) + 1);
	if (!a->note || !a->note_part) {
		free(a->note);
		free(a->note_part);
		a->note = a->note_part = NULL;
		return false;
	}
	strcpy(a->note_part, l->part);
	a->note_file = file;
	return true;
}

/* The open file's pages that are still to be set: a few more. True while
 * there were some. */
bool page_more(reader *a)
{
	if (!a->book || !a->pages || a->pages->done)
		return false;
	set_on(a->pages, a->pages->whole + SLICE_PAGES, 0);
	/* (the foot's numbers are exact from now) */
	if (a->pages->done)
		a->redraw = true;
	return true;
}

long page_letters;      /* turns of the loop that made letters ready ahead, or saw that they were (BOOKS_SAY) */

/* The letters of a page's words, made ready in the faces they are set in:
 * a letter's first draw is its outline made into pixels, and a page that
 * shows a face for the first time (a chapter's heading) would do sixty of
 * them in the frame of its turn. The page's words in one face are given as
 * one run, so a call makes eight letters at the most (zy_font_prepare), and
 * one face is asked a call: `*step` counts the faces that are ready. True
 * while some were left. Faces are told apart by their keys, and one is
 * opened only as its run is given (face_of). */
static bool letters_ready(reader *a, const bk_layout *pages, const bk_doc *doc, int page, int *step)
{
	const bk_page *pg = &pages->pages[page];
	unsigned done[16];
	int n_done = 0;
	bool asked = false;

	for (int i = pg->first; i < pg->first + pg->count; i++) {
		const bk_piece *first = &pages->pieces[i];
		unsigned key;
		char run[4096], caps[512];
		size_t n = 0;
		bool seen = false;

		if (first->kind != BK_PIECE_TEXT)
			continue;
		key = face_key(a, first->marks, first->heading);
		for (int k = 0; k < n_done; k++)
			seen = seen || done[k] == key;
		if (seen || n_done == 16)
			continue;
		done[n_done++] = key;
		/* (the faces before this one are ready; after the one this call
		 * asks, only whether there is another) */
		if (n_done <= *step)
			continue;
		if (asked)
			return true;
		/* Every piece of the page in this face, as the page draws it
		 * (small capitals as capitals); what a run has no room for is
		 * asked for as a run of its own */
		for (int j = i; j < pg->first + pg->count; j++) {
			const bk_piece *p = &pages->pieces[j];
			const char *text = doc->blocks[p->block].text + p->from;
			size_t len = p->len > sizeof(caps) ? sizeof(caps) : p->len;

			if (p->kind != BK_PIECE_TEXT || face_key(a, p->marks, p->heading) != key)
				continue;
			if (n + len > sizeof(run)) {
				if (text_prepare(a, first->marks, first->heading, run, n))
					return true;
				n = 0;
			}
			memcpy(run + n, p->marks & BK_RUN_CAPS ? bk_caps(text, len, caps, sizeof(caps)) : text, len);
			n += len;
		}
		if (n && text_prepare(a, first->marks, first->heading, run, n))
			return true;
		*step = n_done;
		asked = true;
	}
	return false;
}

bool page_ahead(reader *a)
{
	if (!a->book || !a->pages || a->panel >= 0 || a->viewing >= 0 || a->note)
		return false;
	if (page_more(a))
		return true;
	/* The next page's pictures: one a call, and none that would push a
	 * picture of this page out */
	{
		bool in_file = a->page + 1 < a->pages->n_pages;
		const bk_layout *pages = in_file ? a->pages : a->ahead_pages;
		const bk_doc *doc = in_file ? a->doc : a->ahead_doc;
		const bk_page *next = !pages || !pages->whole ? NULL : &pages->pages[in_file ? a->page + 1 : 0];
		int file = in_file ? a->file : a->ahead_file, here = 0, there = 0;

		/* Only where this page's pictures and the next one's all have
		 * room together: else one opened ahead would push out another
		 * that is still wanted, and be opened again, without end */
		for (int i = a->pages->pages[a->page].first; i < a->pages->pages[a->page].first + a->pages->pages[a->page].count; i++)
			here += a->pages->pieces[i].kind == BK_PIECE_PICTURE;
		for (int i = next ? next->first : 0; next && i < next->first + next->count; i++)
			there += pages->pieces[i].kind == BK_PIECE_PICTURE;
		for (int i = next ? next->first : 0; next && here + there <= PICTURES_MOST && i < next->first + next->count; i++) {
			const bk_piece *p = &pages->pieces[i];
			bool have = false;

			if (p->kind != BK_PIECE_PICTURE)
				continue;
			for (int k = 0; k < a->n_pictures; k++)
				have = have || (a->pictures[k].file == file && a->pictures[k].block == p->block);
			if (!have) {
				ahead_now = true;
				picture_in(a, doc, file, p->block, NULL);
				ahead_now = false;
				return true;
			}
		}
		/* The next page's letters: asked for until all are ready, and not again for that page */
		if (next) {
			int page = in_file ? a->page + 1 : 0;

			if (a->letters_file != file || a->letters_page != page || a->letters_faces != a->faces_no) {
				a->letters_file = file;
				a->letters_page = page;
				a->letters_faces = a->faces_no;
				a->letters_step = 0;
			}
			if (a->letters_step >= 0) {
				bool more = letters_ready(a, pages, doc, page, &a->letters_step);

				page_letters++;
				if (a->faces_no != a->letters_faces) {
					/* The faces were closed to make room for one of this
					 * page's: it has more than are kept open, and its
					 * letters are left to its own frame */
					a->letters_faces = a->faces_no;
					a->letters_step = -1;
				} else if (more) {
					return true;
				} else {
					a->letters_step = -1;
				}
			}
		}
	}
	/* The next file: read, then set */
	if (a->file + 1 < a->book->n_spine && a->ahead_file != a->file + 1) {
		ahead_drop(a);
		a->ahead_file = a->file + 1;    /* asked for once, also where it does not open */
		a->ahead_doc = doc_of(a, a->file + 1, a->ahead_dir);
		return true;
	}
	if (a->ahead_doc && !a->ahead_pages) {
		bk_page_style st;

		/* Its first page, and then the rest a few pages a call */
		if (!(a->ahead_pages = pages_of(a, a->ahead_doc, &st)) || !set_on(a->ahead_pages, 2, 0)) {
			bk_layout_free(a->ahead_pages);
			bk_doc_free(a->ahead_doc);
			a->ahead_pages = NULL;
			a->ahead_doc = NULL;
		}
		return true;
	}
	if (a->ahead_pages && !a->ahead_pages->done) {
		set_on(a->ahead_pages, a->ahead_pages->whole + SLICE_PAGES, 0);
		return true;
	}
	return false;
}

bool page_turning(const reader *a)
{
	return a->turn_from >= 0 && zy_time(a->app) - a->turn_at < (Uint32)ZY_MS_MOVE + 40;
}

/* The keys' band and the way back's pill stand still while they show, and
 * leave when their time is over: true when one did, for the one frame that
 * takes it off the page */
bool page_tick(reader *a)
{
	Uint32 now = zy_time(a->app);
	bool gone = false;

	if (a->keys_until && now >= a->keys_until) {
		a->keys_until = 0;
		gone = true;
	}
	if (a->has_back && now >= a->back_until) {
		a->has_back = false;
		gone = true;
	}
	return gone;
}

void page_draw(reader *a)
{
	zy_theme th = paper(a);
	const zy_screen *sc = zy_screen_of(a->app);
	Uint32 now = zy_time(a->app);
	float t = a->turn_from >= 0 ? (float)(now - a->turn_at) / (float)ZY_MS_MOVE : 1;

	target targets[TARGETS_MOST];
	int n_targets = targets_of(a, targets);

	/* (a frame keeps the pictures it draws: picture_in) */
	if (!++a->frame_no)
		a->frame_no = 1;
	SDL_SetRenderDrawColor(zy_renderer(a->app), th.ground.r, th.ground.g, th.ground.b, 255);
	SDL_RenderClear(zy_renderer(a->app));
	if (a->viewing >= 0) {
		draw_viewer(a);
		return;
	}
	if (a->focus >= n_targets)
		a->focus = -1;
	if (t < 1 && a->turn_from < a->pages->n_pages) {
		/* The page slides a screen to the side (move): the one that
		 * leaves and the one that comes, a new press from where it is */
		float off = (1 - zy_ease(ZY_MS_MOVE_CURVE, t)) * (float)sc->units_w * (float)a->turn_way;

		draw_pieces(a, &th, a->turn_from, off - (float)sc->units_w * (float)a->turn_way, NULL);
		draw_pieces(a, &th, a->page, off, NULL);
	} else {
		a->turn_from = -1;
		draw_pieces(a, &th, a->page, 0, a->focus >= 0 ? &targets[a->focus] : NULL);
	}
	draw_foot(a, &th);
	if (mark_here(a) >= 0)
		zy_fill_round(a->app, (int)(a->box_x + a->box_w) - 32, -8, 32, 64, 6, th.accent_ink);
	if (a->keys_until && now < a->keys_until && a->panel < 0) {
		/* The keys, on the surface over the page's foot, for a while */
		zy_hint hints[5] = { { ZY_GLYPH_LEFT_RIGHT, T("Page") }, { ZY_R2, T("Chapter") }, { ZY_X, zy_details_word(a->app) },
			{ ZY_START, T("Contents") },
			/* (while the way back after a jump is up, B is that way, and says so) */
			{ ZY_B, a->has_back && now < a->back_until ? T("Back") : T("Books") } };
		int top = zy_legend(a->app, hints, 5);

		zy_fill_round(a->app, 0, top - 24, sc->units_w, sc->units_h - top + 24, 0, ui_fade(zy_theme_of(a->app)->surface, 0.96f));
		zy_fill_round(a->app, 0, top - 26, sc->units_w, 2, 0, zy_theme_of(a->app)->edge);
		zy_legend(a->app, hints, 5);
	}
	if (a->has_back && now < a->back_until && a->panel < 0) {
		/* The way back after a jump: B's glyph and the page it leads to */
		const zy_theme *st = zy_theme_of(a->app);
		char words[64];
		int w = 0, x;

		char number[16];

		snprintf(number, sizeof(number), "%d", a->back_page);
		ui_words(a, "Back to page {1}", number, NULL, words, sizeof(words));
		zy_text_size(a->app, ZY_TEXT_META, words, &w, NULL);
		x = (sc->units_w - w - 40 - 16 - 54) / 2;
		zy_fill_round(a->app, x - 2, 20, w + 114, 68, 34, st->edge);
		zy_fill_round(a->app, x, 22, w + 110, 64, 32, st->surface);
		zy_glyph(a->app, ZY_B, x + 22, 34, 40, false);
		zy_text(a->app, ZY_TEXT_META, x + 78, 54 - ZY_TYPE_META * 2 / 5, st->text, words);
	}
	if (a->panel >= 0)
		draw_panel(a);
	if (a->note)
		draw_note(a);
}

/* ---- The keys ---- */

static void turn(reader *a, int way, bool held)
{
	int was_file = a->file, was = a->page;

	if (way > 0)
		pages_to(a, a->page + way);
	if (a->page + way >= 0 && a->page + way < a->pages->n_pages) {
		a->page += way;
	} else {
		bool moved = false;

		/* The next file that opens, that way: one that does not is
		 * stepped over, and the book reads on */
		for (int to = a->file + way; to >= 0 && to < a->book->n_spine && !moved && !a->read_failed; to += way)
			if (file_open(a, to)) {
				/* (back into a file: its last page, so all of it is set) */
				if (way < 0)
					set_on(a->pages, 0, a->doc->n_blocks);
				a->page = way > 0 ? 0 : a->pages->n_pages - 1;
				moved = true;
			}
		/* (a file the card did not give is no file to step over, and no end of the book: main.c answers it) */
		if (a->read_failed)
			return;
		if (!moved && way > 0) {
			a->state->permille = 1000;
			a->screen = SCREEN_END;
			zy_sound(a->app, ZY_SOUND_REWARD);
			return;
		}
		if (!moved) {
			zy_sound(a->app, ZY_SOUND_EDGE);
			return;
		}
	}
	a->has_back = false;
	a->at_place = false;
	a->focus = -1;
	a->pages_turned += way > 0;
	/* A held key flips with no motion; a file's first page comes at once */
	if (!held && a->file == was_file) {
		a->turn_from = was;
		a->turn_way = way;
		a->turn_at = zy_time(a->app);
	} else {
		a->turn_from = -1;
	}
	zy_sound(a->app, ZY_SOUND_MOVE);
}

/* Whether a contents entry starts on the page that is open */
static bool entry_on_page(const reader *a, int entry)
{
	const bk_page *pg = &a->pages->pages[a->page];
	const bk_anchor *an;

	if (entry_file(a, entry) != a->file || !entry_before(a, entry))
		return false;
	an = a->book->toc[entry].part[0] ? bk_doc_anchor(a->doc, a->book->toc[entry].part) : NULL;
	/* (with no part named, or one the file does not have, it is the file's start) */
	if (!an)
		return a->page == 0;
	return an->block > pg->block || (an->block == pg->block && an->at >= pg->at);
}

static void chapter(reader *a, int way)
{
	int to = chapter_here(a) + way;

	/* An entry whose file the book does not have is stepped over; going
	 * back, so is one that starts on this very page (a part's name over
	 * its first chapter's): it would lead to where the reader is */
	while (to >= 0 && to < a->book->n_toc && (entry_file(a, to) < 0 || (way < 0 && entry_on_page(a, to))))
		to += way;
	if (to < 0 || to >= a->book->n_toc) {
		zy_sound(a->app, ZY_SOUND_EDGE);
		return;
	}
	jump_from_here(a);
	if (go_to(a, entry_file(a, to), a->book->toc[to].part, 0, 0))
		zy_sound(a->app, ZY_SOUND_ACCEPT);
	else
		a->has_back = false;
}

static void panel_key(reader *a, zy_button_id button)
{
	settings *s = &a->st.set;
	int way = button == ZY_LEFT ? -1 : 1, was;

	if (button == ZY_B) {
		a->panel = -1;
		zy_sound(a->app, ZY_SOUND_BACK);
	} else if (button == ZY_UP || button == ZY_DOWN) {
		a->panel = (a->panel + (button == ZY_DOWN ? 1 : ROWS - 1)) % ROWS;
		zy_sound(a->app, ZY_SOUND_MOVE);
	} else if (button == ZY_LEFT || button == ZY_RIGHT || button == ZY_A) {
		switch (a->panel) {
		case ROW_SIZE:
			was = s->size;
			s->size = s->size + way < 0 ? 0 : s->size + way >= SIZES ? SIZES - 1 : s->size + way;
			if (s->size == was) {
				zy_sound(a->app, ZY_SOUND_EDGE);
				return;
			}
			break;
		case ROW_FACE: s->face = !s->face; break;
		case ROW_LEAD: s->lead = (s->lead + way + 3) % 3; break;
		case ROW_MARGINS: s->margins = (s->margins + way + 3) % 3; break;
		case ROW_EDGES: s->edges = !s->edges; break;
		case ROW_FOOT:
			/* What the foot says; the page is set again only where its room changes */
			was = foot_room(a);
			s->foot = (s->foot + way + FOOTS) % FOOTS;
			if (foot_room(a) != was)
				set_again(a);
			break;
		default: s->paper = (s->paper + way + 3) % 3; break;
		}
		/* The page under the panel is set again at once: it is what is judged */
		if (a->panel != ROW_PAPER && a->panel != ROW_FOOT)
			set_again(a);
		zy_sound(a->app, ZY_SOUND_MOVE);
	} else {
		ui_no_job(a, button);
	}
}

static void search_ask(reader *a);
static void contents_rows(reader *a);

/* Contents, Bookmarks or Search over the page */
static void contents_open(reader *a, int tab)
{
	a->screen = SCREEN_CONTENTS;
	a->tab = tab;
	memset(&a->list, 0, sizeof(a->list));
	/* The list's length before its cursor: a cursor past the length is
	 * brought back to the first row */
	contents_rows(a);
	if (tab == 0 && chapter_here(a) > 0) {
		a->list.cursor = chapter_here(a);
		/* (its window as the list itself puts it for a cursor below it) */
		a->list.top = a->list.cursor - a->list.rows + 1 < 0 ? 0 : a->list.cursor - a->list.rows + 1;
	}
}

/* The open book's name as the shelf has it: its title, or its file's name
 * where the book says none */
static const char *book_name(const reader *a)
{
	for (int i = 0; i < a->n_shelf; i++)
		if (!a->shelf[i].other && strcmp(a->shelf[i].path, a->book_path) == 0)
			return a->shelf[i].title;
	return a->book->title;
}

/* X on a page: the system's Details menu (zy_details), for the book that is
 * open. What a button of its own did before is a row here: the Text panel,
 * this page's bookmark with On or Off as its value (as the system's
 * Favorite has), Contents and Search. */
static void page_menu(reader *a)
{
	int at = mark_here(a);
	const char *rows[4] = { T("Text"), T("Bookmark"), T("Contents"), T("Search") };
	const char *values[4] = { NULL, at >= 0 ? T("On") : T("Off"), NULL, NULL };
	zy_details_menu menu = { .heading = book_name(a), .rows = rows, .n = 4, .values = values };

	a->keys_until = 0;
	/* (it stands over the frame the renderer holds) */
	page_draw(a);
	switch (zy_details(a->app, &menu)) {
	case 0:
		a->panel = 0;
		a->panel_top = 0;
		/* (0 is a sheet at rest) */
		a->panel_at = zy_time(a->app) ? zy_time(a->app) : 1;
		break;
	case 1:
		if (at >= 0) {
			/* Every bookmark of this page: two made at a larger size may
			 * stand on one page at this one */
			while ((at = mark_here(a)) >= 0) {
				memmove(a->state->marks + at, a->state->marks + at + 1, (size_t)(a->state->n_marks - at - 1) * sizeof(place));
				a->state->n_marks--;
			}
		} else if (a->state->n_marks >= MARKS_MOST) {
			/* (as many as the next start reads) */
			zy_sound(a->app, ZY_SOUND_DENY);
		} else {
			place *more = realloc(a->state->marks, (size_t)(a->state->n_marks + 1) * sizeof(*more));

			if (more) {
				a->state->marks = more;
				more[a->state->n_marks++] = (place){ a->file, a->pages->pages[a->page].block, a->pages->pages[a->page].at };
			}
		}
		break;
	case 2:
		contents_open(a, 0);
		break;
	case 3:
		/* Search's tab, and the keyboard at once */
		contents_open(a, 2);
		contents_draw(a);
		search_ask(a);
		break;
	default:
		break;
	}
}

void page_key(reader *a, zy_button_id button, bool held)
{
	target targets[TARGETS_MOST];
	int n_targets;

	if (a->viewing >= 0) {
		/* A picture alone: A makes it large and whole again, the d-pad
		 * moves it while it is large, B goes back to the page */
		float step = 96;

		if (button == ZY_B) {
			a->viewing = -1;
			zy_sound(a->app, ZY_SOUND_BACK);
		} else if (button == ZY_A) {
			a->view_zoom = a->view_zoom > 1 ? 1 : 2.5f;
			a->view_x = a->view_y = 0;
			zy_sound(a->app, ZY_SOUND_ACCEPT);
		} else if (a->view_zoom > 1 && (button == ZY_LEFT || button == ZY_RIGHT || button == ZY_UP || button == ZY_DOWN)) {
			float *v = button == ZY_LEFT || button == ZY_RIGHT ? &a->view_x : &a->view_y, most = button == ZY_LEFT || button == ZY_RIGHT ? 700 : 500;
			float to = *v + (button == ZY_LEFT || button == ZY_UP ? step : -step);

			if (to > most || to < -most) {
				zy_sound(a->app, ZY_SOUND_EDGE);
			} else {
				*v = to;
				zy_sound(a->app, ZY_SOUND_MOVE);
			}
		} else {
			ui_no_job(a, button);
		}
		return;
	}
	if (a->note) {
		if (button == ZY_A) {
			jump_from_here(a);
			if (!go_to(a, a->note_file, a->note_part, 0, 0))
				a->has_back = false;
			zy_sound(a->app, ZY_SOUND_ACCEPT);
		} else if (button != ZY_B) {
			ui_no_job(a, button);
			return;
		} else {
			zy_sound(a->app, ZY_SOUND_BACK);
		}
		free(a->note);
		a->note = NULL;
		return;
	}
	if (a->panel >= 0) {
		panel_key(a, button);
		return;
	}
	n_targets = targets_of(a, targets);
	if (a->focus >= n_targets)
		a->focus = -1;
	if ((button == ZY_UP || button == ZY_DOWN) && n_targets) {
		/* The page's notes and pictures, one after another; past the
		 * first is none in focus, and A turns the page again */
		int to = a->focus + (button == ZY_DOWN ? 1 : -1);

		if (to < -1 || to >= n_targets) {
			zy_sound(a->app, ZY_SOUND_EDGE);
		} else {
			a->focus = to;
			zy_sound(a->app, ZY_SOUND_MOVE);
		}
		return;
	}
	if (button == ZY_A && a->focus >= 0) {
		const target *t = &targets[a->focus];

		if (t->link < 0) {
			a->viewing = t->block;
			a->view_zoom = 1;
			a->view_x = a->view_y = 0;
			zy_sound(a->app, ZY_SOUND_ACCEPT);
		} else if (t->note && note_open(a, t->link)) {
			zy_sound(a->app, ZY_SOUND_ACCEPT);
		} else {
			/* Any other link, and a note with no words to show: there,
			 * with the way back */
			const bk_link *l = &a->doc->links[t->link];
			int file = link_file(a, l);
			char *part = malloc(strlen(l->part) + 1);

			/* (the link is the open file's: going may close it) */
			if (part)
				strcpy(part, l->part);
			jump_from_here(a);
			if (part && file >= 0 && go_to(a, file, part, 0, 0)) {
				zy_sound(a->app, ZY_SOUND_ACCEPT);
			} else {
				a->has_back = false;
				zy_sound(a->app, ZY_SOUND_DENY);
			}
			free(part);
		}
		return;
	}
	switch (button) {
	case ZY_RIGHT: case ZY_A: case ZY_R1: turn(a, 1, held); break;
	case ZY_LEFT: case ZY_L1: turn(a, -1, held); break;
	case ZY_R2: chapter(a, 1); break;
	case ZY_L2: chapter(a, -1); break;
	case ZY_X:
		page_menu(a);
		break;
	case ZY_START:
		contents_open(a, 0);
		zy_sound(a->app, ZY_SOUND_ACCEPT);
		break;
	case ZY_B:
		if (a->has_back && zy_time(a->app) < a->back_until) {
			a->has_back = false;
			go_to(a, a->back.file, NULL, a->back.block, a->back.at);
		} else {
			book_keep(a);
			a->screen = SCREEN_SHELF;
			shelf_sort(a);
			a->cursor = 0;
			a->glide_at = 0;
		}
		zy_sound(a->app, ZY_SOUND_BACK);
		break;
	default:
		/* A press that does nothing here shows what does */
		a->keys_until = zy_time(a->app) + KEYS_MS;
		zy_sound(a->app, ZY_SOUND_EDGE);
		break;
	}
}

/* ---- Contents and Bookmarks ---- */

#define HITS_MOST 200

/* Every place the query is in one file of the book, to HITS_MOST in all */
static void search_file(reader *a, int f)
{
	size_t qn = strlen(a->query);
	char dir[sizeof(a->dir)];

	{
		bk_doc *other = f == a->file ? NULL : doc_of(a, f, dir);
		const bk_doc *d = f == a->file ? a->doc : other;

		for (int b = 0; d && b < d->n_blocks && a->n_hits < HITS_MOST; b++) {
			const bk_block *k = &d->blocks[b];

			if (k->kind != BK_BLOCK_TEXT)
				continue;
			for (size_t took, at = bk_find_next(k->text, k->text_n, 0, a->query, qn, &took); at < k->text_n && a->n_hits < HITS_MOST;
			     at = bk_find_next(k->text, k->text_n, at + took, a->query, qn, &took)) {
				struct hit *h = &a->hits[a->n_hits++];

				h->file = f;
				h->block = b;
				h->at = (unsigned)at;
				bk_find_words(k->text, k->text_n, at, h->words, sizeof(h->words));
			}
		}
		bk_doc_free(other);
	}
}

/* A search reads the book a file at a time, a few milliseconds a frame, so
 * that a book of thousands of pages keeps the screen alive: what is found
 * shows as it is found, and B stops it. */
static void search_start(reader *a)
{
	free(a->hits);
	a->hits = calloc(HITS_MOST, sizeof(*a->hits));
	a->n_hits = 0;
	a->searching = a->hits && a->query[0] ? 0 : -1;
	memset(&a->list, 0, sizeof(a->list));
}

bool contents_tick(reader *a)
{
	/* (real time, not the frames' clock: it is this frame's work that is held to a few milliseconds) */
	Uint32 from = SDL_GetTicks();

	if (a->searching < 0 || !a->book)
		return false;
	while (a->searching >= 0 && SDL_GetTicks() - from < 8) {
		search_file(a, a->searching++);
		if (a->searching >= a->book->n_spine || a->n_hits >= HITS_MOST) {
			a->searching = -1;
			zy_sound(a->app, a->n_hits ? ZY_SOUND_ACCEPT : ZY_SOUND_DENY);
			/* (for a script that waits for the search: it takes the time it takes) */
			zy_mark(a->app, "found");
		}
	}
	return true;
}

static void contents_rows(reader *a)
{
	a->list.count = a->tab == 0 ? a->book->n_toc : a->tab == 1 ? a->state->n_marks : a->n_hits;
	a->list.rows = a->tab == 2 ? 6 : 8;
}

void contents_draw(reader *a)
{
	const zy_theme *th = zy_theme_of(a->app);
	const zy_screen *sc = zy_screen_of(a->app);
	int lw = sc->units_w - 80 > 1120 ? 1120 : sc->units_w - 80, x = (sc->units_w - lw) / 2, here = chapter_here(a), tx = x + 24;
	static const char *const tabs[3] = { "Contents", "Bookmarks", "Search" };
	char words[96];
	zy_hint hints[3] = { { ZY_B, T("Back") }, { ZY_A, T("Go") }, { ZY_X, zy_details_word(a->app) } };
	int top = a->tab == 2 ? 276 : 196;

	SDL_SetRenderDrawColor(zy_renderer(a->app), th->ground.r, th->ground.g, th->ground.b, 255);
	SDL_RenderClear(zy_renderer(a->app));
	zy_statusbar(a->app);
	contents_rows(a);
	/* The tabs on the ground: L1, their names, R1, the accent under the one that is on */
	tx += zy_glyph(a->app, ZY_L1, tx, 132, 32, false) + 24;
	for (int i = 0; i < 3; i++) {
		int w = zy_text(a->app, ZY_TEXT_META, tx, 148 - ZY_TYPE_META * 2 / 5, i == a->tab ? th->text : th->text_dim, T(tabs[i]));

		if (i == a->tab)
			zy_fill_round(a->app, tx, 174, w, 4, 2, th->accent_ink);
		tx += w + 28;
	}
	zy_glyph(a->app, ZY_R1, tx, 132, 32, false);
	if (a->list.count) {
		int w = 0;

		snprintf(words, sizeof(words), "%d / %d", a->list.cursor + 1, a->list.count);
		zy_text_size(a->app, ZY_TEXT_SUPPORT, words, &w, NULL);
		zy_text(a->app, ZY_TEXT_SUPPORT, x + lw - 24 - w, 148 - ZY_TYPE_SUPPORT * 2 / 5, th->text_dim, words);
	} else if (a->tab == 1) {
		char hint[192];

		/* (X's menu by the system's own word for it) */
		ui_words(a, "Bookmark a page from its {1} menu.", zy_details_word(a->app), NULL, hint, sizeof(hint));
		/* (each line under the one before it, however many lines that one took) */
		int y = 330 + ui_centered(a, ZY_TEXT_MENU, 330, th->text_soft, T("No bookmarks yet")) + 74 - ZY_LINE_MENU;

		ui_centered(a, ZY_TEXT_META, y, th->text_dim, hint);
	} else if (a->tab == 2 && a->query[0] && a->searching < 0) {
		ui_centered(a, ZY_TEXT_MENU, 380, th->text_soft, T("Nothing found"));
	}
	if (a->tab == 2) {
		/* The field: what was looked for, or what A does */
		zy_fill_round(a->app, x, 192, lw, 72, ZY_RADIUS_KEY, th->edge);
		zy_fill_round(a->app, x + 2, 194, lw - 4, 68, ZY_RADIUS_KEY - 2, th->surface);
		zy_text_fit(a->app, ZY_TEXT_META, x + 24, 228 - ZY_TYPE_META * 2 / 5, lw - 48, a->query[0] ? th->text : th->text_dim,
		            a->query[0] ? a->query : T("Search this book"), ZY_FIT_ELLIPSIS);
		hints[1] = (zy_hint){ ZY_A, a->list.count ? T("Go") : T("Type") };
		hints[2] = (zy_hint){ ZY_Y, T("New Search") };
		/* How far a running search has read, on the field's lower edge */
		if (a->searching >= 0)
			zy_fill_round(a->app, x + 12, 258, (lw - 24) * a->searching / (a->book->n_spine ? a->book->n_spine : 1), 4, 2, th->accent_ink);
	}
	for (int k = 0; k < a->list.rows && a->list.top + k < a->list.count; k++) {
		int i = a->list.top + k, y = top + k * 56, focus = i == a->list.cursor, right = 0;
		zy_color ink = focus ? th->text : th->text_soft;

		if (focus) {
			ui_lift(a, x, y, lw, 56, ZY_RADIUS_ROW);
			zy_fill_round(a->app, x, y, lw, 56, ZY_RADIUS_ROW, th->surface);
		}
		if (a->tab == 0) {
			const bk_nav *e = &a->book->toc[i];
			int file = entry_file(a, i), indent = e->depth > 3 ? 96 : e->depth * 32;

			if (file >= 0 && a->all_bytes) {
				snprintf(words, sizeof(words), "%d%%", (int)(bytes_before(a, file) * 100 / a->all_bytes));
				zy_text_size(a->app, ZY_TEXT_SUPPORT, words, &right, NULL);
				zy_text(a->app, ZY_TEXT_SUPPORT, x + lw - 24 - right, y + 28 - ZY_TYPE_SUPPORT * 2 / 5, th->text_dim, words);
			}
			if (i == here)
				zy_fill_round(a->app, x + lw - 24 - right - 30, y + 22, 12, 12, 6, th->accent_ink);
			if (focus)
				ui_slide(a, ZY_TEXT_META, x + 24 + indent, y + 28 - ZY_TYPE_META * 2 / 5, lw - 48 - indent - right - 56, ink, e->title);
			else
				zy_text_fit(a->app, ZY_TEXT_META, x + 24 + indent, y + 28 - ZY_TYPE_META * 2 / 5, lw - 48 - indent - right - 56, ink, e->title,
				            ZY_FIT_ELLIPSIS);
		} else if (a->tab == 2) {
			const struct hit *hh = &a->hits[i];

			snprintf(words, sizeof(words), "%d%%", a->all_bytes ? (int)(bytes_before(a, hh->file) * 100 / a->all_bytes) : 0);
			zy_text_size(a->app, ZY_TEXT_SUPPORT, words, &right, NULL);
			zy_text(a->app, ZY_TEXT_SUPPORT, x + lw - 24 - right, y + 28 - ZY_TYPE_SUPPORT * 2 / 5, th->text_dim, words);
			if (focus)
				ui_slide(a, ZY_TEXT_META, x + 24, y + 28 - ZY_TYPE_META * 2 / 5, lw - 48 - right - 24, ink, hh->words);
			else
				zy_text_fit(a->app, ZY_TEXT_META, x + 24, y + 28 - ZY_TYPE_META * 2 / 5, lw - 48 - right - 24, ink, hh->words, ZY_FIT_ELLIPSIS);
		} else {
			const place *m = &a->state->marks[i];

			char number[16];

			snprintf(number, sizeof(number), "%d", m->file + 1);
			ui_words(a, "Part {1}", number, NULL, words, sizeof(words));
			if (m->file == a->file && m->block < a->doc->n_blocks && m->at < a->doc->blocks[m->block].text_n)
				snprintf(words, sizeof(words), "%.90s", a->doc->blocks[m->block].text + m->at);
			zy_text_fit(a->app, ZY_TEXT_META, x + 24, y + 28 - ZY_TYPE_META * 2 / 5, lw - 48 - 120, ink, words, ZY_FIT_ELLIPSIS);
			snprintf(words, sizeof(words), "%d%%", a->all_bytes ? (int)(bytes_before(a, m->file) * 100 / a->all_bytes) : 0);
			zy_text_size(a->app, ZY_TEXT_SUPPORT, words, &right, NULL);
			zy_text(a->app, ZY_TEXT_SUPPORT, x + lw - 24 - right, y + 28 - ZY_TYPE_SUPPORT * 2 / 5, th->text_dim, words);
		}
	}
	if (a->tab == 2 && a->searching >= 0) {
		hints[0] = (zy_hint){ ZY_B, T("Stop") };
		zy_legend(a->app, hints, 1);
		return;
	}
	zy_legend(a->app, hints, a->tab == 2 ? (a->query[0] ? 3 : 2) : !a->list.count ? 1 : a->tab == 1 ? 3 : 2);
}

/* Ask for the words to look for, with the system's keyboard, and look.
 * It types ASCII, so a book in Chinese or Japanese has no search yet. */
static void search_ask(reader *a)
{
	char typed[sizeof(a->query)] = "";
	zy_typing typing = { .heading = T("Search"), .text = typed, .room = sizeof(typed), .start = a->query, .most = 40 };

	if (!zy_type(a->app, &typing) || !typed[0])
		return;
	snprintf(a->query, sizeof(a->query), "%s", typed);
	search_start(a);
}

void contents_key(reader *a, const zy_event *ev)
{
	contents_rows(a);
	if (ev->type != ZY_EV_DOWN)
		return;
	if (a->searching >= 0) {
		/* A search runs: B stops it with what it found, no other key is taken */
		if (ev->button == ZY_B) {
			a->searching = -1;
			zy_sound(a->app, ZY_SOUND_BACK);
		}
		return;
	}
	if (ev->button == ZY_B || ev->button == ZY_START) {
		a->screen = SCREEN_PAGE;
		zy_sound(a->app, ZY_SOUND_BACK);
	} else if (ev->button == ZY_L1 || ev->button == ZY_R1) {
		contents_open(a, (a->tab + (ev->button == ZY_R1 ? 1 : 2)) % 3);
		zy_sound(a->app, ZY_SOUND_MOVE);
	} else if (a->tab == 2 && ((ev->button == ZY_Y && a->query[0]) || (ev->button == ZY_A && !a->list.count))) {
		contents_draw(a);
		search_ask(a);
	} else if (ev->button == ZY_A && a->list.count) {
		int i = a->list.cursor;
		bool went;

		jump_from_here(a);
		if (a->tab == 0)
			went = entry_file(a, i) >= 0 && go_to(a, entry_file(a, i), a->book->toc[i].part, 0, 0);
		else if (a->tab == 2)
			went = go_to(a, a->hits[i].file, NULL, a->hits[i].block, a->hits[i].at);
		else
			went = go_to(a, a->state->marks[i].file, NULL, a->state->marks[i].block, a->state->marks[i].at);
		if (!went)
			a->has_back = false;
		a->back_until = zy_time(a->app) + BACK_MS;
		a->screen = SCREEN_PAGE;
		zy_sound(a->app, went ? ZY_SOUND_ACCEPT : ZY_SOUND_DENY);
	} else if (ev->button == ZY_X && a->tab == 1 && a->list.count) {
		/* Details for the bookmark under the cursor: Delete is its one row, and is asked first */
		int i = a->list.cursor;
		zy_details_menu menu = { .heading = T("Bookmark"), .flags = ZY_DETAILS_WITH_DELETE };
		zy_question q = { .heading = T("Delete Bookmark"), .words = T("Delete this bookmark? The page stays in the book."), .safe = T("Cancel"),
			.other = T("Delete"), .loses = true };

		contents_draw(a);
		if (zy_details(a->app, &menu) != ZY_DETAILS_DELETE)
			return;
		contents_draw(a);
		if (zy_ask(a->app, &q) != ZY_ANSWER_OTHER)
			return;
		memmove(a->state->marks + i, a->state->marks + i + 1, (size_t)(a->state->n_marks - i - 1) * sizeof(place));
		a->state->n_marks--;
		/* The list's length at once, and a cursor that was on the last row on the new last one */
		contents_rows(a);
		if (a->list.cursor >= a->list.count)
			a->list.cursor = a->list.count ? a->list.count - 1 : 0;
	} else {
		/* (X with nothing under it, Y where there is no search to make new) */
		ui_no_job(a, ev->button);
	}
}

/* ---- The end of a book, and a book that does not open ---- */

void end_draw(reader *a)
{
	const zy_theme *th = zy_theme_of(a->app);
	zy_hint hints[2] = { { ZY_B, T("Back to the last page") }, { ZY_A, T("Books") } };
	int y;

	SDL_SetRenderDrawColor(zy_renderer(a->app), th->ground.r, th->ground.g, th->ground.b, 255);
	SDL_RenderClear(zy_renderer(a->app));
	zy_statusbar(a->app);
	y = 280 + ui_centered(a, ZY_TEXT_LABEL, 280, th->text, T("The End")) + 92 - ZY_LINE_LABEL;
	y += ui_centered(a, ZY_TEXT_META, y, th->text_soft, T("You finished")) + 8;
	ui_centered(a, ZY_TEXT_META, y, th->text, a->book->title);
	zy_legend(a->app, hints, 2);
}

void problem_draw(reader *a, const char *heading, const char *line1, const char *line2)
{
	const zy_theme *th = zy_theme_of(a->app);
	const zy_screen *sc = zy_screen_of(a->app);
	zy_hint hints[1] = { { ZY_B, T("Back") } };
	int y;

	SDL_SetRenderDrawColor(zy_renderer(a->app), th->ground.r, th->ground.g, th->ground.b, 255);
	SDL_RenderClear(zy_renderer(a->app));
	zy_statusbar(a->app);
	/* The warning's mark: a bar and a dot in its color */
	zy_fill_round(a->app, sc->units_w / 2 - 6, 216, 12, 56, 6, th->warning);
	zy_fill_round(a->app, sc->units_w / 2 - 7, 286, 14, 14, 7, th->warning);
	/* (each under the one before it: a heading or a sentence of two lines moves the rest down) */
	y = 340 + ui_centered(a, ZY_TEXT_LABEL, 340, th->text, heading) + 92 - ZY_LINE_LABEL;
	y += ui_centered(a, ZY_TEXT_META, y, th->text_soft, line1) + 8;
	ui_centered(a, ZY_TEXT_META, y, th->text_soft, line2);
	zy_legend(a->app, hints, 1);
}
