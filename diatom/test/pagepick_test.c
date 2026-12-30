/* The page the next picture is drawn into (port/page_pick.h): one with no
 * role, the one that left the panel the longest ago. Then a game against a
 * slow copy of the panel, on a made-up clock: the panel at the Brick's
 * 60.235 Hz, a picture drawn from the top down in 5 ms and flipped to at the
 * next refresh, and a copy from the top down of the page on the panel, begun
 * at any moment of a refresh. A copy is torn when the game has drawn over
 * rows it had still to read. The lowest free page, the rule before, is played
 * beside it, so the test is known to see a torn copy. Offline: the header
 * alone. */
#include <stdbool.h>
#include <stdio.h>

#include "../port/page_pick.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

#define REFRESH 16602   /* us: 60.235 Hz */
#define DRAW     5000   /* us: a picture into a page */
#define STEP      500   /* us between two moments tried */
#define FRAMES    400

typedef int (*pick_fn)(const page_ages *a, int front, int inflight, int pending);

static int oldest(const page_ages *a, int front, int inflight, int pending)
{
	return page_pick(a, 3, front, inflight, pending);
}

static int lowest(const page_ages *a, int front, int inflight, int pending)
{
	int i;

	(void)a;
	for (i = 0; i < 3; i++)
		if (i != front && i != inflight && i != pending) return i;
	return -1;
}

/* A game whose every picture is begun `at` us after a refresh: into which
 * page picture k went (page[k]), and the refresh it was flipped to at
 * (from[k]). The flip thread takes a picture as it is published and is back
 * at the refresh, so what is begun before that finds it in flight. */
static int g_page[FRAMES], g_from[FRAMES];

static void play(pick_fn pick, int at)
{
	const int late = at + DRAW > REFRESH ? 2 : 1;   /* refreshes until it shows */
	page_ages ages = { 0 };
	int front = 0, inflight = -1, k;

	for (k = 0; k < FRAMES; k++) {
		/* the refresh that began this turn: the picture in flight shows */
		if (k >= late) {
			page_left(&ages, front);
			front = g_page[k - late];
			inflight = -1;
		}
		if (late == 2 && k >= 1) inflight = g_page[k - 1];
		g_page[k] = pick(&ages, front, inflight, -1);
		g_from[k] = k + late;
	}
}

/* Of the copies begun at each moment of a refresh in the middle of the game,
 * how many a picture was drawn over */
static int torn(pick_fn pick, int at, int copy, int *tried)
{
	int k = FRAMES / 2, s, j, n = 0;

	play(pick, at);
	*tried = 0;
	for (s = 0; s < REFRESH; s += STEP) {
		const long begin = (long)g_from[k] * REFRESH + s;

		(*tried)++;
		for (j = k + 1; j < FRAMES; j++) {
			const long drawn = (long)j * REFRESH + at + DRAW;

			/* Both go from the top down, the game the faster: the last row
			 * says whether it went past the copy */
			if (g_page[j] != g_page[k] || (long)j * REFRESH + at < begin) continue;
			if (drawn < begin + copy) n++;
			break;
		}
	}
	return n;
}

int main(void)
{
	page_ages a = { 0 };
	int f, i, p, page, bad = 0, at, tried, old = 0, was;

	ck(page_pick(&a, 3, 0, -1, -1) == 1, "nothing has left the panel yet: the lowest free page");
	page_left(&a, 0);
	ck(page_pick(&a, 3, 1, -1, -1) == 2, "page 0 has just left the panel: page 2, not page 0");
	page_left(&a, 1);
	ck(page_pick(&a, 3, 2, -1, -1) == 0, "then page 0, before page 1");
	ck(page_pick(&a, 3, 2, 0, -1) == 1, "with page 0 in flight, page 1");
	ck(page_pick(&a, 3, 2, 0, 1) == -1, "every page taken: none");
	ck(page_pick(&a, 2, 1, 0, -1) == -1, "a framebuffer of two pages: never the third");
	for (f = -1; f < 3; f++)
		for (i = -1; i < 3; i++)
			for (p = -1; p < 3; p++) {
				page = page_pick(&a, 3, f, i, p);
				if (page >= 3 || (page >= 0 && (page == f || page == i || page == p))) bad++;
			}
	ck(bad == 0, "of all 64 role mixes, never a page with a role");

	/* Timing's Smooth hands a picture over half a refresh after the last one
	 * showed (src/main.c). 24 ms is about what a copy of the Brick's page
	 * takes at the speed measured on a 480 x 640 panel */
	at = REFRESH / 2 - DRAW;
	was = torn(lowest, at, 24000, &tried);
	bad = torn(oldest, at, 24000, &tried);
	printf("pagepick: a copy of 24 ms: %d of %d torn, %d with the lowest free page\n", bad, tried, was);
	ck(bad == 0, "a copy of 24 ms beside a game at half a refresh is whole");
	ck(was > tried / 2, "with the lowest free page most of them were torn");

	/* A game keeps no place in the refresh without Smooth: every one */
	for (bad = 0, at = 0; at < REFRESH; at += STEP) {
		bad += torn(oldest, at, REFRESH - STEP, &tried);
		old += torn(lowest, at, REFRESH - STEP, &tried);
	}
	ck(bad == 0, "a copy no longer than a refresh is whole, wherever in the refresh the game draws");
	ck(old > 0, "with the lowest free page some of them were torn");

	printf("pagepick-test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
