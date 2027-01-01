/* SPDX-License-Identifier: GPL-3.0-only */
/* zyrec (src/zyrec/zyrec.c) from the one end to the other: frames and a tone
 * made here go in as Diatom sends them (src/recproto.h), and the file that
 * comes out is read back with FFmpeg's own reader and decoders and held to
 * them. make check-zyrec builds it where FFmpeg's libraries are.
 *
 *     zyrec-check ZYREC FOLDER
 *     zyrec-check --capture ZYREC FOLDER ZYCAP     a recording of the system, over the
 *                                 capture's program with a source made here (tools/zycap-fake.c)
 *     zyrec-check --read FILE     what a file is, in one line (diatom/test/rec.py) */
#include "../src/capshare.h"
#include "../src/recproto.h"
#include "../src/vidstill.h"
#include "../src/zyrec/core.h"
#include "../src/zyrec/mp4.h"
#ifdef ZYREC_PLAYER              /* with libavfilter there (Makefile) */
#include "../src/mp4d/dec.h"
#endif

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <libavutil/video_enc_params.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>

extern char **environ;

static int fails;

static void ck(bool ok, const char *name, const char *fmt, ...)
{
	va_list ap;

	printf("  %s %s", ok ? "ok  " : "FAIL", name);
	if (!ok) {
		printf(": ");
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
		fails++;
	}
	printf("\n");
}

/* ---- the way in ---------------------------------------------------------- */

static const char *g_zyrec, *g_dir;

typedef struct {
	int    fd;
	pid_t  pid;
	double rate, fps;
	char   out[512], said[2048];
} job;

/* --most-bytes, for one that is to come to its largest */
static const char *g_most_bytes = "0";

static void start(job *j, const char *name, double rate, double fps, double aspect, const char *min_free)
{
	char r[32], f[32], a[32];
	posix_spawn_file_actions_t fa;
	int sv[2];

	memset(j, 0, sizeof *j);
	j->rate = rate;
	j->fps = fps;
	snprintf(j->out, sizeof j->out, "%s/%s", g_dir, name);
	snprintf(r, sizeof r, "%.6f", rate);
	snprintf(f, sizeof f, "%.6f", fps);
	snprintf(a, sizeof a, "%.6f", aspect);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)g_zyrec, "--out", j->out, "--rate", r, "--fps", f, "--aspect", a,
		                 "--min-free", (char *)(min_free ? min_free : "0"),
		                 "--most-bytes", (char *)(uintptr_t)g_most_bytes, NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
}

static void put(job *j, const void *p, size_t n)
{
	const char *s = p;

	while (n) {
		ssize_t k = write(j->fd, s, n);

		if (k <= 0) return;
		s += k;
		n -= (size_t)k;
	}
}

static void message(job *j, uint32_t kind, int64_t at, const void *a, size_t an, const void *b, size_t bn)
{
	const recp_head h = { kind, (uint32_t)(an + bn), at };

	put(j, &h, sizeof h);
	if (an) put(j, a, an);
	if (bn) put(j, b, bn);
}

/* What the picture at `t` is: gray that steps with time, and white for a
 * tenth of a second from each whole second but the first, where the sound
 * has its tone: what one has to be at the other's place */
static bool flash(double t) { return t >= 1 && t - floor(t) < 0.1; }

static unsigned rgb_at(double t)
{
	return flash(t) ? 0xffffff : t < 0.5 ? 0x204060 : 0x406020;
}

/* A game with something to see, for the cover: squares as bright as the second
 * it is (scene_level), nothing at all in [dark0, dark1), and faded in over the
 * half second after it. Off, and a frame is one color. */
static struct { bool on; double dark0, dark1; } g_scene;

static unsigned scene_level(double t) { return 0x60 + 0x10 * (unsigned)t; }

static unsigned scene_at(double t, int x, int y)
{
	const double up = (t - g_scene.dark1) / 0.5;
	unsigned v = scene_level(t);

	if (((x / 16 + y / 16) & 1) == 0 || (t >= g_scene.dark0 && t < g_scene.dark1)) return 0;
	if (up >= 0 && up < 1) v = (unsigned)(v * up);
	return v << 16 | v << 8 | v;
}

static void frame(job *j, double t, int w, int h, int fmt)
{
	unsigned c = rgb_at(t);
	const recp_frame f = { (uint32_t)w, (uint32_t)h, (uint32_t)fmt, 0 };
	const size_t n = (size_t)w * (size_t)h * (fmt == RECP_RGB565 ? 2 : 4);
	uint8_t *px = malloc(n);

	for (int i = 0; i < w * h; i++) {
		if (g_scene.on) c = scene_at(t, i % w, i / w);
		if (fmt == RECP_RGB565)
			((uint16_t *)px)[i] = (uint16_t)((c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x1f));
		else
			((uint32_t *)px)[i] = c | 0x5a000000;   /* the top byte is nobody's */
	}
	message(j, RECP_FRAME, (int64_t)(t * j->rate + 0.5), &f, sizeof f, px, n);
	free(px);
}

/* `n` frames of sound from place `at`: 440 Hz, loud in a flash */
static void sound(job *j, int64_t at, int n)
{
	int16_t *s = malloc((size_t)n * 4);

	for (int i = 0; i < n; i++) {
		const double t = (double)(at + i) / j->rate;

		s[i * 2] = s[i * 2 + 1] = (int16_t)((flash(t) ? 12000 : 600) * sin(2 * M_PI * 440 * t));
	}
	message(j, RECP_SOUND, at, s, (size_t)n * 4, NULL, 0);
	free(s);
}

/* The end, and what zyrec said until it closed */
static int stop(job *j, int64_t at)
{
	size_t have = 0;
	ssize_t k;
	int st = 0;

	if (at >= 0) message(j, RECP_END, at, NULL, 0, NULL, 0);
	shutdown(j->fd, SHUT_WR);
	while (have + 1 < sizeof j->said && (k = read(j->fd, j->said + have, sizeof j->said - 1 - have)) > 0) have += (size_t)k;
	j->said[have] = '\0';
	close(j->fd);
	waitpid(j->pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* `s` seconds as a core at 1x makes them, but for the frames `drop` says no to
 * and the sound in [quiet0, quiet1) that never came */
static void play(job *j, double s, int w, int h, int fmt, bool (*drop)(int), double quiet0, double quiet1, double big_at)
{
	const int n = (int)(s * j->fps + 0.5);
	int64_t at = 0;

	for (int i = 0; i < n; i++) {
		const double t = i / j->fps;
		const int64_t next = (int64_t)((i + 1) * j->rate / j->fps);
		const bool big = big_at > 0 && t >= big_at;

		if (!drop || !drop(i)) frame(j, t, big ? w * 2 : w, big ? h * 2 : h, fmt);
		if (!(t >= quiet0 && t < quiet1)) sound(j, at, (int)(next - at));
		at = next;
	}
}

/* ---- the way out --------------------------------------------------------- */

typedef struct {
	bool    ok;
	int     w, h, sar_n, sar_d, frames, rate;
	double  vlen, alen;          /* where each ends, seconds */
	double  flash_v[16], flash_a[16];
	int     nfv, nfa;            /* the starts of the flashes seen, and heard */
	double  dark_v;              /* the first picture that is none, -1 for none */
	double  hz;                  /* the tone's, from the length of its loud half waves in the flashes */
	double  long_v;              /* the longest a picture stays */
	int     cw, ch;              /* the cover's, 0 for none */
	unsigned crgb;               /* and its middle pixel */
	unsigned y0, u0, v0;         /* the first picture's middle */
	bool    h264, avcc;          /* its format, and that the file says how to read it at its head */
	int     profile, level, pix, late;
	double  key;                 /* the longest from one key picture to the next */
} got;

/* Each picture's quantizer, as the file has it: how many, up to `max` */
static int read_q(const char *path, int *q, int max)
{
	AVFormatContext *f = NULL;
	AVCodecContext *x = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *v = av_frame_alloc();
	const AVCodec *c = NULL;
	int n = 0, vi;

	if (avformat_open_input(&f, path, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) goto out;
	if ((vi = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, 0, -1, &c, 0)) < 0 || !(x = avcodec_alloc_context3(c))) goto out;
	avcodec_parameters_to_context(x, f->streams[vi]->codecpar);
	x->export_side_data = AV_CODEC_EXPORT_DATA_VIDEO_ENC_PARAMS;
	if (avcodec_open2(x, c, NULL) < 0) goto out;
	for (bool more = true; more;) {
		more = av_read_frame(f, p) >= 0;
		if (more && p->stream_index != vi) { av_packet_unref(p); continue; }
		avcodec_send_packet(x, more ? p : NULL);
		av_packet_unref(p);
		while (avcodec_receive_frame(x, v) == 0) {
			const AVFrameSideData *s = av_frame_get_side_data(v, AV_FRAME_DATA_VIDEO_ENC_PARAMS);
			AVVideoEncParams *e = s ? (AVVideoEncParams *)s->data : NULL;

			if (e && e->nb_blocks && n < max) q[n++] = e->qp + av_video_enc_params_block(e, 0)->delta_qp;
		}
	}
out:
	av_frame_free(&v);
	av_packet_free(&p);
	avcodec_free_context(&x);
	avformat_close_input(&f);
	return n;
}

static void read_back(const char *path, got *g)
{
	AVFormatContext *f = NULL;
	AVCodecContext *vc = NULL, *ac = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *fr = av_frame_alloc();
	int vi = -1, ai = -1, ci = -1;
	bool white = false, loud = false;
	double last_v = -1, last_key = 0, prev = 0, lit_from = 0;
	long waves = 0, whole = 0;
	int lit = 0, wave = 0;
	float top = 0;
	double lit_s = 0;

	memset(g, 0, sizeof *g);
	g->dark_v = -1;
	if (avformat_open_input(&f, path, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) goto out;
	for (unsigned i = 0; i < f->nb_streams; i++) {
		AVCodecParameters *cp = f->streams[i]->codecpar;

		if (f->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) ci = (int)i;
		else if (cp->codec_type == AVMEDIA_TYPE_VIDEO) vi = (int)i;
		else if (cp->codec_type == AVMEDIA_TYPE_AUDIO) ai = (int)i;
	}
	if (vi < 0) goto out;
	for (int k = 0; k < (ai < 0 ? 1 : 2); k++) {
		AVStream *s = f->streams[k ? ai : vi];
		const AVCodec *c = avcodec_find_decoder(s->codecpar->codec_id);
		AVCodecContext *x = avcodec_alloc_context3(c);

		avcodec_parameters_to_context(x, s->codecpar);
		x->pkt_timebase = s->time_base;
		if (avcodec_open2(x, c, NULL) < 0) goto out;
		*(k ? &ac : &vc) = x;
	}
	g->w = f->streams[vi]->codecpar->width;
	g->h = f->streams[vi]->codecpar->height;
	g->sar_n = f->streams[vi]->sample_aspect_ratio.num;
	g->sar_d = f->streams[vi]->sample_aspect_ratio.den;
	if (ai >= 0) g->rate = f->streams[ai]->codecpar->sample_rate;
	{
		const AVCodecParameters *cp = f->streams[vi]->codecpar;

		g->h264 = cp->codec_id == AV_CODEC_ID_H264;
		g->avcc = cp->extradata_size > 8 && cp->extradata[0] == 1;
		g->profile = cp->profile & 0xff;
		g->level = cp->level;
		g->pix = cp->format;
		g->late = cp->video_delay;
	}
	g->vlen = f->streams[vi]->duration * av_q2d(f->streams[vi]->time_base);
	if (ai >= 0) g->alen = f->streams[ai]->duration * av_q2d(f->streams[ai]->time_base);
	if (ci >= 0) {
		const AVCodec *c = avcodec_find_decoder(f->streams[ci]->codecpar->codec_id);
		AVCodecContext *x = avcodec_alloc_context3(c);

		if (f->streams[ci]->codecpar->codec_id == AV_CODEC_ID_PNG && avcodec_open2(x, c, NULL) == 0 &&
		    avcodec_send_packet(x, &f->streams[ci]->attached_pic) == 0 && avcodec_send_packet(x, NULL) == 0 &&
		    avcodec_receive_frame(x, fr) == 0) {
			const uint8_t *d = fr->data[0] + (fr->height / 2) * fr->linesize[0] + (fr->width / 2) * 3;

			g->cw = fr->width;
			g->ch = fr->height;
			g->crgb = (unsigned)d[0] << 16 | (unsigned)d[1] << 8 | d[2];
		}
		avcodec_free_context(&x);
	}
	for (bool more = true; more;) {
		AVCodecContext *x = NULL;

		more = av_read_frame(f, p) >= 0;
		if (more && p->stream_index == vi && (p->flags & AV_PKT_FLAG_KEY)) {
			const double t = p->pts * av_q2d(f->streams[vi]->time_base);

			if (t - last_key > g->key) g->key = t - last_key;
			last_key = t;
		}
		for (int k = 0; k < 2; k++) {
			const int si = k ? ai : vi;

			if (si < 0) continue;
			x = k ? ac : vc;
			if (more && p->stream_index != si) continue;
			avcodec_send_packet(x, more ? p : NULL);
			while (avcodec_receive_frame(x, fr) == 0) {
				const double t = fr->best_effort_timestamp * av_q2d(f->streams[si]->time_base);

				if (!k) {
					const int y = fr->data[0][(fr->height / 2) * fr->linesize[0] + fr->width / 2];

					if (!g->frames++) {
						g->y0 = (unsigned)y;
						g->u0 = fr->data[1][(fr->height / 4) * fr->linesize[1] + fr->width / 4];
						g->v0 = fr->data[2][(fr->height / 4) * fr->linesize[2] + fr->width / 4];
					}
					if (last_v >= 0 && t - last_v > g->long_v) g->long_v = t - last_v;
					last_v = t;
					if (y > 180 && !white && g->nfv < 16) g->flash_v[g->nfv++] = t;
					if (y <= 180 && g->dark_v < 0) g->dark_v = t;
					white = y > 180;
				} else {
					const float *s = (const float *)fr->data[0];

					for (int i = 0; i < fr->nb_samples; i++) {
						const double at = t + (double)i / fr->sample_rate;

						if (fabsf(s[i]) > 0.1f) {
							if (!loud && g->nfa < 16) { g->flash_a[g->nfa++] = at; lit_from = at; whole = lit = 0; }
							loud = true;
						} else if (loud && at - lit_from > 0.12) {
							loud = false;
						}
						/* A whole flash's: what follows one that the end
						 * cut off is silence, and no tone. And its loud half
						 * waves alone: a capture that a full computer let
						 * wait has silence there for what it missed, whose
						 * noise crosses zero too */
						if ((prev < 0) != (s[i] < 0)) {
							if (loud && at - lit_from < 0.09 && top > 0.1f) {
								whole++;
								lit += wave;
							}
							wave = 0;
							top = 0;
						}
						wave++;
						if (fabsf(s[i]) > top) top = fabsf(s[i]);
						if (loud && lit && at - lit_from >= 0.09) {
							waves += whole;
							lit_s += (double)lit / fr->sample_rate;
							whole = lit = 0;
						}
						prev = s[i];
					}
				}
			}
		}
		av_packet_unref(p);
	}
	g->hz = lit_s > 0 ? (double)waves / 2 / lit_s : 0;
	/* Its pictures are counted with no sound too, and it is not `ok` */
	g->ok = ai >= 0;
out:
	avcodec_free_context(&vc);
	avcodec_free_context(&ac);
	av_packet_free(&p);
	av_frame_free(&fr);
	avformat_close_input(&f);
}

static bool near(double a, double b, double by) { return fabs(a - b) <= by; }

/* Each flash seen where it is heard, `n` of them, at 1, 2, 3 ... seconds */
static void together(const got *g, int n, double fps)
{
	double worst = 0;

	ck(g->nfv == n && g->nfa == n, "every flash is there, seen and heard", "%d seen, %d heard of %d", g->nfv, g->nfa, n);
	for (int i = 0; i < n && i < g->nfv && i < g->nfa; i++) {
		const double off = g->flash_v[i] - g->flash_a[i], at = g->flash_v[i] - (i + 1);

		if (fabs(off) > fabs(worst)) worst = off;
		if (fabs(at) > 1.0 / fps + 0.002) ck(false, "each at its second", "the flash at %d s is at %.3f", i + 1, g->flash_v[i]);
	}
	ck(fabs(worst) < 1.0 / fps + 0.005, "the picture is with its sound", "%.1f ms off", worst * 1000);
}

static bool exists(const char *p) { return access(p, F_OK) == 0; }

static int in_folder(void)
{
	DIR *d = opendir(g_dir);
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d))) n += strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
	if (d) closedir(d);
	return n;
}

