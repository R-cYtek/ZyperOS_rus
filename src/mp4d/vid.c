/* SPDX-License-Identifier: GPL-3.0-only */
/* See vid.h; the frames' layout is src/mp4frame.h.
 *
 * WHAT THIS CPU PLAYS. No hardware video decode is usable on the RK3326 under
 * this mainline kernel, so every picture is FFmpeg's software decoder on the
 * four Cortex-A35 cores. Measured on the Pixel 2 2026-11-05, decoding as fast
 * as it would go with four threads (a concert film, 23.976 fps):
 *
 *   H.264  640x360   242 fps     H.264 1280x720   68 fps
 *   H.264  854x480   142 fps     H.264 1920x1080  31 fps, all four cores
 *   HEVC   640x360    86 fps     VP9   640x360   161 fps
 *
 * So H.264 plays at full rate up to 720p, and 480p is the size worth making
 * for a 640x480 panel; HEVC and VP9 up to about 480p; 1080p only just keeps
 * up, and leans on the frame skipping below.
 *
 * AV1 is dav1d's (FFmpeg's own AV1 decoder only drives a GPU's, which this
 * one has not). Measured on the Pixel 2 2026-11-19, playing, with sound:
 * 640x480, 960x720, 1280x720 and 1440x1080 at 23.976 fps all shown whole
 * (one or two pictures dropped as each starts), 1440x1080 with dav1d on about
 * two of the four cores; 1280x720 at 60 fps whole; 1920x1080 at 30 fps with
 * 0 to 4 of every 30 dropped; 1920x1080 at 60 fps not: 4 a second shown, and
 * the picture falling behind the sound, which MP4 says (vidtry.h). */
#include "vid.h"
#include "far.h"
#include "turn.h"
#include "vidtry.h"
#include "../mp4frame.h"

#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>

/* A picture goes out this long before its time: what the launcher takes to
 * notice it (a 4 ms poll), upload it and wait for the panel's next refresh
 * (16.7 ms at most). The sound's own delay is in the clock already - the
 * player counts what is still queued in ALSA. */
#define LEAD    0.025
/* Later than this, a picture is dropped rather than shown late... */
#define LATE    0.060
/* ...unless nothing has been shown for this long, so a file too heavy for
 * the CPU still moves rather than freezing. */
#define STILL   0.200
/* Further behind than this, the decoder skips the frames no other frame is
 * built from (B-frames, mostly) until it has caught up. */
#define BEHIND  0.250
/* vid_sync to within this of where the picture is moves nothing. */
#define NEAR    0.150

static mpf_head *g_shm;
static uint32_t  g_serial;

/* mpf_head.trouble, after what it is about (format, rate_milli) */
static void set_trouble(uint32_t t)
{
	if (__atomic_load_n(&g_shm->trouble, __ATOMIC_RELAXED) != t)
		__atomic_store_n(&g_shm->trouble, t, __ATOMIC_RELEASE);
}

/* Whether the file is too big for this CPU, from the pictures shown and
 * dropped (vidtry.h has the rule and what it was measured on) */
static vidtry g_try;

static void try_restart(void) { vidtry_restart(&g_try); }

/* MP4_VIDEO_DEBUG=1: every two seconds, how many pictures went out and were
 * dropped, and how far from their time they went out (the clock minus the
 * picture's time: about -LEAD when all is well). */
static struct { bool on; double since, sum, worst; long shown, dropped, n; } g_dbg;

static void dbg_note(double off, bool shown)
{
	struct timespec t;
	double now;

	if (!g_dbg.on) return;
	clock_gettime(CLOCK_MONOTONIC, &t);
	now = (double)t.tv_sec + t.tv_nsec / 1e9;
	if (shown) {
		g_dbg.shown++;
		g_dbg.sum += off;
		g_dbg.n++;
		if (fabs(off) > fabs(g_dbg.worst)) g_dbg.worst = off;
	} else {
		g_dbg.dropped++;
	}
	if (g_dbg.since == 0) g_dbg.since = now;
	if (now - g_dbg.since >= 2.0) {
		fprintf(stderr, "mp4d: video: %.1f fps shown, %ld dropped, off %+.1f ms avg, %+.1f worst\n",
		        g_dbg.shown / (now - g_dbg.since), g_dbg.dropped,
		        g_dbg.n ? g_dbg.sum / g_dbg.n * 1000 : 0, g_dbg.worst * 1000);
		memset(&g_dbg, 0, sizeof g_dbg);
		g_dbg.on = true;
		g_dbg.since = now;
	}
}

static struct {
	pthread_mutex_t mu;
	pthread_cond_t  cv;
	unsigned        play;         /* the owner of the requested pictures */
	unsigned        req;          /* bumped by every vid_sync and vid_close */
	char            path[1024];
	double          at;
	bool            open;         /* that request is a file, not a close */
	double          heard;        /* the sound's clock... */
	struct timespec heard_t;      /* ...and when it said so */
	double          speed;        /* ...and how fast it goes */
	bool            playing;
	bool            show;
	bool            resync;       /* show came on: catch up with the sound */
	bool            quit;
	unsigned        there;        /* request at its target or out of pictures (vid_ready) */
	int             sub;          /* the text track asked for, -1 none (vid_subs) */
	unsigned        sub_req;      /* bumped as it changes */
	double          wind;         /* vid_wind's rate, 0 for none... */
	double          wind_at, wind_len;  /* ...where it began... */
	double          wind_t;       /* ...and when (mono) */
	double          wind_out;     /* the time of the picture that is out */
	int             step;         /* pictures to step, vid_step */
	double          step_at;      /* where the last one landed */
} V = { .mu = PTHREAD_MUTEX_INITIALIZER, .sub = -1, .speed = 1 };

/* Subtitles read and not yet taken (vid_sub_take), under V.mu. As many as a
 * packet run between two pictures can hold many times over: the main thread
 * takes each as it is woken. */
#define SUB_RING 32
static struct { vid_sub v[SUB_RING]; int head, n; } g_subs;
static void (*g_wake_main)(void);

static pthread_t g_th;
static bool      g_started;

typedef struct {
	char             path[1024];
	AVFormatContext *fmt;
	AVCodecContext  *cc;
	AVPacket        *pkt;
	AVFrame         *fr;
	AVFrame         *way;         /* the newest one from before skip_before */
	struct SwsContext *sws;
	int              si;
	int              ssi;         /* the text track read with it, -1 none */
	int              sub_asked;   /* ...and the one asked for, text or not */
	double           tb;          /* the stream's time base, in seconds */
	double           origin;      /* stream seconds at zero on the silence clock */
	double           fdur;        /* one frame, from the stream's rate */
	uint32_t         turn;        /* mpf_head.turn */
	bool             stream_turn; /* the stream supplied the turn, even zero */
	double           skip_before; /* after a seek: frames before this are not shown */
	double           pos;         /* the newest frame's time */
	int64_t          read;        /* the newest picture packet's, since the last seek */
	bool             flushed, eof;
	bool             decoded;     /* the decoder has given a picture */
	int              refused;     /* packets it refused before that */
	bool             quiet;       /* it winds: its words are nobody's */
	/* Of a file that is far away (far.h): the requests it answers to, and a
	 * read of it that a newer one ended */
	unsigned         req, sub_req, play;
	bool             known, cut;
} vdec;

