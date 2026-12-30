/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SCRAPER_SCREEN_H
#define ZYPEROS_SCRAPER_SCREEN_H

/* MENU > Scraper (DESIGN.md 11.19): one page - its plan, its run and what
 * it found, its questions and settings, a test of it on a host and its
 * --scraper-page shot - and the ScreenScraper and Video Snaps pages it
 * opens. The screens are src/scraper_screen.c; the run is src/artscrape.c. */
#include "app.h"
#include "panel.h"

/* What main.c uses of it; each is described where it is defined */
extern int shot_scraper_page, shot_scraper_page_t;
extern int g_scp_names;
void scraper_page_shot(app *a);
menu_result ss_page(app *a);
menu_result snaps_screen(app *a);

/* --rows-report: Video Snaps' rows (menu_rows_print) */
void snaps_rows_report(app *a);
/* A run that ended behind the screens (src/dlq.h): the shelves take its
 * names, covers and snaps, on the shelf's own pass */
void scraper_after_run(app *a);

/* For the Downloads page (src/dl_screen.h): the kinds a run gets, and what
 * the page's plan counts with them in - covers to look for, videos to get,
 * names to look up, the room and the time it takes (the page's own
 * estimates), the systems whose switch is on, and whether it can run
 * (a network, the room). scraper_run starts the page's run with them, as
 * its A does; false when there is nothing to fetch, no network or no room. */
typedef struct { bool covers, videos, names; } scraper_kinds;
typedef struct {
	int covers, videos, names, looks;
	int cov_systems, vid_systems;
	double bytes, secs;
	bool net, ss_in, fits;
} scraper_counts;
void scraper_plan_of(app *a, scraper_kinds k, scraper_counts *out);
bool scraper_run(app *a, scraper_kinds k);
/* One system's count, as the page counts it (a's i-th system; false for a
 * system with no games to count): its games, covers missing and the ones a
 * run looks for, video snaps to get by Videos For, names to look up and
 * names it has, what its videos take on the card, and its switches. Each
 * from the games and the rules of the run that would get it: the system
 * card's files, the covers of a shelf a run has a source for, the videos and
 * names of a system ScreenScraper knows. A directory read or two and a look
 * at the library's titles: Downloads resumes within the folder, after
 * scraper_count_begin. `box_art` counts the covers whatever the switch. */
#include "artscrape.h"
#include "snaps.h"
typedef struct {
	int  games, miss, names, named, nvideos, ncovers;
	int  look;                               /* of `miss`, the ones a run looks for */
	int  vneed[SNAPS_FOR_COUNT], both[SNAPS_FOR_COUNT];
	unsigned long long vroom, cover_bytes;   /* cover_bytes: ncovers' bytes, a sample */
	bool cov, vid, ss_named;
} scraper_sys_count;
/* The folder listing belongs to the count. Only the listing reads the card,
 * the covers it lacks and the media it has (esmedia.h's es_take, NULL with
 * no memory); the page takes one game per step from it and the shelf.
 * `go_on` (NULL: always) is asked between two folders, and a listing it ends
 * has a part of its answers: free it, and count nothing from it. */
typedef struct {
	const struct es_index *es;
	char **mp4, **png;
	int nmp4, npng, ncov, miss, at;
	unsigned long long vroom, cover_bytes;
	db_titles titles, misses;
	bool named, known, details;
} scraper_part;
bool scraper_takes(const app *a, int sys, const game_entry *g, int card);
void scraper_part_list(scraper_part *p, const char *root, const char *folder, const char *exts,
                       const struct dl_apart *apart, bool (*go_on)(void));
bool scraper_part_next(scraper_part *p, app *a, int i, int card, const char *folder,
                       bool ss_in, long long now, scraper_sys_count *s);
void scraper_part_free(scraper_part *p);
/* The videos of every folder a system's shelf shows on the system card
 * (src/library.h), `folder` its own: their bytes, `del` deleting them */
unsigned long long snaps_shelf_bytes(const char *folder, bool del);
void scraper_count_begin(void);
bool scraper_count_sys(app *a, int i, bool box_art, bool ss_in, long long now, scraper_sys_count *out);
/* The run on `cfg`'s systems (`only` a console's folder, or NULL), with the
 * kinds `k`; `covers` the covers it looks for (the corner's ring);
 * `names_rule` which systems get names (NULL: the covers' switch). False
 * when it could not start. What the last run did, as it ended; the covers
 * the running one looks for. */
bool scraper_start_run(app *a, scraper_kinds k, const systems_cfg *cfg, const char *only, int covers,
                       bool (*names_rule)(const char *folder));
void scraper_last(art_progress *out);
int  scraper_run_total(void);
/* Names and Details (Settings): the same switch as the page's */
bool scraper_names_on(void);
void scraper_names_set(bool on);
/* A time as the page says one: "12 min", "1 h 20 min" */
void scraper_time_text(double secs, char *out, size_t n);

#endif
