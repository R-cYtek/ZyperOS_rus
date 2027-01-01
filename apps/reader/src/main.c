/* SPDX-License-Identifier: MIT */
/* Books, the ebook reader for ZyperOS.
 *
 * It opens on the card's Books folder as a shelf, or on the page the
 * reader was at when it was left. The pack's own books are copied into
 * that folder at the first start.
 *
 * A check or a picture drives it with the SDK's script for the buttons
 * (ZY_KEYS, sdk/docs/script.md). For those runs:
 *     BOOKS_QUIET=1    a book opens with its keys' band already gone
 *     BOOKS_SAY=1      say where the reader is as it starts and as it leaves
 *     BOOKS_READ_FAILS=N   file N of a book's reading order, and every one
 *                      after it, reads as from a card that was pulled out
 * and it marks for a script's `until` what takes its own time: "found" as a
 * search ends, "shelf" once no book on the shelf waits to be read and what
 * is known of them was written, "ready" once a page that stands has nothing
 * left to be made ready behind it (the file's other pages, the next page's
 * pictures, the next file).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

#include "app.h"
#include "starter.h"

#define SAVE_EVERY_MS 10000     /* what changed is saved this often: a cut loses ten seconds of place at most */
#define REPEAT_AFTER_MS 300     /* a held direction: as the system's lists (src/platform.c) */
#define REPEAT_EVERY_MS 90
#define AHEAD_AFTER_MS 250       /* how long a page stands before the next is made ready */

static void key(reader *a, zy_button_id button, bool held)
{
	a->redraw = true;
	a->busy_at = zy_time(a->app);
	a->ready_said = false;
	switch (a->screen) {
	case SCREEN_SHELF:
		shelf_key(a, button, held);
		break;
	case SCREEN_PAGE:
		page_key(a, button, held);
		break;
	case SCREEN_INFO:
		info_key(a, button);
		break;
	case SCREEN_END:
		if (button == ZY_A) {
			a->screen = SCREEN_SHELF;
			shelf_sort(a);
			a->cursor = 0;
			a->glide_at = 0;
			zy_sound(a->app, ZY_SOUND_ACCEPT);
		} else if (button == ZY_B) {
			a->state->permille = 999;
			a->screen = SCREEN_PAGE;
			zy_sound(a->app, ZY_SOUND_BACK);
		} else {
			ui_no_job(a, button);
		}
		break;
	case SCREEN_PROBLEM:
		if (button == ZY_B || button == ZY_A) {
			a->screen = SCREEN_SHELF;
			zy_sound(a->app, ZY_SOUND_BACK);
		} else {
			ui_no_job(a, button);
		}
		break;
	default:
		break;
	}
}

/* The place and the settings, on the card. A reader that is not in a book
 * starts on the shelf. */
static void keep(reader *a)
{
	bool ok;

	book_keep(a);
	ok = store_save(a->app, &a->st, a->screen == SCREEN_PAGE || a->screen == SCREEN_CONTENTS);
	/* A place that is not on the card (a full card, one that takes no
	 * write, a file that does not read) is said, once and not at every
	 * try: the player must not read on for an hour and find the old page */
	if (!ok && !a->unsaved)
		zy_popup(a->app, zy_tr(a->app, "Your page was not saved. Check the card."));
	a->unsaved = !ok;
}

/* A read of the open book's file failed, or a card went in or came out. A
 * failed read is taken as the book's card pulled out: the book is closed
 * with its place as it was (the page that is open was read before), the
 * reader says so and is on the shelf, which is read again: the books of a
 * card that is out are not on it. Nothing stops. */
static void card_changed(reader *a)
{
	char path[1200];
	bool closed = false;

	if (a->book) {
		book_file(a, a->book_path, path, sizeof(path));
		if (a->read_failed || access(path, R_OK) != 0) {
			shelf_unread(a, a->book_path);
			book_close(a);
			closed = true;
		}
	}
	a->read_failed = a->card_moved = false;
	shelf_scan(a);
	/* (a book's own page and the words of one that did not open are the cursor's book's, which may be gone) */
	if (closed || a->screen == SCREEN_INFO || a->screen == SCREEN_PROBLEM)
		a->screen = SCREEN_SHELF;
	a->redraw = true;
}