static void say(const char *what, const char *path)
{
	const char *slash = strrchr(path, '/');

	fprintf(stderr, "mp4d: video: %s %s\n", what, slash ? slash + 1 : path);
}

/* A stream that is a picture to watch: not a cover carried as a one-frame
 * "video", which an MP3 or an M4A with art has. */
static int video_stream(AVFormatContext *fmt)
{
	unsigned i;

	for (i = 0; i < fmt->nb_streams; i++) {
		AVStream *st = fmt->streams[i];

		if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO &&
		    !(st->disposition & (AV_DISPOSITION_ATTACHED_PIC | AV_DISPOSITION_TIMED_THUMBNAILS)) &&
		    st->codecpar->width > 0 && st->codecpar->height > 0)
			return (int)i;
	}
	return -1;
}

static void vdec_close(vdec *d)
{
	if (!d) return;
	sws_freeContext(d->sws);
	av_frame_free(&d->fr);
	av_frame_free(&d->way);
	av_packet_free(&d->pkt);
	avcodec_free_context(&d->cc);
	far_close(&d->fmt);
	free(d);
}

/* Text track `stream` of the file read with its picture, or none: a stream
 * that is not text is none */
static void vdec_subs(vdec *d, int stream)
{
	if (d->ssi >= 0) d->fmt->streams[d->ssi]->discard = AVDISCARD_ALL;
	d->ssi = -1;
	d->sub_asked = stream;
	if (stream < 0 || (unsigned)stream >= d->fmt->nb_streams ||
	    !subs_is_text(avcodec_get_name(d->fmt->streams[stream]->codecpar->codec_id)))
		return;
	d->fmt->streams[stream]->discard = AVDISCARD_DEFAULT;
	d->ssi = stream;
}

/* A packet of the text track: its words to the main thread */
static void sub_packet(vdec *d)
{
	const AVStream *st = d->fmt->streams[d->ssi];
	const int64_t ts = d->pkt->pts != AV_NOPTS_VALUE ? d->pkt->pts : d->pkt->dts;
	char text[SUB_TEXT];
	vid_sub *s;
	double at, dur;

	if (d->quiet || ts == AV_NOPTS_VALUE ||
	    !subs_packet(avcodec_get_name(st->codecpar->codec_id), d->pkt->data, (size_t)d->pkt->size, text, sizeof text))
		return;
	at = ts * av_q2d(st->time_base) - d->origin;
	dur = d->pkt->duration > 0 ? d->pkt->duration * av_q2d(st->time_base) : 0;
	/* A cue that straddles the first silent picture still has words
	 * left. The launcher rejects a negative start. Keep the original
	 * end, and never turn an expired cue into an open-ended one. */
	if (d->origin > 0 && at < 0) {
		if (at + dur <= 0) return;
		dur += at;
		at = 0;
	}
	pthread_mutex_lock(&V.mu);
	if (g_subs.n == SUB_RING) {
		fprintf(stderr, "mp4d: video: a subtitle nobody took, dropped\n");
		g_subs.head = (g_subs.head + 1) % SUB_RING;
		g_subs.n--;
	}
	s = &g_subs.v[(g_subs.head + g_subs.n++) % SUB_RING];
	snprintf(s->path, sizeof s->path, "%s", d->path);
	s->stream = d->ssi;
	s->at = at;
	s->dur = dur;
	snprintf(s->text, sizeof s->text, "%s", text);
	pthread_mutex_unlock(&V.mu);
	if (g_wake_main) g_wake_main();
}

/* Another request has come. Subtitles can wait for a file that is not open
 * yet. Read with no lock: a word late is the next look. */
static bool vdec_asked(const vdec *d)
{
	return __atomic_load_n(&V.req, __ATOMIC_RELAXED) != d->req || V.quit ||
	       (d->known && __atomic_load_n(&V.sub_req, __ATOMIC_RELAXED) != d->sub_req);
}

/* A read waits for its bytes: ended by that */
static bool vdec_stop(void *ctx)
{
	vdec *d = ctx;

	if (vdec_asked(d)) d->cut = true;
	return d->cut;
}

static vdec *vdec_open(const char *path, unsigned req, unsigned sub_req)
{
	vdec *d = calloc(1, sizeof *d);
	const AVCodec *codec;
	AVStream *st;
	unsigned i;

	if (!d) return NULL;
	d->ssi = d->sub_asked = -1;
	d->req = req;
	d->sub_req = sub_req;
	snprintf(d->path, sizeof d->path, "%s", path);
	if (far_open(&d->fmt, path, vdec_stop, d) < 0 ||
	    avformat_find_stream_info(d->fmt, NULL) < 0 || d->cut ||
	    (d->si = video_stream(d->fmt)) < 0)
		goto fail;
	far_ready(d->fmt);
	d->known = true;
	st = d->fmt->streams[d->si];
	/* dec.c counts silence from zero, like still_there's packet times.
	 * A real sound stream keeps its timestamps, including any delay
	 * between sound and picture. Decide before discarding other tracks. */
	if (st->start_time > 0) {
		const AVCodec *audio = NULL;

		if (av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &audio, 0) < 0)
			d->origin = st->start_time * av_q2d(st->time_base);
	}
	/* What it is, for MP4's words should it not play (mpf_head.trouble) */
	snprintf(g_shm->format, sizeof g_shm->format, "%s", avcodec_get_name(st->codecpar->codec_id));
	g_shm->rate_milli = st->avg_frame_rate.num > 0 && st->avg_frame_rate.den > 0
	                    ? (uint32_t)(av_q2d(st->avg_frame_rate) * 1000 + 0.5) : 0;
	/* Only the picture's packets: the sound has its own demuxer. */
	for (i = 0; i < d->fmt->nb_streams; i++)
		if ((int)i != d->si) d->fmt->streams[i]->discard = AVDISCARD_ALL;
	if (!(codec = avcodec_find_decoder(st->codecpar->codec_id))) {
		say("no decoder for", path);
		set_trouble(MPF_NO_PICTURE);
		goto fail;
	}
	if (!(d->cc = avcodec_alloc_context3(codec)) ||
	    avcodec_parameters_to_context(d->cc, st->codecpar) < 0)
		goto fail;
	/* Two threads carry anything up to 480p with room to spare (H.264 at
	 * 360p is a quarter of one core); more only for what needs them, since
	 * each frame thread holds a frame of delay and its own buffers. */
	d->cc->thread_count = st->codecpar->width * st->codecpar->height <= 640 * 480 ? 2 : 4;
	d->cc->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
	if (avcodec_open2(d->cc, codec, NULL) < 0) {
		say("cannot decode", path);
		set_trouble(MPF_NO_PICTURE);
		goto fail;
	}
	d->pkt = av_packet_alloc();
	d->fr = av_frame_alloc();
	d->way = av_frame_alloc();
	if (!d->pkt || !d->fr || !d->way) goto fail;
	d->tb = av_q2d(st->time_base);
	d->fdur = st->avg_frame_rate.num > 0 ? 1.0 / av_q2d(st->avg_frame_rate) : 1.0 / 25;
	d->stream_turn = turn_stream(st->codecpar, &d->turn);
	d->skip_before = -1;
	d->read = AV_NOPTS_VALUE;
	fprintf(stderr, "mp4d: video: %s %dx%d %.2f fps, %d threads%s\n", codec->name,
	        d->cc->width, d->cc->height, 1.0 / d->fdur, d->cc->thread_count, d->turn ? ", turned" : "");
	return d;