static bool one_in_three(int i) { return i % 3 == 1; }
static bool all_but_first(int i) { return i > 0; }

/* ---- a recording cut short ------------------------------------------------ */

/* `zyrec --finish` on `part`: how it ended */
static int finish_by(const char *zyrec, const char *part)
{
	char *argv[] = { (char *)zyrec, "--finish", (char *)part, NULL };
	pid_t pid;
	int st;

	if (posix_spawn(&pid, zyrec, NULL, NULL, argv, environ) != 0 || waitpid(pid, &st, 0) != pid) return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int finish_it(const char *part) { return finish_by(g_zyrec, part); }

/* The same as Diatom asks for it: with its name, and SAVED said */
static int finish_as(job *j, const char *part)
{
	posix_spawn_file_actions_t fa;
	int sv[2];

	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--finish", (char *)(uintptr_t)part, "--as", j->out, NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
	return stop(j, -1);
}

static void copy_to(const char *from, const char *to)
{
	static char b[65536];
	const int f = open(from, O_RDONLY), t = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	ssize_t n;

	while ((n = read(f, b, sizeof b)) > 0)
		if (write(t, b, (size_t)n) != n) break;
	close(f);
	close(t);
}

static off_t size_of(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0 ? st.st_size : -1;
}

/* The largest file the programs started from here can write, 0 for any */
static void most_a_file(off_t n)
{
	static struct rlimit was;
	struct rlimit now;

	if (n) {
		getrlimit(RLIMIT_FSIZE, &was);
		now = was;
		now.rlim_cur = (rlim_t)n;
		signal(SIGXFSZ, SIG_IGN);
		setrlimit(RLIMIT_FSIZE, &now);
	} else {
		setrlimit(RLIMIT_FSIZE, &was);
		signal(SIGXFSZ, SIG_DFL);
	}
}

/* `secs` of noise at 60 a second and 32000 Hz */
static void noise(job *j, int secs)
{
	static uint16_t px[256 * 224];
	static int16_t snd[2 * 533];
	const recp_frame f = { 256, 224, RECP_RGB565, 0 };
	unsigned s = 1;

	for (int i = 0; i < secs * 60; i++) {
		for (int k = 0; k < 256 * 224; k++) px[k] = (uint16_t)((s = s * 1103515245u + 12345u) >> 16);
		message(j, RECP_FRAME, (int64_t)(i * 32000.0 / 60), &f, sizeof f, px, sizeof px);
		for (int k = 0; k < 2 * 533; k++) snd[k] = (int16_t)((s = s * 1103515245u + 12345u) >> 18);
		message(j, RECP_SOUND, (int64_t)(i * 32000.0 / 60), snd, sizeof snd, NULL, 0);
	}
}

/* The program ended in the middle, by a signal nothing catches, then what a
 * card can have after the power went: less of the file than of the list, a
 * tail of zeros, half a row, no list */
/* A card that fails to read, once, at each read of the finish in turn: what
 * cannot be read is never said to be too little, on which Album deletes it, nor
 * is a part of it cut off. `whole_part` and `whole_list` are copied anew. */
static void unread(const char *part, const char *list, const char *whole_part, const char *whole_list)
{
	const char *bad = getenv("ZYREC_FAULT");
	char at[600], n[16];
	int seen = 0, lost = 0;
	got g;

	if (!bad) { printf("  (no zyrec with a fault in it: a card that fails to read is not looked at)\n"); return; }
	snprintf(at, sizeof at, "%s/fault", g_dir);
	setenv("ZYREC_READ_FAULT_AT", at, 1);
	for (int i = 1; i < 9000; i += 1 + i / 2) {
		int r, again;

		unlink(at);
		copy_to(whole_part, part);
		copy_to(whole_list, list);
		snprintf(n, sizeof n, "%d", i);
		setenv("ZYREC_READ_FAULT", n, 1);
		r = finish_by(bad, part);
		unsetenv("ZYREC_READ_FAULT");
		if (!exists(at)) break;
		seen++;
		again = r == 2 && exists(part) && exists(list) ? finish_it(part) : r;
		read_back(part, &g);
		if (again || !g.ok || g.vlen <= 8.5) lost++, printf("    read %d: exit %d, then %d, %.3f s\n", i, r, again, g.vlen);
	}
	ck(seen > 5 && !lost, "a card that fails to read: not now, and whole when it does", "%d of %d", lost, seen);
	unlink(at);
	unsetenv("ZYREC_READ_FAULT_AT");
}

/* `n` bytes of the list's rows gone, from the first on */
static void damage(const char *list, size_t n)
{
	mp4_is h;
	uint8_t b[4096] = { 0 };
	const int fd = open(list, O_RDWR);

	if (pread(fd, &h, sizeof h, 0) == (ssize_t)sizeof h) (void)!pwrite(fd, b, n, (off_t)sizeof h + h.v_head + h.a_head);
	close(fd);
}

static void nap_ms(long ms) { nanosleep(&(struct timespec){ ms / 1000, ms % 1000 * 1000000 }, NULL); }

/* Five minutes of a game, cut: made whole, and that cut short in its turn at
 * twelve moments of it, each time from what the last one left. What it is in the
 * end is what it is with no second cut, to the byte. */
static void five_minutes(void)
{
	enum { SECS = 300, CUTS = 12 };
	char part[600], list[600], p2[600], l2[600];
	struct timespec t0, t1;
	off_t was = -1, n, whole;
	int st, r, bad = 0;
	double took;
	job j;
	got g;

	printf("five minutes, and the finish cut short\n");
	start(&j, "five.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, SECS, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.five.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.five.mp4.list", g_dir);
	snprintf(p2, sizeof p2, "%s/.five2.mp4.part", g_dir);
	snprintf(l2, sizeof l2, "%s/.five2.mp4.list", g_dir);
	for (int i = 0; i < 400 && (n = size_of(part)) != was; i++) was = n, usleep(300000);
	kill(j.pid, SIGKILL);
	waitpid(j.pid, &st, 0);
	close(j.fd);
	copy_to(part, p2);
	copy_to(list, l2);
	clock_gettime(CLOCK_MONOTONIC, &t0);
	r = finish_it(part);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	took = (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
	whole = size_of(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > SECS - 2 && g.vlen <= SECS + 0.1 && near(g.vlen, g.alen, 0.15), "made whole, all but its last second",
	   "exit %d, %.3f %.3f", r, g.vlen, g.alen);
	printf("  (in %.0f ms)\n", took);
	copy_to(p2, part);
	copy_to(l2, list);
	for (int i = 0; i < CUTS; i++) {
		pid_t pid;
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--finish", part, NULL };

		if (posix_spawn(&pid, g_zyrec, NULL, NULL, argv, environ) != 0) break;
		nap_ms((long)(took * (i + 1) / (CUTS + 1)));
		kill(pid, SIGKILL);
		waitpid(pid, &st, 0);
		if (size_of(part) < size_of(p2) - 4096 * 64 || !exists(list)) bad++;
	}
	r = finish_it(part);
	ck(r == 0 && !bad && size_of(part) == whole, "killed at twelve moments of it, it is the same in the end", "exit %d, %d, %lld bytes, not %lld",
	   r, bad, (long long)size_of(part), (long long)whole);
	unlink(part);
	unlink(list);
	unlink(p2);
	unlink(l2);
}

static bool same_file(const char *a, const char *b);

static void cut_short(void)
{
	char part[600], list[600], p2[600], l2[600];
	off_t was = -1, n;
	job j;
	got g;
	mp4_is h;
	int st, r, fd;

	printf("the program gone in the middle of a recording\n");
	g_scene.on = true;
	g_scene.dark0 = 2.4;
	g_scene.dark1 = 3.1;
	start(&j, "cut.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, 10, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.cut.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.cut.mp4.list", g_dir);
	for (int i = 0; i < 100 && (n = size_of(part)) != was; i++) was = n, usleep(300000);
	r = finish_it(part);
	ck(r == 3 && size_of(part) == was, "one still written is left alone", "exit %d", r);
	kill(j.pid, SIGKILL);
	waitpid(j.pid, &st, 0);
	close(j.fd);
	ck(exists(part) && exists(list) && !exists(j.out), "a file and its list are left", "%d %d %d", exists(part), exists(list), exists(j.out));
	read_back(part, &g);
	ck(!g.ok, "that nothing plays", "it does");
	snprintf(p2, sizeof p2, "%s/.two.mp4.part", g_dir);
	snprintf(l2, sizeof l2, "%s/.two.mp4.list", g_dir);
	copy_to(part, p2);
	copy_to(list, l2);

	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.h264 && g.avcc && g.w == 256 && g.h == 224, "made whole, H.264 at its size", "exit %d, %d, %dx%d", r, g.ok, g.w, g.h);
	ck(g.vlen > 8.5 && g.vlen <= 10.01 && near(g.vlen, g.alen, 0.15), "all but the last second and a bit, the sound to a tenth of its end", "picture %.3f, sound %.3f", g.vlen, g.alen);
	ck(near(g.frames, g.vlen * 60.0988, 4), "every frame of it", "%d in %.3f s", g.frames, g.vlen);
	ck(g.late == 0 && g.key > 1.9 && g.key < 2.1, "a key picture every two seconds, to seek by", "%d late, %.3f s", g.late, g.key);
	ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "in its shape", "%d:%d", g.sar_n, g.sar_d);
	ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
	ck(g.cw == 256 && g.ch == 224 && (g.crgb & 0xff) >= 0x80, "with a cover, not the black one", "%dx%d %06x", g.cw, g.ch, g.crgb);
	unlink(list);

	n = size_of(p2);
	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(part, n / 2 + 7);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 3 && g.vlen < 8 && near(g.vlen, g.alen, 0.15), "half of the file on the card: that half", "exit %d, %.3f %.3f", r, g.vlen, g.alen);

	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(part, n * 3 / 4);
	(void)!truncate(part, n);
	fd = open(list, O_WRONLY | O_APPEND);
	(void)!write(fd, "half a row", 10);
	close(fd);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 5 && g.vlen < 9.5 && near(g.vlen, g.alen, 0.15), "its end never written, zeros: what is before them", "exit %d, %.3f %.3f", r, g.vlen, g.alen);

	/* Ended in its turn, with half an index written */
	copy_to(p2, part);
	copy_to(l2, list);
	finish_it(part);
	(void)!truncate(part, size_of(part) - 900);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 8.5, "the finish cut short too: the next one does it", "exit %d, %.3f", r, g.vlen);

	/* In its index, at each of its parts: none of it, its first bytes, all
	 * but the length of what is before it */
	{
		off_t packets = 0, whole;
		static const uint8_t none[8] = { 0 };
		int bad = 0;

		copy_to(p2, part);
		copy_to(l2, list);
		finish_it(part);
		whole = size_of(part);
		fd = open(part, O_RDWR);
		{
			uint8_t b[8] = { 0 };

			(void)!pread(fd, b, 8, 40);
			packets = 40 + ((off_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
		}
		close(fd);
		for (int i = 0; i < 6; i++) {
			const off_t cut = i < 5 ? packets + (whole - packets) * i / 5 + (i == 1 ? 3 : 0) : whole;

			copy_to(p2, part);
			copy_to(l2, list);
			finish_it(part);
			fd = open(part, O_RDWR);
			(void)!ftruncate(fd, cut);
			(void)!pwrite(fd, none, 4, 40);
			close(fd);
			r = finish_it(part);
			if (r || size_of(part) != whole) bad++, printf("    cut %d at %lld: exit %d, %lld bytes, not %lld\n", i, (long long)cut, r, (long long)size_of(part), (long long)whole);
		}
		copy_to(p2, part);
		copy_to(l2, list);
		(void)!truncate(part, packets);
		most_a_file(packets + 4096);
		r = finish_it(part);
		most_a_file(0);
		ck(r == 2 && exists(part) && exists(list), "a card with no room for the index: not now, and nothing is lost", "exit %d", r);
		r = finish_it(part);
		ck(r == 0 && size_of(part) == whole, "and whole when it has", "exit %d, %lld bytes, not %lld", r, (long long)size_of(part), (long long)whole);
		ck(packets > 1000 && whole > packets && !bad, "gone while its index is written, at six places of it: the same file each time", "%d", bad);
	}

	unlink(part);
	copy_to(p2, part);
	copy_to(l2, list);
	{
		double ms = 0;
		int frames = 0;

		r = finish_as(&j, part);
		sscanf(j.said, "SAVED\tms=%lf\tframes=%d", &ms, &frames);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && !exists(part) && !exists(list), "asked for with its name, it has it, and nothing else is left", "exit %d, %d", r, g.ok);
		ck(near(ms / 1000, g.vlen, 0.02) && frames == g.frames, "and SAVED says how long it is", "%s for %.3f s, %d", j.said, g.vlen, g.frames);
		copy_to(p2, part);
		copy_to(l2, list);
		n = size_of(j.out);
		r = finish_as(&j, part);
		ck(r == 2 && exists(part) && size_of(j.out) == n && !j.said[0], "never over a file that has the name", "exit %d, %s", r, j.said);
		unlink(j.out);
		unlink(part);
	}

	n = size_of(p2);
	unread(part, list, p2, l2);

	copy_to(p2, part);
	copy_to(l2, list);
	fd = open(list, O_RDONLY);
	(void)!pread(fd, &h, sizeof h, 0);
	close(fd);
	(void)!truncate(list, (off_t)sizeof h + h.v_head + h.a_head);
	r = finish_it(part);
	ck(r == 4 && size_of(part) == n, "a list of nothing: no file, and it is kept", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)n);
	/* Its first two rows are of one picture: the seconds after it are not cut
	 * off for that */
	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(list, (off_t)sizeof h + h.v_head + h.a_head + 2 * (off_t)sizeof(mp4_row));
	r = finish_it(part);
	ck(r == 4 && size_of(part) == n && same_file(part, p2), "a list of its first picture: it is kept as it is", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)n);
	/* A list that is there and cannot be opened, as on a card that fails: 1
	 * would have it deleted */
	copy_to(p2, part);
	unlink(list);
	mkdir(list, 0755);
	r = finish_it(part);
	ck(r == 2 && size_of(part) == n, "a list that cannot be read: not now", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)n);
	rmdir(list);
	copy_to(p2, part);
	r = finish_it(part);
	ck(r == 4 && size_of(part) == n, "no list: no file, and nothing written", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)n);
	copy_to(p2, part);
	copy_to(l2, list);
	damage(list, 900);
	r = finish_it(part);
	ck(r == 4 && size_of(part) == n, "its first row damaged: it is kept as it is", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)n);
	(void)!truncate(part, 20000);
	ck(finish_it(part) == 4 && size_of(part) == 20000, "so is a small one: its first picture is whole", "it may be deleted, or is cut");
	unlink(list);
	unlink(part);
	mkdir(part, 0755);
	ck(finish_it(part) == 2, "nor the recording itself: not now", "it says there is too little of it");
	rmdir(part);
	unlink(p2);
	unlink(l2);
	g_scene.on = false;
}

