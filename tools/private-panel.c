/* SPDX-License-Identifier: GPL-3.0-only */
/* The capture's source (src/zycap/source.h) over the launcher's frames in a
 * file (tools/private-watch.c): zycap as on a handheld, over what the launcher
 * shows on a computer, for make check-private. Its picture says of itself
 * whether a secret is on it (tools/private-panel.h). No sound.
 *
 *     PRIVATE_WATCH_PANEL=FILE */
#include "../src/zycap/source.h"

#include "private-panel.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static const panel_shared *shared(void)
{
	static const panel_shared *p;
	const char *path = getenv("PRIVATE_WATCH_PANEL");
	int fd;
	void *m;

	if (p || !path || (fd = open(path, O_RDONLY)) < 0) return p;
	m = mmap(NULL, sizeof *p, PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	if (m != MAP_FAILED) p = m;
	return p;
}

bool source_is(bool half, cap_slot *is)
{
	const panel_shared *p = shared();

	if (!p || !__atomic_load_n(&p->seq, __ATOMIC_ACQUIRE)) return false;
	is->w = PANEL_W >> half;
	is->h = PANEL_H >> half;
	is->fmt = CAP_XRGB8888;
	is->aspect = (4u << 16) / 3;
	return true;
}

const uint8_t *source_look(bool half, cap_slot *is, double *waited)
{
	static uint32_t px[PANEL_W * PANEL_H];
	const panel_shared *p = shared();
	uint32_t seq, bits;

	*waited = 0;
	if (!source_is(half, is)) return NULL;
	do {
		while ((seq = __atomic_load_n(&p->seq, __ATOMIC_ACQUIRE)) & 1u) usleep(200);
		bits = p->bits;
		for (uint32_t y = 0; y < is->h; y++)
			for (uint32_t x = 0; x < is->w; x++) px[y * is->w + x] = p->px[(y << half) * PANEL_W + (x << half)];
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
	} while (__atomic_load_n(&p->seq, __ATOMIC_RELAXED) != seq);
	for (uint32_t y = 0; y < PANEL_BLOCK >> half; y++)
		for (uint32_t x = 0; x < PANEL_BLOCK >> half; x++) px[y * is->w + x] = bits ? 0xff00ff : 0x00ff00;
	return (const uint8_t *)px;
}

/* No share here, and no sign of one */
void source_sign(bool ask) { (void)ask; }
bool source_signed(void) { return false; }
void source_done(void) { }
const char *source_spent(void) { return ""; }
void source_close(void) { }
bool source_arg(const char *arg) { (void)arg; return false; }
const char *source_name(void) { return "the launcher's frames"; }
bool source_sound(ear_codec *c, unsigned *rate) { (void)c; (void)rate; return false; }
void source_feed(void) { }
bool source_moved(void) { return false; }
const char *source_headset(void) { return "/nowhere/heard"; }
void source_mute(void) { }
