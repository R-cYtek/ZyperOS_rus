/* SPDX-License-Identifier: GPL-3.0-only */
/* zycap: what the handheld shows and plays, whoever draws and plays it, for
 * the programs that record or stream it (src/capshare.h, DESIGN.md 11.61).
 *
 *     zycap [--sock PATH] [--card FILE] [--show] [--stay] [--cpu]
 *
 * One runs while something is recorded and no longer: it leaves three seconds
 * after its last reader did, or after another capture found it here, and
 * with no reader it reads and wakes nothing.
 * The picture is the panel's own (panel.c), made by the GPU (gpu.c), so
 * nothing another program draws on a plane of its own is in it: the volume
 * bar, the recording's pill. The sound is the codec's ring (ear.h), and what a
 * Bluetooth headset is sent on top of it (headset.h).
 *
 * --card is what a hidden screen is in the picture (card.h).
 * --show gives the picture whatever the screens say (serve_hidden), for a
 * measurement from a terminal; nothing of ZyperOS's passes it. --stay does not
 * leave. --cpu has the CPU read the panel.
 *
 * The picture has this thread and the sound its own, since a full GPU is
 * waited for longer than the codec's ring lasts. */
#include "busy.h"
#include "card.h"
#include "headset.h"
#include "pace.h"
#include "serve.h"
#include "share.h"
#include "sign.h"
#include "source.h"
#include "spent.h"

#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#define RATE      48000
#define MS        1000000ll
#define SECOND    1000000000ll
#define LINGER    (3 * SECOND)
#define FIRST     (10 * SECOND)       /* for its first reader */
#define NOTE_MS   20                  /* the readers hear of new sound this often */
#define STILL     SECOND              /* a picture that stands still is given again this often */
#define STILL_SHARE (SECOND / 2)      /* and to a share, whose sound goes only as long as its pictures come */

static struct {
	share       output[SERVE_PEERS]; /* one mapping per reader, slot zero also keeps the clock */
	int         count;
	serve       door;
	pace        pace;
	atomic_bool hidden, listen;
	_Atomic int64_t audible_from;     /* first permitted sample on the capture clock */
	bool        said;                 /* somebody waits for an answer */
	pthread_t   ear;
	bool        hears;
	capcard     card;
	sign_seen   sign;
	int64_t     since;                /* the first reader came */
	uint32_t    read, given;          /* pictures of the panel since then */
	int64_t     last;                 /* the one before began to be read, 0 for none */
	spent       apart;                /* from one to the next */
	busy        busy;
} Z;

static volatile sig_atomic_t g_stop;
static void on_stop(int s) { (void)s; g_stop = 1; }

static int64_t now_ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * SECOND + t.tv_nsec;
}

static void nap(int64_t ns)
{
	const struct timespec t = { ns / SECOND, ns % SECOND };

	nanosleep(&t, NULL);
}

/* ---- the sound ----------------------------------------------------------- */

/* Drop a block spanning the end of a private page. The headset can
 * contribute older samples (headset.c: LAG, FAR and interpolation). */
static bool audible(int64_t at, const headset *ears)
{
	if (atomic_load(&Z.hidden)) return false;
	return at >= atomic_load(&Z.audible_from) + (ears->map ? RATE / 10 : 0);
}

/* The membership list cannot move while this thread runs. */
static void publish_sound(int64_t at, const int16_t *pcm, int64_t n)
{
	for (int i = 0; i < Z.count; i++) share_sound(&Z.output[i], at, pcm, n);
}