static bool same_file(const char *a, const char *b)
{
	static char x[65536], y[65536];
	const int f = open(a, O_RDONLY), t = open(b, O_RDONLY);
	bool same = f >= 0 && t >= 0 && size_of(a) == size_of(b);
	ssize_t n;

	while (same && (n = read(f, x, sizeof x)) > 0) same = read(t, y, sizeof y) == n && !memcmp(x, y, (size_t)n);
	close(f);
	close(t);
	return same;
}

static void bytes_to(const char *path, const void *b, size_t n)
{
	const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

	(void)!write(fd, b, n);
	close(fd);
}

/* No more than the first `n` rows in the list; where their packets end */
static off_t rows_kept(const char *list, int n)
{
	const int fd = open(list, O_RDWR);
	mp4_is h = { 0 };
	mp4_row r = { 0 };
	off_t from;

	(void)!pread(fd, &h, sizeof h, 0);
	from = (off_t)sizeof h + h.v_head + h.a_head;
	(void)!pread(fd, &r, sizeof r, from + (n - 1) * (off_t)sizeof r);
	(void)!ftruncate(fd, from + n * (off_t)sizeof r);
	close(fd);
	return (off_t)(r.at + r.size);
}

/* A small recording that a cut left, with its list: `secs` of a calm game */
static void cut_one(const char *name, double secs, char *part, char *list, size_t n)
{
	off_t was = -1, is;
	int st;
	job j;

	snprintf(part, n, "%s/.%s.part", g_dir, name);
	snprintf(list, n, "%s/.%s.list", g_dir, name);
	start(&j, name, 32000, 60, 4.0 / 3, NULL);
	play(&j, secs, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	for (int i = 0; i < 100 && ((is = size_of(part)) != was || is < 1000); i++) was = is, usleep(300000);
	kill(j.pid, SIGKILL);
	waitpid(j.pid, &st, 0);
	close(j.fd);
}

/* Small is not empty: what may be deleted is what was read and has nothing in
 * it, whatever its list says of it, and whatever its size */
static void small(void)
{
	static const char zeros[70000];
	char part[600], list[600], p2[600], l2[600], at[600];
	const char *bad = getenv("ZYREC_FAULT");
	mp4_is h;
	off_t n;
	job j;
	got g;
	int r, fd;

	printf("a small one, cut short\n");
	cut_one("small.mp4", 4, p2, l2, sizeof p2);
	snprintf(part, sizeof part, "%s/.one.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.one.mp4.list", g_dir);
	n = size_of(p2);
	ck(n > 1000 && n < RECP_LITTLE, "it is one", "%lld bytes", (long long)n);

	copy_to(p2, part);
	r = finish_it(part);
	ck(r == 4 && same_file(part, p2), "with no list: kept as it is", "exit %d", r);
	bytes_to(list, "", 0);
	r = finish_it(part);
	ck(r == 4 && same_file(part, p2), "with an empty one, as of a battery that ran out in its first second: kept", "exit %d", r);
	bytes_to(list, zeros, 400);
	r = finish_it(part);
	ck(r == 4 && same_file(part, p2), "with one of zeros: kept", "exit %d", r);
	copy_to(l2, list);
	damage(list, 900);
	r = finish_it(part);
	ck(r == 4 && same_file(part, p2), "with its first row damaged: kept", "exit %d", r);

	/* A third of a second, of the file as of its list */
	copy_to(l2, list);
	fd = open(list, O_RDONLY);
	(void)!pread(fd, &h, sizeof h, 0);
	close(fd);
	(void)!truncate(part, rows_kept(list, 20));
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.frames > 5 && g.vlen < 1, "less than a second of it: made whole, as one that was stopped then", "exit %d, %d frames, %.3f s", r, g.frames, g.vlen);

	/* The first picture alone. The list alone cut to it is below (by_seconds) */
	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(part, rows_kept(list, 1));
	r = finish_it(part);
	read_back(part, &g);
	{
		FILE *f = fopen(part, "rb");
		vidstill v = { 0 };

		ck(r == 0 && g.frames == 1 && f && vidstill_read(f, &v) && v.w > 0, "one picture of it: whole, and a video to Album", "exit %d, %d frames, %d x %d", r, g.frames, v.w, v.h);
		if (f) fclose(f);
	}

	copy_to(p2, part);
	copy_to(l2, list);
	most_a_file(n + 100);
	r = finish_it(part);
	most_a_file(0);
	ck(r == 2 && exists(part) && exists(list), "a full card: not now", "exit %d", r);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 2, "and whole when it has room", "exit %d, %.3f s", r, g.vlen);
	unlink(list);

	bytes_to(part, "", 0);
	r = finish_it(part);
	ck(r == 1, "one with no byte in it: that may be deleted", "exit %d", r);
	bytes_to(part, zeros, sizeof zeros);
	r = finish_it(part);
	ck(r == 1, "so may one of zeros alone", "exit %d", r);
	copy_to(p2, part);
	(void)!truncate(part, MP4_HEAD);
	(void)!truncate(part, 30000);
	r = finish_it(part);
	ck(r == 1, "and one with what each begins with and nothing behind it", "exit %d", r);
	if (bad) {
		int seen = 0, lost = 0;

		snprintf(at, sizeof at, "%s/fault", g_dir);
		setenv("ZYREC_READ_FAULT_AT", at, 1);
		for (int i = 1; i < 40; i++) {
			char k[16];

			unlink(at);
			snprintf(k, sizeof k, "%d", i);
			setenv("ZYREC_READ_FAULT", k, 1);
			r = finish_by(bad, part);
			unsetenv("ZYREC_READ_FAULT");
			if (!exists(at)) break;
			seen++;
			if (r != 2) lost++, printf("    read %d: exit %d\n", i, r);
		}
		ck(seen > 0 && !lost, "but not where the card fails to read it", "%d of %d", lost, seen);
		unlink(at);
		unsetenv("ZYREC_READ_FAULT_AT");
	}
	unlink(part);
	unlink(p2);
	unlink(l2);

	/* The recorder's own, on a card that takes no more in its first moments */
	most_a_file(100000);
	start(&j, "tight.mp4", 32000, 60, 1, NULL);
	most_a_file(0);
	noise(&j, 1);
	r = stop(&j, 32000);
	snprintf(part, sizeof part, "%s/.tight.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.tight.mp4.list", g_dir);
	read_back(j.out, &g);
	ck(r ? size_of(part) > 1000 : g.ok, "a full card in its first second: what it took is there", "exit %d, %s, %lld bytes", r, j.said, (long long)size_of(part));
	unlink(part);
	unlink(list);
	unlink(j.out);
}

