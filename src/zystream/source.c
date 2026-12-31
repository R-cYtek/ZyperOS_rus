/* SPDX-License-Identifier: GPL-3.0-only */
/* See source.h. */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>

#include "../capshare.h"
#include "../zycap/card.h"
#include "source.h"

/* How far past the capture's last picture its sound goes out, in sound frames.
 *
 * The capture hears that a page is private in the thread that makes the
 * pictures. One that hangs there hears nothing, and its other thread goes on
 * with the sound as it was. The page waits for an answer for PRIVATE_WAIT_MS,
 * 1000 ms, and then goes up without one (src/private.h): the launcher tells the
 * senders to end as it does, but a sender may be anywhere in its loop then. So
 * it is held here, with nobody's word needed. The page asked after the capture's
 * last picture was begun, since one that comes after the asking is looked at
 * with the page's word at the door and is given to nobody (src/zycap/zycap.c).
 * It is up 1000 ms after it asked, so later than this many frames past that
 * picture, and what it sounds like is silence here. A capture that runs gives a
 * share a picture twice a second, however still the screen is. */
#define SOUND_VOUCHED (SRC_RATE * 9 / 10)

static struct {
	bool      open, ended, half, show_sensitive;
	src_kind  kind;
	int       fps;
	/* the capture */
	int       sock;
	const void *base;
	uint64_t  have;             /* the last picture taken */
	int64_t   sound_at;         /* the next sound frame to read; -1: from the newest */
	int64_t   open_ns;
	uint8_t  *px, *out;         /* room for the next picture, and the last one given */
	uint8_t  *conv;             /* one changed to I420 */
	/* the share's sign (capshare.h, CAP_SIGNED) */
	enum { GAVE_NONE, GAVE_PICTURE, GAVE_CARD, GAVE_UNSEEN } gave;
	int64_t   bare_ns;          /* since when it is missing, 0 for not */
	cap_slot  bare;             /* what the picture without it was like: the card's size */
	bool      heard;            /* the sound may go out, from here on */
	int64_t   heard_from;
	capcard   card, unseen_card;
	bool      unseen;           /* src_unseen */
	/* the test */
	int64_t   t0_us, test_n, test_sound;
	uint8_t  *test;
	src_picture last;           /* what src_next gave last, its pixels still in px, conv or test */
	bool      has_last;
} S = { .sock = -1 };

static int64_t mono_ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int64_t real_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_REALTIME, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- the test picture ---------------------------------------------------- */

/* The time it was made, the low 32 bits of the clock's ms and 8 of check, in
 * 40 cells of 16 by 32 at the top (at half size: 8 by 16); under it a picture
 * that changes as a game's does, so the bit rate and the encoder's time are a
 * game's and not a still's: a ground of tiles that scrolls, twelve things that
 * move over all of it, a noisy band (a game's dither and text), and a cut to
 * another scene every four seconds. */
static void test_draw(uint8_t *buf, int w, int h, int n, int fps)
{
	uint8_t *y = buf, *u = buf + w * h, *v = u + w * h / 4;
	const uint32_t stamp = (uint32_t)real_ms();
	const uint64_t bits = (uint64_t)stamp << 8 | ((stamp ^ stamp >> 8 ^ stamp >> 16 ^ stamp >> 24 ^ 0xa5) & 0xff);
	const int k = w / 320, scene = n / (fps * 4), sx = n * (2 + scene % 3), tile = (8 * k) << (scene % 2);
	const int cell = w / 40, strip = cell * 2;
	uint32_t r32 = 0x9e3779b9u ^ (uint32_t)n;

	for (int r = strip; r < h; r++)
		for (int c = 0; c < w; c++) {
			const int tx = (c + sx) / tile, ty = (r + scene * 7) / tile;

			y[r * w + c] = (uint8_t)(40 + ((tx * 5 + ty * 3 + scene * 11) & 7) * 18 + (((c + sx) ^ r) & 7));
		}
	for (int r = h - 48 * k; r < h - 24 * k; r++)
		for (int c = 0; c < w; c++) {
			r32 ^= r32 << 13; r32 ^= r32 >> 17; r32 ^= r32 << 5;
			y[r * w + c] = (uint8_t)(60 + (r32 & 127));
		}
	for (int i = 0; i < 12; i++) {
		const int bw = (16 + (i % 3) * 8) * k, bh = (16 + (i % 2) * 8) * k;
		const int x = (int)((w - bw) * (0.5 + 0.5 * sin(n / (11.0 + i) + i * 1.7)));
		const int yy = strip + (int)((h - strip - bh) * (0.5 + 0.5 * cos(n / (9.0 + i * 0.7) + i)));

		for (int r = 0; r < bh; r++)
			for (int c = 0; c < bw; c++) y[(yy + r) * w + x + c] = (uint8_t)(235 - i * 12 - ((r ^ c) & 15));
	}
	for (int r = 0; r < h / 2; r++)
		for (int c = 0; c < w / 2; c++) {
			u[r * (w / 2) + c] = (uint8_t)(r < strip / 2 ? 128 : 96 + (((c * 2 + sx) / tile + scene * 3) & 3) * 20);
			v[r * (w / 2) + c] = (uint8_t)(r < strip / 2 ? 128 : 100 + (((r * 2) / tile + scene * 5) & 3) * 18);
		}
	for (int r = 0; r < strip; r++)
		for (int c = 0; c < cell * 40; c++) y[r * w + c] = (bits >> (39 - c / cell) & 1) ? 235 : 16;
}