/* Where the reader is, in a line, for a check to read */
static void say(reader *a, const char *when)
{
	static const char *const covers[] = { "none", "kept", "in its book" };

	if (!getenv("BOOKS_SAY"))
		return;
	if (a->screen == SCREEN_INFO)
		info_say(a);
	if ((a->screen == SCREEN_PAGE || a->screen == SCREEN_CONTENTS) && a->book && a->pages) {
		fprintf(stderr, "books: %s in %s, file %d, block %d, byte %u, size %d, %d books, %d marks, foot %d\n", when, a->book_path, a->state->where.file,
			a->state->where.block, a->state->where.at, bk_sizes[a->st.set.size], shelf_books(a), a->state->n_marks, a->st.set.foot);
	} else {
		const book_state *st = a->n_shelf ? store_find(&a->st, a->shelf[a->order[a->cursor]].path) : NULL;

		fprintf(stderr, "books: %s on screen %d, view %d, sort %d, %d books\n", when, a->screen, a->st.set.view, a->st.set.sort, shelf_books(a));
		/* The book under the cursor, for the checks */
		if (when[0] == 'l')
			fprintf(stderr, "books: the cursor's book: %d of 1000 read\n", st ? st->permille : 0);
	}
	/* The shelf's first cards, as they stand on it, for the checks */
	for (int i = 0; when[0] == 'l' && i < shelf_books(a) && i < 12; i++) {
		const shelf_book *b = &a->shelf[a->order[i]];

		fprintf(stderr, "books: card %d: %s, by %s, cover %s%s%s\n", i + 1, b->title, b->author, covers[b->has_cover], b->cover ? " and shown" : "",
			b->unread ? ", not read yet" : "");
	}
	/* What is open over the page, for the checks */
	if (when[0] == 'l') {
		char hint[192];

		fprintf(stderr, "books: over the page: picture %d (zoom %d), note %d, focus %d, found %d%s, back %d, panel %d, tab %d\n", a->viewing >= 0,
			a->viewing >= 0 && a->view_zoom > 1, a->note != NULL, a->focus, a->n_hits, a->searching >= 0 ? " so far" : "", a->has_back,
			a->screen == SCREEN_PAGE ? a->panel : -1, a->screen == SCREEN_CONTENTS ? a->tab : -1);
		/* The word the legends have by X, and the sentence that names X's menu by it, in the player's language */
		ui_words(a, "Bookmark a page from its {1} menu.", zy_details_word(a->app), NULL, hint, sizeof(hint));
		fprintf(stderr, "books: by X: %s; with no bookmark: %s\n", zy_details_word(a->app), hint);
		/* Which face the open book's Chinese or Japanese characters are set in */
		if (a->book)
			fprintf(stderr, "books: East Asian characters: %s\n", !a->east_told ? "none met" : a->east_none ? "the system's cuts"
				: a->east_ja ? "Noto Sans JP" : "Noto Sans SC");
	}
}

/* A page stands still: nothing pressed for a while and nothing in motion */
static bool still(const reader *r)
{
	/* (the way back's pill and the keys' band may still show: they are no reason to wait) */
	return r->screen == SCREEN_PAGE && !page_turning(r) && zy_time(r->app) - r->busy_at >= AHEAD_AFTER_MS;
}

/* The shelf stands still: its first frame was shown, nothing was pressed for
 * a while and nothing is in motion. The books that are not known are read
 * then, and never while a page of a book is read. */
static bool shelf_still(const reader *r)
{
	return (r->screen == SCREEN_SHELF || r->screen == SCREEN_INFO || r->screen == SCREEN_PROBLEM) && r->shelf_shown && !r->leave && !shelf_moving(r)
	       && (!r->busy_at || zy_time(r->app) - r->busy_at >= AHEAD_AFTER_MS);
}

