/* SPDX-License-Identifier: GPL-3.0-only */
/* The screensaver's own policy, with no SDL and no device.
 *
 *     make check-saver
 *
 * src/saver.h: the delay's ladder, the battery it does not come under, how
 * each clip fades and when the next is asked for, which is picked, and where
 * a cover (clear of both boxes) and a snap (the whole screen) go. When it
 * comes and what comes after it are src/putdown.h's (check-putdown). The
 * launcher's half - the loop's passes, the daemon, the drawing - is
 * src/saver_screen.c, looked at in the host shots and the VM.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/design.h"
#include "../src/saver.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

int main(void)
{
	int i;

	printf("saver: the screensaver's policy\n");

	/* ---- the ladder ---- */
	CHECK(saver_step(60, +1) == 120 && saver_step(120, +1) == 300 && saver_step(300, +1) == 600,
	      "right goes up the ladder");
	CHECK(saver_step(600, +1) == 600, "and stops at 10 minutes");
	CHECK(saver_step(60, -1) == 30 && saver_step(30, -1) == 15 && saver_step(15, -1) == 0, "left goes down to off");
	CHECK(saver_step(0, -1) == 0, "and stops at off");
	CHECK(saver_step(0, +1) == 15 && saver_step(15, +1) == 30 && saver_step(30, +1) == 60, "off goes up to 15 s, and on");
	CHECK(saver_step(45, +1) == 300 || saver_step(45, +1) == 120,
	      "a value off the ladder lands on a rung (%d)", saver_step(45, +1));
	CHECK(SAVER_DEFAULT_S == 60, "a minute to start with");

	/* ---- the battery ---- */
	CHECK(saver_low_battery(19, false) && !saver_low_battery(20, false), "under 20 percent on battery is low");
	CHECK(!saver_low_battery(5, true), "on the cable it is never low");
	CHECK(!saver_low_battery(-1, false), "an unreadable battery is no reason");

	/* ---- a clip's life ---- */
	{
		saver_show s;
		float a = -1;
		unsigned t = 10000;
		bool next = false;

		saver_show_begin(&s, t, false);
		CHECK(!saver_show_step(&s, t, false, &a) && a == 0, "black while it loads");
		t += SAVER_LOAD_MS - 1;
		CHECK(!saver_show_step(&s, t, false, &a), "still waiting a moment before the timeout");
		t += 1;
		CHECK(saver_show_step(&s, t, false, &a), "a clip that never opens is skipped");

		saver_show_begin(&s, t, false);
		t += 300;
		saver_show_step(&s, t, true, &a);                 /* the first picture */
		CHECK(s.phase == SHOW_IN, "the picture starts the fade up");
		t += SAVER_IN_MS / 2;
		saver_show_step(&s, t, true, &a);
		CHECK(a > 0.5f && a < 1.0f, "halfway through the out curve it is past half (%.2f)", a);
		CHECK(saver_show_moving(&s), "a frame is wanted while it fades");
		t += SAVER_IN_MS;
		saver_show_step(&s, t, true, &a);
		CHECK(a == 1.0f && s.phase == SHOW_ON, "full, and shown");
		saver_show_step(&s, t, true, &a);
		CHECK(!saver_show_moving(&s), "no frame wanted for a still picture");
		t += SAVER_VIDEO_MS - 1;
		saver_show_step(&s, t, true, &a);
		CHECK(s.phase == SHOW_ON, "shown for SAVER_VIDEO_MS");
		t += 1;
		saver_show_step(&s, t, true, &a);
		CHECK(s.phase == SHOW_OUT, "then it fades to black");
		t += SAVER_OUT_MS / 2;
		next = saver_show_step(&s, t, true, &a);
		CHECK(!next && a > 0.4f && a < 0.6f, "linearly (%.2f)", a);
		t += SAVER_OUT_MS;
		next = saver_show_step(&s, t, true, &a);
		CHECK(next && a == 0.0f, "and the next is asked for, once");

		saver_show_begin(&s, t, true);
		CHECK(s.on_ms == SAVER_STILL_MS && SAVER_STILL_MS < SAVER_VIDEO_MS, "a cover is shown for less");
	}

	/* ---- which one ---- */
	{
		saver_recent r;
		int seen[40], n = 0, k, picked;

		saver_recent_clear(&r);
		CHECK(saver_pick(0, 5, &r) == -1, "nothing to pick from");
		CHECK(saver_pick(1, 12345, &r) == 0, "one is the one");
		for (i = 0; i < 40; i++) seen[i] = 0;
		/* 30 in the pool: none of the last 12 comes round again */
		for (k = 0; k < 400; k++) {
			unsigned x = (unsigned)k * 2654435761u + 7u;
			int j;

			picked = saver_pick(30, x, &r);
			CHECK(picked >= 0 && picked < 30, "in the pool (%d)", picked);
			for (j = 0; j < r.n && j < SAVER_RECENT; j++)
				CHECK(r.ring[j] != picked, "%d was one of the last %d", picked, r.n);
			saver_recent_add(&r, picked);
			if (!seen[picked]) n++;
			seen[picked] = 1;
		}
		CHECK(n == 30, "every one comes up in time (%d of 30)", n);
		/* two in the pool: never the same twice running */
		saver_recent_clear(&r);
		picked = saver_pick(2, 0, &r);
		saver_recent_add(&r, picked);
		for (k = 0; k < 50; k++) {
			int next = saver_pick(2, (unsigned)k, &r);

			CHECK(next != picked, "a pool of two alternates");
			picked = next;
			saver_recent_add(&r, picked);
		}
	}

	/* Where a cover goes (saver_art_place): clear of the boxes by the gap,
	 * on the screen, in its own shape, in the middle of the width, for a
	 * tall, a wide and a square cover, the shapes of the snaps, a thin one of
	 * each way, and a box of each width */
	{
		static const int shapes[][2] = { { 300, 420 }, { 420, 236 }, { 320, 320 }, { 640, 480 },
		                                 { 640, 360 }, { 256, 384 }, { 1, 900 }, { 900, 1 } };
		static const float game_w[] = { 200, 432, 928 }, keys_w[] = { 300, 380, 520 };

		for (size_t s = 0; s < sizeof shapes / sizeof shapes[0]; s++)
			for (size_t g = 0; g < 3; g++)
				for (size_t k = 0; k < 6; k++) {
					/* with the time at the top left, and without it */
					saver_rect time = { 48, 48, k < 3 ? 0 : 300, 112 }, tt = { 36, 36, 324, 136 };
					saver_rect game = { 48, 768 - 48 - 134, game_w[g], 134 };
					saver_rect keys = { 1024 - 48 - keys_w[k % 3], 48, keys_w[k % 3], 112 };
					saver_rect gg = { game.x - 12, game.y - 12, game.w + 24, game.h + 24 };
					saver_rect kk = { keys.x - 12, keys.y - 12, keys.w + 24, keys.h + 24 };
					saver_rect at = saver_art_place(1024, 768, game, keys, time, 12, shapes[s][0], shapes[s][1],
					                                1.34f);
					float want = (float)shapes[s][0] / shapes[s][1];

					CHECK(at.w > 0 && at.h > 0, "a %dx%d cover has a place", shapes[s][0], shapes[s][1]);
					CHECK(!saver_rect_meet(at, gg) && !saver_rect_meet(at, kk) && (k < 3 || !saver_rect_meet(at, tt)),
					      "a %dx%d cover clear of the boxes (%.0f,%.0f %.0fx%.0f)",
					      shapes[s][0], shapes[s][1], at.x, at.y, at.w, at.h);
					CHECK(at.x >= -0.01f && at.y >= -0.01f && at.x + at.w <= 1024.01f && at.y + at.h <= 768.01f,
					      "a %dx%d cover on the screen", shapes[s][0], shapes[s][1]);
					CHECK(at.w <= 0 || fabsf(at.w / at.h - want) < want * 0.01f + 0.01f,
					      "a %dx%d cover in its own shape", shapes[s][0], shapes[s][1]);
					CHECK(fabsf(at.x + at.w / 2 - 512) < 0.5f, "a %dx%d cover in the middle",
					      shapes[s][0], shapes[s][1]);
				}
		/* a cover is not blown up past a third more */
		{
			saver_rect game = { 48, 586, 400, 134 }, keys = { 650, 48, 326, 112 };
			saver_rect c = saver_art_place(1024, 768, game, keys, (saver_rect){ 0 }, 12, 64, 64, 1.34f);

			CHECK(c.w <= 64 * 1.34f + 0.01f, "a small cover at most a third larger (%.1f)", c.w);
		}
	}

	/* A snap over the whole screen (saver_fit), the boxes over it, as before
	 * 2026-11-23: the full width or the full height, in its own shape, in the
	 * middle both ways, on the 4:3 screen and the Smart Pro's wide one */
	{
		static const int snaps[][2] = { { 640, 480 }, { 640, 360 }, { 256, 384 }, { 320, 240 } };
		static const float screens[][2] = { { 1024, 768 }, { 1368, 768 } };

		for (size_t c = 0; c < 2; c++)
			for (size_t s = 0; s < sizeof snaps / sizeof snaps[0]; s++) {
				float W = screens[c][0], H = screens[c][1];
				saver_rect at = saver_fit((saver_rect){ 0, 0, W, H }, snaps[s][0], snaps[s][1], 8.0f);
				float want = (float)snaps[s][0] / snaps[s][1];

				CHECK(fabsf(at.w - W) < 0.01f || fabsf(at.h - H) < 0.01f,
				      "a %dx%d snap the whole width or height of %.0fx%.0f (%.1fx%.1f)", snaps[s][0],
				      snaps[s][1], W, H, at.w, at.h);
				CHECK(at.w <= W + 0.01f && at.h <= H + 0.01f, "a %dx%d snap on the screen", snaps[s][0],
				      snaps[s][1]);
				CHECK(fabsf(at.w / at.h - want) < want * 0.001f, "a %dx%d snap in its own shape",
				      snaps[s][0], snaps[s][1]);
				CHECK(fabsf(at.x + at.w / 2 - W / 2) < 0.01f && fabsf(at.y + at.h / 2 - H / 2) < 0.01f,
				      "a %dx%d snap in the middle", snaps[s][0], snaps[s][1]);
			}
		/* not blown up past 8 times, and nothing for a picture with no size */
		{
			saver_rect tiny = saver_fit((saver_rect){ 0, 0, 1024, 768 }, 16, 12, 8.0f);
			saver_rect none = saver_fit((saver_rect){ 0, 0, 1024, 768 }, 0, 480, 8.0f);

			CHECK(fabsf(tiny.w - 128) < 0.01f && fabsf(tiny.x - 448) < 0.01f,
			      "a 16x12 snap at most 8 times, in the middle (%.1f at %.1f)", tiny.w, tiny.x);
			CHECK(none.w == 0 && none.h == 0, "a snap with no size has no place");
		}
	}

	/* ---- the wait of a pass with nothing to draw (saver_rest) ---- */
	{
		/* A minute of the clock, a picture each 100 ms: a pass that draws,
		 * then one wait for the next, not a look every 16 ms */
		unsigned t = 1000, drawn = 1000, draws = 0, waits = 0;

		while (t < 61000) {
			if (t - drawn >= 100) { drawn = t; draws++; t += 1; continue; }
			t += saver_rest(true, drawn + 100, false, t);
			waits++;
		}
		CHECK(draws >= 595 && draws <= 600, "the clock drew %u pictures in a minute, not 600", draws);
		CHECK(waits <= draws + 1, "the clock woke %u times for %u pictures", waits, draws);
		CHECK(saver_rest(true, 5000, false, 5000) == 1 && saver_rest(true, 5000, false, 5007) == 1, "a picture that is due waits");
		CHECK(saver_rest(true, 90000, false, 5000) == SAVER_REST_MS, "a wait longer than a clock's picture");
		CHECK(saver_rest(true, 5100, true, 5000) == SAVER_POLL_MS, "music or files behind it are not looked at");
		CHECK(saver_rest(false, 0, false, 5000) == SAVER_POLL_MS, "a video's next picture is not looked for");
		CHECK(saver_rest(true, 40u, false, 0xfffffff0u) == 56, "wrong across the clock's wrap");
		CHECK(SAVER_REST_MS < SAVER_GAP_MS, "a wait as long as the gap that ends it");
	}

	/* ---- another had the screen (saver_beat) ---- */
	{
		/* The passes as saver_pass makes them: lost? at its start, done at
		 * its end. Its first clip's snap opening in mp4d takes 900 ms (a
		 * Pixel 2, 2026-11-21: 213 ends in 40 minutes, each "something else
		 * had the screen (1 s)"); the next passes at 16 ms */
		saver_beat b;
		unsigned t = 50000;
		int lost = 0;

		saver_beat_clear(&b);
		CHECK(!saver_beat_lost(&b, t), "lost at its first pass");
		t += 900;                                   /* the first pass opens the snap */
		saver_beat_done(&b, t);
		for (i = 0; i < 200; i++) {
			t += 16;
			if (saver_beat_lost(&b, t)) lost++;
			/* every 50 passes another clip: its snap opens slowly too */
			t += i % 50 == 49 ? 1200 : 2;
			saver_beat_done(&b, t);
		}
		CHECK(lost == 0, "its own slow snap openings ended it %d times", lost);
		/* A menu over it for 3 s, then its pass again: lost */
		t += 3000;
		CHECK(saver_beat_lost(&b, t), "a menu had the screen for 3 s, and it went on");
		/* Just under the gap after its end: not lost; at it: lost */
		saver_beat_done(&b, t);
		CHECK(!saver_beat_lost(&b, t + SAVER_GAP_MS - 1), "lost under the gap");
		CHECK(saver_beat_lost(&b, t + SAVER_GAP_MS), "not lost at the gap");
		/* The clock wraps */
		saver_beat_done(&b, 0xffffff00u);
		CHECK(!saver_beat_lost(&b, 0xffffff00u + 300), "lost across the clock's wrap");
		CHECK(saver_beat_lost(&b, 0xffffff00u + 800), "not lost across the wrap after 800 ms");
		/* Ended, and started again much later: its first pass is no gap */
		saver_beat_clear(&b);
		CHECK(!saver_beat_lost(&b, 0xffffff00u + 900000), "lost at a fresh start's first pass");
	}

	/* What is said over it: in as it is whole, there for its time, away until
	 * the next, nothing of it half out in between, and each step a frame */
	for (int start = 0; start < 2; start++) {
		const unsigned t0 = start ? 0xffffff00u : 5000;
		const int whole = SAVER_IN_MS, away = whole + DS_MS_HOLD_TELL + DS_MS_TELL;
		saver_show s = { 0 };
		float a, was = 0;
		int back = 0;

		saver_show_begin(&s, t0, false);
		saver_show_step(&s, t0, false, &a);
		CHECK(s.tell.at == 0, "said over the black before it");
		saver_show_step(&s, t0, true, &a);
		for (int el = 0; el < (int)(SAVER_IN_MS + SAVER_VIDEO_MS); el += 8) {
			saver_show_step(&s, t0 + (unsigned)el, true, &a);
			CHECK(s.tell.moved == (s.tell.at != was), "at %d it moved with no frame", el);
			CHECK(!s.tell.moved || saver_show_moving(&s), "at %d a step of it is not a frame", el);
			if (el <= whole) CHECK(s.tell.at >= was, "at %d it goes back", el);
			if (el > whole && el <= whole + DS_MS_HOLD_TELL) CHECK(s.tell.at == 1, "at %d it is not in: %f", el, (double)s.tell.at);
			if (el > whole + DS_MS_HOLD_TELL) CHECK(s.tell.at <= was, "at %d it is on its way back", el);
			if (el >= away) CHECK(s.tell.at == 0, "at %d it is still there: %f", el, (double)s.tell.at);
			was = s.tell.at;
			back += el >= away + 8 && s.tell.moved;
		}
		CHECK(!back, "it came %d times more on one clip", back);
		CHECK(!saver_tell_step(&s.tell, t0 + 0x90000000u + (unsigned)whole) && s.tell.at == 0, "it comes again as the clock wraps");
		saver_show_begin(&s, t0 + 90000, true);
		saver_show_step(&s, t0 + 90000, true, &a);
		saver_show_step(&s, t0 + 90000 + SAVER_IN_MS, true, &a);
		CHECK(s.tell.at == 1, "the next one says nothing");
		/* Looked at only now: said from its start */
		saver_show_seen(&s, t0 + 96000, t0 + 96000 + DS_MS_DEMO_OPEN);
		saver_show_step(&s, t0 + 96000 + DS_MS_DEMO_OPEN, true, &a);
		CHECK(s.tell.at == 1 && s.t == t0 + 96000, "a demo says nothing as it is seen");
	}
	/* Its frames, as the log says them */
	{
		saver_frames f = { 0 };
		char said[160];

		saver_frames_say(&f, NULL, said, sizeof said);
		CHECK(!strncmp(said, "0 frames, 0 ms apart", 20), "none drawn: %s", said);
		/* Ten of them 100 ms apart over the clock's wrap, one of those late */
		for (unsigned i = 0; i < 10; i++) {
			const unsigned t = 0xfffffe00u + i * 100u, slow = i == 4 ? 30 : 0;

			saver_frame_was(&f, t, t + 6 + slow, t + 10 + slow);
		}
		saver_frames_say(&f, "slow", said, sizeof said);
		CHECK(!strcmp(said, "10 frames, 100 ms apart (130 at most), made in 9 ms (36), put up in 4 ms (4), the memory slow"), "said: %s", said);
		saver_frames_say(&f, NULL, said, sizeof said);
		CHECK(!strstr(said, "memory"), "a memory with one clock is not spoken of: %s", said);
	}
	/* Album has time for all of it before its next picture */
	CHECK(DS_MS_HOLD_SHOW >= DS_MS_HOLD_TELL + DS_MS_TELL + 2000, "a picture of Album's has the screen under two seconds");
	CHECK(DS_MS_SHOW_FADE >= DS_MS_TELL, "a picture's words are in before it");

	if (failures) {
		printf("saver: %d failure(s)\n", failures);
		return 1;
	}
	printf("saver: ok\n");
	return 0;
}