/* A recording made here, of seconds that weigh what is asked: `n` calm ones or
 * loud ones, `a` bytes each, then `m` of `b`. Its first picture is a real one,
 * of `from`; the rest is as long as it says it is. The file, and a whole list. */
enum { PARTS = 10 };            /* a second's rows: a picture, and sound */
static void seconds(const char *part, const char *list, const char *from, const char *from_list, int n, int a, int m, int b)
{
	const int f = open(from, O_RDONLY), l = open(from_list, O_RDONLY);
	static uint8_t px[1 << 20];
	uint8_t head[8192];
	mp4_is h = { 0 };
	mp4_row r = { 0 }, is;
	int64_t at;
	size_t k;
	FILE *t = fopen(part, "wb"), *w = fopen(list, "wb");

	(void)!pread(l, &h, sizeof h, 0);
	k = sizeof h + (size_t)h.v_head + (size_t)h.a_head;
	(void)!pread(l, head, k, 0);
	(void)!pread(l, &r, sizeof r, (off_t)k);
	(void)!pread(f, px, (size_t)r.at, 0);
	fwrite(head, 1, k, w);
	fwrite(px, 1, (size_t)r.at, t);
	at = r.at;
	(void)!pread(f, px, r.size, (off_t)r.at);
	fwrite(px, 1, r.size, t);
	r.dur = (uint32_t)h.v_tick;
	fwrite(&r, sizeof r, 1, w);
	at += r.size;
	memset(px, 0x55, sizeof px);
	for (int s = 0; s < n + m; s++) {
		const uint32_t each = (uint32_t)((s < n ? a : b) / PARTS);

		for (int i = 0; i < PARTS; i++) {
			const bool picture = !i && s;

			if (!i && !s) continue;
			is = (mp4_row){ .at = at, .size = each, .stream = picture ? MP4_PICTURE : MP4_SOUND };
			is.pts = picture ? r.pts + (int64_t)s * h.v_tick : r.pts * h.rate / h.v_tick + (s * PARTS + i) * (int64_t)h.rate / PARTS;
			is.dur = (uint32_t)(picture ? h.v_tick : h.rate / PARTS);
			if (picture) {
				const uint32_t z = each - 4;
				const uint8_t b5[5] = { (uint8_t)(z >> 24), (uint8_t)(z >> 16), (uint8_t)(z >> 8), (uint8_t)z, 0x41 };

				fwrite(b5, 1, 5, t);
				fwrite(px, 1, each - 5, t);
			} else {
				fwrite(px, 1, each, t);
			}
			fwrite(&is, sizeof is, 1, w);
			at += each;
		}
	}
	fclose(t);
	fclose(w);
	close(f);
	close(l);
}

/* `n` bytes of the file from `at` on, all of them `with` */
static void over(const char *path, off_t at, size_t n, uint8_t with)
{
	static uint8_t b[400000];
	const int fd = open(path, O_WRONLY);

	memset(b, with, sizeof b);
	(void)!pwrite(fd, b, n < sizeof b ? n : sizeof b, at);
	close(fd);
}

/* What is behind the list's last row: a second or so after every crash, which
 * goes, or what a damaged list no longer names, which does not */
static void by_seconds(void)
{
	static const struct {
		const char *what;
		int  n, a, m, b;     /* seconds of so many bytes, then of so many */
		int  listed;         /* the seconds the list keeps, 0 for its first picture alone */
		bool cut;            /* made whole, or left as it is */
	} T[] = {
		{ "a minute, its last second in no list: whole up to there", 60, 4000, 0, 0, 59, true },
		{ "its last five, of a slow card: whole up to there", 60, 4000, 0, 0, 55, true },
		{ "three seconds in the list of eight: left as it is", 8, 4000, 0, 0, 3, false },
		{ "a small calm one with a list of its first picture: left as it is", 10, 4000, 0, 0, 0, false },
		{ "25 calm seconds behind the list: cut off", 100, 4000, 0, 0, 75, true },
		{ "40 of them: left as it is", 100, 4000, 0, 0, 60, false },
		{ "a loud start, and 48 calm seconds behind the list: left as it is", 10, 200000, 50, 20000, 12, false },
		{ "a calm start, and two loud seconds behind a loud one: cut off", 60, 4000, 4, 200000, 62, true },
		/* The list knows of nothing loud, so this may be minutes: in doubt it stays */
		{ "a calm start, and all that is loud behind the list: left as it is", 60, 4000, 2, 200000, 60, false },
		{ "gone in its second second, no heavier than its first: its first", 1, 4400, 1, 4000, 1, true },
		/* As a list that lost its rows would leave it. Nothing goes: Album has it, and says it cannot be played */
		{ "gone in its second second, heavier than all before it: left as it is", 1, 4000, 1, 8000, 1, false },
	};
	char part[600], list[600], p2[600], l2[600], p3[600], l3[600];
	off_t end, whole;
	mp4_is h = { 0 };
	int r, fd;
	got g;

	printf("what its list does not name\n");
	cut_one("real.mp4", 1.9, p2, l2, sizeof p2);
	snprintf(part, sizeof part, "%s/.sec.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.sec.mp4.list", g_dir);
	snprintf(p3, sizeof p3, "%s/.sec3.mp4.part", g_dir);
	snprintf(l3, sizeof l3, "%s/.sec3.mp4.list", g_dir);
	copy_to(p2, part);
	copy_to(l2, list);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 0.8 && g.vlen < 1.95, "a game gone in its second second: whole, its first second in it", "exit %d, %d frames, %.3f s", r, g.frames, g.vlen);

	for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
		seconds(part, list, p2, l2, T[i].n, T[i].a, T[i].m, T[i].b);
		copy_to(part, p3);
		end = rows_kept(list, T[i].listed ? T[i].listed * PARTS : 1);
		copy_to(list, l3);
		r = finish_it(part);
		if (T[i].cut) {
			uint8_t b[8] = { 0 };

			fd = open(part, O_RDONLY);
			(void)!pread(fd, b, sizeof b, end);
			close(fd);
			ck(r == 0 && !memcmp(b + 4, "moov", 4), T[i].what, "exit %d, %lld bytes", r, (long long)size_of(part));
		} else {
			ck(r == 4 && same_file(part, p3) && same_file(list, l3), T[i].what, "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)size_of(p3));
		}
	}

	/* One row of it damaged, and all of the others there */
	fd = open(l2, O_RDONLY);
	(void)!pread(fd, &h, sizeof h, 0);
	close(fd);
	for (int i = 0; i < 2; i++) {
		seconds(part, list, p2, l2, 100, 4000, 0, 0);
		copy_to(part, p3);
		over(list, (off_t)sizeof h + h.v_head + h.a_head + (i ? 95 : 50) * PARTS * (off_t)sizeof(mp4_row), sizeof(mp4_row), 0);
		r = finish_it(part);
		if (i) ck(r == 0, "a row damaged five seconds before the end: whole up to there", "exit %d", r);
		else ck(r == 4 && same_file(part, p3), "a row damaged in the middle: left as it is", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)size_of(p3));
	}

	/* Zeros are not counted, however many; what is behind a hole of them is */
	seconds(part, list, p2, l2, 10, 4000, 0, 0);
	end = size_of(part);
	(void)!truncate(part, end + 3000000);
	r = finish_it(part);
	ck(r == 0 && size_of(part) < end + 1000000, "zeros behind it, more than all of it: cut off", "exit %d, %lld bytes", r, (long long)size_of(part));
	seconds(part, list, p2, l2, 20, 4000, 0, 0);
	copy_to(list, l3);
	end = rows_kept(l3, 8 * PARTS);
	over(part, end, 4000, 0);
	copy_to(part, p3);
	r = finish_it(part);
	ck(r == 4 && same_file(part, p3), "a second of zeros in the middle, and more behind it: left as it is", "exit %d, %lld bytes of %lld", r, (long long)size_of(part), (long long)size_of(p3));

	/* A finish cut short in its turn, its index with a cover larger than all of
	 * what was recorded */
	seconds(part, list, p2, l2, 2, 4000, 0, 0);
	copy_to(list, l3);
	end = size_of(part);
	r = finish_it(part);
	whole = size_of(part);
	copy_to(part, p3);
	copy_to(l3, list);
	(void)!truncate(part, end + 8);
	over(part, end + 8, 300000, 0x55);
	ck(r == 0 && finish_it(part) == 0 && size_of(part) == whole && same_file(part, p3), "half an index behind it, with a large cover: the same file as with none", "exit %d, %lld bytes, not %lld", r, (long long)size_of(part), (long long)whole);
	unlink(part);
	unlink(list);
	unlink(p2);
	unlink(l2);
	unlink(p3);
	unlink(l3);
}

/* ---- the pitch ----------------------------------------------------------- */

#define TONE   1370.0           /* no whole turns in 10 ms, so a gap of that is seen */
#define LOUD   (8000 / 32768.0)
#define WINDOW 0.25             /* seconds */

/* A tone's pitch, from one quarter of a second to the next: how far its phase
 * moved is how far it is off, to a hundredth of a cent. That alone says nothing
 * of silence, nor of a tone that is off by a whole turn in each window: what is
 * found of the tone, against what was put in, says both. */
typedef struct {
	double  rate, re, im, was;
	int64_t n, all;
	int     windows;
	double  sum, least, most;   /* cents off TONE */
	double  weight;             /* the least of a window: 1 is LOUD */
} tone;

static void tone_in(tone *t, double v)
{
	const double a = 2 * M_PI * TONE * (double)t->all / t->rate;

	t->re += v * cos(a);
	t->im -= v * sin(a);
	t->all++;
	if (++t->n < (int64_t)(WINDOW * t->rate)) return;
	{
		const double at = atan2(t->im, t->re);
		const double weight = hypot(t->re, t->im) / ((double)t->n * LOUD / 2);
		double by = at - t->was, cents;

		by -= 2 * M_PI * floor(by / (2 * M_PI) + 0.5);
		cents = 1200 * log2(1 + by / (2 * M_PI * TONE * ((double)t->n / t->rate)));
		/* The first two are the filters' beginnings */
		if (++t->windows > 2) {
			t->sum += cents;
			if (t->windows == 3 || weight < t->weight) t->weight = weight;
			if (t->windows == 3 || cents < t->least) t->least = cents;
			if (t->windows == 3 || cents > t->most) t->most = cents;
		}
		t->was = at;
	}
	t->re = t->im = 0;
	t->n = 0;
}