static void *hear(void *unused)
{
	static ear e;
	static int16_t got[2 * EAR_KEEP];
	headset ears = { 0 };
	ear_clock clock = { 0 };
	ear_codec codec;
	bool open = false, placed = false;
	int64_t base = 0, ask_at = 0, missed = 0;
	unsigned rate = RATE;

	(void)unused;
#ifdef __linux__
	/* This thread alone: the ring does not wait as a picture can */
	setpriority(PRIO_PROCESS, 0, 0);
#endif
	/* On from where the readers' clock is, should this be another reader's turn */
	ask_at = now_ns();
	ear_clock_said(&clock, ask_at, cap_at(Z.output[0].base, ask_at), RATE);
	while (atomic_load(&Z.listen)) {
		int64_t now = now_ns(), from, at;
		int n;

		if (open && now >= ask_at) {
			open = !source_moved();
			if (open) ask_at = now + SECOND;
			else source_mute();
		}
		/* None to be had, or its rate another: silence, and asked again in a
		 * second (a headset pulled out, the codec asleep) */
		if (!open && now >= ask_at) {
			ask_at = now + SECOND;
			if (source_sound(&codec, &rate)) {
				open = rate == RATE;
				if (!open) source_mute();
				ear_start(&e, codec.ring);
				placed = false;
				now = now_ns();
			}
		}
		if (open) {
			source_feed();
			n = ear_turn(&e, &codec, &from, got, &at);
			now = now_ns();
			if (n < 0) {
				source_mute();
				open = false;
				ask_at = now + SECOND / 10;
				continue;
			}
			/* Where the codec's count begins on the readers' clock */
			if (!placed) base = ear_clock_at(&clock, now, RATE) - at;
			placed = true;
			ear_clock_said(&clock, now, base + at, RATE);
			headset_add(&ears, source_headset(), got, (unsigned)n, ear_clock_ns(&clock, base + from + n, RATE), now);
			publish_sound(base + from, audible(base + from, &ears) ? got : NULL, n);
			missed = e.missed;
		} else {
			/* No codec: the clock goes on by itself, and a headset with it */
			const int64_t to = ear_clock_at(&clock, now, RATE);
			const int64_t end = ((const cap_head *)(const void *)Z.output[0].base)->sound_end;
			const unsigned last = to - end > (int64_t)EAR_KEEP ? EAR_KEEP : to > end ? (unsigned)(to - end) : 0;

			memset(got, 0, (size_t)last * 4);
			headset_add(&ears, source_headset(), got, last, now, now);
			publish_sound(to - last, audible(to - last, &ears) ? got : NULL, last);
		}
		for (int i = 0; i < Z.count; i++) share_tick(&Z.output[i], ear_clock_at(&clock, now, RATE), now);
		nap(SOURCE_TURN_MS * MS);
	}
	if (open) source_mute();
	headset_close(&ears);
	if (missed) fprintf(stderr, "zycap: %lld frame(s) of sound played before they were read\n", (long long)missed);
	return NULL;
}

static void listen_on(void)
{
	if (Z.hears) return;
	atomic_store(&Z.listen, true);
	Z.hears = pthread_create(&Z.ear, NULL, hear, NULL) == 0;
	if (!Z.hears) fprintf(stderr, "zycap: no thread for the sound\n");
}

static void listen_off(void)
{
	if (!Z.hears) return;
	atomic_store(&Z.listen, false);
	pthread_join(Z.ear, NULL);
	Z.hears = false;
}

/* ---- the picture --------------------------------------------------------- */

static bool put_frame(share *mem, const cap_slot *is, const uint8_t *px, int64_t at)
{
	uint8_t *to = share_begin(mem, is);

	if (!to) return false;
	memcpy(to, px, cap_bytes(is));
	share_commit(mem, at);
	return true;
}

static bool leave_a_card(void)
{
	cap_slot is;
	const uint8_t *px;
	const int64_t at = cap_at(Z.output[0].base, now_ns());

	if (!share_newest(&Z.output[0], &is) || (is.flags & CAP_HIDDEN)) return true;
	is.flags = CAP_HIDDEN;
	if (!(px = capcard_get(&Z.card, &is))) return false;
	for (int i = 0; i < Z.count; i++)
		if (!put_frame(&Z.output[i], &is, px, at)) return false;
	return true;
}