fail:
	vdec_close(d);
	return NULL;
}

/* Words said since longer than this before a seek's keyframe are left out: how
 * far back mpv reads for them too (demuxer-mkv-subtitle-preroll-secs-index) */
#define SUB_BACK 10.0

/* A seek starts at the picture's keyframe before `at`, and Matroska keeps a
 * line of words where it begins, so one begun before that keyframe and still
 * said would be missed. The file's index has where each line begins (the other
 * formats' demuxers seek each track to its own): the words from there to the
 * keyframe are read, and no picture of them decoded. True when it read, and
 * the file is no longer at the keyframe. */
static bool words_before(vdec *d, double at)
{
	AVStream *pic = d->fmt->streams[d->si], *sub;
	const AVIndexEntry *e;
	int64_t key, from;
	double sub_tb;

	if (d->ssi < 0 || !strstr(d->fmt->iformat->name, "matroska")) return false;
	sub = d->fmt->streams[d->ssi];
	sub_tb = av_q2d(sub->time_base);
	/* Copies: an entry is good until the next call */
	if (!(e = avformat_index_get_entry_from_timestamp(pic, (int64_t)(at / d->tb), AVSEEK_FLAG_BACKWARD))) return false;
	key = e->timestamp;
	if (!(e = avformat_index_get_entry_from_timestamp(sub, (int64_t)(at / sub_tb), AVSEEK_FLAG_BACKWARD))) return false;
	from = e->timestamp;
	if (from * sub_tb >= key * d->tb || key * d->tb - from * sub_tb > SUB_BACK) return false;
	if (av_seek_frame(d->fmt, d->si, (int64_t)(from * sub_tb / d->tb), AVSEEK_FLAG_BACKWARD) < 0) return false;
	while (av_read_frame(d->fmt, d->pkt) >= 0) {
		const int64_t ts = d->pkt->pts != AV_NOPTS_VALUE ? d->pkt->pts : d->pkt->dts;
		const bool there = d->pkt->stream_index == d->si && ts != AV_NOPTS_VALUE && ts >= key;

		if (d->pkt->stream_index == d->ssi) sub_packet(d);
		av_packet_unref(d->pkt);
		if (there) break;
	}
	return true;
}

/* Whether the keyframe a seek to `at` starts from is behind the decoder
 * already: it goes on from where it is, and decodes nothing twice. A file
 * with no index gives the last one it has read for any later place: known only
 * with one after `at` too, or it seeks. Not with words read, whose line there
 * may have begun before (words_before). */
static bool vdec_on_way(const vdec *d, double at)
{
	AVStream *st = d->fmt->streams[d->si];
	const int64_t ts = (int64_t)((at + d->origin) / d->tb);
	const AVIndexEntry *key;

	if (d->cut || d->flushed || d->eof || d->ssi >= 0 || d->read == AV_NOPTS_VALUE || at <= d->pos) return false;
	key = avformat_index_get_entry_from_timestamp(st, ts, AVSEEK_FLAG_BACKWARD);
	return key && key->timestamp <= d->read && avformat_index_get_entry_from_timestamp(st, ts, 0);
}

static void vdec_seek(vdec *d, double at)
{
	const int64_t ts = (int64_t)((at + d->origin) / d->tb);

	if (vdec_on_way(d, at)) {
		d->skip_before = at;
		try_restart();
		return;
	}
	d->read = AV_NOPTS_VALUE;
	d->cut = false;
	far_again(d->fmt);
	av_seek_frame(d->fmt, d->si, ts, AVSEEK_FLAG_BACKWARD);
	if (words_before(d, at + d->origin)) av_seek_frame(d->fmt, d->si, ts, AVSEEK_FLAG_BACKWARD);
	avcodec_flush_buffers(d->cc);
	if (!d->stream_turn && at == 0) d->turn = 0;
	av_frame_unref(d->way);
	d->flushed = d->eof = false;
	d->skip_before = at;
	d->pos = at;
	try_restart();
}

static double mono(void)
{
	struct timespec n;

	clock_gettime(CLOCK_MONOTONIC, &n);
	return (double)n.tv_sec + n.tv_nsec / 1e9;
}

/* The next frame into d->fr: 1, or 0 at the end, <0 on an error. Frames
 * before a seek's target are decoded - they have to be - and not handed out,
 * but for VDEC_WAY, the picture it has come to on its way there: another
 * request came, so the rest is for nothing, or it is `by` (mono) and nothing
 * has been shown for too long. */
#define VDEC_WAY 2
static int vdec_next(vdec *d, double *pts, double by)
{
	for (;;) {
		int r = avcodec_receive_frame(d->cc, d->fr);

		if (r == 0) {
			int64_t ts = d->fr->best_effort_timestamp;

			/* A seek can skip the very frame that carries the turn. */
			if (!d->stream_turn) turn_picture(d->fr, &d->turn);
			d->decoded = true;
			double t = ts == AV_NOPTS_VALUE ? d->pos + d->fdur : ts * d->tb - d->origin;

			d->pos = t;
			if (d->skip_before >= 0 && t < d->skip_before - d->fdur / 2) {
				if (vdec_asked(d) || mono() >= by) {
					*pts = t;
					return VDEC_WAY;
				}
				av_frame_unref(d->way);
				av_frame_move_ref(d->way, d->fr);
				continue;
			}
			av_frame_unref(d->way);
			d->skip_before = -1;
			*pts = t;
			return 1;
		}
		if (r == AVERROR_EOF) return 0;
		if (r != AVERROR(EAGAIN)) return -1;
		if (d->flushed) return 0;
		if (av_read_frame(d->fmt, d->pkt) < 0) {
			avcodec_send_packet(d->cc, NULL);      /* drain what is left */
			d->flushed = true;
			continue;
		}
		if (d->ssi >= 0 && d->pkt->stream_index == d->ssi) {
			sub_packet(d);
			av_packet_unref(d->pkt);
			continue;
		}
		/* A decoder that refuses every packet and gives nothing - the
		 * GPU-only AV1 decoder of an FFmpeg without dav1d - decodes
		 * nothing: said at once, not after reading the whole file */
		if (d->pkt->stream_index == d->si && d->pkt->dts != AV_NOPTS_VALUE) d->read = d->pkt->dts;
		if (d->pkt->stream_index == d->si && avcodec_send_packet(d->cc, d->pkt) < 0 &&
		    !d->decoded && ++d->refused >= 8) {
			av_packet_unref(d->pkt);
			return -1;
		}
		av_packet_unref(d->pkt);
	}
}