static double tone_mean(const tone *t) { return t->windows > 2 ? t->sum / (t->windows - 2) : 1e9; }

/* The tone that was put in, all along: `loud` is what of its loudness is left */
static bool tone_is(const tone *t, double loud)
{
	return t->windows > 2 && t->weight > 0.8 * loud && t->weight < 1.2 * loud && fabs(tone_mean(t)) < 0.5 && t->least > -2 && t->most < 2;
}

/* What the measure says of ten seconds of a tone `cents` off, `loud` of LOUD */
static bool tone_taken(double cents, double loud)
{
	const double hz = TONE * pow(2, cents / 1200);
	tone t = { .rate = 48000 };

	for (int i = 0; i < 480000; i++) tone_in(&t, loud * LOUD * sin(2 * M_PI * hz * i / 48000));
	return tone_is(&t, 1);
}

/* The file's own sound, as it says it is */
static bool tone_of(const char *path, tone *t)
{
	AVFormatContext *f = NULL;
	AVCodecContext *x = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *fr = av_frame_alloc();
	const AVCodec *c = NULL;
	bool ok = false;
	int si;

	memset(t, 0, sizeof *t);
	if (avformat_open_input(&f, path, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) goto out;
	if ((si = av_find_best_stream(f, AVMEDIA_TYPE_AUDIO, -1, -1, &c, 0)) < 0 || !(x = avcodec_alloc_context3(c))) goto out;
	avcodec_parameters_to_context(x, f->streams[si]->codecpar);
	if (avcodec_open2(x, c, NULL) < 0) goto out;
	for (bool more = true; more;) {
		more = av_read_frame(f, p) >= 0;
		if (more && p->stream_index != si) { av_packet_unref(p); continue; }
		avcodec_send_packet(x, more ? p : NULL);
		av_packet_unref(p);
		while (avcodec_receive_frame(x, fr) == 0) {
			t->rate = fr->sample_rate;
			for (int i = 0; i < fr->nb_samples; i++) tone_in(t, ((const float *)fr->data[0])[i]);
		}
	}
	ok = t->windows > 2;
out:
	avcodec_free_context(&x);
	av_packet_free(&p);
	av_frame_free(&fr);
	avformat_close_input(&f);
	return ok;
}

#ifdef ZYREC_PLAYER
/* What Album's player hands the speaker (src/mp4d/dec.h) */
static bool tone_played(const char *path, tone *t)
{
	static int16_t b[2 * 1024];
	char err[128] = "";
	dec *d = dec_open(path, 0, 1.0, -1, err, sizeof err);
	int n;

	memset(t, 0, sizeof *t);
	t->rate = DEC_RATE;
	if (!d) return false;
	while ((n = dec_read(d, b, 1024)) > 0)
		for (int i = 0; i < n; i++) tone_in(t, b[i * 2] / 32768.0);
	dec_close(d);
	return t->windows > 2;
}
#endif

/* A steady tone, at each of the rates the cores have: it is as high and as long
 * in the file as in the game, and moves nowhere, in the file and as it is
 * played. The core hands its sound over a frame at a time, or some frames' in
 * one piece, as they do. */
static void pitch(void)
{
	static const struct { const char *what; double rate, fps; int lump; } T[] = {
		{ "a Super Nintendo's", 32040, 60.0988, 1 },
		{ "one at half a sample more, in pieces of four frames", 32040.5, 60.0988, 4 },
		{ "a Game Boy Advance's", 32768, 59.7275, 1 },
		{ "a Mega Drive's", 44100, 59.9227, 1 },
		{ "a Nintendo's", 48000, 60.0988, 3 },
		{ "one past what the file takes", 65536, 59.7275, 1 },
	};
	const double turn = 1200 * log2(1 + 1 / (TONE * WINDOW));   /* one more in each window */
	const double secs = 10;
	uint16_t px[160 * 144] = { 0 };
	const recp_frame f = { 160, 144, RECP_RGB565, 0 };
	char what[160];
	tone t;
	got g;
	job j;
	int r;

	printf("the pitch of a steady tone\n");
	ck(tone_taken(0, 1), "the measure takes the tone", "it does not");
	ck(!tone_taken(0, 0) && !tone_taken(0, 0.5), "not silence, nor half of it", "it does");
	ck(!tone_taken(3, 1) && !tone_taken(turn, 1) && !tone_taken(-turn, 1) && !tone_taken(2 * turn, 1), "not one that is off, by whole turns either", "it does");
	for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
		int64_t at = 0;
		bool have;

		start(&j, "tone.mp4", T[i].rate, T[i].fps, 1, NULL);
		for (int k = 0; k < (int)(secs * T[i].fps); k++) {
			const int64_t next = (int64_t)((k + 1) * T[i].rate / T[i].fps);

			px[k % (160 * 144)] = (uint16_t)k;
			message(&j, RECP_FRAME, (int64_t)(k * T[i].rate / T[i].fps + 0.5), &f, sizeof f, px, sizeof px);
			if ((k + 1) % T[i].lump) continue;
			{
				const int n = (int)(next - at);
				int16_t *s = malloc((size_t)n * 4);

				for (int q = 0; q < n; q++)
					s[q * 2] = s[q * 2 + 1] = (int16_t)(8000 * sin(2 * M_PI * TONE * (double)(at + q) / T[i].rate));
				message(&j, RECP_SOUND, at, s, (size_t)n * 4, NULL, 0);
				free(s);
				at = next;
			}
		}
		r = stop(&j, at);
		read_back(j.out, &g);
		have = tone_of(j.out, &t);
		snprintf(what, sizeof what, "%s: as high in the file, at every moment", T[i].what);
		ck(!r && have && tone_is(&t, 1), what, "exit %d, %.2f cents, %.2f to %.2f, %.2f of it", r, tone_mean(&t), t.least, t.most, t.weight);
		snprintf(what, sizeof what, "%s: as long", T[i].what);
		ck(near(g.alen, (double)at / T[i].rate, 0.05), what, "%.3f s, not %.3f", g.alen, (double)at / T[i].rate);
#ifdef ZYREC_PLAYER
		have = tone_played(j.out, &t);
		snprintf(what, sizeof what, "%s: as high as it is played", T[i].what);
		/* 2 dB less, as the player has everything (GRAPH_TAIL) */
		ck(have && tone_is(&t, pow(10, -2 / 20.0)), what, "%.2f cents, %.2f to %.2f, %.2f of it", tone_mean(&t), t.least, t.most, t.weight);
		snprintf(what, sizeof what, "%s: and as long as it is played", T[i].what);
		ck(near((double)t.all / DEC_RATE, (double)at / T[i].rate, 0.1), what, "%.3f s, not %.3f", (double)t.all / DEC_RATE, (double)at / T[i].rate);
#endif
		unlink(j.out);
	}
}

