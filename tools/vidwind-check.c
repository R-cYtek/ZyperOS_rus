/* SPDX-License-Identifier: GPL-3.0-only */
/* check-vidwind: a video rewound, run forward and shown a picture at a time,
 * by the daemon's own player thread and picture thread. What holds is the
 * order of the pictures and where the film goes on, not a time, so a busy
 * computer changes nothing; SLOW is what each picture costs to decode, in
 * microseconds, as on a handheld that cannot keep up.
 *
 *     vidwind-check FILM SLOW   (mk/checks/check-vidwind.mk makes it:
 *     60 seconds, 25 pictures a second, a keyframe every 4 seconds) */
#include "../src/mp4frame.h"
#undef MPF_PATH
#define MPF_PATH g_path
static char g_path[64];

#include "vidthread.h"
#include <poll.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

static useconds_t g_slow;
static int slow_receive(AVCodecContext *c, AVFrame *f)
{
	const int r = avcodec_receive_frame(c, f);

	if (r == 0 && g_slow) usleep(g_slow);
	return r;
}
#define avcodec_receive_frame slow_receive
#define say vid_say                        /* each has one */
#include "../src/mp4d/vid.c"
#undef say
#undef avcodec_receive_frame

#define main mp4d_main
#include "../src/mp4d/mp4d.c"
#undef main

#include "vidplayer.h"

#define FRAME (1.0 / 25)
#define LEN   60.0

static int fails;
#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

static uint32_t serial(void) { return __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE); }
static double out(void) { return g_shm->slot[__atomic_load_n(&g_shm->latest, __ATOMIC_ACQUIRE) % MPF_SLOTS].pts; }
static double heard(void)
{
	double h;

	pthread_mutex_lock(&S.mu);
	h = S.heard;
	pthread_mutex_unlock(&S.mu);
	return h;
}
/* The picture thread winds at `rate` */
static bool turned(double rate)
{
	double now;

	__atomic_load(&W.rate, &now, __ATOMIC_ACQUIRE);
	return now == rate;
}
static void wind(double x) { send_cmd(&(qcmd){ .c = C_WIND, .speed = x }); }

/* The pictures that come till `until` of them have, or the one out is at
 * `stop` or past it: how many went against `way` */
static int watch_way(int way, int until, double stop, int *n)
{
	const double t = mono();
	uint32_t s = serial();
	double was = out();
	int wrong = 0;

	*n = 0;
	while (*n < until && mono() - t < 60) {
		if (serial() != s) {
			const double now = out();

			s = serial();
			if ((now - was) * way < 0) wrong++;
			was = now;
			++*n;
			if ((now - stop) * way >= 0) break;
		}
		usleep(500);
	}
	return wrong;
}
/* The picture out is the one at `at` */
static bool lands(double at)
{
	const double t = mono();

	while (fabs(out() - at) > FRAME && mono() - t < 60) usleep(1000);
	return fabs(out() - at) <= FRAME;
}
static void open_at(const char *path, double at)
{
	qcmd q = { .c = C_PLAY, .at = at, .speed = 1, .paused = true, .sound = -1, .subs = -1 };

	snprintf(q.path, sizeof q.path, "%s", path);
	send_cmd(&q);
	CHECK(lands(at), "held at %.0f s", at);
	usleep(200000);
}
static double step(int by)
{
	const uint32_t s = serial();
	const double t = mono();

	send_cmd(&(qcmd){ .c = C_STEP, .at = by });
	while (serial() == s && mono() - t < 60) usleep(500);
	while (fabs(heard() - out()) > 1e-6 && mono() - t < 60) usleep(500);
	return out();
}

