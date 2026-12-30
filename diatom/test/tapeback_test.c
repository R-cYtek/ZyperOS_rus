/* SPDX-License-Identifier: MPL-2.0 */
/* The way back from the tape (src/audio.c, diatom_audio_tape_stop), as a
 * rewind's end and Last Time On...'s take it: the first sound of normal play
 * stands behind the sound the tape is at, with the resampler's history, at
 * 1x, in fast forward and in a muted one. The port is stubbed and writes down
 * what it is handed; the game is a tone made from its frame's number, so a
 * frame run again after a rewind sounds as it did. A sample left out, heard
 * twice, or a history of silence is off the tone.
 *
 *   make check-rewind */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diatom.h"

#define RATE 48000
#define SRC  32040
#define FPS  60
#define SPF  (SRC / FPS)
#define CAP  4096
#define W    (2 * 3.14159265358979323846 * 440)

static int fails;
static void ck(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* ---- the port, stubbed --------------------------------------------------- */

static uint64_t now_us = 1000000;
static int16_t out[RATE * 60][2];
static size_t out_n;

uint64_t diatom_port_now_us(void) { return now_us; }
void     diatom_port_sleep_us(double us) { (void)us; }
size_t   diatom_port_audio_queued(void) { return CAP / 2; }
size_t   diatom_port_audio_write(const int16_t *f, size_t n)
{
	if (n > sizeof out / sizeof *out - out_n) n = sizeof out / sizeof *out - out_n;
	memcpy(out + out_n, f, n * sizeof *out);
	out_n += n;
	return n;
}
bool     diatom_port_audio_boost(int db) { (void)db; return false; }
bool     diatom_port_audio_aside(const int16_t *m, size_t n, float l, float r) { (void)m; (void)n; (void)l; (void)r; return false; }

/* ---- the game ------------------------------------------------------------ */

static long at;                      /* the frame it is at */

static void frame(void)
{
	int16_t f[SPF * 2];
	int i;

	for (i = 0; i < SPF; i++) f[2 * i] = f[2 * i + 1] = (int16_t)lrint(9000 * sin(W * (double)(at * SPF + i) / SRC));
	diatom_audio_ingest(f, SPF, false);
	diatom_audio_tape_frame();
	at++;
}

static void turns(int n, int frames)
{
	while (n--) {
		const uint64_t began = now_us;
		int i;

		for (i = 0; i < frames; i++) frame();
		now_us += 1000000 / FPS;
		if (diatom_audio_fast()) diatom_audio_fast_end(began, now_us, 1000000.0 / FPS, frames * 2);
	}
}

/* A rewind of `back` frames: the tape heard backwards, landed, and the way
 * back, main.c's own calls in their order */
static void rewound(int back, bool mute)
{
	int i;

	diatom_audio_tape_moved(DIATOM_TAPE_KEEP, 0);
	diatom_audio_tape_cue(0, mute);
	for (i = 0; i < back; i++) { diatom_audio_tape_play(-1, 1000000.0 / FPS); now_us += 1000000 / FPS; }
	diatom_audio_tape_moved(DIATOM_TAPE_LAND, back);
	at -= back;
	diatom_audio_tape_cue(0, mute);
	diatom_audio_tape_stop();
}

/* The most a stretch of the output is off a tone of `hz`: three samples of
 * one say the next */
static double off_tone(size_t from, size_t n, double hz)
{
	const double c = 2 * cos(2 * 3.14159265358979323846 * hz / RATE);
	double worst = 0;
	size_t i;

	for (i = from + 1; i + 1 < from + n; i++) {
		const double d = fabs(out[i + 1][0] - c * out[i][0] + out[i - 1][0]);

		if (d > worst) worst = d;
	}
	return worst;
}

static int loudest(size_t from, size_t n)
{
	int most = 0;

	for (; n--; from++) if (abs(out[from][0]) > most) most = abs(out[from][0]);
	return most;
}

static void begin(void)
{
	at = 0;
	out_n = 0;
	diatom_audio_configure(SRC, RATE, CAP);
	diatom_audio_turn(false, false, false);
	ck(diatom_audio_tape_open(30, FPS), "a tape");
}

int main(void)
{
	size_t back;
	double was, off;

	begin();
	turns(300, 1);
	was = off_tone(out_n - 4000, 4000, 440);
	rewound(100, false);
	back = out_n;
	turns(60, 1);
	off = off_tone(back, 4000, 440);
	if (off > was + 40) printf("       1x: %.0f off the tone, %.0f before the rewind\n", off, was);
	ck(off <= was + 40, "at 1x the sound goes on from the tape's, no sample of silence before it");

	/* 2x: the budget walks the pitch a little, so the first block is
	 * held against what a jump out of silence is */
	begin();
	turns(120, 1);
	diatom_audio_turn(true, false, false);
	turns(120, 2);
	was = off_tone(out_n - 4000, 4000, 880);
	rewound(100, false);
	back = out_n;
	turns(60, 2);
	off = off_tone(back, 400, 880);
	if (off > was + 120) printf("       2x: %.0f off the tone, %.0f before the rewind\n", off, was);
	ck(off <= was + 120, "and in fast forward, from the same sound");
	ck(out_n - back > RATE * 9 / 10 && out_n - back < RATE * 11 / 10, "a second of it is a second");

	begin();
	turns(120, 1);
	diatom_audio_turn(true, true, false);
	turns(120, 2);
	rewound(100, true);
	back = out_n;
	turns(60, 2);
	ck(loudest(back, out_n - back) == 0, "muted in fast forward, it stays muted");
	diatom_audio_turn(false, false, false);
	turns(60, 1);
	ck(loudest(out_n - 4000, 4000) > 8000, "and is heard again at 1x");

	printf("tapeback: %d failed\n", fails);
	return fails != 0;
}
