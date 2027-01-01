/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDPLAYER_H
#define ZYPEROS_VIDPLAYER_H

/* After src/mp4d/vid.c and src/mp4d/mp4d.c in a check that has the daemon's
 * own player and picture threads in it: a stand-in output that plays at the
 * film's pace, nothing for what the check does not look at, and send_cmd. */
#include <stdatomic.h>

/* What the check does as the first sound since begin() comes, before it is
 * counted; false ends that write */
#ifndef FIRST_SOUND
#define FIRST_SOUND() true
#endif

/* ---- the output: it plays what it is given, at 48 kHz ---------------------- */

static atomic_int g_given;                 /* writes since begin() */
static uint32_t g_was, g_at_first;         /* the pictures before it, and at its first sound */
static double g_asked, g_began, g_plays_to;
static pthread_mutex_t o_mu = PTHREAD_MUTEX_INITIALIZER;

static long left(void)
{
	double d;

	pthread_mutex_lock(&o_mu);
	d = g_plays_to - mono();
	pthread_mutex_unlock(&o_mu);
	return d > 0 ? (long)(d * DEC_RATE) : 0;
}
bool pcm_write(const int16_t *f, int n)
{
	(void)f;
	if (!atomic_load(&g_given)) {
		g_at_first = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
		g_began = mono();
		if (!FIRST_SOUND()) return false;
	}
	atomic_fetch_add(&g_given, 1);
	pthread_mutex_lock(&o_mu);
	if (g_plays_to < mono()) g_plays_to = mono();
	g_plays_to += (double)n / DEC_RATE;
	pthread_mutex_unlock(&o_mu);
	while (left() > DEC_RATE / 5) usleep(2000);
	return true;
}
long pcm_queued(void) { return left(); }
void pcm_rest(void) {}
bool pcm_lost(void) { return false; }
bool pcm_boost(int db) { (void)db; return false; }
void pcm_drop(void) { pthread_mutex_lock(&o_mu); g_plays_to = 0; pthread_mutex_unlock(&o_mu); }
long pcm_ahead(void) { return 0; }
bool pcm_open(const char *device) { (void)device; return true; }
void pcm_close(void) {}
const char *pcm_error(void) { return ""; }
bool pcm_is_open(void) { return true; }
bool pcm_busy(void) { return false; }
void pcm_note(const char *fmt, ...) { (void)fmt; }
void pcm_trail_dump(int fd) { (void)fd; }
long pcm_in_write_ms(void) { return 0; }

bool snap_init(void) { return true; }
void snap_quit(void) {}
void snap_play(const char *path, int vol, bool hold, unsigned request) { (void)path; (void)vol; (void)hold; (void)request; }
void bands_feed(const int16_t *f, int n, long q) { (void)f; (void)n; (void)q; }
void bands_drop(void) {}
bool bands_now(uint8_t out[BANDS_N]) { (void)out; return false; }
int cover_extract(const char *p, const char *b, char *out, size_t n) { (void)p; (void)b; (void)out; (void)n; return 0; }
int tags_folder_artist(const char *dir, char *out, size_t n) { (void)dir; (void)out; (void)n; return 0; }
double tags_folder_length(const char *dir) { (void)dir; return 0; }
int tags_lyrics_to(const char *path, const char *file) { (void)path; (void)file; return 0; }
void index_start(const char *card, unsigned asker, void (*w)(void)) { (void)card; (void)asker; (void)w; }
void index_stop(void) {}
bool index_take(index_status *st_, bool all) { (void)st_; (void)all; return false; }

static void send_cmd(const qcmd *q)
{
	pthread_mutex_lock(&S.mu);
	q_push(q);
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
}

#endif
