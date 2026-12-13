/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-libco (tools/libco-check.sh): a libco co_switch keeps d8-d15
 * on aarch64, both ways.
 *
 * AAPCS64 makes d8-d15, the low halves of v8-v15, callee-saved: a function
 * that calls another may keep a value there across the call. co_switch is
 * such a call on each side, the frontend's retro_run and the core's
 * cothread, so it must hand each side its own d8-d15 back. libretro-common's
 * libco/aarch64.c before 52781c4 saved x8-x15 instead, and ScummVM's
 * libretro core was built with it: SCI's diagonal rolls kept their rects'
 * steps in d8/d9 across a switch and came back with the frontend's values
 * (the assertion `h >= 0 && w >= 0', default.cpp:193), and Diatom's own
 * doubles came back from retro_run with the cothread's.
 *
 * probe() puts its own numbers in d8-d15, switches, and on its return says
 * which of the eight came back changed, a bit each. Each side runs it with
 * numbers of its own, so a switch that hands one side's registers to the
 * other changes all eight on both. Linked with the libco/aarch64.c under
 * test; exit 0 when every switch kept them, 1 when one did not. */
#include <stdint.h>
#include <stdio.h>

#include "libco.h"

uint64_t probe(cothread_t to, double base);

__asm__(
	".text\n"
	".p2align 2\n"
	".globl probe\n"
	".globl _probe\n"
	"probe:\n"
	"_probe:\n"
	"  stp x29, x30, [sp, #-96]!\n"
	"  mov x29, sp\n"
	"  stp d8, d9, [sp, #16]\n"
	"  stp d10, d11, [sp, #32]\n"
	"  stp d12, d13, [sp, #48]\n"
	"  stp d14, d15, [sp, #64]\n"
	/* d8 = base, d9 = base + 1, ... d15 = base + 7 */
	"  str d0, [sp, #80]\n"
	"  fmov d1, #1.0\n"
	"  fmov d8, d0\n"
	"  fadd d9, d8, d1\n"
	"  fadd d10, d9, d1\n"
	"  fadd d11, d10, d1\n"
	"  fadd d12, d11, d1\n"
	"  fadd d13, d12, d1\n"
	"  fadd d14, d13, d1\n"
	"  fadd d15, d14, d1\n"
#ifdef __APPLE__
	"  bl _co_switch\n"
#else
	"  bl co_switch\n"
#endif
	/* bit i set when d(8+i) is no longer base + i */
	"  mov x0, #0\n"
	"  ldr d0, [sp, #80]\n"
	"  fmov d1, #1.0\n"
	"  fcmp d8, d0\n  cset x1, ne\n  orr x0, x0, x1\n  fadd d0, d0, d1\n"
	"  fcmp d9, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #1\n  fadd d0, d0, d1\n"
	"  fcmp d10, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #2\n  fadd d0, d0, d1\n"
	"  fcmp d11, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #3\n  fadd d0, d0, d1\n"
	"  fcmp d12, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #4\n  fadd d0, d0, d1\n"
	"  fcmp d13, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #5\n  fadd d0, d0, d1\n"
	"  fcmp d14, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #6\n  fadd d0, d0, d1\n"
	"  fcmp d15, d0\n  cset x1, ne\n  orr x0, x0, x1, lsl #7\n"
	"  ldp d8, d9, [sp, #16]\n"
	"  ldp d10, d11, [sp, #32]\n"
	"  ldp d12, d13, [sp, #48]\n"
	"  ldp d14, d15, [sp, #64]\n"
	"  ldp x29, x30, [sp], #96\n"
	"  ret\n");

static cothread_t frontend, core;
static uint64_t core_lost;
static int core_runs;

/* The core's side: its own numbers in d8-d15 at each switch back, as a
 * core function with values live there across a switch has them */
static void core_main(void)
{
	for (;;) {
		core_lost |= probe(frontend, 100.0 + core_runs);
		core_runs++;
	}
}

int main(void)
{
	uint64_t lost = 0;
	int i;

	frontend = co_active();
	core = co_create(65536, core_main);
	if (!core) {
		printf("  FAIL co_create\n");
		return 1;
	}
	/* The first switch starts the core; the rest resume it inside probe(),
	 * as each retro_run resumes a core where its last switch left it */
	for (i = 0; i < 4; i++)
		lost |= probe(core, 1.0 + i);

	if (lost || core_lost) {
		printf("  lost d8-d15 across co_switch: frontend side mask 0x%02x, core side mask 0x%02x\n",
		       (unsigned)lost, (unsigned)core_lost);
		return 1;
	}
	printf("  co_switch kept d8-d15 on both sides (%d switches back from the core)\n", core_runs);
	return 0;
}