/* The sound thread has stopped. Keep surviving sockets on their own
 * mappings. Retire closed ones before admitting new readers, even if the
 * kernel assigns a new socket the same number as a closed one. */
static bool readers_changed(void)
{
	const int64_t now = now_ns(), at = cap_at(Z.output[0].base, now);
	cap_slot is;
	const bool had = share_newest(&Z.output[0], &is) != NULL;

	for (int i = Z.count - 1; i >= 0; i--) {
		bool keep = false;

		for (int j = 0; j < Z.door.n; j++) {
			const serve_peer *p = &Z.door.p[j];

			if (p->role == CAP_READER && p->output == Z.output[i].ro) keep = true;
		}
		if (keep) continue;
		share_close(&Z.output[i]);
		Z.count--;
		if (i != Z.count) Z.output[i] = Z.output[Z.count];
	}
	/* With no connections only a fresh clock mapping remains. */
	if (!Z.count && !Z.output[0].base) {
		if (!share_open(&Z.output[0], RATE)) return false;
		share_tick(&Z.output[0], at, now);
	}
	for (int j = 0; j < Z.door.n; j++) {
		serve_peer *p = &Z.door.p[j];
		share *mem;

		if (p->role != CAP_READER || p->output >= 0) continue;
		mem = &Z.output[Z.count];
		if (Z.count && !share_open(mem, RATE)) return false;
		Z.count++;
		share_tick(mem, at, now);
		if (had) {
			const uint8_t *card;

			is.flags = CAP_HIDDEN;
			if (!(card = capcard_get(&Z.card, &is)) || !put_frame(mem, &is, card, at)) return false;
		}
		p->output = mem->ro;
	}
	return true;
}

/* Who comes, goes and says something, for `ms` at most. It is hidden from here
 * on where they say so, before the answer: what is drawn after that is not
 * read, and not heard (this thread reads nothing now) */
static void door_turn(int ms)
{
	const bool was = atomic_load(&Z.hidden);
	const uint64_t epoch = Z.door.readers_epoch;
	bool now;

	Z.said |= serve_turn(&Z.door, ms);
	now = serve_hidden(&Z.door);
	const bool changed = epoch != Z.door.readers_epoch;

	if (now || changed) atomic_store(&Z.hidden, true);
	if (changed) listen_off();
	if ((now && !was && !leave_a_card()) || (changed && !readers_changed())) {
		g_stop = 1;
		return;
	}
	if (!now && (was || changed)) atomic_store(&Z.audible_from, cap_at(Z.output[0].base, now_ns()));
	atomic_store(&Z.hidden, now);
	if (changed && Z.count) listen_on();
	if (now == was) return;
	fprintf(stderr, "zycap: the screen %s\n", now ? "is hidden" : "may be seen");
}

static void door_answer(uint32_t fps, uint32_t size)
{
	if (!g_stop && Z.said) serve_answer(&Z.door, fps, size);
	Z.said = false;
}

