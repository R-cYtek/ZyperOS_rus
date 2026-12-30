// SPDX-License-Identifier: GPL-3.0-only
/* make check-n64-texture-list: Glide64's list of textures, before and after
 * mk/patches/parallel-n64-texture-list.patch. tools/n64-texture-list-check.sh
 * cuts the list's functions out of the two sources (LIST) and builds this
 * with each.
 *
 *   same    random textures at the addresses the renderer gives: one line for
 *           what was deleted, and what each address finds. Both must say the
 *           same.
 *   cost    a menu's picture: 12 new textures, with 60 in the list and with
 *           4000. Exit 1 when a long list makes them dear.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef unsigned int GLuint;
typedef int GLsizei;
static GLuint made;
static uint64_t seen = 14695981039346656037ull;
static void note(uint64_t v) { seen = (seen ^ v) * 1099511628211ull; }
static int by_name(const void *a, const void *b) { return *(const GLuint *)a < *(const GLuint *)b ? -1 : 1; }
static void glGenTextures(GLsizei n, GLuint *t) { while (n--) *t++ = ++made; }
static int quiet;
static void glDeleteTextures(GLsizei n, const GLuint *t)
{
	GLuint *s;
	int i;

	if (quiet) return;
	note((uint64_t)n);
	if (!n) return;
	s = malloc((size_t)n * sizeof *s);
	memcpy(s, t, (size_t)n * sizeof *s);
	qsort(s, (size_t)n, sizeof *s, by_name);
	for (i = 0; i < n; i++) note(s[i]);
	free(s);
}
#include "uthash.h"
#include LIST

#define SPACE (64u * 1024 * 1024)
static uint32_t x = 2463534242u;
static uint32_t rnd(uint32_t n) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x % n; }
/* As grTexSource has it */
static void upload(unsigned at, unsigned size) { remove_tex(at + 1, at + 1 + size); add_tex(at + 1); }

static int same(void)
{
	unsigned at = 16, i, k, textures = 0;

	init_textures();
	for (i = 0; i < 300000; i++) {
		const unsigned size = (8u << rnd(4)) * (8u << rnd(4)) * (1u << rnd(3));

		/* The end of the memory, the most textures, or a game that says so */
		if (at + size >= SPACE || textures >= 4096 || !rnd(9000)) at = 16, textures = 0;
		upload(at, size);
		note(get_tex_id(at + 1));
		at += size;
		textures++;
		for (k = 0; k < 3; k++) note(get_tex_id(1 + 16 + 64 * rnd(at / 64 + 2)));
		if (!rnd(100000)) { free_textures(); at = 16; textures = 0; }
		if (!rnd(100000)) add_tex(at + 1 + rnd(4096));
		if (!rnd(40)) upload(16 + 64 * rnd(SPACE / 64 - 1024), 8u << rnd(8));
	}
	free_textures();
	printf("%u textures, %016llx\n", made, (unsigned long long)seen);
	return 0;
}

/* One picture's 12 textures with `n` older ones in the list: the best of 9
 * times 200 pictures */
static double picture_us(unsigned n)
{
	double best = 1e9;
	unsigned i, k, at = 16;

	free_textures();
	for (i = 0; i < n; i++) upload(16 + i * 4096, 4096);
	for (k = 0; k < 9; k++) {
		struct timespec a, b;
		double us;

		clock_gettime(CLOCK_MONOTONIC, &a);
		for (i = 0; i < 200 * 12; i++, at += 4096) {
			if (at + 4096 > 16 + n * 4096) at = 16;
			upload(at, 4096);
		}
		clock_gettime(CLOCK_MONOTONIC, &b);
		us = ((double)(b.tv_sec - a.tv_sec) * 1e6 + (double)(b.tv_nsec - a.tv_nsec) / 1e3) / 200;
		if (us < best) best = us;
	}
	return best;
}

static int cost(void)
{
	double few, many;

	quiet = 1;
	init_textures();
	few = picture_us(60);
	many = picture_us(4000);
	printf("12 textures cost %.2f us with 60 in the list and %.2f us with 4000\n", few, many);
	return many > 8 * few + 2;
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	return !strcmp(argv[1], "cost") ? cost() : !strcmp(argv[1], "same") ? same() : 0;
}
