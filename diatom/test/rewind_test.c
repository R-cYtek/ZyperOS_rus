/* The tape a rewind goes back along (src/rewind.h), on a machine of the
 * test's own: its memory is a function of every button it was ever told, so
 * one wrong bit, one frame too many or one answer out of place is another
 * machine, and shows. Links src/rewind.c and LZ4 and nothing else. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rewind.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

enum { MEM = 60000, W = 64, H = 48, LONGEST = 6000 };
static struct { uint32_t frame, sum; size_t n; uint8_t mem[MEM]; } M;
static uint32_t sums[LONGEST];          /* the machine at each moment, as it was first */
static uint16_t px[W * H];
static bool vary, refuse;
/* This plays thousands of frames a second, which leaves the packing behind and
 * pictures out, as designed. `steady`: not here, each frame packed before the next. */
static bool steady;
static int  dupes;                      /* which of every two frames draws nothing: 1 or 2 */

static size_t size(void *c) { (void)c; return 16 + M.n; }
static bool take(void *c, void *to, size_t n)
{
	(void)c;
	if (refuse || n != 16 + M.n) return false;
	memset(to, 0, 16);
	memcpy(to, &M.frame, 4);
	memcpy((uint8_t *)to + 4, &M.sum, 4);
	memcpy((uint8_t *)to + 16, M.mem, M.n);
	return true;
}
static bool put(void *c, const void *from, size_t n)
{
	(void)c;
	memcpy(&M.frame, from, 4);
	memcpy(&M.sum, (const uint8_t *)from + 4, 4);
	M.n = n - 16;
	memset(M.mem, 0, sizeof M.mem);
	memcpy(M.mem, (const uint8_t *)from + 16, M.n);
	return true;
}
/* `slow`: the packing thread, which asks the time before each job, takes this
 * much longer over it, as on a machine that is busy with something else */
