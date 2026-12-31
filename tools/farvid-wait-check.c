/* SPDX-License-Identifier: GPL-3.0-only */
/* A local clock, an in-memory server and the real worker and window.
 * No socket, launcher, account or sleep. Each case owns one generation. */
#include <time.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

static uint64_t elapsed;
static int test_clock(clockid_t id, struct timespec *t)
{
	(void)id;
	t->tv_sec = (time_t)(elapsed / 1000);
	t->tv_nsec = (long)(elapsed % 1000) * 1000000;
	return 0;
}

static int tick(unsigned us) { elapsed += us / 1000; return 0; }
#define clock_gettime test_clock
#define usleep tick
#include "../src/farvid.c"
#undef clock_gettime
#undef usleep

enum mode { ROUTE, LOOKUP, HEADERS, BODY, PART, BUSY, DENIED, CANCEL, SLOW, RECOVER };
static enum mode mode;
static int calls, done, failed;
static uint64_t start;
static const unsigned budget = 21000;
#define CHECK(c, msg) do { if (!(c)) { fprintf(stderr, "FAIL %s\n", msg); failed++; } } while (0)

static bool halt(void *p)
{
	(void)p;
	return elapsed - start >= 4 * budget || (mode == CANCEL && elapsed - start >= 300);
}

static void finish(void *p) { (void)p; done++; }

static bool route(void *p, net_req *q)
{
	(void)p; (void)q;
	if (mode == LOOKUP) {
		while (farvid_wanted()) elapsed += 100;
		return false;
	}
	return mode != ROUTE;
}

bool net_stream(const net_req *q, long long from, net_begins head, net_data write_data)
{
	static const char bytes[FAR_BLOCK];
	far_video *v = q->ctx;

	calls++;
	if (mode == BUSY || mode == DENIED) return head(v, mode == BUSY ? 503 : 403, 0, 0);
	if (mode != HEADERS && !head(v, 206, from, FAR_BLOCK + 1)) return false;
	if (mode == PART) {
		elapsed += 100;
		return write_data(v, bytes, 100);
	}
	if (mode == RECOVER || mode == SLOW) {
		int steps = mode == SLOW ? 4 : 1;
		for (int i = 0; i < steps; i++) {
			elapsed += budget - 100;
			if (!write_data(v, bytes, 100)) return false;
		}
		CHECK(write_data(v, bytes, FAR_BLOCK - steps * 100), "useful partial writes finish");
		CHECK(far_slot(v->h, 0) >= 0, "the recovered block is readable");
		atomic_store(&v->closing, true);
		return true;
	}
	while (!q->stop(v)) elapsed += 100;
	return false;
}

static void trial(enum mode kind, const char *name)
{
	far_head h = { .magic = FAR_MAGIC, .version = FAR_VERSION, .state = FAR_OPEN };
	FILE *fp = tmpfile();
	if (!fp) exit(2);
	far_video v = { .from = { .where = route, .stop = halt, .done = finish },
	                .fd = fileno(fp), .h = &h, .slot = -1 };
	atomic_init(&v.refs, 2);
	atomic_init(&v.state, FARVID_COMES);
	h.reader[0].live = FAR_OPENING;
	h.reader[0].waits = 1;
	mode = kind;
	start = elapsed = UINT32_MAX - 1000u;
	calls = done = 0;
	fetcher(&v);
	t_v = NULL;
	const int state = atomic_load(&v.state);
	const uint64_t ms = elapsed - start;
	printf("%s: %llu ms, state %d, %d calls, %d cleanup\n", name, (unsigned long long)ms, state, calls, done);
	CHECK(done == 1 && atomic_load(&v.refs) == 1, "worker releases once");
	if (kind <= BUSY) {
		CHECK(state == FARVID_TIMEOUT && h.state == FAR_CLOSED && ms >= budget && ms <= budget + 100, name);
	} else if (kind == DENIED) {
		CHECK(state == FARVID_NO && h.state == FAR_REFUSED && calls == 1, name);
	} else {
		CHECK(state != FARVID_TIMEOUT && h.state == FAR_CLOSED && atomic_load(&v.closing) == (kind != CANCEL), name);
	}
	fclose(fp);
}