/* The picture that shows now, to the readers; whether there was one */
static bool picture(int64_t now, int64_t *given)
{
	const bool hidden = atomic_load(&Z.hidden), half = serve_size(&Z.door) == CAP_HALF;
	const int64_t at = cap_at(Z.output[0].base, now);
	const uint64_t readers = Z.door.readers_epoch;
	const uint8_t *px, *was;
	double waited = 0;
	cap_slot is = { 0 }, old;
	bool sign;

	source_sign(serve_shared(&Z.door));
	if (hidden) px = source_is(half, &is) ? capcard_get(&Z.card, &is) : NULL;
	else px = source_look(half, &is, &waited);
	if (px && !hidden) {
		if (Z.last) spent_add(&Z.apart, now - Z.last);
		Z.last = now;
		Z.read++;
	} else Z.last = 0;
	sign = sign_look(&Z.sign, source_signed(), now);
	if (!px) {
		if (!hidden && !sign)
			for (int i = 0; i < Z.count; i++) share_unsigned(&Z.output[i], at);
		if (hidden && !leave_a_card()) g_stop = 1;
		return false;
	}
	if (!hidden) {
		/* A look that took long may have read what went up without an
		 * answer from here (src/private.h): its word is at the door by
		 * then, and this picture is nobody's */
		door_turn(0);
		/* A new reader cannot receive a frame acquired for an earlier
		 * reader, even when the screen became clear during source_look. */
		if (g_stop || readers != Z.door.readers_epoch || atomic_load(&Z.hidden)) {
			source_done();
			return true;
		}
	}
	is.flags = hidden ? CAP_HIDDEN | (serve_nobody(&Z.door) ? CAP_NOBODY : 0) : sign ? CAP_SIGNED : 0;
	was = share_newest(&Z.output[0], &old);
	/* The same as the last one: nothing for an encoder to do */
	if (!was || now - *given >= (serve_shared(&Z.door) ? STILL_SHARE : STILL) || old.w != is.w || old.h != is.h || old.fmt != is.fmt || old.flags != is.flags ||
	    memcmp(was, px, cap_bytes(&is)) != 0) {
		for (int i = 0; i < Z.count; i++)
			if (!put_frame(&Z.output[i], &is, px, at)) { g_stop = 1; break; }
		*given = now;
		if (!hidden) Z.given++;
	}
	if (!hidden) {
		source_done();
		if (pace_took(&Z.pace, now, waited)) {
			fprintf(stderr, "zycap: %d pictures a second\n", Z.pace.fps);
			serve_note(&Z.door, CAP_CHANGED, (uint32_t)Z.pace.fps, serve_size(&Z.door));
		}
		for (int i = 0; i < Z.count; i++) share_waited(&Z.output[i], Z.pace.mid);
	}
	return true;
}

/* One line as the last reader goes. Pictures that stood still are read and not
 * given, so a panel that changed seldom and one that is slow to read are told
 * apart by the two numbers. */
static void spent_say(void)
{
	const int64_t now = now_ns();
	const double s = (double)(now - Z.since) / SECOND;
	char cores[64];

	fprintf(stderr, "zycap: %.1f s, %u pictures read and %u given (%.1f and %.1f a second), %.1f ms from one to the next, %.1f at most%s%s\n",
	        s, Z.read, Z.given, Z.read / s, Z.given / s, spent_ms(&Z.apart), spent_most(&Z.apart),
	        busy_say(&Z.busy, now, cores, sizeof cores), source_spent());
}