/* ---- pictures that are not YUV yet (the capture's other two kinds) ------- */

/* BT.601, limited range, as the capture's own YUV is */
static void to_i420(const cap_slot *is, const uint8_t *px, uint8_t *out)
{
	const int w = (int)is->w & ~1, h = (int)is->h & ~1;
	uint8_t *y = out, *u = out + w * h, *v = u + w * h / 4;

	for (int r = 0; r < h; r++)
		for (int c = 0; c < w; c++) {
			int R, G, B;

			if (is->fmt == CAP_XRGB8888) {
				const uint8_t *p = px + ((size_t)r * is->w + c) * 4;

				B = p[0]; G = p[1]; R = p[2];
			} else {
				const uint8_t *p = px + ((size_t)r * is->w + c) * 2;
				const unsigned q = p[0] | p[1] << 8;

				R = (q >> 11) * 255 / 31; G = (q >> 5 & 63) * 255 / 63; B = (q & 31) * 255 / 31;
			}
			y[r * w + c] = (uint8_t)((66 * R + 129 * G + 25 * B + 128 + 16 * 256) >> 8);
			if (!(r & 1) && !(c & 1)) {
				u[(r / 2) * (w / 2) + c / 2] = (uint8_t)((-38 * R - 74 * G + 112 * B + 128 + 128 * 256) >> 8);
				v[(r / 2) * (w / 2) + c / 2] = (uint8_t)((112 * R - 94 * G - 18 * B + 128 + 128 * 256) >> 8);
			}
		}
}

/* ---- the capture --------------------------------------------------------- */

static bool map_fd(int fd)
{
	struct stat st;
	const void *m;

	if (fstat(fd, &st) || (size_t)st.st_size < CAP_SIZE) return false;
	m = mmap(NULL, CAP_SIZE, PROT_READ, MAP_SHARED, fd, 0);
	if (m == MAP_FAILED) return false;
	S.base = m;
	return ((const cap_head *)m)->magic == CAP_MAGIC && ((const cap_head *)m)->version == CAP_VERSION;
}

/* For a capture that is starting: the launcher starts it as the sender says
 * that it needs it, and the socket is there some moments later. As long as a
 * recording gives it (src/zyrec/capture.c). */
#define JOIN_MS 3000
#define JOIN_STEP_NS 20000000

