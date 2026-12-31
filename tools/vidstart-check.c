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
 *     vidstart-check FILM SONG BROKEN SILENT OFFSET ZERO CAPTIONS EDIT UNKNOWN SHORT
 *     (mk/checks/check-vidstart.mk makes them) */
#include "../src/mp4frame.h"
#undef MPF_PATH
#define MPF_PATH g_path
static char g_path[64];

#include "vidthread.h"
#include <poll.h>
#include <stdatomic.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

/* Observe the packet reader independently of the picture demuxer. */
#include "../src/farwin.h"
static atomic_int packet_seek_ms, blocked;
static int packet_seek(AVFormatContext *fmt, int stream, int64_t ts, int flags)
{
	const int r = av_seek_frame(fmt, stream, ts, flags);

	if (stream == -1 && r >= 0) atomic_store(&packet_seek_ms, (int)(ts / 1000));
	return r;
}
#define av_seek_frame packet_seek
#include "../src/mp4d/dec.c"
#undef av_seek_frame

/* The picture can stall after the sound opened. Only this reader sees
 * the local window with no available blocks. No socket or server. */
static int picture_open(AVFormatContext **fmt, const char *path, bool (*stop)(void *), void *ctx)
{
	return far_open(fmt, atomic_load(&blocked) ? FAR_DIR "7" : path, stop, ctx);
}

/* The target is 13.5 seconds. Require a real seek to an earlier
 * keyframe even when the encoder inserted an extra one near the target.
 * Only the video translation unit sees this wrapper. */
static atomic_int resume_probe, ready_ms, landed_early;
static atomic_int restart_probe, second_done, next_shown, g_given_restart;
static double second_clock, second_pts;
static bool second_shown;
#include "../src/mp4d/vidtry.h"
static uint32_t observe_decision(vidtry *, double, bool, uint32_t);

static int earlier_key(AVFormatContext *fmt, int stream, int64_t ts, int flags)
{
	if (atomic_load(&resume_probe) && stream >= 0 && (flags & AVSEEK_FLAG_BACKWARD)) {
		const int64_t earlier = av_rescale_q(12, (AVRational){ 1, 1 }, fmt->streams[stream]->time_base);

		if (ts > earlier) {
			ts = earlier;
			atomic_store(&landed_early, 1);
		}
	}
	return av_seek_frame(fmt, stream, ts, flags);
}

static int slow_open(AVFormatContext *f, AVDictionary **o)
{
	usleep(300000);
	return avformat_find_stream_info(f, o);
}
static atomic_int received;                /* frames the picture thread has decoded */
static int slow_receive(AVCodecContext *c, AVFrame *f)
{
	const int r = avcodec_receive_frame(c, f);

	if (r == 0) atomic_fetch_add(&received, 1);
	if (r == 0 && !atomic_load(&restart_probe)) usleep(26000);
	return r;
}
/* The places of the pictures shown since a PLAY, in order (start_tracks) */
static atomic_int shown_n, shown_ms[32];
static void observe_publish(mpf_head *h, int slot, unsigned play)
{
	const int i = atomic_load(&shown_n);

	if (i < 32) atomic_store(&shown_ms[i], (int)lround(h->slot[slot].pts * 1000.0));
	mpf_publish_play(h, slot, play);
	atomic_store(&shown_n, i + 1);
}
#define mpf_publish_play observe_publish
#define vidtry_note observe_decision
#define far_open picture_open
#define av_seek_frame earlier_key
#define avformat_find_stream_info slow_open
#define avcodec_receive_frame     slow_receive
#define say vid_say                        /* each has one */
#include "../src/mp4d/vid.c"
#undef say
#undef mpf_publish_play
#undef far_open
#undef vidtry_note
#undef av_seek_frame
#undef avformat_find_stream_info
#undef avcodec_receive_frame

/* The first picture bypasses the late decision. Observe the next one
 * while the test output still holds the first write. Only this player
 * request runs with the normal (unthrottled) decoder. */
static uint32_t observe_decision(vidtry *t, double now, bool shown, uint32_t trouble)
{
	if (atomic_load(&restart_probe)) {
		if (!atomic_load(&second_done)) {
			pthread_mutex_lock(&V.mu);
			second_clock = V.heard;
			pthread_mutex_unlock(&V.mu);
			second_shown = shown;
			second_pts = g_shm->slot[g_shm->latest].pts;
			atomic_store(&second_done, 1);
		} else if (shown && atomic_load(&g_given_restart)) {
			atomic_store(&next_shown, 1);
		}
	}
	return vidtry_note(t, now, shown, trouble);
}