static pthread_t player;
static long slow;
static uint64_t now_us(void)
{
	struct timespec t;

	if (slow && !pthread_equal(pthread_self(), player)) {
		t = (struct timespec){ 0, slow };
		nanosleep(&t, NULL);
	}
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
static const rw_core CORE = { size, take, put, NULL, now_us };

static int16_t asked(int16_t v)
{
	if (rw_replaying()) return rw_replay_input();
	rw_input(v);
	return v;
}
static uint32_t whole(void)
{
	uint32_t h = M.sum ^ M.frame;
	size_t i;

	for (i = 0; i < M.n; i++) h = h * 16777619u ^ M.mem[i];
	return h;
}
/* One frame: a number of questions that is not the same each time */
static void run(void)
{
	int i, q = 1 + (int)(M.frame % 5);

	for (i = 0; i < q; i++) M.sum = M.sum * 31u + (uint16_t)asked((int16_t)(rand() & 0x7fff));
	for (i = 0; i < 40; i++) M.mem[(M.sum + (uint32_t)i * 977u) % M.n] ^= (uint8_t)(M.sum >> (i % 24));
	/* Past its end there is nothing, as a state says nothing of it */
	if (vary && M.frame % 37 == 0) {
		M.n = MEM - (M.sum % 5000);
		memset(M.mem + M.n, 0, MEM - M.n);
	}
	M.frame++;
	for (i = 0; i < W * H; i++) px[i] = (uint16_t)(M.frame + (uint32_t)i / 9u);
}
static void play(int n)
{
	while (n--) {
		rw_frame_begin(1e9);
		run();
		rw_frame_end(dupes && M.frame % 2 == (unsigned)dupes - 1 ? NULL : px, W, H, W * 2, 2);
		if (steady) {
			rw_stats s;

			rw_figures(&s);
		}
		sums[rw_last()] = whole();
	}
}
/* Lets go at `at`: the machine there is the one that was there */
static bool land(long at)
{
	int behind, i;

	if (!rw_land(at, &behind)) return false;
	for (i = 0; i < behind; i++) { rw_replay(i); run(); }
	rw_replay_end();
	return whole() == sums[at] && rw_last() == at;
}
static void fresh(double seconds, size_t room)
{
	rw_stop();
	memset(&M, 0, sizeof M);
	M.n = MEM - 100;
	sums[0] = whole();
	ck(rw_start(&CORE, seconds, 60.0, room), "it starts");
}

/* What the tape has, held, is `least` to `most` frames */
static void kept(long least, long most)
{
	const long has = rw_last() - rw_first();
	char what[96];

	snprintf(what, sizeof what, "%ld frames are kept, %ld to %ld asked for", has, least, most);
	ck(has >= least && has <= most, what);
}

int main(void)
{
	int i, bad = 0;
	uint32_t live, first;
	rw_pic p;

	player = pthread_self();
	srand(7);
	/* Every distance back, one after another from a new game each */
	for (i = 0; i < 40; i++) {
		fresh(30, 64u << 20);
		play(200);
		ck(rw_hold(), "it holds");
		bad += !land(200 - i);
	}
	ck(!bad, "any of the last 40 frames is landed on exactly");

	/* The packing far behind at the moment of the hold: no more is kept, but
	 * for the oldest cell's own length. That is 60 frames at the most while
	 * the thread keeps up, so it is slow only once 10 seconds are there. */
	fresh(10, 64u << 20);
	steady = true;
	play(600);
	steady = false;
	slow = 1000000;
	play(300);
	ck(rw_hold(), "it holds with the packing behind");
	slow = 0;
	kept(600, 600 + 60);

	/* Long play, many rewinds, sizes that change, undone or not */
	for (vary = 0; ; vary = 1) {
		fresh(10, 64u << 20);
		bad = 0;
		play(900);
		for (i = 0; i < 25; i++) {
			long at;

			live = whole();
			bad += !rw_hold();
			if (whole() != live) bad++;
			kept(i ? 1 : 600, LONGEST);
			at = rw_first() + rand() % (rw_last() - rw_first() + 1);
			bad += !land(at);
			play(rand() % 500);
		}
		ck(!bad, vary ? "25 rewinds with a state that changes size" : "25 rewinds are exact");
		if (vary) break;
	}
	vary = false;

	steady = true;
	/* 10 seconds, and past them only what is let go of a cell at a time: the
	 * oldest and the newest, of 60 frames at the most. Not above, where a
	 * thread that is behind makes a cell as long as it is behind. */
	fresh(10, 64u << 20);
	for (i = 0; i < 20; i++) {
		play(i ? 97 : 900);
		rw_hold();
		kept(600, 600 + 2 * 60);
		land(rw_last());
	}
	/* The picture: the one of the moment asked, or the one just before it */
	fresh(30, 64u << 20);
	play(300);
	rw_hold();
	for (bad = 0, i = 300; i >= 1; i--)
		bad += !rw_show(i, &p) || p.at > i || p.at < i - 1 ||
		       ((const uint16_t *)p.px)[0] != p.at || p.w != W || p.h != H || p.bpp != 2;
	for (i = 1; i <= 300; i++) bad += !rw_show(i, &p) || ((const uint16_t *)p.px)[0] != p.at || p.at < i - 1;
	ck(!bad, "each moment's picture, both ways");
	ck(rw_show(0, &p) && p.at == 1, "before the first picture, the first");

	/* A game that draws every other frame, the odd ones or the even */
	ck(land(100), "back 200 frames, before a new game");
	for (dupes = 1; dupes <= 2; dupes++) {
		fresh(30, 64u << 20);
		play(300);
		rw_hold();
		for (bad = 0, i = 300; i >= 3; i--) bad += !rw_show(i, &p) || p.at > i || p.at < i - 1;
		ck(!bad, "all the pictures of a game at half the rate");
		land(300);
	}
	dupes = 0;
	fresh(30, 64u << 20);
	play(300);
	rw_hold();

	/* Undo: back to the moment the rewind began, and the tape whole again */
	ck(land(100), "back 200 frames");
	ck(rw_can_undo(), "there is a rewind to undo");
	first = sums[140];
	play(50);
	ck(sums[140] != first, "played differently");
	ck(rw_undo() && whole() == sums[300] && rw_last() == 300, "undone");
	sums[140] = first;
	ck(!rw_can_undo(), "once");
	play(1);
	rw_hold();
	ck(land(140), "and the tape before it is whole");

	/* Made ready while held, wherever the hand went meanwhile; and the
	 * state's own moment, with no frame to run */
	fresh(30, 64u << 20);
	play(300);
	rw_hold();
	rw_follow(40);
	rw_follow(250);
	rw_follow(120);
	{
		const long kept = rw_kept(120);
		int behind = -1;

		ck(kept <= 120 && kept > 120 - 60, "a state not far before it");
		ck(rw_land(kept, &behind) && behind == 0 && whole() == sums[kept], "there at once");
	}

	/* Two rewinds close together are one, whichever way the second goes */
	for (i = 0; i < 3; i++) {
		const long second = i == 0 ? 60 : i == 1 ? 130 : 100;
		uint32_t was;

		fresh(30, 64u << 20);
		play(300);
		was = whole();
		rw_hold();
		ck(land(100), "the first");
		play(60);
		rw_hold();
		ck(land(second), "the second");
		play(20);
		ck(rw_undo() && whole() == was && rw_last() == 300, "both undone at once");
	}
	/* What was seen of the old tape is there after it is undone */
	rw_hold();
	{
		ck(rw_show(90, &p) && p.at == 89, "its pictures");
	}
	land(300);

	/* Played on for longer than an undo is kept, or past where it began */
	fresh(30, 64u << 20);
	play(1500);
	rw_hold();
	land(600);
	play(RW_UNDO_SECONDS * 60);
	ck(rw_can_undo(), "10 seconds on, still");
	play(2);
	ck(!rw_can_undo(), "and not after");
	rw_hold();
	land(rw_last() - 100);
	play(100);
	ck(!rw_can_undo(), "nor past where the rewind began");

	/* A cut: the machine is another one between two frames */
	fresh(30, 64u << 20);
	play(100);
	M.sum ^= 0x5a5a;
	M.mem[7] ^= 1;
	rw_cut();
	play(100);
	rw_hold();
	ck(land(150), "after a state was loaded, exact");
	rw_hold();
	ck(land(60), "and before it");
	M.sum ^= 1;
	rw_cut();
	live = whole();
	ck(rw_hold() && land(rw_last()) == false && whole() == live, "a cut and a hold with no frame between");

	/* The room: the oldest go, and what is left is right */
	fresh(30, 200u << 10);
	play(1500);
	rw_hold();
	{
		rw_stats s;

		rw_figures(&s);
		ck(s.bytes <= (200u << 10) + 20000 && s.moments > 60 && s.moments < 1500, "it stays in its room");
	}
	ck(land(rw_first()), "the oldest there is, exact");

	/* A load and a reset: the tape goes through them, and the last moment
	 * before each is a place with its name */
	fresh(30, 64u << 20);
	play(100);
	ck(rw_cut_for(RW_LOAD) && rw_last() == 101, "a load takes a moment");
	ck(!rw_cut_for(RW_RESET) && rw_last() == 101, "two with no frame between are one");
	M.sum ^= 0x77;
	M.mem[9] ^= 3;
	sums[101] = whole();
	play(100);
	rw_index(rw_last(), RW_SAVE);
	play(50);
	rw_hold();
	ck(rw_cut_between(251, 50) == 100 && rw_cut_between(251, 150) == -1 && rw_cut_between(100, 0) == -1,
	   "going back meets it once");
	ck(rw_cut_after(60) == RW_RESET && rw_cut_after(100) == RW_RESET && !rw_cut_after(101), "what comes after");
	ck(rw_index_from(251, -1) == 201 && rw_index_from(201, -1) == 100 && rw_index_from(100, -1) == -1 &&
	   rw_index_from(0, 1) == 100 && rw_index_from(100, 1) == 201 && rw_index_from(201, 1) == -1, "the places, both ways");
	ck(rw_index_at(201) == RW_SAVE && rw_index_at(100) == RW_RESET && !rw_index_at(150), "and what each is");
	ck(land(101), "the machine after it, exact");
	play(10);
	ck(rw_undo() && whole() == sums[251], "undone, the places with it");
	rw_hold();
	ck(rw_index_at(201) == RW_SAVE && land(100), "and the one before it: the load is undone");
	play(5);
	rw_hold();
	ck(rw_index_from(rw_last(), -1) == -1 && !rw_cut_after(0), "with nothing of it left");
	land(rw_last());
	/* A name in a cell's last moment, which is the next one's first */
	fresh(30, 64u << 20);
	for (i = 0; i < 40; i++) { play(1); if (i % 7 == 0) rw_index(rw_last(), RW_SAVE); }
	rw_hold();
	for (bad = 0, i = 0; i < 40; i++) bad += (rw_index_at(i + 1) == RW_SAVE) != (i % 7 == 0);
	ck(!bad, "a name wherever its cell ends");

	/* A look at a moment leaves the tape, and what is landed on after it */
	fresh(30, 64u << 20);
	play(300);
	rw_hold();
	for (bad = 0, i = 0; i < 40; i++) {
		const long at = rand() % 301;
		int behind, k;

		bad += !rw_peek(at, &behind);
		for (k = 0; k < behind; k++) { rw_replay(k); run(); }
		rw_replay_end();
		bad += whole() != sums[at] || rw_last() != 300;
	}
	ck(!bad && land(222), "any moment looked at, and another landed on");

	/* Back at the newest moment from the far end: at once, whatever was kept
	 * between, and the tape as it was */
	fresh(30, 64u << 20);
	play(1500);
	rw_hold();
	rw_follow(rw_first());
	{
		rw_stats was, now;

		rw_figures(&was);
		ck(was.walked > 10, "the far end is a walk");
		ck(land(1500), "the newest moment again");
		rw_figures(&now);
		ck(now.walked == was.walked, "without the walk back");
	}
	play(40);
	rw_hold();
	rw_follow(rw_first());
	rw_follow(rw_last());
	rw_follow(700);
	ck(land(700), "and the way back from it is right");

	/* The practice mark: on the tape, before a rewind went past it, and off
	 * the tape's end */
	for (i = 0; i < 3; i++) {
		uint32_t mark, end;
		long at = 0;
		int behind = 0, k;

		fresh(5, 64u << 20);
		play(400);
		rw_hold();
		ck(!rw_marked(NULL) && rw_mark(100) && rw_mark(333) && rw_marked(&at) && at == 333, "a mark is set, one at a time");
		ck(rw_index_at(100) == RW_NONE, "and the one before it is none");
		mark = sums[333];
		ck(land(i == 1 ? 200 : 333), "and the game goes on");
		if (i == 1) {
			ck(!rw_marked(NULL), "a rewind to before it takes it along");
			ck(rw_undo() && rw_marked(&at) && at == 333, "and undone, it is there again");
			rw_hold();
			ck(land(200), "and once more");
		}
		rw_forget_undo();
		ck(!rw_can_undo(), "a clean spot");
		play(i == 2 ? 900 : 90);
		end = whole();
		live = (uint32_t)rw_last();
		rw_hold();
		ck(rw_marked(NULL) == (i == 0) && (rw_index_at(333) == RW_MARK) == (i == 0), "it is on the tape, or none");
		ck(rw_began() && whole() == end, "the machine the hold began with, for a state of it");
		if (i) {
			ck(!rw_land_mark(&behind), "and none is not gone back to");
			ck(land(rw_last()) && whole() == end && rw_last() == (long)live, "the game is where it was");
			continue;
		}
		ck(rw_land_mark(&behind), "back to it");
		for (k = 0; k < behind; k++) { rw_replay(k); run(); }
		rw_replay_end();
		ck(whole() == mark && rw_last() == 333, "exact");
		play(40);
		ck(rw_undo() && whole() == end && rw_last() == (long)live, "and that undone");
		play(30);
		rw_hold();
		ck(rw_land_mark(&behind), "and again");
		for (k = 0; k < behind; k++) { rw_replay(k); run(); }
		rw_replay_end();
		ck(whole() == mark, "as often as one likes");
		sums[333] = mark;
		play(200);
		rw_hold();
		ck(land(400), "and the tape after it is right");
	}

	/* A clip: the last seconds, thinned to a state a second, on another tape */
	for (i = 0; i < 4; i++) {
		size_t n = 0, thin_n = 0, part_n = 0;
		uint8_t *raw, *thin, *part;
		static long map[LONGEST];
		long frames, at, k;
		int left, behind;

		vary = i & 1;
		fresh(30, 64u << 20);
		play(900);
		if (i & 2) {                     /* a state loaded and a reset in it */
			ck(rw_cut_for(RW_LOAD), "a load in it");
			M.sum ^= 0x99;
			sums[901] = whole();
			play(200);
			ck(rw_cut_for(RW_RESET), "and a reset");
			M.mem[5] ^= 9;
			sums[1102] = whole();
			play(200);
		}
		rw_hold();
		live = whole();
		raw = rw_pack_clip(10, &n);
		ck(raw != NULL && whole() == live, "a clip is taken, the machine as it was");
		thin = rw_thin(raw, n, 1.0, &thin_n);
		ck(thin && thin_n < n, "with fewer states it is smaller");
		frames = rw_piece(thin, thin_n);
		ck(frames == rw_piece(raw, n) && frames >= 600 && frames < 600 + 60, "and as long, ten seconds");
		/* The moment a load takes on the tape is no frame, and the clip has
		 * none of it: what it is at the moment `at` was first at map[at] */
		for (k = rw_last(), at = frames; at >= 0; at--, k--) {
			while (i & 2 && (k == 901 || k == 1102)) k--;
			map[at] = k;
		}
		ck(land(rw_last()), "and the game goes on");
		free(raw);

		/* On its own tape, as a clip is shown */
		rw_stop();
		memset(&M, 0, sizeof M);
		M.n = MEM - 100;
		ck(rw_start(&CORE, 60, 60.0, 64u << 20) && rw_unpack(thin, thin_n) && rw_began() && rw_hold(), "it goes on a tape");
		ck(rw_last() - rw_first() == frames && whole() == live, "as long as it was, its end the machine's");
		for (bad = 0, at = rw_first(); at < rw_last(); ) {
			if (!rw_cell(at, &left) || left < 1) { bad++; break; }
			for (k = 0; k < left; k++) {
				rw_replay((int)k);
				run();
				rw_replay_end();
				at++;
				/* The moment before a load is the load's own frame */
				bad += whole() != sums[map[at - rw_first()]];
			}
		}
		ck(!bad, "played, every frame of it is the one there was");
		for (bad = 0, k = 0; k < 60; k++) {
			at = rw_first() + 1 + rand() % frames;
			if (!rw_peek_to(at, &behind) || behind < 1) { bad++; continue; }
			for (left = 0; left < behind; left++) { rw_replay(left); run(); }
			rw_replay_end();
			bad += whole() != sums[map[at - rw_first()]];
		}
		ck(!bad, "and so is any one looked at");
		for (bad = 0, k = 0; k < 20; k++) {  /* pictures come in any order */
			at = rw_first() + 1 + rand() % frames;
			for (left = 0; left < W * H; left++) px[left] = (uint16_t)at;
			rw_paste(at, px, W, H, W * 2, 2);
			bad += !rw_show(at, &p) || p.at != at || ((const uint16_t *)p.px)[0] != (uint16_t)at;
		}
		ck(!bad, "a picture put in is there");

		/* Trim: a part of it, from a state on */
		at = rw_kept(rw_first() + 200);
		{
			const long end = at + 250, was = at - rw_first();

			ck(rw_peek_to(end, &behind), "the part's end");
			for (left = 0; left < behind; left++) { rw_replay(left); run(); }
			rw_replay_end();
			live = whole();
			part = rw_cut_out(at, end, &part_n);
			ck(part && rw_piece(part, part_n) == 250, "a part is cut out, as long as asked");
			rw_stop();
			ck(part && rw_start(&CORE, 60, 60.0, 64u << 20) && rw_unpack(part, part_n) && rw_began() && rw_hold(), "and is a clip");
			ck(rw_last() - rw_first() == 250 && whole() == live, "with its own end");
			for (bad = 0, at = rw_first(); at < rw_last(); ) {
				if (!rw_cell(at, &left) || left < 1) { bad++; break; }
				for (k = 0; k < left; k++) {
					rw_replay((int)k);
					run();
					rw_replay_end();
					at++;
					bad += whole() != sums[map[was + (at - rw_first())]];
				}
			}
			ck(!bad, "every frame of the part too");
			for (k = 0; part && k < 200; k++) {   /* cut short anywhere: refused, nothing read past it */
				const size_t cut = (size_t)rand() % part_n;
				uint8_t *q = malloc(cut ? cut : 1);

				memcpy(q, part, cut);
				(void)rw_piece(q, cut);
				free(rw_thin(q, cut, 1.0, &n));
				free(q);
			}
		}
		free(part);
		free(thin);
	}
	vary = false;
	fresh(30, 64u << 20);

	/* A core that stops giving states: no rewind, and nothing else */
	refuse = true;
	play(30);
	ck(!rw_on() && !rw_hold(), "a core that refuses ends it");
	refuse = false;
	rw_stop();
	ck(!rw_on() && !rw_can_undo(), "stopped");

	printf("rewind: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
