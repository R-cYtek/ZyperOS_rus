/* SPDX-License-Identifier: GPL-3.0-only */
/* Get Lyrics' run (src/lyrrun.h) against a network that answers by script,
 * as check-mp4art's does: words found are written beside the song as its
 * .lrc; a 404 and an instrumental are songs with none, said to the caller
 * and no failure; a song that has its file already is asked about by nobody;
 * requests keep their gap, and in any minute their budget, over the end of a
 * run too; a 429 and a 503 are given the time their Retry-After says and the
 * song is asked about again, so none is lost to a server that is full now
 * and then, and one that stays full ends the run as busy; a song that gets
 * no answer is asked about again after 5, 15 and 30 s, so a slow line gets
 * its songs, and only two songs in a row with none end the run as no
 * network; a card that takes no words is said to be that; a song's job is made when its turn comes and not
 * before; and a song gone from the library since the run was listed is
 * passed over. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/lyrrun.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* What the stub network says, request by request: a status (0: nothing
 * answered), with 200 a body, and its Retry-After (0: none) */
#define ASKS 400
typedef struct { int http; const char *body; int after; } answer;
static answer   g_script[ASKS];
static int      g_nscript, g_at, g_http = 200, g_after = -1, g_nurls;
static char     g_path[1024], g_urls[ASKS][600];
static unsigned g_when[ASKS], g_now;
static const char SYNCED[] = "{\"instrumental\":false,\"plainLyrics\":\"Kettle on\\n\",\"syncedLyrics\":\"[00:08.00] Kettle on\"}";
/* ...or a slow line in the script's place: what each answer takes, SLOW_NONE
 * one that never comes, and the request's own time limit */
#define SLOW_NONE 1000000
static unsigned (*g_takes)(void);
static unsigned g_took, g_limit;

bool net_get_async_after(const char *url, const char *path, int timeout_s)
{
	g_limit = (unsigned)timeout_s * 1000;
	if (g_takes) g_took = g_takes();
	if (g_nurls < ASKS) {
		snprintf(g_urls[g_nurls], sizeof g_urls[0], "%s", url);
		g_when[g_nurls++] = g_now;
	}
	snprintf(g_path, sizeof g_path, "%s", path);
	return true;
}

int net_async_poll(void)
{
	answer a = g_at < g_nscript ? g_script[g_at] : (answer){ 0, NULL, 0 };
	FILE *f;

	if (g_takes) {
		if (g_now - g_when[g_nurls - 1] < (g_took < g_limit ? g_took : g_limit)) return 0;
		a = g_took > g_limit ? (answer){ 0, NULL, 0 } : (answer){ 200, SYNCED, 0 };
	}
	g_at++;
	g_http = a.http;
	g_after = a.after ? a.after : -1;
	if (a.http != 200) return -1;
	if ((f = fopen(g_path, "wb"))) { fputs(a.body ? a.body : "", f); fclose(f); }
	return 1;
}

int net_async_http(void) { return g_http; }
int net_async_retry_after(void) { return g_after; }
int net_async_exit(void) { return g_http ? 22 : 7; }
int net_async_ms(void) { return 0; }
void net_async_abort(void) { }

/* The line of a Pixel 2 far from its router, 2026-12-30 */
static unsigned slow_line(void)
{
	static unsigned n = 7;

	n = n * 1103515245u + 12345u;
	if ((n >> 16) % 3 == 0) return SLOW_NONE;
	n = n * 1103515245u + 12345u;
	return 11000 + (n >> 16) % 14000;
}

static char g_dir[200];

static void job(lyrrun_job *j, const char *name)
{
	memset(j, 0, sizeof *j);
	snprintf(j->song, sizeof j->song, "Music/A/B/%s.mp3", name);
	snprintf(j->title, sizeof j->title, "%s", name);
	snprintf(j->artist, sizeof j->artist, "Low Tide");
	snprintf(j->album, sizeof j->album, "First Light");
	j->seconds = 236;
	snprintf(j->lrc, sizeof j->lrc, "%s/%s.lrc", g_dir, name);
	remove(j->lrc);
}

