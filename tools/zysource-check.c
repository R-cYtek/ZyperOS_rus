/* SPDX-License-Identifier: GPL-3.0-only */
/* zystream's source and encoder (src/zystream/source.c, encoder.c) against
 * the capture's shared memory, written here as the capture will write it
 * (tools/zycap-write.h): every kind of picture the capture may give, a size
 * that changes from one picture to the next, the sound in whole pieces with
 * its place in the count, a gap, and the test picture. Each picture goes
 * through the encoder, which must give a whole new picture at a new size.
 *
 * Then a share's sign, with the capture itself (src/zycap/) over a source made
 * here (tools/zycap-fake.c), whose sign comes and goes with a file: what this
 * reader gives of it, and when.
 *
 *     zysource-check [FILE [ZYCAP]] */
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#include "../src/capsay.h"
#include "../src/private.h"
#include "../src/zystream/encoder.h"
#include "../src/zystream/source.h"
#include "zycap-fake.h"
#include "zycap-write.h"

extern char **environ;

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static bool is_key(const uint8_t *au, size_t n)
{
	/* An IDR slice among the picture's NALs */
	while (n > 4) {
		const size_t len = (size_t)au[0] << 24 | (size_t)au[1] << 16 | (size_t)au[2] << 8 | au[3];

		if (len > n - 4) return false;
		if ((au[4] & 0x1f) == 5) return true;
		au += 4 + len; n -= 4 + len;
	}
	return false;
}

static void put(zcw *z, uint32_t w, uint32_t h, uint32_t fmt, int64_t at, uint8_t fill)
{
	cap_slot s = { .w = w, .h = h, .fmt = fmt };

	memset(zcw_pixels(z), fill, cap_bytes(&s));
	zcw_picture(z, w, h, fmt, CAP_SIGNED, at);
}

/* A capture that comes late, as one that is only starting does: no door for a
 * moment, then one that leaves (the call taken, no welcome), then its welcome */
typedef struct { const char *sock; int mem; } late_cap;

static void *late(void *arg)
{
	const late_cap *l = arg;
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	cap_welcome w = { CAP_MAGIC, CAP_VERSION, 1, 30, CAP_WHOLE };
	cap_hello hi;
	union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr h; } c;
	struct iovec v = { &w, sizeof w };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = c.b, .msg_controllen = sizeof c.b };
	const int door = socket(AF_UNIX, CAP_SOCK_KIND, 0);
	int fd;

	usleep(300000);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", l->sock);
	unlink(l->sock);
	CHECK(door >= 0 && bind(door, (struct sockaddr *)&a, sizeof a) == 0 && listen(door, 4) == 0);
	if ((fd = accept(door, NULL, NULL)) >= 0) close(fd);
	fd = accept(door, NULL, NULL);
	CHECK(fd >= 0 && recv(fd, &hi, sizeof hi, 0) == (ssize_t)sizeof hi && hi.role == CAP_READER);
	memset(&c, 0, sizeof c);
	CMSG_FIRSTHDR(&m)->cmsg_level = SOL_SOCKET;
	CMSG_FIRSTHDR(&m)->cmsg_type = SCM_RIGHTS;
	CMSG_FIRSTHDR(&m)->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(CMSG_FIRSTHDR(&m)), &l->mem, sizeof(int));
	CHECK(sendmsg(fd, &m, 0) == (ssize_t)sizeof w);
	usleep(200000);
	close(fd);
	close(door);
	unlink(l->sock);
	return NULL;
}

/* ---- a share's sign, with the capture itself ------------------------------ */

static int64_t ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* What the source gave in a time: how many of what the panel shows and how
 * many cards, when the first of each came, and the sound that is no silence */
typedef struct { int shown, cards, loud, sound; int64_t first_shown, first_card; } gave;

static bool of_panel(const src_picture *p)
{
	for (int i = 0; i < 64; i++)
		if (p->plane[0][i] != FAKE_MARK(i)) return false;
	return true;
}

