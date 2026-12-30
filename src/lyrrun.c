/* SPDX-License-Identifier: GPL-3.0-only */
/* See lyrrun.h. */
#include "lyrrun.h"

#include "atomic.h"
#include "fileio.h"
#include "lyrfetch.h"
#include "net.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { S_NEXT, S_ASK, S_DONE };

static lyrrun_list   g_list;
static lyrrun_job_fn g_job_fn;
static lyrrun_job    g_job;               /* of the song whose turn it is, once g_have */
static bool          g_have;
static int           g_i, g_state = S_DONE;
static int           g_tries;             /* a busy server's answers about this song */
static int           g_asks;              /* requests about this song that got no answer */
static int           g_silent, g_refused, g_unkept, g_odd;   /* in a row: no answer; refused; not written; not LRCLIB's */
static bool          g_asked;
static unsigned      g_last_ms;
static char          g_reply[LIB_PATH], g_base[160], g_no_network[96], g_busy[96], g_card[96];
static lyrrun_status g_st;

/* Kept from one run to the next, since LRCLIB counts an address and not a
 * run. The time given, from `g_held_at` for `g_held_ms` (0 none); and the
 * budget as one moment: when all of it will be there again. */
static unsigned g_held_at, g_held_ms;
static bool     g_held_line;              /* the network's, not LRCLIB's: over with its run */
static unsigned g_full_at, g_each = 60000 / LR_PER_MIN;
static bool     g_spent;

static void say(const char *fmt, ...)
{
#ifdef LYRRUN_QUIET
	(void)fmt;
#else
	va_list ap;

	va_start(ap, fmt);
	fprintf(stderr, "lyrics: song %d of %d: ", g_i + 1, g_st.n);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
#endif
}

bool lyrrun_list_add(lyrrun_list *l, const char *song)
{
	if (l->n == l->cap) {
		int more = l->cap ? l->cap * 2 : 256;
		char **bigger = realloc(l->song, (size_t)more * sizeof *bigger);

		if (!bigger) return false;
		l->song = bigger;
		l->cap = more;
	}
	if (!(l->song[l->n] = strdup(song))) return false;
	l->n++;
	return true;
}

void lyrrun_list_free(lyrrun_list *l)
{
	int i;

	for (i = 0; i < l->n; i++) free(l->song[i]);
	free(l->song);
	memset(l, 0, sizeof *l);
}

static void finish(void)
{
	lyrrun_list_free(&g_list);
	g_have = false;
	g_st.wait_ms = 0;
	g_state = S_DONE;
}

/* The run ends before its last song, and says why */
static void stop(const char *why)
{
	snprintf(g_st.problem, sizeof g_st.problem, "%s", why);
	finish();
}

/* Nothing is asked for `ms` */
static void hold(unsigned now, unsigned ms)
{
	g_held_at = now;
	g_held_ms = ms;
	g_held_line = false;
}

/* What is left of the time given; 0 when it is over */
static unsigned held(unsigned now)
{
	if (g_held_ms && now - g_held_at < g_held_ms) return g_held_ms - (now - g_held_at);
	g_held_ms = 0;
	return 0;
}

/* Whether the budget has a request in it now */
static bool budget(unsigned now)
{
	const int away = g_spent ? (int)(g_full_at - now) : 0;

	/* All of it there again, or a moment so far off that the clock went
	 * round since */
	if (away <= 0 || away > LR_EACH_MAX_MS * LR_BURST) { g_spent = false; return true; }
	return away <= (int)g_each * (LR_BURST - 1);
}

static void spend(unsigned now)
{
	g_full_at = (g_spent ? g_full_at : now) + g_each;
	g_spent = true;
}

bool lyrrun_begin(lyrrun_list *l, lyrrun_job_fn job, const char *reply, const char *base,
                  const lyrrun_words *words)
{
	lyrrun_cancel();
	memset(&g_st, 0, sizeof g_st);
	if (l->n <= 0 || !job) { lyrrun_list_free(l); return false; }
	g_list = *l;
	memset(l, 0, sizeof *l);
	g_job_fn = job;
	g_have = false;
	g_st.n = g_list.n;
	g_i = g_tries = g_asks = 0;
	g_silent = g_refused = g_unkept = g_odd = 0;
	if (g_held_line) g_held_ms = 0;
	g_asked = false;
	g_each = 60000 / LR_PER_MIN;
	g_state = S_NEXT;
	snprintf(g_reply, sizeof g_reply, "%s", reply);
	snprintf(g_base, sizeof g_base, "%s", base);
	snprintf(g_no_network, sizeof g_no_network, "%s", words->no_network);
	snprintf(g_busy, sizeof g_busy, "%s", words->busy);
	snprintf(g_card, sizeof g_card, "%s", words->card);
	return true;
}

