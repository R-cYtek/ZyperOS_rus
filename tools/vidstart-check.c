/* SPDX-License-Identifier: GPL-3.0-only */
/* check-vidstart: a video's sound begins with its picture. The daemon's own
 * player thread (src/mp4d/mp4d.c), sound decoder and picture thread
 * (src/mp4d/vid.c) on films made for it, with a stand-in output that plays at
 * the film's pace, and a CPU that opens the picture in a third of a second
 * and just keeps up with it, as an RK3326 does with 1080p. What holds is the
 * order, not a time, so a busy computer changes nothing: when the first sound
 * is given to the output, a picture of that file is there. What has no
 * picture to wait for is not held up.
 *
 *     vidstart-check FILM SONG BROKEN   (mk/checks/check-vidstart.mk makes them) */
#include "../src/mp4frame.h"
#undef MPF_PATH
#define MPF_PATH g_path
static char g_path[64];

#include "vidthread.h"
#include <poll.h>
#include <stdatomic.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

static int slow_open(AVFormatContext *f, AVDictionary **o)
{
	usleep(300000);
	return avformat_find_stream_info(f, o);
}
static int slow_receive(AVCodecContext *c, AVFrame *f)
{
	const int r = avcodec_receive_frame(c, f);

	if (r == 0) usleep(26000);
	return r;
}
#define avformat_find_stream_info slow_open
#define avcodec_receive_frame     slow_receive
#define say vid_say                        /* each has one */
#include "../src/mp4d/vid.c"
#undef say
#undef avformat_find_stream_info
#undef avcodec_receive_frame

#define main mp4d_main
#include "../src/mp4d/mp4d.c"
#undef main

static int fails;
#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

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
	if (atomic_fetch_add(&g_given, 1) == 0) {
		g_at_first = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
		g_began = mono();
	}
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
void snap_play(const char *path, int vol, bool hold) { (void)path; (void)vol; (void)hold; }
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

/* ---- a file, from its PLAY ------------------------------------------------- */

static void send_cmd(const qcmd *q)
{
	pthread_mutex_lock(&S.mu);
	q_push(q);
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
}
static void begin(const char *path, double at, bool paused)
{
	qcmd q = { .c = C_PLAY, .at = at, .speed = 1, .paused = paused, .sound = -1, .subs = -1 };

	send_cmd(&(qcmd){ .c = C_STOP });
	usleep(300000);
	atomic_store(&g_given, 0);
	g_was = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
	g_asked = mono();
	snprintf(q.path, sizeof q.path, "%s", path);
	send_cmd(&q);
}
/* Until there is sound; false: it never came */
static bool sound(double s)
{
	const double t = mono();

	while (!atomic_load(&g_given) && mono() - t < s) usleep(2000);
	return atomic_load(&g_given) > 0;
}

int main(int argc, char **argv)
{
	pthread_t th;
	bool ok;
	uint32_t n;

	(void)mp4d_main;
	if (argc != 4) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	snprintf(g_path, sizeof g_path, "/tmp/zyperos-vidstart-%d", (int)getpid());
	if (pipe(g_wake) || !vid_init(NULL)) return 2;
	fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
	fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
	S.speed = 1.0;
	vid_show(true);
	if (pthread_create(&th, NULL, player, NULL)) return 2;

	begin(argv[1], 0, false);
	ok = sound(60);
	CHECK(ok && g_at_first != g_was, "a film from its start: its first picture is there as its sound begins");
	usleep(2000000);
	n = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE) - g_was;
	printf("     sound after %.2f s, %u pictures shown in the two seconds after\n", g_began - g_asked, n);

	begin(argv[1], 12, false);
	ok = sound(60);
	CHECK(ok && g_at_first != g_was, "and from a place in it");

	begin(argv[1], 5, true);
	usleep(1500000);
	CHECK(!atomic_load(&g_given), "opened to be held: no sound");
	send_cmd(&(qcmd){ .c = C_RESUME });
	CHECK(sound(60) && g_at_first != g_was, "and let go: it goes on");

	begin(argv[2], 0, false);
	CHECK(sound(60), "a song has no picture to wait for");
	begin(argv[3], 0, false);
	CHECK(sound(60), "nor a film whose picture cannot be decoded");

	/* Held before its first picture: the command has its turn, and the film
	 * begins with its picture all the same */
	begin(argv[1], 0, false);
	usleep(150000);
	send_cmd(&(qcmd){ .c = C_PAUSE });
	usleep(1200000);
	pthread_mutex_lock(&S.mu);
	ok = S.state == ST_PAUSED;
	pthread_mutex_unlock(&S.mu);
	CHECK(ok, "held while it opens: it stands");
	send_cmd(&(qcmd){ .c = C_RESUME });
	CHECK(sound(60), "and goes on");

	/* Nobody looks at it (MP4 beside a game): nothing is decoded */
	vid_show(false);
	begin(argv[1], 0, false);
	CHECK(sound(60), "with no one to see it, it is heard");

	/* The screen goes dark while the sound waits */
	vid_show(true);
	begin(argv[1], 0, false);
	usleep(100000);
	vid_show(false);
	CHECK(sound(60), "and when the screen goes dark as it opens");

	pthread_mutex_lock(&S.mu);
	g_quit = 1;
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
	pthread_join(th, NULL);
	vid_quit();
	unlink(g_path);
	if (fails) { printf("check-vidstart: %d wrong\n", fails); return 1; }
	printf("ok: a video's sound begins with its picture\n");
	return 0;
}