int main(int argc, char **argv)
{
	double page_ms_most = 0, page_ms_all = 0, open_ms_most = 0, page_ms_before = 0, shelf_turn_most = 0;
	long shelf_turns = 0;
	bool left;
	int page_frames = 0, drawn = -1;        /* (the screen of the frame before this one, or none yet) */
	zy_config cfg = { .api = 2, .title = "Books" };
	reader r = { 0 };
	Uint32 saved_at, paused_at = 0, held_since = 0, held_last = 0;
	int held = -1;
	bool away = false;      /* between the system's PAUSE and its RESUME */
	char starter[8];
	zy_event ev;

	(void)argc;
	(void)argv;
	r.app = zy_open(&cfg);
	if (!r.app) {
		fprintf(stderr, "books: %s\n", zy_error());
		return 1;
	}
	/* A book's title, its author and its chapters' names stand in the
	 * system's lines: on the shelf, in a page's foot, in Contents, in a
	 * heading of Details. The system's faces for Chinese and Japanese hold
	 * what its own words use, and a title with another character lost it
	 * (紅樓夢 read 紅夢). The pack's two whole faces go behind them, here
	 * for every such line: the player's language's first, since a
	 * character both have is drawn by the first. */
	{
		const bool zh = strncmp(zy_lang(r.app), "zh", 2) == 0;

		if (!zy_text_behind(r.app, zh ? BOOKS_FACE_ZH : BOOKS_FACE_JA) || !zy_text_behind(r.app, zh ? BOOKS_FACE_JA : BOOKS_FACE_ZH))
			fprintf(stderr, "books: %s\n", zy_error());
	}
	store_load(r.app, &r.st);
	/* The first size: the step nearest to letters 2.4 mm tall on this panel */
	if (r.st.set.size < 0)
		r.st.set.size = zy_mm(r.app, 49) > 2.6f ? 0 : 3;
	/* The books the pack carries go into the card's folder, once: a book
	 * the player removed does not come back. A copy that failed (a full
	 * card) is tried again at the next start. */
	if (zy_dir(r.app, ZY_DIR_CARD) && !zy_load(r.app, "starter", starter, sizeof(starter), NULL)) {
		char from[1024];

		snprintf(from, sizeof(from), "%s/data/books", zy_dir(r.app, ZY_DIR_APP));
		if (bk_starter_copy(from, zy_dir(r.app, ZY_DIR_CARD)) >= 0)
			zy_save(r.app, "starter", "1", 1);
	}
	r.sorting = -1;
	r.panel = -1;
	r.turn_from = -1;
	r.viewing = -1;
	r.focus = -1;
	r.searching = -1;
	r.ahead_file = -1;
	r.behind_file = -1;
	r.letters_file = -1;
	{
		Uint64 began = SDL_GetPerformanceCounter();

		shelf_scan(&r);
		/* (the folders and the list of what is known, and no book: how long that took, for a check to read) */
		if (getenv("BOOKS_SAY"))
			fprintf(stderr, "books: the shelf listed %d books in %.1f ms\n", shelf_books(&r),
				(double)(SDL_GetPerformanceCounter() - began) * 1000.0 / (double)SDL_GetPerformanceFrequency());
	}
	/* Where it was left: in a book, or on the shelf */
	r.screen = SCREEN_SHELF;
	if (r.st.open && book_open(&r, r.st.open, NULL))
		r.screen = SCREEN_PAGE;
	saved_at = zy_time(r.app);
	r.redraw = true;
	say(&r, "starts");
	while (!r.leave) {
		Uint32 now;
		Uint64 began = SDL_GetPerformanceCounter();
		const bool reading = shelf_reading();

		if (r.read_failed || r.card_moved) {
			card_changed(&r);
			held = -1;
		}
		while (zy_poll(r.app, &ev)) {
			/* The direction that repeats is up again, on whatever screen
			 * it comes up: one let go over Contents must not go on
			 * turning pages after it */
			if (ev.type == ZY_EV_UP && (int)ev.button == held)
				held = -1;
			if (ev.type == ZY_EV_QUIT) {
				r.leave = true;
			} else if (ev.type == ZY_EV_PAUSE) {
				shelf_rest();
				/* The system's menu comes over the reader, or the lock:
				 * the place is on the card before it does */
				keep(&r);
				saved_at = paused_at = zy_time(r.app);
				away = true;
			} else if (ev.type == ZY_EV_RESUME) {
				/* The time away is no reading time (the foot's time left) */
				if (away)
					r.reading_since += zy_time(r.app) - paused_at;
				away = false;
				r.redraw = true;
				held = -1;
			} else if (ev.type == ZY_EV_CARD) {
				r.card_moved = true;
			} else if (ev.type == ZY_EV_IMAGE) {
				if (!shelf_image(&r, ev.id))
					page_image(&r, ev.id);
			} else if (r.screen == SCREEN_CONTENTS) {
				/* L1 and R1 are the tabs' here, and not a window of the list */
				bool tab = ev.type == ZY_EV_DOWN && (ev.button == ZY_L1 || ev.button == ZY_R1);

				if (!tab && zy_scroll_press(r.app, &r.list, &ev)) {
					zy_sound(r.app, ZY_SOUND_MOVE);
					r.redraw = true;
				} else if (ev.type == ZY_EV_DOWN) {
					contents_key(&r, &ev);
					r.redraw = true;
				}
			} else if (ev.type == ZY_EV_DOWN) {
				key(&r, ev.button, false);
				if (ev.button == ZY_LEFT || ev.button == ZY_RIGHT || ev.button == ZY_UP || ev.button == ZY_DOWN) {
					held = (int)ev.button;
					held_since = held_last = zy_time(r.app);
				}
			}
		}
		now = zy_time(r.app);
		/* A direction held repeats: a page flips, a shelf runs */
		if (held >= 0 && r.screen != SCREEN_CONTENTS && now - held_since >= REPEAT_AFTER_MS && now - held_last >= REPEAT_EVERY_MS) {
			held_last = now;
			key(&r, (zy_button_id)held, true);
		}
		if (r.screen == SCREEN_CONTENTS && zy_scroll_hold(r.app, &r.list)) {
			zy_sound(r.app, ZY_SOUND_MOVE);
			r.redraw = true;
		}
		/* What changed since the last save, on any screen: a mark made on
		 * the shelf too. A save of nothing new writes nothing (store.c). */
		if (now - saved_at >= SAVE_EVERY_MS) {
			keep(&r);
			saved_at = now;
		}
		/* A still screen is not drawn again (DESIGN.md 8.2): only while
		 * something moves, and after a press */
		if (r.screen == SCREEN_CONTENTS && contents_tick(&r))
			r.redraw = true;
		if (r.screen == SCREEN_PAGE && page_tick(&r))
			r.redraw = true;
		if (r.redraw || r.slides || shelf_moving(&r) || (r.screen == SCREEN_PAGE && page_turning(&r))) {
			Uint64 drawing = SDL_GetPerformanceCounter();
			/* (a frame for a long line that slides, and for nothing else) */
			const bool slides_only = !r.redraw && !shelf_moving(&r);

			r.redraw = false;
			if (r.screen == SCREEN_SHELF)
				shelf_draw(&r);
			else if (r.screen == SCREEN_PAGE)
				page_draw(&r);
			else if (r.screen == SCREEN_CONTENTS)
				contents_draw(&r);
			else if (r.screen == SCREEN_END)
				end_draw(&r);
			else if (r.screen == SCREEN_INFO)
				info_draw(&r);
			else if (r.n_shelf && r.shelf[r.order[r.cursor]].bad == (int)BK_LOCKED)
				problem_draw(&r, zy_tr(r.app, "This Book Is Locked"), zy_tr(r.app, "A store's lock (DRM) is on it. Books cannot open it."), "");
			else if (r.n_shelf && r.shelf[r.order[r.cursor]].bad == (int)BK_TOO_LARGE)
				problem_draw(&r, zy_tr(r.app, "This Book Cannot Be Opened"), zy_tr(r.app, "A part of it is larger than Books can open."), "");
			else if (r.n_shelf && r.shelf[r.order[r.cursor]].bad == (int)BK_SCRIPT)
				problem_draw(&r, zy_tr(r.app, "This Book Cannot Be Shown Yet"),
				             zy_tr(r.app, "It is written from right to left or joins its letters, as Arabic, Hebrew and Hindi do."),
				             zy_tr(r.app, "Books cannot show this writing yet."));
			else
				problem_draw(&r, zy_tr(r.app, "This Book Cannot Be Opened"), zy_tr(r.app, "The file is damaged or is not a book."),
				             zy_tr(r.app, "Copy it to the card again."));
			/* The reader's own work for this frame, from its keys to its
			 * last drawn piece: a page's (a turn, also into the next
			 * file), and the frame a book opens in, which is also the
			 * first frame of a start in a book */
			{
				double ms = (double)(SDL_GetPerformanceCounter() - began) * 1000.0 / (double)SDL_GetPerformanceFrequency();

				if (drawn == SCREEN_PAGE && r.screen == SCREEN_PAGE) {
					/* (the longest one's two parts: its buttons and events, and its drawing) */
					if (ms > page_ms_most)
						page_ms_before = (double)(drawing - began) * 1000.0 / (double)SDL_GetPerformanceFrequency();
					page_ms_most = ms > page_ms_most ? ms : page_ms_most;
					page_ms_all += ms;
					page_frames++;
				} else if (r.screen == SCREEN_PAGE) {
					open_ms_most = ms > open_ms_most ? ms : open_ms_most;
				}
				drawn = r.screen;
			}
			zy_present(r.app);
			/* A line longer than its place slides: the next frame is drawn too */
			r.slides = zy_sliding(r.app);
			if (r.screen == SCREEN_SHELF)
				r.shelf_shown = true;
			/* A long name in focus slides for as long as it is there, and
			 * the shelf has no round that shows nothing: its books are
			 * read between two of those frames */
			if (slides_only && shelf_still(&r))
				shelf_more(&r);
		} else if (r.screen == SCREEN_PAGE && page_more(&r)) {
			/* The open file's pages that are not set yet: a few a turn
			 * of this loop, from the moment its first page shows */
		} else if (still(&r) && page_ahead(&r)) {
			/* A page that stands still: the next one is made ready, a
			 * piece a turn of this loop, so a press waits for one piece
			 * at most */
		} else if (shelf_still(&r) && shelf_more(&r)) {
			/* A shelf that stands still: a book it does not know is
			 * read, one a turn of this loop */
		} else {
			/* Nothing is left to make ready, and every picture that was
			 * started has come: said once after each press */
			if (still(&r) && !r.ready_said && !page_images_owed(&r)) {
				zy_mark(r.app, "ready");
				r.ready_said = true;
			}
			SDL_Delay(12);
		}
		/* A book is read for the shelf on a thread of its own, so that
		 * this loop goes on hearing PAUSE, POWER and the buttons. How
		 * long its longest turn was in that time, for a check to read:
		 * the system gives an app 100 ms at MENU. */
		if (reading || shelf_reading()) {
			double ms = (double)(SDL_GetPerformanceCounter() - began) * 1000.0 / (double)SDL_GetPerformanceFrequency();

			shelf_turn_most = ms > shelf_turn_most ? ms : shelf_turn_most;
			shelf_turns++;
		}
	}
	/* Leaving: the place and the settings, whole or not at all. A reader
	 * left on the shelf starts on the shelf (keep). */
	book_keep(&r);
	say(&r, "leaves");
	if (getenv("BOOKS_SAY") && page_frames)
		fprintf(stderr, "books: a page's frame took %.1f ms at most (%.1f ms before its drawing, %.1f ms drawing), %.2f ms in the mean of %d; a book's first frame %.1f ms at most\n",
			page_ms_most, page_ms_before, page_ms_most - page_ms_before, page_ms_all / page_frames, page_frames, open_ms_most);
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: %ld widths asked for; pictures opened ahead %ld, in a turn %ld; files set ahead %ld, in a turn %ld\n", page_widths_asked,
			page_pictures_ahead, page_pictures_late, page_files_ahead, page_files_late);
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: %ld pages set in all, %ld at the most in one go\n", page_set_all, page_set_most);
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: %ld pictures came, %ld were refused, %ld were opened for a frame alone\n", page_pictures_came, page_pictures_refused,
			page_pictures_lone);
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: letters made ready ahead in %ld turns of the loop\n", page_letters);
	/* (a picture's part here is its reading and its taking: its decoding is on the SDK's thread) */
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: the longest: a picture's part on the frame %.1f ms, a file's reading %.1f ms, a file's first pages %.1f ms, a typeface's opening %.1f ms (%ld opened)\n",
			page_picture_ms, page_read_ms, page_first_ms, page_face_ms, page_faces);
	if (getenv("BOOKS_SAY"))
		fprintf(stderr, "books: the shelf opened %ld books, %ld of them before its first frame, and %ld covers from books\n", shelf_opened, shelf_opened_early,
			shelf_covers_read);
	if (getenv("BOOKS_SAY") && shelf_turns)
		fprintf(stderr, "books: while books were read for the shelf the loop turned %ld times, its longest turn %.1f ms\n", shelf_turns, shelf_turn_most);
	if (getenv("BOOKS_SAY")) {
		struct rusage use;

		/* (the most memory the reader held at once; a Mac counts it in bytes, Linux in KiB) */
		if (getrusage(RUSAGE_SELF, &use) == 0)
#ifdef __APPLE__
			fprintf(stderr, "books: the most memory held %ld MB\n", (long)(use.ru_maxrss >> 20));
#else
			fprintf(stderr, "books: the most memory held %ld MB\n", (long)(use.ru_maxrss >> 10));
#endif
	}
	keep(&r);
	book_close(&r);
	left = shelf_close(&r);
	store_free(&r.st);
	zy_close(r.app);
	/* A book is still read on the shelf's thread, perhaps from a card that
	 * does not answer. The place and the list are written: the program
	 * ends here, and not in the C library's sweep of every open file,
	 * which waits for a file that is being read. */
	if (left) {
		fflush(stdout);
		fflush(stderr);
		_exit(0);
	}
	return 0;
}