/* On to the next song, counting this one as `outcome` said */
static void next(int *outcome)
{
	if (outcome) (*outcome)++;
	g_i++;
	g_have = false;
	g_st.done = g_i;
	g_tries = g_asks = 0;
	g_state = S_NEXT;
}

/* LRCLIB answered: whatever came before it in a row is over */
static void settled(int *outcome)
{
	g_silent = g_refused = g_unkept = g_odd = 0;
	next(outcome);
}

/* Something answered, and the song has no words for it: failed. `most` in a
 * row, counted in `row`, end the run, which says `why`. */
static void failed(int *row, int most, const char *why)
{
	const int n = *row + 1;

	settled(&g_st.failed);
	*row = n;
	if (n >= most) stop(why);
}

/* Nothing answered. The same song again when the line has had time to come
 * back, and on to the next when it had its turns (lyrrun.h). */
static void silent(unsigned now)
{
	static const unsigned AGAIN[] = { 5000, 15000, 30000 };
	const unsigned ms = AGAIN[g_silent < 2 ? g_silent : 2];
	bool over = false;

	g_refused = g_unkept = g_odd = 0;
	g_silent++;
	g_state = S_NEXT;
	if (++g_asks >= LR_ASKS) {
		next(&g_st.failed);
		/* The last one, and nothing answered in the whole run */
		over = g_i >= g_st.n && !g_st.found && !g_st.missing;
	}
	if (over || g_silent >= LR_SILENT) { stop(g_no_network); return; }
	hold(now, ms);
	g_held_line = true;
}

/* LRCLIB asks for time: as long as it says, and twice as long each time it
 * says so again; up to a third more, as it asks, so that many handhelds told
 * at one moment do not all come back at one moment. The song keeps its turn. */
static void busy(unsigned now, int http)
{
	const int after = net_async_retry_after();
	unsigned ms = after >= 0 ? (unsigned)after * 1000 : http == 429 ? LR_BUSY_MS : 0;
	const unsigned least = 1000u << g_tries;

	if (ms < least) ms = least;
	ms += (now * 2654435761u >> 8) % (ms * 3 / 10 + 1);
	g_asks = g_silent = g_refused = g_unkept = g_odd = 0;
	hold(now, ms);
	if (http == 429) {
		/* The budget was too large: a smaller one, with one request in it
		 * when the time is over */
		if ((g_each = g_each * 4 / 3) > LR_EACH_MAX_MS) g_each = LR_EACH_MAX_MS;
		g_full_at = now + ms + g_each * (LR_BURST - 1);
		g_spent = true;
	}
	g_state = S_NEXT;
	if (++g_tries >= LR_TRIES || ms > LR_WAIT_MAX_MS) {
		say("HTTP %d, Retry-After %d; the run ends", http, after);
		stop(g_busy);
	} else {
		say("HTTP %d, Retry-After %d; asked again in %u ms", http, after, ms);
	}
}

/* The words into the song's .lrc, whole or not at all */
static bool keep(const char *file, const char *words)
{
	FILE *f = atomic_open(file, 0644);
	size_t len = strlen(words);

	if (!f) return false;
	if (fwrite(words, 1, len, f) != len) { atomic_abort(f, file); return false; }
	if (len && words[len - 1] != '\n') fputc('\n', f);
	return atomic_commit(f, file);
}

unsigned long long lyrrun_key(const lyrrun_job *j)
{
	const char *fields[] = { j->title, j->artist, j->album };
	unsigned long long h = 14695981039346656037ULL;
	int i;

	/* FNV-1a, including each field's end. Lengths outside LRCLIB's range
	 * are left out of the request (lf_url). */
	for (i = 0; i < 3; i++) {
		const unsigned char *p = (const unsigned char *)fields[i];

		do h = (h ^ *p) * 1099511628211ULL; while (*p++);
	}
	if (j->seconds >= 1 && j->seconds <= 3600) h ^= (unsigned)j->seconds;
	return h ? h : 1;
}