/* The clock says the same time twice */
static void same_clock(void)
{
	static const char *const next[] = { "Zelda 2026-12-20 23.59.59.mp4", "Zelda 2026-12-21 00.00.00.mp4", "Zelda 2026-12-21 00.00.01.mp4",
	                                    "Zelda 2026-12-21 00.00.02.mp4", "Zelda 2026-12-21 00.00.03.mp4" };
	char part[600], list[600], p2[600], l2[600], out[5][600];
	job a, b, c;
	got g;
	int ra, rb;

	printf("the same time twice\n");
	for (int i = 0; i < 5; i++) snprintf(out[i], sizeof out[i], "%s/%s", g_dir, next[i]);
	start(&a, next[0], 32000, 60, 4.0 / 3, NULL);
	play(&a, 2, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.%s.part", g_dir, next[0]);
	for (int i = 0; i < 100 && !exists(part); i++) usleep(20000);
	start(&b, next[0], 32000, 60, 4.0 / 3, NULL);
	play(&b, 3, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	rb = stop(&b, 3 * 32000);
	ra = stop(&a, 2 * 32000);
	read_back(out[0], &g);
	ck(ra == 0 && g.ok && near(g.vlen, 2, 0.05), "two at once: the first is whole, by its name", "exit %d, %.3f s", ra, g.vlen);
	read_back(out[1], &g);
	ck(rb == 0 && g.ok && near(g.vlen, 3, 0.05), "and the second, a second later, on the next day", "exit %d, %.3f s", rb, g.vlen);
	ck(!strncmp(b.said, "WHEN\t2026-12-21 00.00.00\n", 25) && !strncmp(a.said, "WHEN\t2026-12-20 23.59.59\n", 25), "each says which it has", "%s%s", a.said, b.said);

	/* One that a cut left has the third second, with a list that would have
	 * it made whole; a list alone, the fourth */
	cut_one(next[2], 3, part, list, sizeof part);
	snprintf(p2, sizeof p2, "%s/was.part", g_dir);
	snprintf(l2, sizeof l2, "%s/was.list", g_dir);
	copy_to(part, p2);
	copy_to(list, l2);
	{
		char alone[600];

		snprintf(alone, sizeof alone, "%s/.%s.list", g_dir, next[3]);
		bytes_to(alone, "mine", 4);
		start(&c, next[0], 32000, 60, 4.0 / 3, NULL);
		play(&c, 2, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
		ra = stop(&c, 2 * 32000);
		read_back(out[4], &g);
		ck(ra == 0 && g.ok && near(g.vlen, 2, 0.05), "past videos, a cut one and a list: the first free second", "exit %d, %s", ra, c.said);
		ck(same_file(part, p2) && same_file(list, l2) && !exists(out[2]), "and the cut one is as it was, its list too", "it is not");
		ck(size_of(alone) == 4 && !exists(out[3]), "as is the list", "%lld bytes", (long long)size_of(alone));
		unlink(alone);
	}
	unlink(part);
	unlink(list);
	snprintf(list, sizeof list, "%s/.%s.left", g_dir, next[2]);
	bytes_to(list, "x", 1);
	start(&c, next[2], 32000, 60, 4.0 / 3, NULL);
	play(&c, 1, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	stop(&c, 32000);
	ck(size_of(list) == 1 && !exists(out[2]) && !strncmp(c.said, "WHEN\t2026-12-21 00.00.02\n", 25), "nor is a name with a count that a cut left taken", "%s", c.said);
	unlink(list);

	/* With no time in its name there is no other to take */
	snprintf(part, sizeof part, "%s/.plain.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.plain.mp4.list", g_dir);
	copy_to(p2, part);
	copy_to(l2, list);
	start(&c, "plain.mp4", 32000, 60, 4.0 / 3, NULL);
	play(&c, 1, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	ra = stop(&c, 32000);
	ck(ra != 0 && !strstr(c.said, "SAVED") && !exists(c.out), "a cut one is not said to be the new one", "exit %d, %s", ra, c.said);
	ck(same_file(part, p2) && same_file(list, l2), "nor touched", "it is");
	unlink(part);
	unlink(list);
	unlink(p2);
	unlink(l2);
	for (int i = 0; i < 5; i++) unlink(out[i]);
}

/* Its name is another's as it starts, who takes that file away: as the Album
 * does with one that has nothing in it */
static void in_use(void)
{
	char part[600];
	double ms = 0;
	pid_t pid;
	job j;
	int r;

	printf("its name in use as it starts\n");
	snprintf(part, sizeof part, "%s/.used.mp4.part", g_dir);
	if (!(pid = fork())) {
		const int fd = open(part, O_RDWR | O_CREAT, 0644);

		flock(fd, LOCK_EX);
		(void)!write(fd, "x", 1);
		usleep(1500000);
		unlink(part);
		_exit(0);
	}
	for (int i = 0; i < 100 && size_of(part) != 1; i++) usleep(20000);
	start(&j, "used.mp4", 32000, 60, 4.0 / 3, NULL);
	play(&j, 3, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, 3 * 32000);
	waitpid(pid, NULL, 0);
	sscanf(j.said, "SAVED\tms=%lf", &ms);
	ck(r == 0 && near(ms, 3000, 2) && exists(j.out) && !exists(part), "it waits, and has a file of its own", "exit %d, %s", r, j.said);
	unlink(j.out);
}

/* Its name is a cut recording's, or comes to be a video's while it records:
 * neither is written over */
static void taken(void)
{
	char part[600], b[500];
	job j;
	FILE *f;
	int r;

	printf("its name taken\n");
	memset(b, 0x5a, sizeof b);
	snprintf(part, sizeof part, "%s/.taken.mp4.part", g_dir);
	if ((f = fopen(part, "wb"))) {
		fwrite(b, 1, sizeof b, f);
		fclose(f);
	}
	start(&j, "taken.mp4", 32000, 60, 4.0 / 3, NULL);
	play(&j, 1, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, 32000);
	ck(r != 0 && size_of(part) == (long)sizeof b && !exists(j.out), "a cut recording that has it stays as it is", "exit %d, %ld bytes", r, size_of(part));
	unlink(part);

	snprintf(part, sizeof part, "%s/.late.mp4.part", g_dir);
	start(&j, "late.mp4", 32000, 60, 4.0 / 3, NULL);
	play(&j, 3, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	if ((f = fopen(j.out, "wb"))) {
		fwrite("mine", 1, 4, f);
		fclose(f);
	}
	r = stop(&j, 3 * 32000);
	ck(r != 0 && size_of(j.out) == 4, "a video that has it is not written over", "exit %d, %ld bytes", r, size_of(j.out));
	ck(exists(part) && finish_it(part) == 0, "and the new one waits beside it, whole", "exit %d", r);
	unlink(part);
	unlink(j.out);
}

/* ---- the whole system ---------------------------------------------------- */

static const char *g_zycap;
static char g_sock[100];

static pid_t capture_start(const char *fmt)
{
	char *argv[] = { (char *)(uintptr_t)g_zycap, "--sock", g_sock, NULL };
	pid_t pid = -1;

	setenv("ZYCAP_FAKE_FMT", fmt, 1);
	posix_spawn(&pid, g_zycap, NULL, NULL, argv, environ);
	return pid;
}

/* The screen's program: what it says of the picture (cap_say), and its answer */
static bool screen_says(int fd, uint32_t what)
{
	cap_say s = { what };

	return send(fd, &s, sizeof s, 0) == (ssize_t)sizeof s && recv(fd, &s, sizeof s, 0) == (ssize_t)sizeof s && s.say == what;
}

static int screen(void)
{
	const cap_hello h = { CAP_MAGIC, CAP_VERSION, CAP_SCREEN, 0, 0, 0, "the check" };
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	cap_welcome w;

	snprintf(a.sun_path, sizeof a.sun_path, "%s", g_sock);
	for (int i = 0; i < 150; i++) {
		const int fd = socket(AF_UNIX, CAP_SOCK_KIND, 0);

		if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && send(fd, &h, sizeof h, 0) == (ssize_t)sizeof h &&
		    recv(fd, &w, sizeof w, 0) == (ssize_t)sizeof w)
			return fd;
		close(fd);
		usleep(20000);
	}
	return -1;
}

static void start_system(job *j, const char *name)
{
	posix_spawn_file_actions_t fa;
	int sv[2];

	memset(j, 0, sizeof *j);
	snprintf(j->out, sizeof j->out, "%s/%s", g_dir, name);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--capture", g_sock, "--out", j->out, "--fps", "30", NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
}

/* Each flash seen where it is heard, a second from the one before */
static void flashes(const got *g, int least)
{
	double worst = 0, apart = 0;

	ck(g->nfv >= least && g->nfv == g->nfa, "every flash is there, seen and heard", "%d seen, %d heard", g->nfv, g->nfa);
	for (int i = 0; i < g->nfv && i < g->nfa; i++) {
		const double off = g->flash_v[i] - g->flash_a[i];

		if (fabs(off) > fabs(worst)) worst = off;
		if (i && fabs(g->flash_a[i] - g->flash_a[i - 1] - 1) > apart) apart = fabs(g->flash_a[i] - g->flash_a[i - 1] - 1);
	}
	/* The panel is looked at 30 times a second */
	ck(fabs(worst) < 0.040, "the picture is with its sound", "%.1f ms off", worst * 1000);
	ck(apart < 0.003, "and each a second after the last", "%.1f ms off", apart * 1000);
}

static int system_check(void)
{
	static const char *const fmts[] = { "nv12", "xrgb", "i420", "rgb565" };
	double ms = -1;
	pid_t cap;
	job j;
	got g;
	int r, s;

	for (size_t i = 0; i < sizeof fmts / sizeof *fmts; i++) {
		char name[32];

		printf("the system's, %s\n", fmts[i]);
		snprintf(name, sizeof name, "sys-%s.mp4", fmts[i]);
		cap = capture_start(fmts[i]);
		s = screen();
		screen_says(s, CAP_CLEAR);
		start_system(&j, name);
		usleep(i ? 3200000 : 5700000);   /* its end far from a flash */
		r = stop(&j, 0);
		sscanf(j.said, "SAVED\tms=%lf", &ms);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && g.w == 320 && g.h == 240 && ms > (i ? 2900 : 5400) && ms < (i ? 3300 : 5800), "saved, and as long as it ran",
		   "exit %d, %dx%d, %s", r, g.w, g.h, j.said);
		ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01) && g.rate == 48000, "the panel's shape, the codec's rate", "%d:%d %d", g.sar_n,
		   g.sar_d, g.rate);
		ck(near(g.vlen, g.alen, 0.05) && near(g.vlen, ms / 1000, 0.03), "both to the end", "%.3f %.3f", g.vlen, g.alen);
		/* 0x204060, whichever way it came */
		ck(near(g.y0, 66, 3) && near(g.u0, 147, 3) && near(g.v0, 112, 3), "the colors are the colors", "%u %u %u", g.y0, g.u0, g.v0);
		ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
		flashes(&g, i ? 2 : 5);
		if (i) {
			kill(cap, SIGTERM);
			waitpid(cap, NULL, 0);
			close(s);
			continue;
		}

		/* From its own start: the second, third and fourth flash while it hides */
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
		cap = capture_start(fmts[i]);
		s = screen();
		screen_says(s, CAP_CLEAR);
		printf("a screen that hides in the middle\n");
		start_system(&j, "hides.mp4");
		usleep(1500000);
		ck(screen_says(s, CAP_HIDE), "is answered", "not");
		usleep(3000000);
		screen_says(s, CAP_CLEAR);
		usleep(1200000);
		r = stop(&j, 0);
		read_back(j.out, &g);
		ck(r == 0 && g.nfv == 2 && g.nfa == 2, "its flashes are neither seen nor heard", "exit %d, %d and %d", r, g.nfv, g.nfa);
		ck(near(g.vlen, 5.7, 0.3) && near(g.vlen, g.alen, 0.05), "and it runs on", "%.3f %.3f", g.vlen, g.alen);
		ck((g.crgb & 0xff) > 0x40, "the cover is not the card", "%06x", g.crgb);

		printf("the capture killed in the middle\n");
		start_system(&j, "killed.mp4");
		usleep(2200000);
		kill(cap, SIGKILL);
		waitpid(cap, NULL, 0);
		usleep(300000);
		r = stop(&j, 0);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && near(g.vlen, 2.1, 0.3), "what there was is a whole file", "exit %d, %.3f, %s", r, g.vlen, j.said);
		close(s);
	}

	/* Dark from the second look on, while the size waits for the sixth, and
	 * the capture gives what stands still again after a second only */
	printf("a picture that changes before the size is known\n");
	setenv("ZYCAP_FAKE_FIRST", "1", 1);
	for (int i = 0; i < 2; i++) {
		char barred[120];

		cap = capture_start("nv12");
		s = screen();
		screen_says(s, CAP_CLEAR);
		if (i) {               /* a file where its folder would be */
			snprintf(barred, sizeof barred, "%s/barred", g_dir);
			close(open(barred, O_CREAT | O_WRONLY | O_CLOEXEC, 0644));
		}
		start_system(&j, i ? "barred/x.mp4" : "changes.mp4");
		usleep(1600000);
		r = stop(&j, 0);
		if (i) {
			ck(r == 1 && !strncmp(j.said, "FAILED\twhy=", 11), "and where the first could not be kept, it says why", "exit %d, %s", r, j.said);
			unlink(barred);
		} else {
			read_back(j.out, &g);
			ck(r == 0 && g.dark_v >= 0 && g.dark_v < 0.5, "is in the file as it came", "exit %d, at %.3f of %.3f", r, g.dark_v, g.vlen);
		}
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
	}
	unsetenv("ZYCAP_FAKE_FIRST");

	printf("a recording that is nobody's child\n");
	{
		char door[120], last[130], got_[600] = "", word[600] = "";
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--capture", g_sock, "--out", j.out, "--fps", "30", "--ctl", door, "--most", "60000", NULL };
		pid_t p, q;
		int st = -1, fd = -1;
		FILE *f;

		snprintf(door, sizeof door, "%s/r", g_dir);
		snprintf(last, sizeof last, "%s.last", door);
		snprintf(a.sun_path, sizeof a.sun_path, "%s", door);
		cap = capture_start("nv12");
		s = screen();
		screen_says(s, CAP_CLEAR);
		snprintf(j.out, sizeof j.out, "%s/alone.mp4", g_dir);
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		usleep(1600000);
		posix_spawn(&q, g_zyrec, NULL, NULL, argv, environ);
		waitpid(q, &st, 0);
		ck(WIFEXITED(st) && WEXITSTATUS(st) == 3, "a second one has no place", "%x", st);
		fd = socket(AF_UNIX, SOCK_STREAM, 0);
		r = connect(fd, (struct sockaddr *)&a, sizeof a);
		(void)!read(fd, got_, sizeof got_ - 1);
		ms = -1;
		sscanf(got_, "REC\tms=%lf", &ms);
		ck(!r && ms > 800 && ms < 2600 && strstr(got_, j.out), "who comes to its door hears how long it has run", "%d, %s", r, got_);
		close(fd);
		usleep(300000);
		fd = socket(AF_UNIX, SOCK_STREAM, 0);
		r = connect(fd, (struct sockaddr *)&a, sizeof a);
		(void)!read(fd, got_, sizeof got_ - 1);
		(void)!write(fd, "STOP\n", 5);
		memset(got_, 0, sizeof got_);
		(void)!read(fd, got_, sizeof got_ - 1);
		close(fd);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(!strncmp(got_, "SAVED\tms=", 9) && WIFEXITED(st) && !WEXITSTATUS(st) && g.ok && g.vlen > 1.2, "stopped there, by another than it was first heard by", "%s %x %.3f", got_, st, g.vlen);
		if ((f = fopen(last, "r"))) {
			(void)!fgets(word, sizeof word, f);
			fclose(f);
		}
		ck(!strncmp(word, "SAVED\tms=", 9) && strstr(word, "full=0") && strstr(word, j.out) && !exists(door), "its last word is left beside the door", "%s", word);

		/* Each a name of its own: a recording never takes one that a file has */
		argv[10] = "1500";
		snprintf(j.out, sizeof j.out, "%s/alone-most.mp4", g_dir);
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(WIFEXITED(st) && !WEXITSTATUS(st) && near(g.vlen, 1.5, 0.1), "it ends by itself when its time is out", "%x %.3f", st, g.vlen);

		argv[10] = "0";
		snprintf(j.out, sizeof j.out, "%s/alone-off.mp4", g_dir);
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		usleep(1500000);
		kill(p, SIGTERM);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(WIFEXITED(st) && !WEXITSTATUS(st) && g.ok && g.vlen > 0.8, "a power-off saves it", "%x %.3f", st, g.vlen);
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
		unlink(last);
	}

	printf("the size, by how full the GPU is\n");
	for (int i = 0; i < 3; i++) {
		static const char *const busy[] = { "9", "2", "9" }, *const names[] = { "gpu-full.mp4", "gpu-room.mp4", "gpu-short.mp4" };
		const char *saved;

		/* Full; with room; and full, but over before that was known */
		setenv("ZYCAP_FAKE_BUSY", busy[i], 1);
		cap = capture_start("nv12");
		s = screen();
		screen_says(s, CAP_CLEAR);
		start_system(&j, names[i]);
		usleep(i == 2 ? 120000 : 3400000);
		r = stop(&j, 0);
		saved = strstr(j.said, "SAVED");
		ms = -1;
		if (saved) sscanf(saved, "SAVED\tms=%lf", &ms);
		read_back(j.out, &g);
		if (i == 2) {
			ck(r == 0 && g.ok && g.w == 320 && ms > 0 && ms < 600, "stopped before it is known: a whole file", "exit %d, %d, %s", r, g.w, j.said);
		} else if (i == 1) {
			ck(r == 0 && g.w == 320 && g.h == 240 && !strstr(j.said, "HALF"), "room: the panel's size", "%dx%d, %s", g.w, g.h, j.said);
			flashes(&g, 2);
		} else {
			ck(r == 0 && g.w == 160 && g.h == 120 && !strncmp(j.said, "HALF\n", 5), "full: half of each side, and it says so", "%dx%d, %s", g.w, g.h, j.said);
			ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "the panel's shape", "%d:%d", g.sar_n, g.sar_d);
			ck(ms > 3000 && ms < 3700 && near(g.vlen, g.alen, 0.05), "from its first moment, the one before that was known", "%.0f, %.3f %.3f", ms, g.vlen, g.alen);
			ck(near(g.y0, 66, 3) && near(g.u0, 147, 3) && near(g.v0, 112, 3), "the first picture made smaller is the picture", "%u %u %u", g.y0, g.u0, g.v0);
			flashes(&g, 2);
		}
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
	}
	unsetenv("ZYCAP_FAKE_BUSY");

	printf("the core\n");
	{
		static const int even[] = { 40, 38, 41, 30 }, one[] = { 90, 60, 20, 60 };

		ck(core_pick(even, 4, -1) == 3, "at first the one the others leave most of", "%d", core_pick(even, 4, -1));
		ck(core_pick(even, 4, 0) == 0, "not from one to another that is much the same", "%d", core_pick(even, 4, 0));
		ck(core_pick(one, 4, 0) == 2, "but from one that a game fills", "%d", core_pick(one, 4, 0));
		ck(core_pick(one, 1, 0) == 0 && core_pick(one, 0, -1) == -1 && core_pick(one, 2, 3) == 1, "one alone, none, and one that is off", "%s", "no");
	}

	printf("no capture to join\n");
	start_system(&j, "nothing.mp4");
	r = stop(&j, -1);
	ck(r == 1 && !strncmp(j.said, "FAILED\twhy=", 11) && access(j.out, F_OK) != 0, "says so, and leaves nothing", "exit %d, %s", r, j.said);
	printf(fails ? "zyrec: %d FAILED\n" : "zyrec: ok\n", fails);
	return fails ? 1 : 0;
}