/* Advance time at the same worker checkpoints as a real read. */
static void controls(void)
{
	far_head h = { .size = 200u * FAR_BLOCK };
	far_video v = { .h = &h, .wait = { .active = -1, .published = true } };
	far_reader *r = h.reader;
	g = &v;
	elapsed = 0;
	r[0].live = FAR_READING;
	r[0].waits = 1;
	CHECK(!stopped(&v), "start waiting");
	elapsed += budget - 100;
	CHECK(!stopped(&v), "time remains");
	farvid_playback(true, false);
	CHECK(!stopped(&v), "pause a waiting reader");
	elapsed += 3 * budget;
	CHECK(!stopped(&v), "manual pause");
	farvid_playback(false, false);
	CHECK(!stopped(&v), "resume at the same range");
	elapsed += 100;
	CHECK(stopped(&v), "manual pause preserves elapsed demand");

	v.wait = (wait_clock){ .active = -1, .published = true };
	r[0].waits = 0;
	CHECK(!stopped(&v), "playback without demand");
	elapsed += 3 * budget;
	CHECK(!stopped(&v), "normal playback does not expire");
	farvid_playback(false, true);
	for (int i = 0; i < AHEAD; i++) h.tag[i] = i + 1;
	CHECK(!stopped(&v), "full buffer");
	elapsed += 3 * budget;
	CHECK(!stopped(&v), "full buffer suspends the clock");
	h.tag[1] = 0;
	v.block = 1;
	CHECK(!stopped(&v), "missing range during auto hold");
	elapsed += budget;
	CHECK(stopped(&v), "buffering cannot wait forever");

	v.wait = (wait_clock){ .active = -1, .published = true };
	farvid_playback(false, false);
	memset(h.tag, 0, sizeof h.tag);
	r[0].waits = 1;
	r[1] = r[0];
	v.block = 0;
	CHECK(!stopped(&v) && v.wait.count == 1, "readers share a missing block");
	elapsed += budget - 100;
	r[1].at = FAR_BLOCK * 99u;
	v.block = 99;
	CHECK(!stopped(&v), "second reader takes a turn");
	elapsed += budget - 100;
	v.have = 1024;
	CHECK(!stopped(&v), "second reader remains active");
	written(&v);
	v.block = 0;
	CHECK(!stopped(&v), "first reader regains its turn");
	elapsed += 100;
	CHECK(stopped(&v), "unrelated progress cannot buy more time");

	v.wait = (wait_clock){ .active = -1, .published = true };
	r[1].live = FAR_FREE;
	CHECK(!stopped(&v), "new window after timeout");
	elapsed += budget - 100;
	r[0].at = 120u * FAR_BLOCK;
	v.block = 120;
	CHECK(!stopped(&v), "seek to a different range");
	elapsed += budget - 1;
	CHECK(!stopped(&v), "seek has its own time");
	elapsed++;
	CHECK(stopped(&v), "seek deadline");
	CHECK(!begins(&v, 206, 120u * FAR_BLOCK, h.size), "late headers cannot revive the window");
	g = NULL;
}

int main(void)
{
	controls();
	trial(ROUTE, "no route");
	trial(LOOKUP, "lookup waits");
	trial(HEADERS, "headers wait");
	trial(BODY, "body waits");
	trial(PART, "same partial block");
	trial(BUSY, "repeated 503");
	trial(DENIED, "refusal");
	trial(CANCEL, "cancel");
	trial(SLOW, "new bytes before every deadline");
	trial(RECOVER, "recovery just before expiry");
	return failed != 0;
}