static uint32_t color_of(const AVFrame *f)
{
	if (f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P)
		return MPF_FULL;
	if (f->colorspace == AVCOL_SPC_BT709) return MPF_BT709;
	/* Untagged, the size says it: HD is 709 and SD 601, as players assume. */
	if (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720) return MPF_BT709;
	return MPF_BT601;
}

/* A plane's rows `stride` apart, each one's last pixel copied to its end:
 * the texture is drawn from the picture's own width, and filtering at the
 * right edge then meets the picture, not stale bytes (mpf_stride) */
static void pad_plane(uint8_t *dst, uint32_t stride, uint32_t w, uint32_t h)
{
	uint32_t y;

	if (stride > w)
		for (y = 0; y < h; y++) {
			uint8_t *row = dst + (size_t)y * stride;

			memset(row + w, row[w - 1], stride - w);
		}
}

static void copy_plane(uint8_t *dst, uint32_t stride, uint32_t w, uint32_t h,
                       const uint8_t *src, int pitch)
{
	uint32_t y;

	for (y = 0; y < h; y++) {
		uint8_t *row = dst + (size_t)y * stride;

		memcpy(row, src + (size_t)y * pitch, w);
		if (stride > w) memset(row + w, row[w - 1], stride - w);
	}
}

/* d->fr into the next slot, and the launcher told. */
static void publish(vdec *d, double pts)
{
	AVFrame *f = d->fr;
	uint32_t w = (uint32_t)f->width, h = (uint32_t)f->height, ow = w, oh = h, st, cst;
	bool direct = (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) &&
	              w <= MPF_MAX_W && h <= MPF_MAX_H;
	int s = mpf_begin(g_shm);
	uint8_t *y = mpf_slot_data(g_shm, s), *u, *v;

	if (!direct && (w > MPF_MAX_W || h > MPF_MAX_H)) {
		double k = fmin((double)MPF_MAX_W / w, (double)MPF_MAX_H / h);

		ow = (uint32_t)(w * k) & ~1u;
		oh = (uint32_t)(h * k) & ~1u;
	}
	st = mpf_stride(ow);
	cst = mpf_chroma(st);
	u = y + (size_t)st * oh;
	v = u + (size_t)cst * mpf_chroma(oh);
	if (direct) {
		copy_plane(y, st, w, h, f->data[0], f->linesize[0]);
		copy_plane(u, cst, mpf_chroma(w), mpf_chroma(h), f->data[1], f->linesize[1]);
		copy_plane(v, cst, mpf_chroma(w), mpf_chroma(h), f->data[2], f->linesize[2]);
	} else {
		/* 10-bit HEVC, 4:2:2, NV12 and the rest: once through swscale. */
		uint8_t *dst[4] = { y, u, v, NULL };
		int pitch[4] = { (int)st, (int)cst, (int)cst, 0 };

		d->sws = sws_getCachedContext(d->sws, (int)w, (int)h, (enum AVPixelFormat)f->format,
		                              (int)ow, (int)oh, AV_PIX_FMT_YUV420P,
		                              SWS_BILINEAR, NULL, NULL, NULL);
		if (d->sws) sws_scale(d->sws, (const uint8_t *const *)f->data, f->linesize, 0,
		                      (int)h, dst, pitch);
		pad_plane(y, st, ow, oh);
		pad_plane(u, cst, mpf_chroma(ow), mpf_chroma(oh));
		pad_plane(v, cst, mpf_chroma(ow), mpf_chroma(oh));
	}
	g_shm->slot[s].w = ow;
	g_shm->slot[s].h = oh;
	g_shm->slot[s].stride = st;
	g_shm->slot[s].color = color_of(f);
	g_shm->slot[s].serial = ++g_serial ? g_serial : ++g_serial;
	g_shm->slot[s].file = g_shm->file;
	g_shm->slot[s].pts = pts;
	if (f->sample_aspect_ratio.num > 0 && f->sample_aspect_ratio.den > 0) {
		g_shm->sar_num = (uint32_t)f->sample_aspect_ratio.num;
		g_shm->sar_den = (uint32_t)f->sample_aspect_ratio.den;
	}
	g_shm->turn = d->turn;
	mpf_publish_play(g_shm, s, d->play);
}

/* ---- winding, and single pictures ----------------------------------------
 *
 * A film can be decoded forward alone, from a picture that needs no other (a
 * keyframe), and those are up to ten seconds apart. So back goes a run at a
 * time: from a keyframe up to the one after it, some of its pictures kept,
 * small, and shown from its end to its start while the run before it is
 * decoded. A CPU that is not done by then shows what it has of that run,
 * its keyframe first: fewer pictures, and never one that stands still. */

#define WIND_FPS  12             /* pictures a second kept of a run */
#define WIND_KEEP 48             /* ...and at most: past it, every other one goes */
#define WIND_W    640            /* a kept picture's size at most, no place on the screen */
#define WIND_H    480
#define STEP_KEEP 64             /* whole ones, behind a step back, and... */
#define STEP_BYTES (24u << 20)   /* ...of these bytes at most, never under two */

typedef struct { double pts; uint32_t w, h, st, color, turn; size_t cap; uint8_t *px; } wpic;
typedef struct {
	wpic   p[WIND_KEEP];
	int    n;
	double end;                  /* its pictures are before this */
	double space;                /* seconds between two of them */
	bool   full;
} wrun;

static struct {
	bool   on;
	double rate;                 /* the direction it was begun for */
	wrun   run[2];
	int    cur;                  /* the one shown; the other is the next */
	int    fill;                 /* the one being decoded, -1 none */
	bool   start;                /* there is nothing before `cur` */
	double shown;                /* the time of the picture out */
	double shown_t;              /* and when it went (mono) */
	bool   have;                 /* forward: d->fr waits for its time */
	double pts;
} W;

static struct { wpic p[STEP_KEEP]; int n; } G_step;

static uint32_t pic_bytes(uint32_t st, uint32_t h) { return mpf_bytes(st, h); }

