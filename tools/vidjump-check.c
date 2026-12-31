/* SPDX-License-Identifier: GPL-3.0-only */
/* check-vidjump: the picture after a jump, with the daemon's own picture
 * thread (src/mp4d/vid.c), decoder and all, on a film with a full picture
 * every 250 only. What a jump costs is counted in pictures decoded, not in
 * time, so a busy computer changes nothing.
 *
 *     vidjump-check FILM NOINDEX   (mk/checks/check-vidjump.mk makes it) */
#include "../src/mp4frame.h"
#undef MPF_PATH
#define MPF_PATH g_path
static char g_path[64];

#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/adler32.h>

static atomic_int decoded, sought;       /* since the last count() */
static int slow_us = 4000;               /* a small CPU's time for one */

static int slow_receive(AVCodecContext *c, AVFrame *f)
{
	const int r = avcodec_receive_frame(c, f);

	if (r == 0) { atomic_fetch_add(&decoded, 1); usleep((useconds_t)slow_us); }
	return r;
}
static int count_seek(AVFormatContext *f, int s, int64_t ts, int how)
{
	atomic_fetch_add(&sought, 1);
	return av_seek_frame(f, s, ts, how);
}

#include "vidthread.h"

#define avcodec_receive_frame slow_receive
#define av_seek_frame         count_seek
#include "../src/mp4d/vid.c"
#undef avcodec_receive_frame
#undef av_seek_frame

#define FPS 30
#define MOST 2000
static unsigned g_sum[MOST];              /* each picture of the film, read from its start */
static int g_n, fails;
static const char *film;

#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

static unsigned sum_of(const uint8_t *y, int stride, int w, int h)
{
	unsigned a = 1;

	for (int i = 0; i < h; i++) a = (unsigned)av_adler32_update(a, y + (size_t)i * stride, (unsigned)w);
	return a;
}

