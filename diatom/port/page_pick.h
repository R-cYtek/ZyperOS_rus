/* The framebuffer page the next picture is drawn into (port/brick.c), from
 * the roles the flip mailbox's pages hold: front, on the panel; inflight,
 * being panned to; pending, published and waiting. Of the pages with no role,
 * the one that left the panel the longest ago; -1 with none.
 *
 * Another program reads the page on the panel: a recording of the whole
 * screen and Share Screen copy it out of memory that is slow to read
 * (src/zycap/fb/fbdev.c), and that copy goes on after the next flip. With the
 * lowest free page, two of the three pages were in use, and the page being
 * copied was drawn over right after it left the panel: a seam across the
 * copy, half one picture and half another. The oldest one stays whole for a
 * refresh more. Checked by test/pagepick_test.c. */
#ifndef DIATOM_PAGE_PICK_H
#define DIATOM_PAGE_PICK_H

#include <stdint.h>

/* When each page left the panel, counted in flips; 0 is never */
typedef struct {
	uint64_t flips;
	uint64_t left[3];
} page_ages;

static inline void page_left(page_ages *a, int page)
{
	if (page >= 0 && page < 3) a->left[page] = ++a->flips;
}

static inline int page_pick(const page_ages *a, int pages, int front, int inflight, int pending)
{
	int i, best = -1;

	for (i = 0; i < pages && i < 3; i++) {
		if (i == front || i == inflight || i == pending) continue;
		if (best < 0 || a->left[i] < a->left[best]) best = i;
	}
	return best;
}

#endif