/* d->fr copied into `p`, no larger than maxw by maxh */
static bool pic_take(vdec *d, wpic *p, double pts, uint32_t maxw, uint32_t maxh)
{
	const AVFrame *f = d->fr;
	const double k = fmin(1, fmin((double)maxw / f->width, (double)maxh / f->height));
	uint32_t w = (uint32_t)f->width, h = (uint32_t)f->height, st, cst;
	uint8_t *dst[4];
	int pitch[4];
	size_t need;

	if (k < 1) {
		w = (uint32_t)(w * k) & ~1u;
		h = (uint32_t)(h * k) & ~1u;
	}
	if (w < 2 || h < 2) return false;
	st = mpf_stride(w);
	cst = mpf_chroma(st);
	need = pic_bytes(st, h);
	if (p->cap < need) {
		uint8_t *px = realloc(p->px, need);

		if (!px) return false;
		p->px = px;
		p->cap = need;
	}
	d->sws = sws_getCachedContext(d->sws, f->width, f->height, (enum AVPixelFormat)f->format,
	                              (int)w, (int)h, AV_PIX_FMT_YUV420P, SWS_FAST_BILINEAR, NULL, NULL, NULL);
	if (!d->sws) return false;
	dst[0] = p->px;
	dst[1] = dst[0] + (size_t)st * h;
	dst[2] = dst[1] + (size_t)cst * mpf_chroma(h);
	dst[3] = NULL;
	pitch[0] = (int)st;
	pitch[1] = pitch[2] = (int)cst;
	pitch[3] = 0;
	sws_scale(d->sws, (const uint8_t *const *)f->data, f->linesize, 0, f->height, dst, pitch);
	pad_plane(dst[0], st, w, h);
	pad_plane(dst[1], cst, mpf_chroma(w), mpf_chroma(h));
	pad_plane(dst[2], cst, mpf_chroma(w), mpf_chroma(h));
	p->pts = pts;
	p->w = w;
	p->h = h;
	p->st = st;
	p->color = color_of(f);
	p->turn = d->turn;
	return true;
}

static void pic_show(const vdec *d, const wpic *p)
{
	const int s = mpf_begin(g_shm);

	memcpy(mpf_slot_data(g_shm, s), p->px, pic_bytes(p->st, p->h));
	g_shm->slot[s].w = p->w;
	g_shm->slot[s].h = p->h;
	g_shm->slot[s].stride = p->st;
	g_shm->slot[s].color = p->color;
	g_shm->slot[s].serial = ++g_serial ? g_serial : ++g_serial;
	g_shm->slot[s].file = g_shm->file;
	g_shm->slot[s].pts = p->pts;
	g_shm->turn = p->turn;
	mpf_publish_play(g_shm, s, d->play);
}

static void pics_free(wpic *p, int n)
{
	for (int i = 0; i < n; i++) free(p[i].px);
	memset(p, 0, (size_t)n * sizeof *p);
}

static void step_forget(void)
{
	pics_free(G_step.p, STEP_KEEP);
	G_step.n = 0;
}

/* The decoder to the keyframe at or before `at`, whose picture is the next.
 * A seek goes by when a picture is decoded, and a keyframe is decoded some
 * pictures before it is shown - how many, the file's header does not say
 * reliably. So the one found is looked at, and one shown after `at` gives way
 * to the one before it. */
static void to_key(vdec *d, double at)
{
	int64_t to = (int64_t)((at + d->origin) / d->tb);

	d->cut = false;
	far_again(d->fmt);
	for (bool there = false; !there;) {
		const int64_t was = to;

		there = true;
		if (av_seek_frame(d->fmt, d->si, to, AVSEEK_FLAG_BACKWARD) < 0) break;
		while (av_read_frame(d->fmt, d->pkt) >= 0) {
			if (d->pkt->stream_index != d->si) { av_packet_unref(d->pkt); continue; }
			if (d->pkt->pts != AV_NOPTS_VALUE && d->pkt->dts != AV_NOPTS_VALUE &&
			    d->pkt->pts * d->tb - d->origin > at && d->pkt->dts <= was) {
				to = d->pkt->dts - 1;
				there = false;
				av_packet_unref(d->pkt);
			}
			break;
		}
	}
	avcodec_flush_buffers(d->cc);
	av_frame_unref(d->way);
	d->flushed = d->eof = false;
	d->read = AV_NOPTS_VALUE;
	d->skip_before = -1;
	d->pos = at;
	/* The packet looked at is the decoder's first */
	if (d->pkt->data) {
		d->read = d->pkt->dts;
		avcodec_send_packet(d->cc, d->pkt);
		av_packet_unref(d->pkt);
	}
}

/* Where the winding is. Under V.mu. */
static double wind_now(void)
{
	const double t = V.wind_at + V.wind * (mono() - V.wind_t);

	return t < 0 ? 0 : V.wind_len > 0 && t > V.wind_len ? V.wind_len : t;
}

/* The winding ended, or turned round: the decoder is anywhere, and whoever
 * plays on seeks first (d->cut) */
static void wind_end(vdec *d)
{
	if (!W.on) return;
	if (d) {
		if (W.have) av_frame_unref(d->fr);
		d->cc->skip_frame = AVDISCARD_DEFAULT;
		d->quiet = false;
		d->cut = true;
	}
	for (int i = 0; i < 2; i++) pics_free(W.run[i].p, WIND_KEEP);
	memset(&W, 0, sizeof W);
}

static void wind_begin(vdec *d, double rate, double at)
{
	wind_end(d);
	W.on = true;
	W.rate = rate;
	W.fill = -1;
	W.shown = at;
	step_forget();
	d->quiet = true;
	d->cc->skip_frame = AVDISCARD_NONREF;
	try_restart();
}

/* The newest picture of `r` at or before `t`, or its first */
static const wpic *run_at(const wrun *r, double t)
{
	int i = r->n - 1;

	while (i > 0 && r->p[i].pts > t) i--;
	return i >= 0 ? &r->p[i] : NULL;
}

static void run_begin(vdec *d, int which, double end, double rate)
{
	wrun *r = &W.run[which];

	r->n = 0;
	r->end = end;
	r->space = fabs(rate) / WIND_FPS;
	r->full = false;
	W.fill = which;
	/* A hair before it, or the keyframe at `end` itself is found again */
	to_key(d, end - d->fdur / 2);
}

/* One picture more of the run being decoded. No lock held. */
static void run_more(vdec *d)
{
	wrun *r = &W.run[W.fill];
	double pts;
	const int got = vdec_next(d, &pts, INFINITY);

	if (got <= 0 || pts >= r->end - d->fdur / 2) {
		if (got > 0) av_frame_unref(d->fr);
		/* A run with no picture: there is nothing before its end */
		if (!r->n) W.start = true;
		r->full = true;
		W.fill = -1;
		return;
	}
	if (!r->n || pts >= r->p[r->n - 1].pts + r->space) {
		if (r->n == WIND_KEEP) {
			for (int i = 1; i < WIND_KEEP / 2; i++) {
				const wpic t = r->p[i];

				r->p[i] = r->p[2 * i];
				r->p[2 * i] = t;
			}
			r->n = WIND_KEEP / 2;
			r->space *= 2;
		}
		if (pic_take(d, &r->p[r->n], pts, WIND_W, WIND_H)) r->n++;
	}
	av_frame_unref(d->fr);
}