static void run(bool stay)
{
	int64_t next = 0, given = 0, noted = 0, heard = 0, alone = now_ns() + FIRST - LINGER;
	uint64_t frames = 0;
	bool on = false, dark = false;

	while (!g_stop) {
		int64_t now = now_ns(), wait = on ? next - now : 500 * MS;

		if (on && wait > NOTE_MS * MS) wait = NOTE_MS * MS;
		if (Z.said) wait = 0;
		door_turn(wait > 0 ? (int)((wait + MS - 1) / MS) : 0);
		if (g_stop) break;
		if (!serve_readers(&Z.door)) {
no_readers:
			door_answer(0, CAP_WHOLE);
			if (on) {
				on = false;
				spent_say();
				listen_off();
				source_close();
				if (!leave_a_card()) { g_stop = 1; break; }
				alone = now_ns();
			}
			now = now_ns();
			if (serve_called(&Z.door) && alone < now) alone = now;
			if (!stay && now_ns() - alone > LINGER) return;
			continue;
		}
		if (!on) {
			on = true;
			pace_open(&Z.pace, (int)serve_fps(&Z.door));
			for (int i = 0; i < Z.count; i++) share_waited(&Z.output[i], 0);
			listen_on();
			given = 0;
			Z.since = now_ns();
			Z.read = Z.given = 0;
			Z.last = 0;
			Z.apart = (spent){ 0 };
			busy_start(&Z.busy, Z.since);
			Z.sign = (sign_seen){ 0 };
			fprintf(stderr, "zycap: %d pictures a second, %s\n", Z.pace.fps, source_name());
			/* Before the welcome: what shows now is there with it, where
			 * one that stands still is not given again for a second */
			next = now_ns();
			dark = !picture(next, &given);
			if (g_stop) break;
			/* The first acquisition polls the door again. Its only reader
			 * may already have left, so retire this run before pacing. */
			if (!serve_readers(&Z.door)) goto no_readers;
			next += SECOND / Z.pace.fps;
		}
		pace_most(&Z.pace, (int)serve_fps(&Z.door));
		pace_least(&Z.pace, serve_size(&Z.door) == CAP_HALF ? PACE_LEAST_HALF : PACE_LEAST);
		door_answer((uint32_t)Z.pace.fps, serve_size(&Z.door));
		now = now_ns();
		if (now >= next) {
			const int64_t one = SECOND / Z.pace.fps;
			const bool there = picture(now, &given);

			if (g_stop) break;

			if (there == dark) {
				dark = !there;
				fprintf(stderr, "zycap: the panel is %s\n", dark ? "dark" : "lit");
			}
			next += one;
			if (next < now_ns()) next = now_ns() + one / 4;
		}
		busy_look(&Z.busy, now_ns());
		now = now_ns();
		const cap_head *h = (const cap_head *)(const void *)Z.output[0].base;
		if (h->frames != frames || now - noted >= NOTE_MS * MS) {
			const int64_t end = __atomic_load_n(&h->sound_end, __ATOMIC_ACQUIRE);
			const uint32_t what = (h->frames != frames ? CAP_NEW_FRAME : 0) | (end != heard ? CAP_NEW_SOUND : 0);

			frames = h->frames;
			heard = end;
			noted = now;
			if (what) serve_note(&Z.door, what, 0, 0);
		}
	}
	if (on) spent_say();
	serve_note(&Z.door, CAP_END, 0, 0);
}

int main(int argc, char **argv)
{
	const char *sock = CAP_SOCK, *card = NULL;
	bool show = false, stay = false;
	struct sigaction sa = { .sa_handler = on_stop };

	setvbuf(stderr, NULL, _IOLBF, 0);
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--sock") && i + 1 < argc) sock = argv[++i];
		else if (!strcmp(argv[i], "--card") && i + 1 < argc) card = argv[++i];
		else if (!strcmp(argv[i], "--show")) show = true;
		else if (!strcmp(argv[i], "--stay")) stay = true;
		else if (!source_arg(argv[i])) {
			fprintf(stderr, "usage: zycap [--sock PATH] [--card FILE] [--show] [--stay] [--cpu]\n");
			return 2;
		}
	}
	/* Below the game */
	setpriority(PRIO_PROCESS, 0, 5);
	signal(SIGPIPE, SIG_IGN);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	atomic_store(&Z.hidden, true);
	if (!share_open(&Z.output[0], RATE)) {
		perror("zycap: the shared memory");
		return 1;
	}
	share_tick(&Z.output[0], 0, now_ns());
	if (!serve_open(&Z.door, sock)) {
		fprintf(stderr, "zycap: %s is another capture's, or cannot be made\n", sock);
		return 1;
	}
	if (card && !capcard_open(&Z.card, card)) fprintf(stderr, "zycap: %s: no card there: a plain one\n", card);
	Z.door.show = show;
	run(stay);
	serve_close(&Z.door);         /* first: the next one waits for the name */
	listen_off();
	source_close();
	for (int i = 0; i < Z.count || i == 0; i++) share_close(&Z.output[i]);
	capcard_close(&Z.card);
	return 0;
}