static void read_whole(void)
{
	AVFormatContext *f = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *fr = av_frame_alloc();
	AVCodecContext *c;
	int s, r;

	if (avformat_open_input(&f, film, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) exit(2);
	s = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
	c = avcodec_alloc_context3(avcodec_find_decoder(f->streams[s]->codecpar->codec_id));
	avcodec_parameters_to_context(c, f->streams[s]->codecpar);
	if (avcodec_open2(c, NULL, NULL) < 0) exit(2);
	do {
		r = av_read_frame(f, p);
		if (r < 0 || p->stream_index == s) avcodec_send_packet(c, r < 0 ? NULL : p);
		av_packet_unref(p);
		while (avcodec_receive_frame(c, fr) == 0 && g_n < MOST) g_sum[g_n++] = sum_of(fr->data[0], fr->linesize[0], fr->width, fr->height);
	} while (r >= 0);
	av_frame_free(&fr);
	av_packet_free(&p);
	avcodec_free_context(&c);
	avformat_close_input(&f);
}

/* The sound's clock, as the player says it */
static pthread_mutex_t c_mu = PTHREAD_MUTEX_INITIALIZER;
static double c_at, c_was, c_speed = 1;
static bool c_plays, c_quit;

static void *clock_goes(void *arg)
{
	(void)arg;
	for (;;) {
		pthread_mutex_lock(&c_mu);
		if (c_quit) { pthread_mutex_unlock(&c_mu); return NULL; }
		if (c_plays) c_at += (mono() - c_was) * c_speed;
		c_was = mono();
		vid_clock(c_at, c_plays, c_speed);
		pthread_mutex_unlock(&c_mu);
		usleep(20000);
	}
}
static void jump(double to, bool plays)
{
	pthread_mutex_lock(&c_mu);
	c_at = to;
	c_was = mono();
	c_plays = plays;
	vid_sync(film, to, 1);
	vid_clock(to, plays, c_speed);
	pthread_mutex_unlock(&c_mu);
}

/* The pictures the launcher would find, each looked at once */
typedef struct { double pts; unsigned serial; int cost; } shot;
static shot g_shot[4000];
static int g_shots, g_spoiled;
static bool look(void)
{
	static uint32_t was;
	const uint32_t s = __atomic_load_n(&g_shm->latest, __ATOMIC_ACQUIRE) % MPF_SLOTS;
	const mpf_slot *m = &g_shm->slot[s];
	const uint32_t seq = __atomic_load_n(&m->seq, __ATOMIC_ACQUIRE);
	const mpf_slot is = *m;
	unsigned a;
	int n;

	if ((seq & 1u) || !is.serial || is.serial == was) return false;
	a = sum_of(mpf_slot_data(g_shm, (int)s), (int)is.stride, (int)is.w, (int)is.h);
	if (__atomic_load_n(&m->seq, __ATOMIC_ACQUIRE) != seq) return false;
	was = is.serial;
	n = (int)(is.pts * FPS + 0.5);
	if (n < 0 || n >= g_n || a != g_sum[n]) { g_spoiled++; printf("     the picture at %.3f is not the film's\n", is.pts); }
	if (g_shots < (int)(sizeof g_shot / sizeof *g_shot)) g_shot[g_shots++] = (shot){ is.pts, is.serial, atomic_load(&decoded) };
	return true;
}
static void count(void)
{
	while (look()) ;
	g_shots = 0;
	atomic_store(&decoded, 0);
	atomic_store(&sought, 0);
}
/* Until the picture at `at` (or after it, where it plays) is there; -1: it never came */
static int until(double at, bool plays)
{
	const double t = mono();
	int k = 0;

	while (mono() - t < 60) {
		look();
		for (; k < g_shots; k++)
			if (plays ? g_shot[k].pts > at - 0.02 && g_shot[k].pts < at + 5 : fabs(g_shot[k].pts - at) < 0.02) return k;
		usleep(1000);
	}
	return -1;
}

int main(int argc, char **argv)
{
	pthread_t th;
	int k;

	if (argc != 3) return 2;
	film = argv[1];
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	snprintf(g_path, sizeof g_path, "/tmp/zyperos-vidjump-%d", (int)getpid());
	read_whole();
	if (!vid_init(NULL)) return 2;
	vid_show(true);
	pthread_create(&th, NULL, clock_goes, NULL);

	jump(0, false);
	k = until(0, false);
	CHECK(k >= 0, "it opens at its start");

	count();
	jump(7, false);
	k = until(7, false);
	CHECK(k == 0 && g_shots == 1, "paused, a jump shows the one picture (%d shown)", g_shots);
	usleep(100000);

	count();
	jump(7.5, false);
	k = until(7.5, false);
	CHECK(k >= 0 && atomic_load(&decoded) < 40, "a little forward: %d pictures decoded, not all from the full one again", atomic_load(&decoded));
	usleep(100000);

	count();
	jump(10, false);
	k = until(10, false);
	CHECK(k >= 0 && atomic_load(&decoded) < 70, "past the next full picture: from that one, %d decoded", atomic_load(&decoded));
	usleep(100000);

	count();
	jump(9.5, false);
	k = until(9.5, false);
	CHECK(k >= 0 && atomic_load(&sought) > 0, "back in the same stretch: read again from its full picture, %d decoded", atomic_load(&decoded));
	usleep(100000);

	/* The first of the two is 240 pictures of work */
	count();
	jump(8.2, false);
	usleep(100000);
	jump(17, false);
	k = until(17, false);
	CHECK(k >= 0 && atomic_load(&decoded) < 150, "two at once: the first one's work ends, %d decoded", atomic_load(&decoded));
	usleep(100000);

	/* LEFT and RIGHT held: jumps faster than the decoder */
	count();
	for (int i = 0; i < 12; i++) {
		const double t = mono();

		jump(i % 2 ? 16.5 - i * 0.05 : 7.9 - i * 0.05, false);
		while (mono() - t < 0.12) { look(); usleep(1000); }
	}
	k = g_shots;
	jump(4, false);
	CHECK(until(4, false) >= 0 && k >= 3, "jumps faster than the decoder: the picture moves, %d shown, and the last one is right", k);
	usleep(100000);

	/* 230 pictures from the full one, while the sound plays */
	count();
	slow_us = 12000;
	jump(16, true);
	k = until(16, true);
	CHECK(k > 4 && g_shot[0].pts > 8.3 && g_shot[0].pts < 12, "playing, a jump far into a stretch: the pictures on the way are shown, %d, from %.1f on", k, g_shots ? g_shot[0].pts : -1);
	for (int i = 1; i < k; i++)
		if (g_shot[i].pts <= g_shot[i - 1].pts) { CHECK(false, "and they go on, %.3f after %.3f", g_shot[i].pts, g_shot[i - 1].pts); break; }
	slow_us = 4000;

	count();
	jump(19.9, true);
	k = until(19.9, true);
	usleep(700000);
	CHECK(k >= 0, "near the end, and played to it");
	count();
	jump(2, false);
	CHECK(until(2, false) >= 0, "and back from there");

	/* Matroska made as it was sent, with no index: what is known of it is
	 * what has been read, and a jump far on is not read through */
	film = argv[2];
	c_speed = 5;
	jump(0, true);
	k = until(9, true);
	c_speed = 1;
	CHECK(k >= 0, "a film with no index opens, and is played past the last full picture known");
	count();
	jump(17, false);
	CHECK(until(17, false) >= 0 && atomic_load(&decoded) < 60, "and a jump far on seeks: %d pictures decoded", atomic_load(&decoded));
	film = argv[1];
	jump(2, false);
	CHECK(until(2, false) >= 0, "and the first film again");
	usleep(100000);

	/* Over the end of a jump under way: the video closes at once */
	count();
	jump(8.2, false);
	usleep(100000);
	vid_close();
	usleep(400000);
	CHECK(atomic_load(&decoded) < 150 && !__atomic_load_n(&g_shm->active, __ATOMIC_ACQUIRE), "closed in the middle of a jump: %d decoded", atomic_load(&decoded));

	CHECK(!g_spoiled, "every picture shown is the film's own at its time (%d are not)", g_spoiled);
	pthread_mutex_lock(&c_mu);
	c_quit = true;
	pthread_mutex_unlock(&c_mu);
	pthread_join(th, NULL);
	vid_quit();
	unlink(g_path);
	if (fails) { printf("check-vidjump: %d wrong\n", fails); return 1; }
	printf("ok: a jump's picture\n");
	return 0;
}