/* One turn of winding back to `now`; false when there is nothing to do until
 * the clock has moved on. No lock held. */
static bool wind_back(vdec *d, double now, double rate)
{
	wrun *cur = &W.run[W.cur], *next = &W.run[!W.cur];
	const wpic *p;

	/* Past the start of the one shown: the one before it, whole or not */
	if (cur->n && now < cur->p[0].pts && next->n) {
		cur->n = 0;
		W.cur = !W.cur;
		cur = &W.run[W.cur];
		next = &W.run[!W.cur];
	}
	/* Past that one too, before it was even whole: from where it is now */
	if (cur->n && !next->n && now < cur->p[0].pts - 1e-6 && W.fill == W.cur) W.fill = -1;
	p = run_at(cur, now);
	/* Still being decoded, and not as far as the clock: the two meet, one
	 * going on and the other back. Its last one shown before they do would
	 * leave nothing to show until the clock was there. */
	if (p && W.fill == W.cur && p == &cur->p[cur->n - 1] && now - p->pts > cur->space) p = NULL;
	if (p && p->pts < W.shown) {
		pic_show(d, p);
		W.shown = p->pts;
		W.shown_t = mono();
	}
	if (W.fill >= 0) { run_more(d); return true; }
	if (W.start) return false;
	if (!cur->n) { run_begin(d, W.cur, now + d->fdur, rate); return true; }
	if (!next->n) {
		run_begin(d, !W.cur, fmin(cur->p[0].pts, now + d->fdur), rate);
		return true;
	}
	return false;
}

/* The same forward, where the film can be decoded as it comes: behind the
 * clock by more than BEHIND, on from the last keyframe before it */
static bool wind_forward(vdec *d, double now, double rate)
{
	if (!W.have) {
		if (d->eof) return false;
		if (vdec_next(d, &W.pts, INFINITY) <= 0) {
			if (!d->cut) d->eof = true;
			return false;
		}
		W.have = true;
	}
	if (W.pts > now) return false;
	if ((now - W.pts) / rate > BEHIND && !vdec_on_way(d, now)) {
		av_frame_unref(d->fr);
		W.have = false;
		to_key(d, now);
		return true;
	}
	if (W.pts > W.shown && mono() - W.shown_t >= 1.0 / 30) {
		publish(d, W.pts);
		W.shown = W.pts;
		W.shown_t = mono();
	}
	av_frame_unref(d->fr);
	W.have = false;
	return true;
}

/* The picture before the one at `at`: a run back from it is decoded once,
 * and its last ones kept for the steps after this */
static double step_back(vdec *d, double at)
{
	double pts;
	int keep;

	while (G_step.n && G_step.p[G_step.n - 1].pts >= at - d->fdur / 2) G_step.n--;
	if (!G_step.n) {
		to_key(d, at - d->fdur / 2);
		while (vdec_next(d, &pts, INFINITY) == 1 && pts < at - d->fdur / 2) {
			const uint32_t one = pic_bytes(mpf_stride((uint32_t)d->fr->width), (uint32_t)d->fr->height);

			keep = (int)(STEP_BYTES / one);
			keep = keep < 2 ? 2 : keep > STEP_KEEP ? STEP_KEEP : keep;
			if (G_step.n >= keep) {
				const wpic first = G_step.p[0];

				memmove(G_step.p, G_step.p + 1, (size_t)(G_step.n - 1) * sizeof first);
				G_step.p[--G_step.n] = first;
			}
			if (pic_take(d, &G_step.p[G_step.n], pts, MPF_MAX_W, MPF_MAX_H)) G_step.n++;
			av_frame_unref(d->fr);
		}
		av_frame_unref(d->fr);
	}
	/* Whoever goes on from here seeks first */
	d->cut = true;
	if (!G_step.n) return at;
	pic_show(d, &G_step.p[G_step.n - 1]);
	return G_step.p[G_step.n - 1].pts;
}

/* The picture after the one at `at` */
static double step_on(vdec *d, double at)
{
	double pts;

	if (d->cut || d->pos > at + d->fdur / 2) {
		to_key(d, at + d->fdur / 2);
	}
	while (vdec_next(d, &pts, INFINITY) == 1) {
		if (pts > at + d->fdur / 2) {
			publish(d, pts);
			av_frame_unref(d->fr);
			return pts;
		}
		av_frame_unref(d->fr);
	}
	d->cut = true;
	return at;
}

/* The sound's clock, now: where it last said, and on from there while it
 * plays - a tenth of a second at most, so a stalled sound stalls the picture
 * rather than leaving it running alone. Under V.mu. */
static double clock_now(void)
{
	double t = V.heard;

	if (V.playing) {
		struct timespec n;
		double dt;

		clock_gettime(CLOCK_MONOTONIC, &n);
		dt = (double)(n.tv_sec - V.heard_t.tv_sec) + (n.tv_nsec - V.heard_t.tv_nsec) / 1e9;
		if (dt > 0.1) dt = 0.1;
		if (dt > 0) t += dt * V.speed;
	}
	return t;
}

/* A file opened, or closed: nothing known against it */
static void try_reset(void)
{
	vidtry_reset(&g_try);
	set_trouble(MPF_FINE);
}

/* A picture shown or dropped while playing */
static void try_note(bool shown, double speed)
{
	/* Faster than it was made, dropped pictures say nothing of the file */
	if (speed > 1.001) { try_restart(); return; }
	set_trouble(vidtry_note(&g_try, mono(), shown, __atomic_load_n(&g_shm->trouble, __ATOMIC_RELAXED)));
}

/* Waits on V.cv for up to `sec`. Under V.mu. */
static void wait_for(double sec)
{
	struct timespec t;
	long ns;

	clock_gettime(CLOCK_MONOTONIC, &t);
	ns = t.tv_nsec + (long)(sec * 1e9);
	t.tv_sec += ns / 1000000000L;
	t.tv_nsec = ns % 1000000000L;
	pthread_cond_timedwait(&V.cv, &V.mu, &t);
}