static gave watch(int ms)
{
	static int16_t pcm[ENC_SOUND * 2];
	const int64_t t0 = ms_now();
	gave g = { .first_shown = -1, .first_card = -1 };
	src_picture p;
	int64_t at, now;
	int n;

	while ((now = ms_now() - t0) < ms) {
		while (src_next(&p)) {
			if (of_panel(&p)) {
				if (!g.shown++) g.first_shown = now;
			} else if (!g.cards++) g.first_card = now;
		}
		while ((n = src_sound(pcm, ENC_SOUND, &at)) > 0)
			for (int i = 0; i < n; i++) g.sound++, g.loud += pcm[2 * i] != 0;
		usleep(2000);
	}
	return g;
}

static void sign_file(const char *path, bool up)
{
	if (!up) { unlink(path); return; }
	{
		FILE *f = fopen(path, "w");

		CHECK(f && fputs("share", f) >= 0);
		if (f) fclose(f);
	}
}

static void sign(const char *zycap)
{
	static const char sock[] = "/tmp/zysource-check.cap.sock", up[] = "/tmp/zysource-check.sign", hang[] = "/tmp/zysource-check.hang";
	char *args[] = { (char *)(uintptr_t)zycap, "--sock", (char *)(uintptr_t)sock, NULL };
	src_picture p;
	pid_t pid = -1;
	gave g;

	sign_file(up, false);
	setenv("ZYCAP_FAKE_FMT", "nv12", 1);
	setenv("ZYCAP_FAKE_SIGN", up, 1);
	sign_file(hang, false);
	setenv("ZYCAP_FAKE_HANG", hang, 1);
	CHECK(posix_spawn(&pid, zycap, NULL, NULL, args, environ) == 0);
	capsay_at(sock);
	for (int i = 0; i < 150 && !capsay_open("the check"); i++) usleep(20000);
	CHECK(capsay_clear());
	usleep(100000);

	/* No sign as the share starts: the card at once, never nothing, and never the panel */
	CHECK(src_open(SRC_CAPTURE, sock, 30, false));
	g = watch(1500);
	CHECK(g.cards >= 1 && g.first_card < 300 && !g.shown && g.sound > 48000 && !g.loud);
	CHECK(src_again(&p) && !of_panel(&p));
	/* The sign is up: the pictures, and the sound */
	sign_file(up, true);
	g = watch(1500);
	CHECK(g.shown >= 2 && g.first_shown < 400 && !g.cards && g.loud > 40000);
	/* It goes in the middle: the last picture stands and nothing new of the panel comes, the
	 * sound is silent at once. It stands for as long as the sign is away, as while a game loads:
	 * no card. (A moment for the capture's next look.) */
	sign_file(up, false);
	watch(100);
	CHECK(src_again(&p) && of_panel(&p));
	g = watch(2500);
	CHECK(!g.shown && !g.cards && g.sound > 48000 && !g.loud);
	CHECK(src_again(&p) && of_panel(&p));
	/* It is back, with no word from anybody */
	sign_file(up, true);
	g = watch(1500);
	CHECK(g.shown >= 2 && g.first_shown < 400 && !g.cards && g.loud > 40000);
	/* It hangs in a look at the panel, and its sound goes on: silence within a second */
	sign_file(hang, true);
	watch(1100);
	g = watch(500);
	CHECK(!g.shown && g.sound > 10000 && !g.loud);
	sign_file(hang, false);
	g = watch(1000);
	CHECK(g.shown >= 1 && g.loud > 20000);
	/* A private page while the last picture stands: the card */
	sign_file(up, false);
	watch(100);
	CHECK(src_again(&p) && of_panel(&p));
	CHECK(capsay_hide(CAPSAY_WAIT_MS) == CAPSAY_HIDDEN);
	g = watch(300);
	CHECK(g.cards >= 1 && g.first_card < 200 && !g.shown && !g.loud);
	/* It leaves with the sign still away: nothing of the panel until the sign is back */
	CHECK(capsay_clear());
	g = watch(500);
	CHECK(!g.shown && !g.loud && src_again(&p) && !of_panel(&p));
	sign_file(up, true);
	g = watch(1000);
	CHECK(g.shown >= 1 && !g.cards);
	/* Same synthetic page, three different sender lifetimes. */
	CHECK(capsay_sensitive(CAPSAY_WAIT_MS) == CAPSAY_HIDDEN);
	g = watch(700);
	CHECK(g.cards && !g.shown && !g.loud && src_again(&p) && !of_panel(&p));
	src_close();
	CHECK(src_open_choice(SRC_CAPTURE, sock, 30, false, true));
	g = watch(1000);
	CHECK(g.shown && g.loud && src_again(&p) && of_panel(&p));
	CHECK(capsay_hide(CAPSAY_WAIT_MS) == CAPSAY_HIDDEN);
	g = watch(700);
	CHECK(g.cards && !g.shown && !g.loud && src_again(&p) && !of_panel(&p));
	CHECK(capsay_sensitive(CAPSAY_WAIT_MS) == CAPSAY_HIDDEN);
	g = watch(1000);
	CHECK(g.shown && g.loud);
	src_close();
	CHECK(src_open(SRC_CAPTURE, sock, 30, false));
	g = watch(700);
	CHECK(g.cards && !g.shown && !g.loud && src_again(&p) && !of_panel(&p));
	src_close();
	capsay_close();
	kill(pid, SIGTERM);
	waitpid(pid, NULL, 0);
	sign_file(up, false);
	unlink("/tmp/zysource-check.hang.in");
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "build-native/zysource-check.cap";
	static int16_t pcm[4000 * 2], got[ENC_SOUND * 2];
	src_picture p;
	const uint8_t *au;
	size_t n;
	int64_t at = -1;
	zcw z;

	CHECK(zcw_open(&z, path));
	put(&z, 640, 480, CAP_NV12, 100, 90);       /* what shows as the reader comes: its first picture */
	zcw_tick(&z, 0);
	CHECK(src_open(SRC_FILE, path, 30, false));
	CHECK(src_fd() == -1 && !src_ended());
	CHECK(src_next(&p) && p.at == 100 && p.plane[0][0] == 90 && !src_next(&p));

	/* Each kind, and a new size each time: a whole new picture from the encoder */
	put(&z, 640, 480, CAP_NV12, 1600, 120);
	CHECK(src_next(&p) && p.w == 640 && p.h == 480 && p.fmt == SRC_NV12 && p.at == 1600 && p.plane[0][0] == 120 && p.plane[1][639] == 120);
	CHECK(enc_picture(&p, 30, false, &au, &n) && is_key(au, n));
	CHECK(!src_next(&p));                        /* the same one is not given twice */
	put(&z, 640, 480, CAP_NV12, 3200, 121);
	CHECK(src_next(&p) && enc_picture(&p, 30, false, &au, &n) && !is_key(au, n));
	CHECK(enc_picture(&p, 30, true, &au, &n) && is_key(au, n));      /* a viewer asked */
	put(&z, 320, 240, CAP_NV12, 4800, 122);
	CHECK(src_next(&p) && p.w == 320 && p.h == 240 && enc_picture(&p, 30, false, &au, &n) && is_key(au, n));
	put(&z, 320, 240, CAP_I420, 6400, 123);
	CHECK(src_next(&p) && p.fmt == SRC_I420 && p.stride[1] == 160 && enc_picture(&p, 30, false, &au, &n) && is_key(au, n));
	put(&z, 1024, 768, CAP_XRGB8888, 8000, 255);
	CHECK(src_next(&p) && p.fmt == SRC_I420 && p.w == 1024 && p.plane[0][0] == 235 && p.plane[1][0] == 128 && p.plane[2][0] == 128);
	CHECK(enc_picture(&p, 30, false, &au, &n) && is_key(au, n));
	put(&z, 256, 224, CAP_RGB565, 9600, 0);
	CHECK(src_next(&p) && p.w == 256 && p.h == 224 && p.plane[0][0] == 16 && enc_picture(&p, 30, false, &au, &n));
	/* A still screen: the last one again, as shown now, with the same pixels */
	{
		src_picture q;

		CHECK(src_again(&q) && q.w == 256 && q.h == 224 && q.plane[0] == p.plane[0] && q.at >= 0);
	}
	/* Two pictures while we were away: the newest alone */
	put(&z, 640, 480, CAP_NV12, 11200, 10);
	put(&z, 640, 480, CAP_NV12, 12800, 11);
	CHECK(src_next(&p) && p.at == 12800 && p.plane[0][5] == 11 && !src_next(&p));
	/* What the capture must not give is not taken: an odd size, a size past the most, a kind nobody knows */
	put(&z, 641, 480, CAP_XRGB8888, 14400, 1);
	CHECK(!src_next(&p));
	zcw_picture(&z, 4000, 4000, CAP_NV12, CAP_SIGNED, 16000);
	CHECK(!src_next(&p));
	zcw_picture(&z, 640, 480, 99, CAP_SIGNED, 17600);
	CHECK(!src_next(&p));

	/* Sound: nothing until a whole piece is there; then its place in the count */
	for (int i = 0; i < 4000; i++) pcm[2 * i] = pcm[2 * i + 1] = (int16_t)i;
	CHECK(src_sound(got, ENC_SOUND, &at) == 0);
	zcw_sound(&z, pcm, 500);
	CHECK(src_sound(got, ENC_SOUND, &at) == 0);
	zcw_sound(&z, pcm + 1000, 1500);
	CHECK(src_sound(got, ENC_SOUND, &at) == ENC_SOUND && at == 0 && got[0] == 0 && got[2 * 499] == 499 && got[2 * 500] == 500);
	CHECK(src_sound(got, ENC_SOUND, &at) == ENC_SOUND && at == ENC_SOUND && got[0] == 960);
	CHECK(src_sound(got, ENC_SOUND, &at) == 0);
	{
		uint8_t op[400];

		CHECK(enc_sound(got, op, sizeof op) > 0);
	}
	/* The clock's pair gives the count now, at or after where it was set */
	zcw_tick(&z, 48000);
	CHECK(src_now() >= 48000 && src_now() < 48000 + 48000);
	src_close();
	enc_close();
	CHECK(!src_is_open() && !enc_is_open());
	CHECK(!src_nothing(0));
	/* Between two programs, and over a port that cannot be shown */
	{
		src_picture was;
		zcw t;

		CHECK(zcw_open(&t, path));
		put(&t, 640, 480, CAP_NV12, 0, 50);
		CHECK(src_open(SRC_FILE, path, 30, false) && src_next(&p) && p.plane[0][9] == 50);
		/* Nobody is there to say anything: the last picture stands, no card */
		memset(zcw_pixels(&t), 60, 640 * 480 * 3 / 2);
		zcw_picture(&t, 640, 480, CAP_NV12, CAP_HIDDEN | CAP_NOBODY, 1600);
		CHECK(!src_next(&p) && src_again(&p) && p.plane[0][9] == 50);
		/* Somebody says that it is private: the card */
		memset(zcw_pixels(&t), 61, 640 * 480 * 3 / 2);
		zcw_picture(&t, 640, 480, CAP_NV12, CAP_HIDDEN, 3200);
		CHECK(src_next(&p) && p.plane[0][9] == 61);
		put(&t, 640, 480, CAP_NV12, 4800, 62);
		CHECK(src_next(&p) && p.plane[0][9] == 62);
		/* The page, once and of the same size, and nothing of the port whatever the capture says */
		src_unseen(true);
		CHECK(src_next(&was) && was.w == 640 && was.h == 480 && was.plane[0][9] != 62);
		put(&t, 640, 480, CAP_NV12, 6400, 63);
		CHECK(!src_next(&p) && src_again(&p) && p.plane[0][9] == was.plane[0][9]);
		/* It is over: the page stands until a picture comes with the sign up */
		src_unseen(false);
		zcw_picture(&t, 640, 480, CAP_NV12, 0, 8000);
		CHECK(!src_next(&p) && src_again(&p) && p.plane[0][9] == was.plane[0][9]);
		put(&t, 640, 480, CAP_NV12, 9600, 64);
		CHECK(src_next(&p) && p.plane[0][9] == 64);
		src_close();
	}
	/* A capture that never made a picture is told from one that did, once its time is over */
	{
		zcw none;

		CHECK(zcw_open(&none, path) && src_open(SRC_FILE, path, 30, false));
		CHECK(!src_next(&p) && !src_nothing(60000) && src_nothing(0));
		put(&none, 640, 480, CAP_NV12, 0, 10);
		CHECK(!src_nothing(0) && src_next(&p));
		src_close();
	}
	CHECK(!src_open(SRC_FILE, "/nonexistent/zycap", 30, false));
	CHECK(!src_open(SRC_CAPTURE, "/nonexistent/zycap.sock", 30, false));
	/* One that is only starting is waited for, and one that was leaving is asked again */
	{
		static const char sock[] = "/tmp/zysource-check.sock";
		late_cap l = { sock, -1 };
		pthread_t th;
		zcw c;

		signal(SIGPIPE, SIG_IGN);       /* as zystream and zycast have it */
		CHECK(zcw_open(&c, path));
		put(&c, 640, 480, CAP_NV12, 7, 33);
		l.mem = c.fd;
		CHECK(pthread_create(&th, NULL, late, &l) == 0);
		CHECK(src_open(SRC_CAPTURE, sock, 30, false) && src_fd() >= 0 && src_next(&p) && p.at == 7 && p.plane[0][0] == 33);
		pthread_join(th, NULL);
		CHECK(!src_next(&p) && src_ended());
		src_close();
	}

	/* A picture without the sign's word is never given, whatever wrote it, nor its sound */
	{
		zcw bare;

		CHECK(zcw_open(&bare, path) && src_open(SRC_FILE, path, 30, false));
		memset(zcw_pixels(&bare), 200, 640 * 480 * 3 / 2);
		zcw_picture(&bare, 640, 480, CAP_NV12, 0, 10);
		CHECK(src_next(&p) && p.w == 640 && p.h == 480 && p.plane[0][0] != 200 && !src_next(&p));
		CHECK(src_sound(got, ENC_SOUND, &at) == 0);
		for (int i = 0; i < 2000; i++) pcm[2 * i] = pcm[2 * i + 1] = 500;
		zcw_sound(&bare, pcm, ENC_SOUND);
		CHECK(src_sound(got, ENC_SOUND, &at) == ENC_SOUND && !got[0] && !got[2 * ENC_SOUND - 1]);
		src_close();
	}
	/* The capture hangs: its sound goes on and no picture comes. The sound goes out for less than
	 * PRIVATE_WAIT_MS past the last picture, so for less than a private page waits for it */
	{
		int64_t last = -1;
		int loud = 0;
		zcw hung;

		CHECK(zcw_open(&hung, path) && src_open(SRC_FILE, path, 30, false));
		put(&hung, 640, 480, CAP_NV12, 0, 50);
		CHECK(src_next(&p) && src_sound(got, ENC_SOUND, &at) == 0);
		for (int i = 0; i < 2000; i++) pcm[2 * i] = pcm[2 * i + 1] = 500;
		for (int k = 0; k < 100; k++) {
			zcw_sound(&hung, pcm, ENC_SOUND);
			CHECK(src_sound(got, ENC_SOUND, &at) == ENC_SOUND && at == (int64_t)k * ENC_SOUND);
			for (int i = 0; i < ENC_SOUND; i++)
				if (got[2 * i]) loud++, last = at + i;
		}
		CHECK(loud == last + 1 && last > SRC_RATE * 8 / 10 && last < SRC_RATE * PRIVATE_WAIT_MS / 1000);
		/* A picture comes again, and so does the sound */
		put(&hung, 640, 480, CAP_NV12, 100 * ENC_SOUND, 51);
		zcw_sound(&hung, pcm, ENC_SOUND);
		CHECK(src_next(&p) && src_sound(got, ENC_SOUND, &at) == ENC_SOUND && got[0] == 500);
		src_close();
	}
	if (argc > 2) sign(argv[2]);

	/* The test picture: its size by the wish, and a rate that holds */
	CHECK(src_open(SRC_TEST, NULL, 60, true));
	CHECK(src_next(&p) && p.w == 320 && p.h == 240 && p.fmt == SRC_I420);
	src_want(60, false);
	usleep(40000);
	CHECK(src_next(&p) && p.w == 640 && p.h == 480 && enc_picture(&p, 60, false, &au, &n) && is_key(au, n));
	CHECK(enc_kbps(640, 480, 30) == 2500 && enc_kbps(320, 240, 30) < 1300 && enc_kbps(1280, 960, 60) == 6000);
	src_close();
	enc_close();
	unlink(path);
	if (fails) { printf("zysource-check: %d failed\n", fails); return 1; }
	printf("zysource-check: ok\n");
	return 0;
}