/* One call at the capture's door; the descriptor of its memory, -1 for none */
static int cap_call(const struct sockaddr_un *a, int64_t until)
{
	cap_hello hi = { CAP_MAGIC, CAP_VERSION, CAP_READER, (uint32_t)S.fps, S.half ? CAP_HALF : CAP_WHOLE,
	                 S.show_sensitive ? CAP_SHARE_ALL : CAP_SHARE, "stream" };
	cap_welcome wel;
	char ctl[CMSG_SPACE(sizeof(int))];
	struct iovec io = { &wel, sizeof wel };
	struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof ctl };
	struct cmsghdr *c;
	struct pollfd p = { .events = POLLIN };
	int64_t left;
	int fd = -1;

	S.sock = socket(AF_UNIX, CAP_SOCK_KIND, 0);
	if (S.sock < 0 || connect(S.sock, (const struct sockaddr *)a, sizeof *a)) return -1;
	if (send(S.sock, &hi, sizeof hi, 0) != (ssize_t)sizeof hi) return -1;
	p.fd = S.sock;
	left = (until - mono_ns()) / 1000000;
	if (poll(&p, 1, left > 0 ? (int)left : 0) != 1 || recvmsg(S.sock, &m, 0) != (ssize_t)sizeof wel) return -1;
	for (c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c))
		if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && c->cmsg_len == CMSG_LEN(sizeof(int))) memcpy(&fd, CMSG_DATA(c), sizeof fd);
	if (wel.magic == CAP_MAGIC && wel.version == CAP_VERSION && wel.ok) return fd;
	if (fd >= 0) close(fd);
	return -1;
}

static bool cap_connect(const char *path)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	const int64_t until = mono_ns() + JOIN_MS * (int64_t)1000000;
	int fd;
	bool ok;

	if (strlen(path) >= sizeof a.sun_path) return false;
	strcpy(a.sun_path, path);
	/* One that was leaving took the call and gave no welcome: the next one
	 * is on its way (src/zycap/serve.c) */
	while ((fd = cap_call(&a, until)) < 0) {
		if (S.sock >= 0) close(S.sock);
		S.sock = -1;
		if (mono_ns() >= until) return false;
		nanosleep(&(struct timespec){ 0, JOIN_STEP_NS }, NULL);
	}
	ok = map_fd(fd);
	close(fd);
	return ok && fcntl(S.sock, F_SETFL, O_NONBLOCK) == 0;
}

/* What waits on the socket: only that there is news, and the end */
static void notes(void)
{
	cap_note n;

	while (S.sock >= 0) {
		const ssize_t r = recv(S.sock, &n, sizeof n, 0);

		if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) { S.ended = true; return; }
		if (r < 0) return;
		if (r >= (ssize_t)sizeof n.what && (n.what & CAP_END)) S.ended = true;
	}
}

/* The count now: the place in the sound that is heard at this moment (capshare.h's cap_at) */
static int64_t cap_now(void) { return cap_at(S.base, mono_ns()); }

/* A picture of the capture's, or its card, as the encoder takes it: kept as the last one given */
static bool give(src_picture *p, const cap_slot *is, const uint8_t *b, int64_t at)
{
	const int w = (int)is->w, h = (int)is->h;

	if (is->fmt == CAP_XRGB8888 || is->fmt == CAP_RGB565) { to_i420(is, b, S.conv); b = S.conv; }
	if (is->fmt == CAP_NV12) *p = (src_picture){ w, h, SRC_NV12, { b, b + w * h, NULL }, { w, w, 0 }, at };
	else *p = (src_picture){ w, h, SRC_I420, { b, b + w * h, b + w * h * 5 / 4 }, { w, w / 2, w / 2 }, at };
	S.last = *p;
	S.has_last = true;
	return true;
}

/* The sign is missing: the last picture shown with it stands, in silence, for as
 * long as that is so. The sign is away each time the display goes from one
 * program to another, a moment for a game's menu and seconds while a game
 * loads, and nothing is private then: the card says that something is. What
 * stands there is a picture they were shown with the sign up, and nothing
 * newer. A display that takes no sign ends the share (sharesign_refused,
 * src/sharesign.h), or over a port has a page that says so (src_unseen). The
 * capture hides too between two programs, where nobody is there to say that the
 * screen may be seen (CAP_NOBODY): the same. A private page's card stays the card. With no picture yet,
 * as a share starts, the card is given at once: a sender that has nothing to
 * send says that nobody watches, and the sign is only up while somebody does. */
static bool give_card(src_picture *p)
{
	const uint8_t *px;

	if (S.gave == GAVE_PICTURE || S.gave == GAVE_UNSEEN) return false;
	if (S.gave == GAVE_CARD && S.last.w == (int)S.bare.w && S.last.h == (int)S.bare.h) return false;
	if (!(px = capcard_get(&S.card, &S.bare))) return false;
	S.gave = GAVE_CARD;
	return give(p, &S.bare, px, cap_now());
}