static void missing(const lyrrun_job *j)
{
	snprintf(g_st.none, sizeof g_st.none, "%s", j->song);
	g_st.none_key = lyrrun_key(j);
	settled(&g_st.missing);
}

int lyrrun_step(unsigned now)
{
	lyrrun_job *j;
	char url[2400], *body, *words;
	struct stat st;
	size_t len;
	lf_kind kind;
	unsigned left;
	int r, http;

	g_st.none[0] = '\0';
	g_st.none_key = 0;
	g_st.landed = false;
	if (g_state == S_DONE) return 0;
	if (g_i >= g_list.n) { finish(); return 0; }
	/* The song's job, now that its turn has come. No song of the library
	 * any more: on to the next, counted as done and as nothing else */
	if (!g_have) {
		if (!g_job_fn(g_list.song[g_i], &g_job)) { next(NULL); return g_state != S_DONE; }
		g_have = true;
	}
	j = &g_job;
	snprintf(g_st.now, sizeof g_st.now, "%s - %s", j->title, j->artist);
	switch (g_state) {
	case S_NEXT:
		/* Its words came since the run was listed (copied on, or got by
		 * an earlier run that was stopped): nothing to ask */
		if (stat(j->lrc, &st) == 0 && st.st_size > 0) { next(&g_st.had); return g_state != S_DONE; }
		if ((left = held(now))) {
			/* More than a run waits for: it was told so by the run before */
			if (left > LR_WAIT_MAX_MS) { stop(g_busy); return 0; }
			g_st.wait_ms = g_held_ms >= LR_SAY_MS ? left : 0;
			return 1;
		}
		g_st.wait_ms = 0;
		if ((g_asked && now - g_last_ms < LR_GAP_MS) || !budget(now)) return 1;
		if (!lf_url(g_base, j->title, j->artist, j->album, j->seconds, url, sizeof url)) {
			next(&g_st.missing);
			return g_state != S_DONE;
		}
		if (!net_get_async_after(url, g_reply, LR_ASK_S)) { say("no request could be started"); silent(now); return g_state != S_DONE; }
		spend(now);
		g_last_ms = now;
		g_asked = true;
		g_state = S_ASK;
		return 1;
	case S_ASK:
		if ((r = net_async_poll()) == 0) return 1;
		if (r < 0) {
			http = net_async_http();
			if (http == 404) {
				/* LRCLIB does not have the song: no failure, and remembered */
				missing(j);
				return g_state != S_DONE;
			}
			if (http == 429 || http == 503) {
				busy(now, http);
			} else if (http >= 400) {
				say("HTTP %d, %d ms", http, net_async_ms());
				failed(&g_refused, LR_REFUSED, g_busy);
			} else {
				say("no answer (HTTP %d, curl %d), %d ms", http, net_async_exit(), net_async_ms());
				silent(now);
			}
			return g_state != S_DONE;
		}
		body = file_read(g_reply, 1024L * 1024 + 1, &len);
		remove(g_reply);
		if (!body) { say("the reply could not be read"); failed(&g_odd, LR_ODD, g_no_network); return g_state != S_DONE; }
		kind = lf_words(body, len, &words);
		free(body);
		if (kind == LF_SYNCED || kind == LF_PLAIN) {
			if (keep(j->lrc, words)) {
				g_st.landed = true;
				settled(&g_st.found);
			} else {
				say("its words could not be written: %s", strerror(errno));
				failed(&g_unkept, 3, g_card);
			}
			free(words);
		} else if (kind == LF_BAD) {
			/* No answer about the song: asked about again at the next run */
			say("a reply that is not LRCLIB's, %d ms", net_async_ms());
			failed(&g_odd, LR_ODD, g_no_network);
		} else {
			missing(j);
		}
		return g_state != S_DONE;
	}
	return 1;
}

void lyrrun_status_get(lyrrun_status *st)
{
	*st = g_st;
}

void lyrrun_cancel(void)
{
	if (g_state == S_ASK) net_async_abort();
	if (g_reply[0]) remove(g_reply);
	finish();
}