/* Observe the exact readiness decision that releases the sound,
 * before it writes any frames. The test never waits for the decoder
 * while the player holds its own mutex. */
static bool ready_at_target(void)
{
	const bool ready = vid_ready();

	if (ready) {
		uint32_t seq;
		const int slot = mpf_peek(g_shm, 0, &seq);
		int ms = -1;

		if (slot >= 0) {
			const double pts = g_shm->slot[slot].pts;
			const uint32_t file = g_shm->slot[slot].file;
			if (file == g_shm->file && mpf_still_good(g_shm, slot, seq))
				ms = (int)lround(pts * 1000.0);
		}
		atomic_store(&ready_ms, ms);
	}
	return ready;
}

/* Sample on the player thread at the first clock update near half a
 * second. A slow test runner cannot move that sample to a later frame. */
static atomic_int sample, sampled;
static uint32_t sample_serial;
static double sample_at;

static void observe_clock(double heard, bool playing, double speed)
{
	if (playing && heard >= .45 && atomic_exchange(&sample, 0)) {
		sample_serial = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
		sample_at = heard;
		atomic_store(&sampled, 1);
	}
	vid_clock(heard, playing, speed);
	if (playing && heard < .3 && atomic_load(&restart_probe) && atomic_load(&second_done))
		atomic_store(&g_given_restart, 1);
}

#define vid_clock observe_clock
#define vid_ready ready_at_target
#define main mp4d_main
#include "../src/mp4d/mp4d.c"
#undef main
#undef vid_ready
#undef vid_clock

static int fails;
#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

/* ---- the output: it plays what it is given, at 48 kHz ---------------------- */