/* `--trim`: 0 and the part of `from`, or why not */
static int trim_it(const char *from, const char *a, const char *b, const char *to)
{
	const pid_t pid = fork();
	int st;

	if (!pid) {
		dup2(open("/dev/null", O_RDWR), RECP_FD);
		execl(g_zyrec, g_zyrec, "--trim", from, "--from", a, "--to", b, "--out", to, (char *)NULL);
		_exit(127);
	}
	waitpid(pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* A part of a recording, begun between two key pictures */
static void trimmed(void)
{
	char whole[600], one[600], two[600], part[600], junk[600];
	got w, g;
	job j;
	int r;

	printf("a part of one\n");
	start(&j, "whole.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, 8, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	stop(&j, (int64_t)(8 * j.rate));
	snprintf(whole, sizeof whole, "%s/whole.mp4", g_dir);
	snprintf(one, sizeof one, "%s/one-trim.mp4", g_dir);
	snprintf(two, sizeof two, "%s/two-trim.mp4", g_dir);
	read_back(whole, &w);
	r = trim_it(whole, "2500", "6500", one);
	read_back(one, &g);
	ck(r == 0 && g.ok && near(g.vlen, 4, 0.03) && near(g.alen, 4, 0.03), "four seconds of eight, from between two key pictures", "exit %d, %.3f and %.3f s", r, g.vlen, g.alen);
	ck(near(g.frames, 4 * 60.0988, 1), "its pictures and no more: a player drops what is before it", "%d", g.frames);
	ck(g.w == w.w && g.h == w.h && g.sar_n == w.sar_n && g.sar_d == w.sar_d && g.rate == w.rate, "as large, and its shape and sound the same", "%dx%d", g.w, g.h);
	/* The whole one's flashes are at each second: at 3, 4, 5 and 6 of it */
	ck(g.nfv == 4 && near(g.flash_v[0], 0.5, 0.02) && near(g.flash_v[3], 3.5, 0.02), "begun at the very picture", "%d, the first at %.3f", g.nfv, g.flash_v[0]);
	ck(g.nfa == 4 && near(g.flash_a[0], g.flash_v[0], 0.03) && near(g.flash_a[3], g.flash_v[3], 0.03), "the sound with its picture", "%d, at %.3f and %.3f",
	   g.nfa, g.flash_a[0], g.flash_a[3]);
	ck(near(g.hz, w.hz, 2), "at its pitch", "%.1f of %.1f Hz", g.hz, w.hz);
	ck(g.cw == g.w && g.ch == g.h, "with a cover", "%dx%d", g.cw, g.ch);
	snprintf(part, sizeof part, "%s/.one-trim.mp4.part", g_dir);
	snprintf(junk, sizeof junk, "%s/.one-trim.mp4.list", g_dir);
	ck(!exists(part) && !exists(junk), "and nothing left beside it", "%d %d", exists(part), exists(junk));
	r = trim_it(one, "1200", "2700", two);
	read_back(two, &g);
	ck(r == 0 && near(g.vlen, 1.5, 0.03) && near(g.frames, 1.5 * 60.0988, 1) && g.nfv == 2 && near(g.flash_v[0], 0.3, 0.02) && near(g.flash_v[1], 1.3, 0.02), "a part of that one",
	   "exit %d, %.3f s, %d pictures, a flash at %.3f", r, g.vlen, g.frames, g.flash_v[0]);
	snprintf(junk, sizeof junk, "%s/junk.mp4", g_dir);
	snprintf(two, sizeof two, "%s/junk-trim.mp4", g_dir);
	snprintf(part, sizeof part, "%s/.junk-trim.mp4.part", g_dir);
	copy_to(whole, junk);
	if (truncate(junk, size_of(whole) - 2000) != 0) perror(junk);
	r = trim_it(junk, "1000", "3000", two);
	ck(r == 1 && !exists(two) && !exists(part), "one that ends inside its index: none, and nothing left", "exit %d", r);
	r = trim_it(whole, "9000", "9500", two);
	ck(r == 1 && !exists(two) && !exists(part), "after its end: none", "exit %d", r);
}

int main(int argc, char **argv)
{
	/* What is said before it is stopped is in the log */
	setvbuf(stdout, NULL, _IOLBF, 0);
	char part[600];
	struct stat st;
	double ms = -1;
	job j;
	got g;
	int r;

	if (argc == 5 && !strcmp(argv[1], "--capture")) {
		g_zyrec = argv[2];
		g_dir = argv[3];
		g_zycap = argv[4];
		snprintf(g_sock, sizeof g_sock, "%s/s", g_dir);
		signal(SIGPIPE, SIG_IGN);
		av_log_set_level(AV_LOG_ERROR);
		return system_check();
	}
	if (argc == 4 && !strcmp(argv[1], "--trimmed")) {
		g_zyrec = argv[2];
		g_dir = argv[3];
		signal(SIGPIPE, SIG_IGN);
		av_log_set_level(AV_LOG_ERROR);
		trimmed();
		return fails != 0;
	}
	if (argc != 3) return 2;
	if (!strcmp(argv[1], "--read")) {
		av_log_set_level(AV_LOG_ERROR);
		read_back(argv[2], &g);
		if (!g.ok) return 1;
		printf("codec=%s w=%d h=%d sar=%d:%d frames=%d v=%.4f a=%.4f rate=%d longest=%.4f cover=%dx%d\n", g.h264 ? "h264" : "other", g.w, g.h, g.sar_n, g.sar_d,
		       g.frames, g.vlen, g.alen, g.rate, g.long_v, g.cw, g.ch);
		return 0;
	}
	g_zyrec = argv[1];
	g_dir = argv[2];
	signal(SIGPIPE, SIG_IGN);
	av_log_set_level(AV_LOG_ERROR);

	printf("a Super Nintendo game's: 256x224 RGB565 at 60.0988, sound at 32040.5, shown 4:3\n");
	start(&j, "snes.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, 5, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.snes.mp4.part", g_dir);
	for (int i = 0; i < 100 && !exists(part); i++) usleep(20000);
	ck(exists(part) && !exists(j.out), "written under a name nothing lists", "%d %d", exists(part), exists(j.out));
	{
		const int fd = open(part, O_RDONLY);

		ck(fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0, "and locked while it is", "not locked");
		close(fd);
	}
	r = stop(&j, (int64_t)(5 * j.rate));
	sscanf(j.said, "SAVED\tms=%lf", &ms);
	ck(r == 0 && near(ms, 5000, 2), "saved, and says how long it is", "exit %d, %s", r, j.said);
	ck(exists(j.out) && !exists(part), "in its place, the other name gone", "%d %d", exists(j.out), exists(part));
	snprintf(part, sizeof part, "%s/.snes.mp4.list", g_dir);
	ck(!exists(part), "and its list", "still there");
	read_back(j.out, &g);
	/* What a browser, a phone and a chat all play: MPEG-4 Part 2 has no picture in most browsers */
	ck(g.h264 && g.avcc && (g.profile == 66 || g.profile == 77 || g.profile == 100) && g.level <= 41 && g.pix == AV_PIX_FMT_YUV420P,
	   "H.264 that anything plays", "H.264 %d, its head %d, profile %d, level %d, format %d", g.h264, g.avcc, g.profile, g.level, g.pix);
	ck(g.late == 0 && g.key > 1.9 && g.key < 2.1, "each picture after the one before, a key one every two seconds", "%d late, %.3f s", g.late, g.key);
	ck(g.ok && g.w == 256 && g.h == 224, "the game's own size", "%dx%d", g.w, g.h);
	ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "in the shape the screen shows it at", "%d:%d", g.sar_n, g.sar_d);
	ck(g.frames == (int)(5 * 60.0988 + 0.5), "every frame", "%d", g.frames);
	ck(near(g.vlen, 5, 0.02) && near(g.alen, 5, 0.03) && near(g.vlen, g.alen, 0.05), "five seconds of both, within 50 ms",
	   "picture %.3f, sound %.3f", g.vlen, g.alen);
	ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
	together(&g, 4, 60.0988);
	/* 0x204060 in BT.601 at studio range: 71, 147, 108 */
	ck(near(g.y0, 71, 4) && near(g.u0, 147, 4) && near(g.v0, 108, 4), "the colors are the colors", "%u %u %u", g.y0, g.u0, g.v0);
	/* Of 1, 2 and 4 seconds the last two are kept, and the older of them is
	 * the cover: the flash at 2 s */
	ck(g.cw == 256 && g.ch == 224 && g.crgb == 0xffffff, "a cover, the frame at 2 s at the game's size", "%dx%d %06x", g.cw, g.ch, g.crgb);

	printf("frames that never came, and a third of a second of sound\n");
	start(&j, "dropped.mp4", 44100, 60, 4.0 / 3, NULL);
	play(&j, 4, 320, 240, RECP_RGB565, one_in_three, 1.3, 1.65, 0);
	r = stop(&j, 4 * 44100);
	read_back(j.out, &g);
	/* One more than came: the last picture said again at the end, where it
	 * was one of the dropped */
	ck(r == 0 && (g.frames == 160 || g.frames == 161), "the others are there", "exit %d, %d", r, g.frames);
	ck(near(g.vlen, 4, 0.02) && near(g.vlen, g.alen, 0.05), "and as long as it was", "%.3f %.3f", g.vlen, g.alen);
	together(&g, 3, 60);

	printf("a frame twice the size from the middle on, and pixels of 4 bytes\n");
	start(&j, "size.mp4", 48000, 50, 4.0 / 3, NULL);
	play(&j, 4, 256, 224, RECP_XRGB8888, NULL, 0, 0, 1.5);
	r = stop(&j, 4 * 48000);
	read_back(j.out, &g);
	ck(r == 0 && g.w == 256 && g.h == 224 && g.frames == 200, "one file of the first size, every frame in it", "exit %d %dx%d, %d", r, g.w, g.h, g.frames);
	together(&g, 3, 50);

	printf("nothing on the screen when the cover's turn comes\n");
	{
		static const struct { const char *file, *what; double s, dark0, dark1; unsigned from, to; } dark[] = {
			/* 1, 2, 4 and 8 seconds have their turn, and 4's is the cover */
			{ "dark.mp4",  "the picture that comes after, not the black", 10, 3.9, 4.5, 0x80, 0xff },
			{ "long.mp4",  "however long that takes",                     10, 3.9, 6.5, 0x80, 0xff },
			{ "short.mp4", "a recording of a second that starts black",   1, 0, 0.4, 0x40, 0xff },
			{ "black.mp4", "all of it black, a black one",                3, 0, 9, 0, 0 },
		};

		for (size_t i = 0; i < sizeof dark / sizeof *dark; i++) {
			g_scene.on = true;
			g_scene.dark0 = dark[i].dark0;
			g_scene.dark1 = dark[i].dark1;
			start(&j, dark[i].file, 32000, 60, 4.0 / 3, NULL);
			play(&j, dark[i].s, 256, 224, RECP_XRGB8888, NULL, 0, 0, 0);
			r = stop(&j, (int64_t)(dark[i].s * 32000));
			read_back(j.out, &g);
			ck(r == 0 && g.cw == 256 && g.ch == 224 && (g.crgb & 0xff) >= dark[i].from && (g.crgb & 0xff) <= dark[i].to,
			   dark[i].what, "exit %d %dx%d %06x", r, g.cw, g.ch, g.crgb);
		}
		g_scene.on = false;
	}

	printf("odd sides, and a picture that stands still\n");
	start(&j, "odd.mp4", 22050, 59.94, 4.0 / 3, NULL);
	play(&j, 3, 257, 243, RECP_RGB565, all_but_first, 0, 0, 0);
	r = stop(&j, 3 * 22050);
	read_back(j.out, &g);
	ck(r == 0 && g.w == 258 && g.h == 244, "made even", "exit %d %dx%d", r, g.w, g.h);
	ck(g.cw == 257 && g.ch == 243 && g.crgb == 0x204062, "its cover the frame itself", "%dx%d %06x", g.cw, g.ch, g.crgb);
	ck(g.frames == 2 && near(g.vlen, 3, 0.02) && near(g.vlen, g.alen, 0.05), "the one frame is there to the end",
	   "%d frames, %.3f %.3f", g.frames, g.vlen, g.alen);

	printf("Diatom gone with no word\n");
	start(&j, "gone.mp4", 32000, 60, 1, NULL);
	play(&j, 2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, -1);
	read_back(j.out, &g);
	ck(r == 0 && g.ok && near(g.vlen, 2, 0.02) && near(g.alen, 2, 0.05), "what came is a whole file", "exit %d, %.3f %.3f", r, g.vlen, g.alen);
	ck(near((double)g.w * g.sar_n / (g.sar_d ? g.sar_d : 1) / g.h, 1, 0.01), "a square one", "%d:%d", g.sar_n, g.sar_d);

	cut_short();
	small();
	by_seconds();
	pitch();
	same_clock();
	five_minutes();
	in_use();
	taken();

	printf("a card with no room left\n");
	start(&j, "full.mp4", 32000, 60, 1, "999999999999999999");
	play(&j, 2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, 64000);
	ck(r == 1 && !strncmp(j.said, "FULL\nFAILED\twhy=", 16), "says so, and there is no recording of one frame", "exit %d, %s", r, j.said);
	ck(access(j.out, F_OK) != 0, "nor a file", "%s", j.out);

	printf("a fault in the middle\n");
	start(&j, "fault.mp4", 32000, 60, 1, NULL);
	play(&j, 5, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	message(&j, RECP_FRAME, -1, NULL, 0, NULL, 0);
	r = stop(&j, 5 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "SAVED\tms=", 9), "what there is of it is saved, and said to be", "exit %d, %s", r, j.said);
	ck(g.ok && g.vlen > 3.5 && g.vlen < 5.1 && near(g.vlen, g.alen, 0.15), "to a second before it", "%.3f %.3f", g.vlen, g.alen);
	r = in_folder();
	start(&j, "early.mp4", 32000, 60, 1, NULL);
	play(&j, 0.3, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	message(&j, RECP_FRAME, -1, NULL, 0, NULL, 0);
	ck(stop(&j, 32000) == 1 && !strncmp(j.said, "FAILED\twhy=", 11) && in_folder() == r, "a third of a second of it: none, and nothing left", "%s, %d files, not %d", j.said, in_folder(), r);

	/* Seconds of it, and a list that says a moment: how long it was is what
	 * its own zyrec knows, and the list is no proof of it */
	{
		char part[600], list[600];
		off_t was = -1, n;
		mp4_is h = { 0 };
		int fd;

		start(&j, "listcut.mp4", 32000, 60, 1, NULL);
		play(&j, 5, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
		snprintf(part, sizeof part, "%s/.listcut.mp4.part", g_dir);
		snprintf(list, sizeof list, "%s/.listcut.mp4.list", g_dir);
		for (int i = 0; i < 100 && (n = size_of(part)) != was; i++) was = n, usleep(300000);
		if ((fd = open(list, O_RDONLY)) >= 0) {
			(void)!pread(fd, &h, sizeof h, 0);
			close(fd);
		}
		(void)!truncate(list, (off_t)sizeof h + h.v_head + h.a_head + 2 * (off_t)sizeof(mp4_row));
		message(&j, RECP_FRAME, -1, NULL, 0, NULL, 0);
		r = stop(&j, 5 * 32000);
		ck(n > 1000 && (size_of(part) >= n || exists(j.out)), "five seconds of it with a list of a moment: never taken away", "exit %d, %s", r, j.said);
		unlink(part);
		unlink(list);
		unlink(j.out);
	}
	/* Half a second, whole, whose name another file took meanwhile */
	{
		char part[600], list[600];

		start(&j, "half.mp4", 32000, 60, 1, NULL);
		play(&j, 0.5, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
		snprintf(part, sizeof part, "%s/.half.mp4.part", g_dir);
		snprintf(list, sizeof list, "%s/.half.mp4.list", g_dir);
		for (int i = 0; i < 100 && !exists(list); i++) usleep(20000);
		bytes_to(j.out, "taken", 5);
		r = stop(&j, 16000);
		ck(r == 1 && size_of(j.out) == 5 && size_of(part) > 100, "half a second, and its name taken meanwhile: both are kept", "exit %d, %s", r, j.said);
		unlink(part);
		unlink(list);
		unlink(j.out);
	}

	printf("a card that takes no more, all of a sudden\n");
	most_a_file(12000000);
	start(&j, "stuck.mp4", 32000, 60, 1, NULL);
	most_a_file(0);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "SAVED\tms=", 9), "what it took is saved, and said to be", "exit %d, %s", r, j.said);
	ck(g.ok && size_of(j.out) > 9000000 && size_of(j.out) <= 12000000 && near(g.vlen, g.alen, 0.15), "whole", "%.3f %.3f, %lld bytes", g.vlen, g.alen, (long long)size_of(j.out));

	printf("a file as large as one can be\n");
	g_most_bytes = "6000000";
	start(&j, "big.mp4", 32000, 60, 1, NULL);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "BIG\nSAVED\tms=", 13), "says so and is saved", "exit %d, %s", r, j.said);
	ck(g.ok && g.vlen > 0.5 && g.vlen < 15 && near(g.vlen, g.alen, 0.15), "whole, and it ends where it was said", "%.3f %.3f", g.vlen, g.alen);
	ck(size_of(j.out) > 1000000 && size_of(j.out) < 6000000, "and is no larger, its index and all", "%lld bytes", (long long)size_of(j.out));
	g_most_bytes = "0";

	printf("no place to write, and nothing to\n");
	r = in_folder();
	{
		char blocked[600];
		int fd;

		snprintf(blocked, sizeof blocked, "%s/blocked", g_dir);
		if ((fd = open(blocked, O_CREAT | O_WRONLY, 0644)) >= 0) close(fd);
		start(&j, "blocked/x.mp4", 32000, 60, 1, NULL);
		play(&j, 0.2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
		ck(stop(&j, 6400) == 1 && !strncmp(j.said, "FAILED\twhy=", 11), "says so", "%s", j.said);
		unlink(blocked);
	}
	start(&j, "none.mp4", 32000, 60, 1, NULL);
	ck(stop(&j, 0) == 1 && !strncmp(j.said, "FAILED\twhy=", 11), "a recording of no frame is none", "%s", j.said);
	ck(in_folder() == r, "and leaves nothing", "%d files, not %d", in_folder(), r);

	printf("a game that will not press small: noise, 20 s\n");
	start(&j, "noise.mp4", 32000, 60, 1, NULL);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	stat(j.out, &st);
	printf("       %.1f MB a minute, %s", (double)st.st_size * 3 / 1e6, strstr(j.said, "SAVED"));
	ck(r == 0 && st.st_size > 0, "is still a file", "exit %d", r);
	/* 173 MB a minute at the quantizer it starts with; its coarsest is a few seconds away */
	ck((double)st.st_size * 3 / 1e6 < 60, "that comes down to size in seconds", "%.1f MB a minute", (double)st.st_size * 3 / 1e6);

	printf("noise for 5 s, then a calm picture\n");
	start(&j, "calm.mp4", 32000, 60, 1, NULL);
	{
		static uint16_t px[256 * 224];
		static int q[30 * 60];
		const recp_frame f = { 256, 224, RECP_RGB565, 0 };
		unsigned s = 1;
		int n, top = 0, jump = 0;

		for (int i = 0; i < 30 * 60; i++) {
			for (int k = 0; k < 256 * 224; k++)
				px[k] = i < 5 * 60 ? (uint16_t)((s = s * 1103515245u + 12345u) >> 16)
				                   : (uint16_t)(((k % 256 + i / 4) / 16 + k / 256 / 16) % 2 ? 0x2d7f : 0x1b0a);
			message(&j, RECP_FRAME, (int64_t)(i * 32000.0 / 60), &f, sizeof f, px, sizeof px);
		}
		r = stop(&j, 30 * 32000);
		n = read_q(j.out, q, 30 * 60);
		for (int i = 0; i < n; i++) {
			if (i < 5 * 60 && q[i] > top) top = q[i];
			if (i > 5 * 60 + 5 && abs(q[i] - q[i - 1]) > jump) jump = abs(q[i] - q[i - 1]);
		}
		ck(r == 0 && n == 30 * 60, "every picture says its quantizer", "%d of %d", n, 30 * 60);
		ck(top == 42, "the noise makes it as coarse as it gets", "%d", top);
		ck(jump == 1, "and it is finer again a step at a time, none to be seen", "a step of %d", jump);
		ck(n > 0 && q[n - 1] == 20, "until it is as fine as it gets", "%d", n ? q[n - 1] : -1);
	}

	printf("a DS game's two screens and a PSP's size\n");
	{
		static const struct { const char *file; int w, h; } big[] = { { "ds.mp4", 256, 384 }, { "psp.mp4", 480, 272 }, { "ps1.mp4", 640, 480 } };

		for (size_t i = 0; i < sizeof big / sizeof *big; i++) {
			start(&j, big[i].file, 44100, 60, (double)big[i].w / big[i].h, NULL);
			play(&j, 2.5, big[i].w, big[i].h, RECP_XRGB8888, NULL, 0, 0, 0);
			r = stop(&j, (int64_t)(2.5 * 44100));
			read_back(j.out, &g);
			ck(r == 0 && g.w == big[i].w && g.h == big[i].h && g.frames == 150 && g.level <= 41, big[i].file, "exit %d %dx%d, %d, level %d", r,
			   g.w, g.h, g.frames, g.level);
		}
	}

	printf(fails ? "zyrec: %d FAILED\n" : "zyrec: ok\n", fails);
	return fails ? 1 : 0;
}
