/* SPDX-License-Identifier: GPL-3.0-only */
/* A slow picture encoder: each time it finishes, the capture already has
 * another picture and 40 ms of sound. Stop after three so a sender that
 * never yields fails the check instead of hanging it. No wall clock needed. */
#include <stdio.h>
#include <string.h>

#include "../src/zystream/encoder.h"
#include "zycap-write.h"

static zcw capture;
static int pictures, sounds;

static bool slow_picture(const src_picture *p, int fps, bool key, const uint8_t **au, size_t *len)
{
	static const int16_t pcm[2 * ENC_SOUND * 2];

	if (!enc_picture(p, fps, key, au, len)) {
		fputs("FAIL picture encoder\n", stderr);
		exit(1);
	}
	zcw_sound(&capture, pcm, 2 * ENC_SOUND);
	if (++pictures < 3)
		zcw_picture(&capture, 16, 16, CAP_NV12, CAP_SIGNED, pictures * 2 * ENC_SOUND);
	return true;
}

static int count_sound(const int16_t *pcm, uint8_t *out, int cap)
{
	const int n = enc_sound(pcm, out, cap);

	if (n > 0) sounds++;
	return n;
}

#define enc_picture slow_picture
#define enc_sound count_sound
#define main zystream_main
#include "../src/zystream/main.c"
#undef main
#undef enc_sound
#undef enc_picture

int main(void)
{
	const char *path = "build-native/zystream-pump.cap";
	int16_t pcm[ENC_SOUND * 2];
	int64_t at;
	int failed = 0;

	/* No address, peer or socket. Only ready changes enter the history. */
	g_v[0].used = true;
	drop(&g_v[0], "incomplete");
	if (g_change || g_events[0] || watching()) return 1;
	for (int i = 0; i < 10; i++) {
		g_v[0].used = g_v[0].ready = true;
		viewer_changed(true);
		if (watching() != 1 || g_change != 2 * i + 1) return 1;
		drop(&g_v[0], "synthetic");
		if (watching() || g_change != -(2 * i + 2)) return 1;
	}
	if (strcmp(g_events, "+-+-+-+-+-+-+-+-")) return 1;
	g_change = 0;
	g_events[0] = 0;
	if (!zcw_open(&capture, path) || !src_open(SRC_FILE, path, 30, false)) return 1;
	unlink(path);
	/* Start reading at the capture's present end before the first picture. */
	if (src_sound(pcm, ENC_SOUND, &at) != 0) return 1;
	zcw_picture(&capture, 16, 16, CAP_NV12, CAP_SIGNED, 0);
	for (int turn = 1; turn <= 3; turn++) {
		pump();
		if (pictures != turn || sounds != 2 * turn) {
			printf("FAIL turn %d: %d pictures, %d sound packets\n", turn, pictures, sounds);
			failed = 1;
			break;
		}
	}
	enc_close();
	src_close();
	munmap(capture.base, CAP_SIZE);
	close(capture.fd);
	if (!failed) puts("zystream-pump-check: ok");
	return failed;
}