/* The check's library: the songs a run may be over, and how many jobs were
 * made of them */
static lyrrun_job *g_lib;
static int         g_nlib, g_made;

/* A song's job when its turn comes (lyrrun_job_fn): false for one that is
 * no song of the library */
static bool job_of(const char *song, lyrrun_job *out)
{
	int i;

	for (i = 0; i < g_nlib; i++)
		if (!strcmp(g_lib[i].song, song)) {
			*out = g_lib[i];
			g_made++;
			return true;
		}
	return false;
}

/* A run over the first `n` of `j`, by their paths, as the launcher begins one */
static bool begin(lyrrun_job *j, int n, const char *reply, const char *base, const char *no_network, const char *busy)
{
	lyrrun_list l = { 0 };
	bool ok;
	int i;

	g_lib = j;
	g_nlib = n;
	g_made = 0;
	for (i = 0; i < n; i++)
		if (!lyrrun_list_add(&l, j[i].song)) return false;
	ok = lyrrun_begin(&l, job_of, reply, base, &(lyrrun_words){ no_network, busy, "card" });
	CHECK(l.n == 0 && !l.song, "the list is the caller's still after a run was begun over it");
	return ok;
}

static void script(const answer *a, int n)
{
	memcpy(g_script, a, sizeof *a * (size_t)n);
	g_nscript = n;
	g_at = g_nurls = 0;
}

/* The run to its end on a clock that goes on `step` ms a pass; the songs it
 * said have no words, joined with a comma */
static void run(lyrrun_status *st, unsigned step, char *none, size_t nn)
{
	int guard = 0;

	none[0] = '\0';
	for (;;) {
		int going = lyrrun_step(g_now);

		lyrrun_status_get(st);
		CHECK(!!st->none[0] == !!st->none_key, "a miss and its request must travel together");
		if (st->none[0]) { strncat(none, st->none, nn - strlen(none) - 1); strncat(none, ",", nn - strlen(none) - 1); }
		if (!going || ++guard > 100000) break;
		g_now += step;
	}
}

static bool file_has(const char *path, const char *want)
{
	char text[400] = "";
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(text, 1, sizeof text - 1, f);
	text[n] = '\0';
	fclose(f);
	return !strcmp(text, want);
}