static void *vthread(void *arg)
{
	vdec *d = NULL;
	unsigned seen = 0, sub_seen = 0;
	bool have = false, preroll = false;
	bool opening = false;           /* no picture of this PLAY is out yet */
	double out_at = 0;           /* the time of the picture that is out */
	double pts = 0, shown_at = 0, asked_at = 0, speed, late;
	long dropped = 0, shown = 0;

	(void)arg;
	/* The sound first: a picture late by a frame is dropped and nobody
	 * notices, a sound late by a frame is a click. The decoder's own
	 * threads are made from this one and keep its niceness. */
	setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);

	pthread_mutex_lock(&V.mu);
	while (!V.quit) {
		double now;

		if (V.req != seen) {
			char path[1024];
			double at = V.at;
			bool open = V.open;
			const int sub = V.sub;
			const unsigned play = V.play;
			const bool new_play = d && d->play != play;

			seen = V.req;
			sub_seen = V.sub_req;
			snprintf(path, sizeof path, "%s", V.path);
			V.resync = false;
			asked_at = mono();
			pthread_mutex_unlock(&V.mu);
			if (W.on) { wind_end(d); have = false; }
			step_forget();
			if (d) { d->req = seen; d->sub_req = sub_seen; d->play = play; }
			if (d && (!open || strcmp(d->path, path))) {
				if (dropped) fprintf(stderr, "mp4d: video: %ld shown, %ld dropped\n", shown, dropped);
				vdec_close(d);
				d = NULL;
				have = false;
			}
			if (!open) {
				__atomic_store_n(&g_shm->active, 0u, __ATOMIC_RELEASE);
				try_reset();
			} else if (!d) {
				try_reset();
				g_shm->format[0] = 0;
				g_shm->rate_milli = 0;
				d = vdec_open(path, seen, sub_seen);
				g_shm->file++;
				g_shm->sar_num = g_shm->sar_den = 1;
				g_shm->turn = d ? d->turn : 0;
				__atomic_store_n(&g_shm->active, d ? 1u : 0u, __ATOMIC_RELEASE);
				if (d) { d->play = play; vdec_subs(d, sub); vdec_seek(d, at); }
				have = false;
				preroll = opening = true;
				shown = dropped = 0;
			} else if (new_play || fabs((have ? pts : d->pos) - at) >= NEAR || d->sub_asked != sub || d->cut || d->skip_before >= 0) {
				if (d->sub_asked != sub) vdec_subs(d, sub);
				vdec_seek(d, at);
				have = false;
				preroll = true;
				if (new_play) opening = true;
			}
			pthread_mutex_lock(&V.mu);
			/* No picture of it, or the one it has is the one asked for */
			if (!d || !preroll) V.there = seen;
			continue;
		}
		/* Another text track of the open file: read again from here */
		if (V.sub_req != sub_seen && d) {
			const int sub = V.sub;

			sub_seen = d->sub_req = V.sub_req;
			now = clock_now();
			pthread_mutex_unlock(&V.mu);
			vdec_subs(d, sub);
			if (d->ssi >= 0 || d->cut) {
				vdec_seek(d, now);
				have = false;
				preroll = true;
			}
			pthread_mutex_lock(&V.mu);
			continue;
		}
		if (W.on && (V.wind == 0 || (V.wind < 0) != (W.rate < 0))) {
			/* Turned round: from the picture that is out, which a clock
			 * the decoder does not keep up with is past */
			if (V.wind != 0) {
				V.wind_at = V.wind_out = W.shown;
				V.wind_t = mono();
			}
			wind_end(d);
			have = preroll = false;
		}
		if (d && V.show && V.wind != 0) {
			const double rate = V.wind;
			bool more;

			now = wind_now();
			pthread_mutex_unlock(&V.mu);
			if (!W.on) {
				if (have) av_frame_unref(d->fr);
				have = false;
				/* Forward goes on from the picture that is out */
				const bool there = rate > 0 && !d->cut && !d->eof && fabs(d->pos - now) < NEAR * 2;

				wind_begin(d, rate, now);
				if (rate > 0 && !there) to_key(d, now);
				/* Its pictures are this PLAY's: none is waited for now */
				opening = false;
			}
			more = rate < 0 ? wind_back(d, now, rate) : wind_forward(d, now, rate);
			pthread_mutex_lock(&V.mu);
			if (V.wind == rate) V.wind_out = W.shown;
			if (!more && V.req == seen && V.wind == rate) wait_for(1.0 / 60);
			continue;
		}
		if (V.step && d && !V.playing && V.show && !preroll) {
			const int by = V.step > 0 ? 1 : -1;

			pthread_mutex_unlock(&V.mu);
			/* Held, it has the next one ready, unless it was cut from its place */
			if (have && by > 0 && !d->cut && pts > out_at) {
				publish(d, pts);
				out_at = pts;
				av_frame_unref(d->fr);
			} else {
				if (have) av_frame_unref(d->fr);
				out_at = by > 0 ? step_on(d, out_at) : step_back(d, out_at);
			}
			have = false;
			pthread_mutex_lock(&V.mu);
			V.step -= by;
			V.step_at = out_at;
			continue;
		}
		if (V.step && (!d || !V.show || V.playing)) V.step = 0;
		if (!d || !V.show || (d->eof && !have)) {
			/* A PLAY from a place its pictures end before: the last one
			 * stands there, once the sound goes on from that place. Past
			 * the end of both, the player starts at zero again instead. */
			const bool last = d && V.show && opening && d->way->buf[0];

			if (last && V.playing && V.heard > V.at) {
				pthread_mutex_unlock(&V.mu);
				av_frame_move_ref(d->fr, d->way);
				publish(d, d->pos);
				out_at = d->pos;
				av_frame_unref(d->fr);
				pthread_mutex_lock(&V.mu);
				preroll = opening = false;
				shown_at = mono();
			} else if (last && V.playing) {
				wait_for(0.05);         /* the clock wakes nobody (vid_clock) */
			} else {
				pthread_cond_wait(&V.cv, &V.mu);
			}
			continue;
		}
		if (V.resync) {
			now = clock_now();
			V.resync = false;
			try_restart();
			if (fabs((have ? pts : d->pos) - now) >= NEAR || d->cut) {
				pthread_mutex_unlock(&V.mu);
				vdec_seek(d, now);
				pthread_mutex_lock(&V.mu);
				have = false;
				preroll = true;
			}
			continue;
		}
		if (!have) {
			const unsigned waited = far_waited();
			/* Paused, a jump shows where it lands and nothing before.
			 * So does a PLAY from a saved place: its sound waits for
			 * the picture of that place, and one from before it
			 * would stand still and then skip. */
			const double by = V.playing && !opening ? fmax(shown_at, asked_at) + STILL : INFINITY;
			int r;

			pthread_mutex_unlock(&V.mu);
			r = vdec_next(d, &pts, by);
			pthread_mutex_lock(&V.mu);
			/* Late for the network and not for this file */
			if (far_waited() != waited) try_restart();
			if (r == VDEC_WAY) {
				/* A long way there, or jumps faster than the
				 * decoder: the picture still moves, as with a file
				 * too heavy for the CPU */
				if (!opening && mono() - shown_at >= STILL) {
					pthread_mutex_unlock(&V.mu);
					publish(d, pts);
					pthread_mutex_lock(&V.mu);
					/* Progress before the target keeps a jump visible.
					 * Only the target picture or EOF releases a PLAY. */
					shown_at = mono();
				}
				av_frame_unref(d->fr);
				continue;
			}
			if (r <= 0 && d->cut) continue;
			if (r <= 0) {
				if (r < 0) say("decoding stopped in", d->path);
				/* Not one picture from its decoder, to its end or an
				 * error: as good as no decoder */
				if (!d->decoded) set_trouble(MPF_NO_PICTURE);
				d->eof = true;
				V.there = seen;
				continue;
			}
			have = true;
			continue;               /* a request may have come meanwhile */
		}
		/* The first picture after an open or a seek goes out at once, playing
		 * or not: a seek while paused shows where it landed. */
		if (preroll) {
			pthread_mutex_unlock(&V.mu);
			publish(d, pts);
			out_at = pts;
			av_frame_unref(d->fr);
			pthread_mutex_lock(&V.mu);
			have = preroll = opening = false;
			V.there = seen;
			shown_at = mono();
			continue;
		}
		if (!V.playing) { try_restart(); wait_for(0.25); continue; }
		now = clock_now();
		if (now + LEAD * V.speed < pts) {
			double w = (pts - now) / V.speed - LEAD;

			wait_for(w < 0.05 ? w : 0.05);
			continue;
		}
		speed = V.speed;
		late = (now - pts) / speed;
		pthread_mutex_unlock(&V.mu);
		if (late > LATE && mono() - shown_at < STILL) {
			dropped++;
			dbg_note(late, false);
			try_note(false, speed);
		} else {
			publish(d, pts);
			out_at = pts;
			shown++;
			shown_at = mono();
			dbg_note(late, true);
			try_note(true, speed);
		}
		av_frame_unref(d->fr);
		/* Read before the next decode, which is what it changes. */
		d->cc->skip_frame = late > BEHIND ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
		pthread_mutex_lock(&V.mu);
		have = false;
	}
	pthread_mutex_unlock(&V.mu);
	wind_end(d);
	step_forget();
	vdec_close(d);
	return NULL;
}