static atomic_int g_given;                 /* writes since begin() */
static atomic_int first_pts_ms;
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
static bool wait_for_output(atomic_int *event, double s);
bool pcm_write(const int16_t *f, int n)
{
	(void)f;
	if (!atomic_load(&g_given)) {
		uint32_t seq;
		const int slot = mpf_peek(g_shm, 0, &seq);
		int ms = -1;

		if (slot >= 0) {
			const double pts = g_shm->slot[slot].pts;
			if (mpf_still_good(g_shm, slot, seq)) ms = (int)lround(pts * 1000);
		}
		atomic_store(&first_pts_ms, ms);
		g_at_first = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
		g_began = mono();
		if (atomic_load(&restart_probe) && !wait_for_output(&second_done, 3)) return false;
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

/* ---- a file, from its PLAY ------------------------------------------------- */

static void send_cmd(const qcmd *q)
{
	pthread_mutex_lock(&S.mu);
	q_push(q);
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
}
static bool stop_player(void)
{
	const double deadline = mono() + 5;

	send_cmd(&(qcmd){ .c = C_STOP });
	do {
		pthread_mutex_lock(&S.mu);
		bool stopped = !q_len && S.state == ST_STOPPED && !S.opening;
		pthread_mutex_unlock(&S.mu);
		pthread_mutex_lock(&V.mu);
		stopped = stopped && !V.open && V.there == V.req;
		pthread_mutex_unlock(&V.mu);
		if (stopped) return true;
		unsigned char buf[128];
		struct pollfd fd = { .fd = g_wake[0], .events = POLLIN };
		if (poll(&fd, 1, 10) > 0) (void)read(fd.fd, buf, sizeof buf);
	} while (mono() < deadline);
	return false;
}

static void start_tracks(const char *path, double at, bool paused, int audio, int subs)
{
	qcmd q = { .c = C_PLAY, .at = at, .speed = 1, .paused = paused, .sound = audio, .subs = subs };

	CHECK(stop_player(), "preceding PLAY stopped");
	atomic_store(&packet_seek_ms, -1);
	atomic_store(&ready_ms, -1);
	atomic_store(&g_given, 0);
	atomic_store(&shown_n, 0);
	g_was = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
	g_asked = mono();
	snprintf(q.path, sizeof q.path, "%s", path);
	send_cmd(&q);
}
static void begin(const char *path, double at, bool paused)
{
	start_tracks(path, at, paused, -1, -1);
}

static bool wait_for_output(atomic_int *event, double s)
{
	const double t = mono();

	while (!atomic_load(event) && mono() - t < s) usleep(2000);
	return atomic_load(event) > 0;
}

static bool sound(double s) { return wait_for_output(&g_given, s); }

/* Seek in file seconds. A real sound track keeps its own timestamps.
 * Silence runs from zero even if the first picture is a second in. */
static void check_origin(const char *path, bool silent)
{
	vdec *d = vdec_open(path, V.req, V.sub_req);
	double pts = -1;

	CHECK(d != NULL, "open the offset picture stream");
	if (!d) return;
	const double origin = d->fmt->streams[d->si]->start_time * d->tb;
	CHECK(fabs(origin - 1) < .01, "one-second picture offset, got %.3f", origin);
	vdec_seek(d, 13.5);
	int result = vdec_next(d, &pts, INFINITY);
	const double raw = d->fr->best_effort_timestamp * d->tb;
	CHECK(result == 1 && fabs(pts - 13.5) < .017 && fabs(raw - (silent ? 14.5 : 13.5)) < .017,
	      "%s seek: clock %.3f, source %.3f", silent ? "silent" : "audible", pts, raw);
	vdec_close(d);
}

#include "vidstart-cases.h"

int main(int argc, char **argv)
{
	pthread_t th;
	bool ok;
	uint32_t n;

	(void)mp4d_main;
	if (argc != 11) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	snprintf(g_path, sizeof g_path, "/tmp/zyperos-vidstart-%d", (int)getpid());
	if (pipe(g_wake) || !vid_init(NULL)) return 2;
	fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
	fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
	check_origin(argv[4], true);
	check_origin(argv[5], false);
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

	/* A PLAY can start from a saved place between keyframes. A
	 * progress picture from before that place cannot release audio.
	 * The existing fixture is 30 fps, so allow half a frame. */
	atomic_store(&ready_ms, -1);
	atomic_store(&landed_early, 0);
	atomic_store(&resume_probe, 1);
	begin(argv[1], 13.5, false);
	ok = sound(60);
	atomic_store(&resume_probe, 0);
	CHECK(ok && atomic_load(&landed_early), "a visible PLAY seeks to a keyframe before its target");
	CHECK(abs(atomic_load(&ready_ms) - 13500) <= 17,
	      "the picture at sound release must reach 13.5 s, got %d ms", atomic_load(&ready_ms));
	/* Nor is it shown: a film that opens a second before its place, and
	 * then goes on from it, looks like a skip */
	CHECK(g_at_first - g_was == 1,
	      "and it is the first one shown: %d on the way there", (int)(g_at_first - g_was) - 1);

	/* The same film asked for again: its decoder is kept. Held first, so
	 * that every picture from here on is the second PLAY's. */
	send_cmd(&(qcmd){ .c = C_PAUSE });
	usleep(300000);
	atomic_store(&g_given, 0);
	g_was = __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE);
	{
		qcmd q = { .c = C_PLAY, .at = 13.5, .speed = 1, .sound = -1, .subs = -1, .play = 41 };

		atomic_store(&resume_probe, 1);
		snprintf(q.path, sizeof q.path, "%s", argv[1]);
		send_cmd(&q);
	}
	ok = sound(60);
	atomic_store(&resume_probe, 0);
	CHECK(ok && g_at_first - g_was == 1,
	      "nor when the same film is asked for again: %d on the way there", (int)(g_at_first - g_was) - 1);

	begin(argv[1], 5, true);
	usleep(1500000);
	CHECK(!atomic_load(&g_given), "opened to be held: no sound");
	send_cmd(&(qcmd){ .c = C_RESUME });
	CHECK(sound(60) && g_at_first != g_was, "and let go: it goes on");

	/* Silent, starting at file position zero. The picture stream has
	 * a positive timestamp origin. Its first second must advance with
	 * the silence clock rather than hold the first frame for a second. */
	begin(argv[4], 0, false);
	ok = sound(60);
	atomic_store(&sample, 1);
	ok = ok && wait_for_output(&sampled, 5);
	atomic_store(&sample, 0);
	if (ok) {
		n = sample_serial - g_was;
		CHECK(sample_at >= .45 && sample_at < .80, "sampled the early silence clock at %.3f", sample_at);
		CHECK(n > 1, "silent video must advance beyond its first frame, got %u pictures", n);
	} else CHECK(false, "silent clock did not advance");

	check_player_cases(argv);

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