int main(void)
{
	static const char PLAIN[] = "{\"instrumental\":false,\"plainLyrics\":\"Map is folded\\n\",\"syncedLyrics\":null}";
	static const char INSTR[] = "{\"instrumental\":true,\"plainLyrics\":null,\"syncedLyrics\":null}";
	lyrrun_job j[5];
	lyrrun_status st;
	char reply[260], cmd[300], none[600];
	FILE *f;

	snprintf(g_dir, sizeof g_dir, "/tmp/zyperos-lyrrun-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s'", g_dir);
	if (system(cmd)) return 2;
	snprintf(reply, sizeof reply, "%s/reply.json", g_dir);

	/* Five songs: found with times, found plain, not in LRCLIB, an
	 * instrumental, and one that has its file already */
	job(&j[0], "First Light"); job(&j[1], "Open Road"); job(&j[2], "Home Again"); job(&j[3], "Seedling"); job(&j[4], "Salt Air");
	if ((f = fopen(j[4].lrc, "wb"))) { fputs("[00:01.00] Mine\n", f); fclose(f); }
	script((answer[]){ { 200, SYNCED, 0 }, { 200, PLAIN, 0 }, { 404, NULL, 0 }, { 200, INSTR, 0 } }, 4);
	g_now = 1000;
	CHECK(begin(j, 5, reply, "http://lrclib.test/api/get", "no network", "busy"), "a run of five did not begin");
	run(&st, 50, none, sizeof none);
	CHECK(st.done == 5 && st.n == 5 && st.found == 2 && st.missing == 2 && st.failed == 0 && st.had == 1 && !st.problem[0],
	      "five songs: %d done, %d found, %d missing, %d failed, %d had, '%s'", st.done, st.found, st.missing, st.failed, st.had, st.problem);
	CHECK(file_has(j[0].lrc, "[00:08.00] Kettle on\n"), "the synced words were not written as the song's .lrc");
	CHECK(file_has(j[1].lrc, "Map is folded\n"), "the plain words were not written");
	CHECK(access(j[2].lrc, F_OK) != 0 && access(j[3].lrc, F_OK) != 0, "a song with no words got a file");
	CHECK(file_has(j[4].lrc, "[00:01.00] Mine\n"), "a song's own file was written over");
	CHECK(!strcmp(none, "Music/A/B/Home Again.mp3,Music/A/B/Seedling.mp3,"), "the songs with no words, said once each: %s", none);
	CHECK(g_nurls == 4, "%d requests for four songs to ask about", g_nurls);
	CHECK(strstr(g_urls[0], "http://lrclib.test/api/get?track_name=First%20Light&artist_name=Low%20Tide&album_name=First%20Light&duration=236"),
	      "the first request: %s", g_urls[0]);
	CHECK(g_when[1] - g_when[0] >= LR_GAP_MS && g_when[2] - g_when[1] >= LR_GAP_MS && g_when[3] - g_when[2] >= LR_GAP_MS,
	      "requests closer than their gap: %u %u %u", g_when[1] - g_when[0], g_when[2] - g_when[1], g_when[3] - g_when[2]);
	CHECK(access(reply, F_OK) != 0, "a reply was left behind");

	/* The index can arrive after the request starts. The miss belongs to
	 * the names sent, not to the tags that replaced them. */
	job(&j[0], "Open Road");
	j[0].album[0] = '\0';
	j[0].seconds = 0;
	script((answer[]){ { 404, NULL, 0 } }, 1);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	CHECK(lyrrun_step(g_now) && g_nurls == 1 && !strstr(g_urls[0], "album_name=") && !strstr(g_urls[0], "duration="),
	      "a song without tags sent an album or duration");
	{
		unsigned long long sent = lyrrun_key(&j[0]);

		snprintf(j[0].album, sizeof j[0].album, "First Light");
		CHECK(lyrrun_step(g_now), "the request did not finish");
		lyrrun_status_get(&st);
		CHECK(st.none_key == sent && sent && sent != lyrrun_key(&j[0]) && g_nurls == 1,
		      "a 404 was remembered for a different album or asked twice");
		j[0].album[0] = '\0';
		j[0].seconds = 236;
		CHECK(sent != lyrrun_key(&j[0]), "a new duration did not change the request");
	}

	/* Asked to slow down once, and not for how long: a minute, then the same
	 * song again */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 429, NULL, 0 }, { 200, SYNCED, 0 }, { 200, PLAIN, 0 } }, 3);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(st.found == 2 && st.failed == 0 && !st.problem[0] && g_nurls == 3, "a 429 once: %d found, %d requests, '%s'", st.found, g_nurls, st.problem);
	CHECK(g_when[1] - g_when[0] >= LR_BUSY_MS, "asked again %u ms after a 429", g_when[1] - g_when[0]);
	/* ...and for seven seconds: seven, and up to a third more, said on the
	 * way as long as it lasts */
	job(&j[0], "First Light");
	script((answer[]){ { 429, NULL, 7 }, { 200, SYNCED, 0 } }, 2);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	{
		unsigned most = 0, last = 0;

		while (lyrrun_step(g_now += 100)) {
			lyrrun_status_get(&st);
			if (st.wait_ms > most) most = st.wait_ms;
			last = st.wait_ms;
		}
		lyrrun_status_get(&st);
		CHECK(st.found == 1 && !st.failed && g_when[1] - g_when[0] >= 7000 && g_when[1] - g_when[0] <= 9100 + 200,
		      "asked for 7 s: again after %u ms", g_when[1] - g_when[0]);
		CHECK(most > 6000 && most <= 9100 && last == 0 && st.wait_ms == 0, "the wait said: %u ms at the most, %u at the end", most, last);
	}
	/* A server that is full, four times for one song: the song has its words,
	 * and no failure is counted. Three of them ended the run as "no network"
	 * before. A second is not said on the screen */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 503, NULL, 1 }, { 503, NULL, 1 }, { 503, NULL, 0 }, { 503, NULL, 1 }, { 200, SYNCED, 0 }, { 200, PLAIN, 0 } }, 6);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(st.found == 2 && !st.failed && !st.problem[0] && g_nurls == 6 && !none[0],
	      "a full server: %d found, %d failed, '%s'", st.found, st.failed, st.problem);
	CHECK(g_when[1] - g_when[0] >= 1000 && g_when[1] - g_when[0] < 1600 && g_when[2] - g_when[1] >= 2000 && g_when[4] - g_when[3] >= 8000,
	      "a full server asked again after %u, %u and %u ms", g_when[1] - g_when[0], g_when[2] - g_when[1], g_when[4] - g_when[3]);
	/* ...and one that stays full: the run stops and says it is busy */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	{
		answer full[LR_TRIES + 2];
		int i;

		for (i = 0; i < LR_TRIES + 2; i++) full[i] = (answer){ 503, NULL, 1 };
		script(full, LR_TRIES + 2);
	}
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(!strcmp(st.problem, "busy") && !st.found && !st.failed && g_nurls == LR_TRIES && !none[0],
	      "a server that stays full: '%s', %d requests", st.problem, g_nurls);
	/* Asked to stay away for ten minutes: the run ends at once, and one
	 * begun inside them asks for nothing */
	g_now += 200000;
	job(&j[0], "First Light");
	script((answer[]){ { 429, NULL, 600 }, { 200, SYNCED, 0 } }, 2);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(!strcmp(st.problem, "busy") && g_nurls == 1, "ten minutes: '%s', %d requests", st.problem, g_nurls);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(!strcmp(st.problem, "busy") && g_nurls == 1, "a run inside the ten minutes: '%s', %d requests", st.problem, g_nurls);
	g_now += 800000;
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(st.found == 1 && !st.problem[0] && g_nurls == 2, "after the ten minutes: %d found, '%s'", st.found, st.problem);

	/* The budget: two hundred songs that are not there, over two runs, with
	 * a request's answer there at once. No minute has more than it */
	{
		static lyrrun_job many[100];
		static answer gone[200];
		char name[20];
		int i, k, most = 0;

		g_now += 60000;
		for (i = 0; i < 200; i++) gone[i] = (answer){ 404, NULL, 0 };
		script(gone, 200);
		for (k = 0; k < 2; k++) {
			for (i = 0; i < 100; i++) { snprintf(name, sizeof name, "Song %d", i); job(&many[i], name); }
			CHECK(begin(many, 100, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
			while (lyrrun_step(g_now += 8)) { }
		}
		CHECK(g_nurls == 200, "%d requests for 200 songs", g_nurls);
		for (i = k = 0; i < g_nurls; i++) {
			while (g_when[i] - g_when[k] >= 60000) k++;
			if (i - k + 1 > most) most = i - k + 1;
		}
		CHECK(most <= LR_PER_MIN + LR_BURST && most >= LR_PER_MIN - 2, "%d requests in one minute, the budget is %d", most, LR_PER_MIN);
		CHECK(g_when[1] - g_when[0] < 60000 / LR_PER_MIN, "the first requests are held back: %u ms", g_when[1] - g_when[0]);
	}

	/* No answer: the same song again after 5, 15 and 30 s, and an answer
	 * then is as good as any */
	job(&j[0], "A"); job(&j[1], "B");
	script((answer[]){ { 0, NULL, 0 }, { 0, NULL, 0 }, { 0, NULL, 0 }, { 200, SYNCED, 0 }, { 0, NULL, 0 }, { 200, PLAIN, 0 } }, 6);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(!st.problem[0] && st.found == 2 && !st.failed && g_nurls == 6 && !strcmp(g_urls[0], g_urls[3]),
	      "three with no answer, then words: '%s', %d found, %d requests", st.problem, st.found, g_nurls);
	CHECK(g_when[1] - g_when[0] >= 5000 && g_when[1] - g_when[0] < 6000 && g_when[2] - g_when[1] >= 15000 &&
	      g_when[2] - g_when[1] < 16000 && g_when[3] - g_when[2] >= 30000 && g_when[3] - g_when[2] < 31000 &&
	      g_when[5] - g_when[4] < 6000, "asked again after %u, %u and %u ms, and after an answer %u",
	      g_when[1] - g_when[0], g_when[2] - g_when[1], g_when[3] - g_when[2], g_when[5] - g_when[4]);
	/* A song that never gets one has failed, and those behind it have their
	 * turn */
	job(&j[0], "A"); job(&j[1], "B");
	script((answer[]){ { 0, NULL, 0 }, { 0, NULL, 0 }, { 0, NULL, 0 }, { 0, NULL, 0 }, { 200, SYNCED, 0 } }, 5);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 100, none, sizeof none);
	CHECK(!st.problem[0] && st.found == 1 && st.failed == 1 && !none[0], "a song LRCLIB is too slow over: '%s', %d found, %d failed",
	      st.problem, st.found, st.failed);
	/* A second one in a row, or the only one there is: the network has gone */
	{
		answer gone[LR_SILENT + 1];
		int i;

		for (i = 0; i < LR_SILENT + 1; i++) gone[i] = (answer){ 0, NULL, 0 };
		job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
		script(gone, LR_SILENT + 1);
		CHECK(begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
		run(&st, 100, none, sizeof none);
		CHECK(!strcmp(st.problem, "no network") && st.failed == 2 && st.done == 2 && g_nurls == LR_SILENT && !none[0],
		      "no network: '%s', %d failed, %d requests", st.problem, st.failed, g_nurls);
		script(gone, LR_SILENT + 1);
		CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
		run(&st, 100, none, sizeof none);
		CHECK(!strcmp(st.problem, "no network") && st.failed == 1 && g_nurls == LR_ASKS, "no network for one song: '%s'", st.problem);
	}
	/* A slow line: 11 to 25 s for an answer, one request in three gets none,
	 * fifty songs. A limit of 20 s and three in a row left it after five */
	{
		static lyrrun_job many[50];
		char name[20];
		int i, k, got = 0, ended = 0;

		g_takes = slow_line;
		for (k = 0; k < 40; k++) {
			for (i = 0; i < 50; i++) { snprintf(name, sizeof name, "Song %d", i); job(&many[i], name); }
			script((answer[]){ { 0, NULL, 0 } }, 0);
			CHECK(begin(many, 50, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
			run(&st, 100, none, sizeof none);
			CHECK(!none[0], "a slow line's song remembered as one with no words: %s", none);
			got += st.found;
			ended += st.problem[0] != 0;
		}
		g_takes = NULL;
		CHECK(got >= 40 * 48 && ended <= 1, "a slow line: %d songs of 2000, %d runs of 40 ended early", got, ended);
	}
	/* Three pages in a row that are none of LRCLIB's: a network that does not
	 * reach it */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C"); job(&j[3], "D");
	script((answer[]){ { 200, "<html>1</html>", 0 }, { 200, "<html>2</html>", 0 }, { 200, "<html>3</html>", 0 }, { 200, SYNCED, 0 } }, 4);
	CHECK(begin(j, 4, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "no network") && st.failed == LR_ODD && g_nurls == LR_ODD && !none[0], "a hotspot's own page: '%s'", st.problem);
	/* Three answers that refuse are three songs' failures, on a network that
	 * is well */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C"); job(&j[3], "D");
	script((answer[]){ { 500, NULL, 0 }, { 400, NULL, 0 }, { 500, NULL, 0 }, { 200, SYNCED, 0 } }, 4);
	CHECK(begin(j, 4, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!st.problem[0] && st.failed == 3 && st.found == 1 && !none[0], "three refusals: '%s', %d failed, %d found", st.problem, st.failed, st.found);
	/* Ten of them end the run as busy */
	{
		static lyrrun_job many[LR_REFUSED + 2];
		answer no[LR_REFUSED + 2];
		char name[20];
		int i;

		for (i = 0; i < LR_REFUSED + 2; i++) { snprintf(name, sizeof name, "Song %d", i); job(&many[i], name); no[i] = (answer){ 403, NULL, 0 }; }
		script(no, LR_REFUSED + 2);
		CHECK(begin(many, LR_REFUSED + 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
		run(&st, 500, none, sizeof none);
		CHECK(!strcmp(st.problem, "busy") && g_nurls == LR_REFUSED && !none[0], "refused every time: '%s' after %d", st.problem, g_nurls);
	}
	/* Words that cannot be written: the card's fault, and said so */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C"); job(&j[3], "D");
	{
		int i;

		for (i = 0; i < 4; i++) snprintf(j[i].lrc, sizeof j[i].lrc, "%s/no such folder/%d.lrc", g_dir, i);
	}
	script((answer[]){ { 200, SYNCED, 0 }, { 200, SYNCED, 0 }, { 200, SYNCED, 0 }, { 200, SYNCED, 0 } }, 4);
	CHECK(begin(j, 4, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "card") && st.failed == 3 && g_nurls == 3 && !none[0], "a card that takes nothing: '%s', %d failed", st.problem, st.failed);
	/* A failure between answers is one failure, and the run goes on */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 500, NULL, 0 }, { 404, NULL, 0 }, { 200, SYNCED, 0 } }, 3);
	CHECK(begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!st.problem[0] && st.failed == 1 && st.missing == 1 && st.found == 1, "one failure in three: %d %d %d", st.failed, st.missing, st.found);
	/* A reply that is none of LRCLIB's (a network's own page) is no answer: a failure,
	 * and the song is not said to have no words */
	job(&j[0], "A"); job(&j[1], "B");
	script((answer[]){ { 200, "<html>Sign in to this network</html>", 0 }, { 200, SYNCED, 0 } }, 2);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(st.failed == 1 && st.found == 1 && st.missing == 0 && !none[0] && access(j[0].lrc, F_OK) != 0,
	      "another page for a reply: %d failed, %d missing, said none: '%s'", st.failed, st.missing, none);
	/* A song with no artist is asked about by nobody */
	job(&j[0], "A");
	j[0].artist[0] = '\0';
	script((answer[]){ { 200, SYNCED, 0 } }, 1);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(g_nurls == 0 && st.missing == 1 && st.done == 1, "a song with no artist: %d requests", g_nurls);
	CHECK(!begin(j, 0, reply, "x", "", ""), "a run of no songs began");
	lyrrun_cancel();

	/* A job is made when its song's turn comes, one at a time: none as the
	 * run begins, and none for a song the run was stopped before */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 200, SYNCED, 0 }, { 200, PLAIN, 0 }, { 200, SYNCED, 0 } }, 3);
	CHECK(begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy") && g_made == 0, "%d jobs made as the run began", g_made);
	lyrrun_step(g_now);
	CHECK(g_made == 1, "%d jobs made at the first song's turn", g_made);
	while (lyrrun_step(g_now += 500)) {
		lyrrun_status_get(&st);
		if (st.done >= 2) break;
	}
	CHECK(g_made == 2, "%d jobs made with two songs done", g_made);
	lyrrun_cancel();
	lyrrun_status_get(&st);
	CHECK(g_made == 2 && access(j[2].lrc, F_OK) != 0, "a job made, or words written, for a song after the run was stopped");
	/* A song gone from the library since the run was listed is passed over:
	 * asked about by nobody, and no failure */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 200, SYNCED, 0 }, { 200, PLAIN, 0 } }, 2);
	{
		lyrrun_list l = { 0 };

		g_lib = j;
		g_nlib = 3;
		g_made = 0;
		CHECK(lyrrun_list_add(&l, j[0].song) && lyrrun_list_add(&l, "Music/A/B/Gone.mp3") && lyrrun_list_add(&l, j[2].song) && l.n == 3,
		      "a list of three");
		CHECK(lyrrun_begin(&l, job_of, reply, "http://lrclib.test/api/get", &(lyrrun_words){ "no network", "busy", "card" }), "begin");
	}
	run(&st, 500, none, sizeof none);
	CHECK(st.done == 3 && st.n == 3 && st.found == 2 && !st.missing && !st.failed && !st.had && !st.problem[0] && g_nurls == 2 && !none[0],
	      "a song gone from the library: %d done, %d found, %d missing, %d failed, %d requests", st.done, st.found, st.missing, st.failed, g_nurls);
	{
		lyrrun_list l = { 0 };

		CHECK(lyrrun_list_add(&l, j[0].song) && !lyrrun_begin(&l, NULL, reply, "x", &(lyrrun_words){ "", "", "" }) && l.n == 0 && !l.song,
		      "a run with nobody to make its jobs began, or kept no hold of its list");
		lyrrun_list_free(&l);
	}

	/* An exact studio match and a live performance stay separate.
	 * Each changed request is a different miss, and no reply for the
	 * studio version supplies words for the live one. */
	{
		const char *base = "http://lrclib.test/api/get";
		const char *exact = "http://lrclib.test/api/get?track_name=North%20Road&artist_name=Paper%20Sky&album_name=Harbor&duration=236";
		const char *live = "http://lrclib.test/api/get?track_name=North%20Road%20-%20Live&artist_name=Paper%20Sky&album_name=Harbor%20Live&duration=347";
		lyrrun_job pair[2];
		unsigned long long studio_key;
		job(&pair[0], "Studio");
		job(&pair[1], "Stage");
		strcpy(pair[0].title, "North Road");
		strcpy(pair[1].title, "North Road - Live");
		strcpy(pair[0].artist, "Paper Sky");
		strcpy(pair[1].artist, "Paper Sky");
		strcpy(pair[0].album, "Harbor");
		strcpy(pair[1].album, "Harbor Live");
		pair[1].seconds = 347;
		studio_key = lyrrun_key(&pair[0]);
		CHECK(studio_key != lyrrun_key(&pair[1]), "one miss key for two performances");
		script((answer[]){ { 200, SYNCED, 0 }, { 503, NULL, 3 }, { 404, NULL, 0 } }, 3);
		g_now += 900000;
		CHECK(begin(pair, 2, reply, base, "no network", "busy"), "studio and live begin");
		run(&st, 100, none, sizeof none);
		CHECK(g_nurls == 3 && !strcmp(g_urls[0], exact) && !strcmp(g_urls[1], live) && !strcmp(g_urls[2], live),
		      "wrong performance, changed retry, or extra fallback");
		CHECK(g_when[1] - g_when[0] >= LR_GAP_MS && g_when[2] - g_when[1] >= 3000, "retry budget");
		CHECK(st.done == 2 && st.found == 1 && st.missing == 1 && !st.failed &&
		      !strcmp(none, "Music/A/B/Stage.mp3,"), "the live miss must stand alone");
		CHECK(file_has(pair[0].lrc, "[00:08.00] Kettle on\n") && access(pair[1].lrc, F_OK) != 0,
		      "studio and live files mixed");

		static const char *const query[] = {
			"track_name=North%20Road%20-%20Live&artist_name=Paper%20Sky&album_name=Harbor&duration=236",
			"track_name=North%20Road&artist_name=Paper%20Sky%20Trio&album_name=Harbor&duration=236",
			"track_name=North%20Road&artist_name=Paper%20Sky&album_name=Paper%20Sky%20-%20Harbor&duration=236",
			"track_name=North%20Road&artist_name=Paper%20Sky&album_name=Harbor&duration=347",
			"track_name=North%20Road&artist_name=Paper%20Sky&duration=236",
			"track_name=North%20Road&artist_name=Paper%20Sky&album_name=Harbor",
		};
		for (int i = 0; i < 6; i++) {
			lyrrun_job changed = pair[0];
			char want[512];
			strcpy(changed.song, pair[1].song);
			strcpy(changed.lrc, pair[1].lrc);
			switch (i) {
			case 0: strcpy(changed.title, pair[1].title); break;
			case 1: strcpy(changed.artist, "Paper Sky Trio"); break;
			case 2: strcpy(changed.album, "Paper Sky - Harbor"); break;
			case 3: changed.seconds = 347; break;
			case 4: changed.album[0] = 0; break;
			case 5: changed.seconds = 0; break;
			}
			snprintf(want, sizeof want, "%s?%s", base, query[i]);
			script((answer[]){ { 404, NULL, 0 } }, 1);
			CHECK(begin(&changed, 1, reply, base, "no network", "busy"), "single-field change %d", i);
			for (int pass = 0; pass < 1400; pass++) {
				g_now += 100;
				lyrrun_step(g_now);
				lyrrun_status_get(&st);
				if (st.done || st.problem[0] || g_nurls >= 2) break;
			}
			CHECK(st.missing == 1 && st.none_key == lyrrun_key(&changed) && st.none_key != studio_key &&
			      g_nurls == 1 && !strcmp(g_urls[0], want), "single-field query or miss key %d", i);
			lyrrun_cancel();
		}

		/* A positive live answer after the miss. Another show uses the
		 * same title, artist and duration. Only the album distinguishes it. */
		lyrrun_job shows[2] = { pair[1], pair[1] };
		const char *other = "http://lrclib.test/api/get?track_name=North%20Road%20-%20Live&artist_name=Paper%20Sky&album_name=Pier%20Live&duration=347";
		strcpy(shows[1].album, "Pier Live");
		strcpy(shows[1].song, "Music/A/B/Pier.mp3");
		snprintf(shows[1].lrc, sizeof shows[1].lrc, "%s/Pier.lrc", g_dir);
		CHECK(lyrrun_key(&shows[0]) != lyrrun_key(&shows[1]), "two shows share a miss key");
		script((answer[]){ { 200, "{\"syncedLyrics\":\"[00:19.00] At the harbor\"}", 0 }, { 404, NULL, 0 } }, 2);
		g_now += 900000;
		CHECK(begin(shows, 2, reply, base, "no network", "busy"), "two concerts begin");
		run(&st, 100, none, sizeof none);
		CHECK(g_nurls == 2 && !strcmp(g_urls[0], live) && !strcmp(g_urls[1], other) &&
		      g_when[1] - g_when[0] >= LR_GAP_MS, "changed show or fallback");
		CHECK(st.done == 2 && st.found == 1 && st.missing == 1 && !st.failed &&
		      !strcmp(none, "Music/A/B/Pier.mp3,"), "wrong concert missed");
		CHECK(file_has(pair[0].lrc, "[00:08.00] Kettle on\n") &&
		      file_has(shows[0].lrc, "[00:19.00] At the harbor\n") && access(shows[1].lrc, F_OK) != 0,
		      "studio and concert results crossed");
	}

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "lyrrun-check: %d failed\n", fails); return 1; }
	printf("lyrrun-check: words written as the song's .lrc, a 404 and an instrumental said and no failure, a song's own "
	       "file left alone, the gap and the budget kept, a 429 and a 503 waited for as long as they say, a slow line's "
	       "songs got and only no answer again and again no network, a job made at its song's turn, "
	       "a song gone from the library passed over\n");
	return 0;
}