/* The page over a port that cannot be shown, once: the size of the last picture */
static bool give_unseen(src_picture *p)
{
	const cap_slot like = { .w = S.has_last ? (uint32_t)S.last.w : 640, .h = S.has_last ? (uint32_t)S.last.h : 480, .fmt = CAP_NV12 };
	const uint8_t *px;

	S.heard = false;
	if (S.gave == GAVE_UNSEEN || !(px = capcard_get(&S.unseen_card, &like))) return false;
	S.gave = GAVE_UNSEEN;
	return give(p, &like, px, cap_now());
}

void src_unseen(bool on) { S.unseen = on; }

/* Where in the count the sound ends that may go out, by the newest picture,
 * whether it was taken or not: silent from the moment the capture misses the
 * sign, and SOUND_VOUCHED after a picture that no other follows */
static int64_t sound_until(void)
{
	const cap_head *h = S.base;
	const cap_slot *is = &h->slot[__atomic_load_n(&h->latest, __ATOMIC_ACQUIRE) % CAP_SLOTS];

	return is->flags & CAP_SIGNED ? is->at + SOUND_VOUCHED : INT64_MIN;
}

/* ---- the source ---------------------------------------------------------- */

bool src_open(src_kind kind, const char *where, int fps, bool half)
{
	return src_open_choice(kind, where, fps, half, false);
}

bool src_open_choice(src_kind kind, const char *where, int fps, bool half, bool show_sensitive)
{
	src_close();
	memset(&S, 0, sizeof S);
	S.sock = -1;
	S.kind = kind;
	S.show_sensitive = show_sensitive;
	S.fps = fps;
	S.half = half;
	S.sound_at = -1;
	if (kind == SRC_TEST) {
		S.test = malloc(640 * 480 * 3 / 2);
		S.t0_us = mono_ns() / 1000;
		S.open = S.test != NULL;
	} else {
		S.px = malloc(CAP_SLOT_BYTES);
		S.out = malloc(CAP_SLOT_BYTES);
		S.conv = malloc((size_t)CAP_MAX_W * CAP_MAX_H * 3 / 2);
		(void)capcard_open(&S.card, CAP_CARD);        /* with no file it is a plain one */
		(void)capcard_open(&S.unseen_card, CAP_CARD_PORT);
		if (S.px && S.out && S.conv) {
			if (kind == SRC_CAPTURE) S.open = cap_connect(where);
			else {
				const int fd = open(where, O_RDONLY | O_CLOEXEC);

				S.open = fd >= 0 && map_fd(fd);
				if (fd >= 0) close(fd);
			}
		}
		/* The newest picture there is what shows now (capshare.h): it is the first one given,
		 * so a viewer who comes to a screen that stands still has it at once */
	}
	S.open_ns = mono_ns();
	if (!S.open) src_close();
	return S.open;
}

void src_close(void)
{
	if (S.sock >= 0) close(S.sock);
	if (S.base) munmap((void *)(uintptr_t)S.base, CAP_SIZE);
	free(S.px);
	free(S.out);
	free(S.conv);
	capcard_close(&S.card);
	capcard_close(&S.unseen_card);
	free(S.test);
	memset(&S, 0, sizeof S);
	S.sock = -1;
}

bool src_is_open(void) { return S.open; }
bool src_ended(void) { return S.ended; }

bool src_nothing(int ms)
{
	if (!S.open || S.kind == SRC_TEST || mono_ns() - S.open_ns < (int64_t)ms * 1000000) return false;
	return __atomic_load_n(&((const cap_head *)S.base)->frames, __ATOMIC_ACQUIRE) == 0;
}

int src_fd(void) { return S.open && S.kind == SRC_CAPTURE ? S.sock : -1; }

int src_wait_ms(void)
{
	int64_t left;

	if (!S.open) return 20;
	if (S.kind != SRC_TEST) return 2;
	left = (S.t0_us + (S.test_n * 1000000 / S.fps) - mono_ns() / 1000) / 1000;
	return left < 0 ? 0 : left > 20 ? 20 : (int)left;
}

int64_t src_now(void)
{
	if (!S.open) return 0;
	if (S.kind == SRC_TEST) return (mono_ns() / 1000 - S.t0_us) * SRC_RATE / 1000000;
	return cap_now();
}