int main(int argc, char **argv)
{
	pthread_t th;
	int n, wrong, given;
	double at;
	bool ok;

	(void)mp4d_main;
	if (argc != 3) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	g_slow = (useconds_t)atoi(argv[2]);
	printf("each picture takes %u us more\n", (unsigned)g_slow);
	snprintf(g_path, sizeof g_path, "/tmp/zyperos-vidwind-%d", (int)getpid());
	if (pipe(g_wake) || !vid_init(NULL)) return 2;
	fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
	fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
	S.speed = 1.0;
	vid_show(true);
	if (pthread_create(&th, NULL, player, NULL)) return 2;

	open_at(argv[1], 40);
	given = atomic_load(&g_given);
	wind(-4);
	wrong = watch_way(-1, 12, 20, &n);
	CHECK(n > 2 && !wrong, "rewound: %d pictures, each before the last", n);
	wind(-16);
	wrong = watch_way(-1, 3, 4, &n);
	CHECK(n > 0 && !wrong, "faster: on back from where it was");
	wind(0);
	usleep(100000);
	at = heard();
	CHECK(lands(at) && at < 40, "let go: it stands at the picture that was out, %.2f s", at);

	wind(4);
	wrong = watch_way(1, 12, 50, &n);
	CHECK(n > 2 && !wrong, "run forward: %d pictures, each after the last", n);
	/* A picture in hand as it is told still goes out the old way: from the
	 * one that is out as it turns */
	wind(-8);
	for (double t = mono(); !turned(-8) && mono() - t < 60;) usleep(500);
	wrong = watch_way(-1, 3, 0, &n);
	CHECK(n > 0 && wrong == 0, "and turned round, with no stop between");
	CHECK(atomic_load(&g_given) == given, "with no sound in any of it");

	wind(-32);
	CHECK(lands(0), "back to the start: it stands at the first picture");
	wind(0);
	wind(32);
	for (double t = mono(); heard() < LEN - 6 && mono() - t < 60;) usleep(1000);
	usleep(500000);
	CHECK(heard() < LEN && heard() >= LEN - 6, "and forward to the end, not past it (%.2f s)", heard());
	wind(0);

	/* A picture at a time, over a keyframe (20 s) and back */
	open_at(argv[1], 20 + 2 * FRAME);
	at = out();
	ok = true;
	for (int i = 1; i <= 6; i++) ok = ok && fabs(step(-1) - (at - i * FRAME)) < 0.001;
	CHECK(ok, "six steps back are six pictures back");
	for (int i = 5; i >= -4; i--) ok = ok && fabs(step(1) - (at - i * FRAME)) < 0.001;
	CHECK(ok, "and ten on are ten on");
	CHECK(atomic_load(&g_given) == given, "with no sound");

	send_cmd(&(qcmd){ .c = C_RESUME });
	wrong = watch_way(1, 5, LEN, &n);
	CHECK(n == 5 && !wrong && atomic_load(&g_given) > given, "played, it goes on from there");
	wind(-4);
	wrong = watch_way(-1, 4, 0, &n);
	given = atomic_load(&g_given);
	usleep(200000);
	CHECK(n > 0 && !wrong && atomic_load(&g_given) == given, "rewound as it plays: it is silent");
	wind(0);
	for (double t = mono(); atomic_load(&g_given) == given && mono() - t < 60;) usleep(1000);
	CHECK(atomic_load(&g_given) > given, "and let go it plays again");

	/* A pause while it winds ends it there */
	wind(-4);
	(void)watch_way(-1, 2, 0, &n);
	send_cmd(&(qcmd){ .c = C_PAUSE });
	for (double t = mono(); mono() - t < 60;) {
		pthread_mutex_lock(&S.mu);
		ok = S.state == ST_PAUSED && S.wind == 0;
		pthread_mutex_unlock(&S.mu);
		if (ok) break;
		usleep(1000);
	}
	CHECK(ok && lands(heard()), "paused as it winds: it stands there");
	/* The film changes under it */
	wind(-4);
	open_at(argv[1], 10);

	pthread_mutex_lock(&S.mu);
	g_quit = 1;
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
	pthread_join(th, NULL);
	vid_quit();
	unlink(g_path);
	if (fails) { printf("check-vidwind: %d wrong\n", fails); return 1; }
	printf("ok: a video winds back and forward\n");
	return 0;
}