bool vid_init(void (*wake)(void))
{
	pthread_condattr_t ca;
	void *p;
	int fd;

	/* The same file every time, never removed: a launcher that mapped it
	 * from the daemon before this one keeps reading the right pages. */
	fd = open(MPF_PATH, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (fd < 0 || ftruncate(fd, MPF_SIZE) != 0) {
		fprintf(stderr, "mp4d: video: cannot make %s\n", MPF_PATH);
		if (fd >= 0) close(fd);
		return false;
	}
	p = mmap(NULL, MPF_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (p == MAP_FAILED) return false;
	g_shm = p;
	if (g_shm->magic != MPF_MAGIC || g_shm->version != MPF_VERSION) {
		memset(g_shm, 0, sizeof *g_shm);
		g_shm->version = MPF_VERSION;
		__atomic_store_n(&g_shm->magic, MPF_MAGIC, __ATOMIC_RELEASE);
	}
	g_serial = g_shm->serial;
	g_shm->active = 0;
	g_dbg.on = getenv("MP4_VIDEO_DEBUG") != NULL;
	g_wake_main = wake;

	pthread_condattr_init(&ca);
	pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
	pthread_cond_init(&V.cv, &ca);
	pthread_condattr_destroy(&ca);
	if (pthread_create(&g_th, NULL, vthread, NULL) != 0) return false;
	g_started = true;
	return true;
}

void vid_quit(void)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	V.quit = true;
	pthread_cond_signal(&V.cv);
	pthread_mutex_unlock(&V.mu);
	pthread_join(g_th, NULL);
	g_started = false;
}

void vid_sync(const char *path, double at, unsigned play)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	snprintf(V.path, sizeof V.path, "%s", path);
	V.at = at;
	V.play = play;
	/* Publish the position and its clock together. A PLAY beyond the
	 * end reopens at zero inside the player loop, without another
	 * command to set the clock before the second picture is due. */
	V.heard = at;
	clock_gettime(CLOCK_MONOTONIC, &V.heard_t);
	V.open = true;
	V.req++;
	pthread_cond_signal(&V.cv);
	pthread_mutex_unlock(&V.mu);
}

void vid_subs(int stream)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	if (stream != V.sub) {
		V.sub = stream;
		V.sub_req++;
		pthread_cond_signal(&V.cv);
	}
	pthread_mutex_unlock(&V.mu);
}

bool vid_sub_take(vid_sub *out)
{
	bool got;

	pthread_mutex_lock(&V.mu);
	if ((got = g_subs.n > 0)) {
		*out = g_subs.v[g_subs.head];
		g_subs.head = (g_subs.head + 1) % SUB_RING;
		g_subs.n--;
	}
	pthread_mutex_unlock(&V.mu);
	return got;
}

void vid_close(void)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	if (V.open) {
		V.open = false;
		V.req++;
		pthread_cond_signal(&V.cv);
	}
	pthread_mutex_unlock(&V.mu);
}

void vid_clock(double heard, bool playing, double speed)
{
	bool changed;

	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	changed = playing != V.playing;
	V.heard = heard;
	clock_gettime(CLOCK_MONOTONIC, &V.heard_t);
	V.playing = playing;
	V.speed = speed;
	/* Only a change wakes the thread: the clock itself moves every 21 ms,
	 * and the thread already knows when its next picture is due. */
	if (changed) pthread_cond_signal(&V.cv);
	pthread_mutex_unlock(&V.mu);
}

bool vid_ready(void)
{
	bool is;

	if (!g_started) return true;
	pthread_mutex_lock(&V.mu);
	is = !V.open || !V.show || V.there == V.req;
	pthread_mutex_unlock(&V.mu);
	return is;
}

void vid_wind(double rate, double at, double len)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	V.wind_at = V.wind != 0 && rate != 0 ? wind_now() : at;
	V.wind_len = len;
	V.wind_t = mono();
	if (V.wind == 0) V.wind_out = at;
	if (V.wind != 0 && rate == 0) {
		/* The picture is where it was wound to, and what plays on is told
		 * so by the clock that comes next */
		V.heard = at;
		clock_gettime(CLOCK_MONOTONIC, &V.heard_t);
		V.resync = true;
	}
	V.wind = rate;
	pthread_cond_signal(&V.cv);
	pthread_mutex_unlock(&V.mu);
}

double vid_wind_at(void)
{
	double at;

	pthread_mutex_lock(&V.mu);
	at = V.wind_out;
	pthread_mutex_unlock(&V.mu);
	return at;
}

void vid_step(int by)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	V.step = by > 0 ? 1 : -1;
	V.step_at = V.heard;            /* no picture to step: where it stands */
	pthread_cond_signal(&V.cv);
	pthread_mutex_unlock(&V.mu);
}

bool vid_stepped(double *at)
{
	bool is;

	pthread_mutex_lock(&V.mu);
	is = V.step == 0;
	if (at) *at = V.step_at;
	pthread_mutex_unlock(&V.mu);
	return is;
}

void vid_show(bool on)
{
	if (!g_started) return;
	pthread_mutex_lock(&V.mu);
	if (on != V.show) {
		V.show = on;
		if (on) V.resync = true;
		pthread_cond_signal(&V.cv);
	}
	pthread_mutex_unlock(&V.mu);
}