bool src_next(src_picture *p)
{
	cap_slot is;

	if (!S.open) return false;
	if (S.kind == SRC_TEST) {
		const int w = S.half ? 320 : 640, h = S.half ? 240 : 480;
		const int64_t due = (mono_ns() / 1000 - S.t0_us) * S.fps / 1000000;

		if (due < S.test_n) return false;
		S.test_n = due;                 /* a picture we were late for is not made up */
		test_draw(S.test, w, h, (int)S.test_n, S.fps);
		*p = (src_picture){ w, h, SRC_I420, { S.test, S.test + w * h, S.test + w * h * 5 / 4 }, { w, w / 2, w / 2 }, S.test_n * SRC_RATE / S.fps };
		S.test_n++;
		S.last = *p;
		S.has_last = true;
		return true;
	}
	notes();
	if (S.ended) return false;
	if (S.unseen) return give_unseen(p);
	if (!cap_frame(S.base, S.have, S.px, CAP_SLOT_BYTES, &is)) return S.bare_ns && give_card(p);
	S.have = is.frame;
	if ((is.w | is.h) & 1) return false;
	if (!(is.flags & (CAP_SIGNED | CAP_HIDDEN)) || (is.flags & CAP_NOBODY)) {
		/* Its pixels stay where they are, and the next picture is written
		 * over them: what was given last is in the other room */
		S.heard = false;
		S.bare = is;
		if (!S.bare_ns) S.bare_ns = mono_ns();
		return give_card(p);
	}
	{
		uint8_t *was = S.out;

		S.out = S.px;
		S.px = was;
	}
	S.bare_ns = 0;
	S.gave = is.flags & CAP_HIDDEN ? GAVE_CARD : GAVE_PICTURE;
	/* What was played before the sign was up is not heard after it either */
	if (!S.heard) S.heard_from = is.at;
	S.heard = !(is.flags & CAP_HIDDEN);
	return give(p, &is, S.out, is.at);
}

bool src_again(src_picture *p)
{
	if (!S.open || !S.has_last) return false;
	*p = S.last;
	p->at = src_now();
	return true;
}

int src_sound(int16_t *out, int most, int64_t *at)
{
	int64_t lost;

	if (!S.open) return 0;
	if (S.kind == SRC_TEST) {
		/* A short tone each second, as far as the clock is */
		const int64_t now = src_now();
		int n = 0;

		*at = S.test_sound;
		while (n < most && S.test_sound < now) {
			out[2 * n] = out[2 * n + 1] = S.test_sound % SRC_RATE < 2400 ? (int16_t)(3000 * sin((double)S.test_sound * 2 * M_PI * 880 / SRC_RATE)) : 0;
			n++;
			S.test_sound++;
		}
		return n;
	}
	if (((const cap_head *)S.base)->rate != SRC_RATE) return 0;   /* a game's own rate: no sound from this reader yet */
	if (S.sound_at < 0) S.sound_at = __atomic_load_n(&((const cap_head *)S.base)->sound_end, __ATOMIC_ACQUIRE);
	/* Whole pieces only: what is not there yet is waited for, not padded */
	if (__atomic_load_n(&((const cap_head *)S.base)->sound_end, __ATOMIC_ACQUIRE) - S.sound_at < most) {
		const int64_t behind = __atomic_load_n(&((const cap_head *)S.base)->sound_end, __ATOMIC_ACQUIRE) - S.sound_at;

		if (behind >= 0) return 0;
		S.sound_at = -1;                /* the capture began again */
		return 0;
	}
	*at = S.sound_at;
	{
		const int n = (int)cap_sound(S.base, &S.sound_at, out, (uint32_t)most, &lost);

		if (lost) { *at = S.sound_at - n; }
		/* A share's sound goes with its pictures: silence in its place, so the
		 * count goes on */
		{
			const int64_t until = sound_until();

			for (int i = 0; i < n; i++)
				if (!S.heard || *at + i < S.heard_from || *at + i >= until) out[2 * i] = out[2 * i + 1] = 0;
		}
		return n;
	}
}

void src_want(int fps, bool half)
{
	cap_want w = { (uint32_t)fps, half ? CAP_HALF : CAP_WHOLE };

	if (!S.open) return;
	S.fps = fps;
	S.half = half;
	if (S.kind == SRC_CAPTURE && S.sock >= 0) send(S.sock, &w, sizeof w, MSG_DONTWAIT);
}
