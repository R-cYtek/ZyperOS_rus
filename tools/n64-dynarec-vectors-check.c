// SPDX-License-Identifier: GPL-3.0-only
/* make check-n64-dynarec-vectors: ParallelN64's whole aarch64 translator,
 * before and after mk/patches/parallel-n64-dynarec-vectors.patch, on the same
 * programs. tools/n64-dynarec-vectors-check.sh builds this three times:
 *
 *   -DPARTS         what the translator names and does not hold: the rest of
 *                   the core is not here, and only its addresses go into the
 *                   code that is made, which never runs
 *   (neither)       after the text of new_dynarec_64.c, once as it was and
 *                   once as it is, with every name at the same address
 *
 * The programs are random, from every operation the translator knows, with
 * loops, likely branches, constants and 64-bit values: stranger than a game's.
 * For each program it prints a sum of the bytes made and of every table that
 * the passes leave. The two outputs must be the same text.
 *
 *   check SEED PROGRAMS [time]
 */
#ifdef PARTS
#include <stdarg.h>
#define F(n) void n(void) { __asm__("nop"); }
#define SMALL(n) char n[262144] __attribute__((aligned(64)));
#define MEDIUM(n) char n[1048576] __attribute__((aligned(64)));
#define LARGE(n) char n[8388608] __attribute__((aligned(16384)));
void DebugMessage(int level, const char *format, ...) { (void)level; (void)format; }
SMALL(FCR0) SMALL(FCR31) SMALL(PC) SMALL(ROM_HEADER) SMALL(address) SMALL(branch_target)
SMALL(cached_interpreter_table) SMALL(count_per_op) SMALL(cpu_byte) SMALL(cpu_dword) SMALL(cpu_hword) SMALL(cpu_word)
SMALL(cycle_count) SMALL(dynarec_local) SMALL(fake_pc) SMALL(g_cp0_regs) SMALL(g_dev) SMALL(g_rom) SMALL(hi)
SMALL(invc_ptr) SMALL(last_count) SMALL(lo) SMALL(mini_ht) SMALL(next_interrupt) SMALL(pcaddr)
SMALL(pending_exception) SMALL(ram_offset) SMALL(rdword) SMALL(reg) SMALL(reg_cop1_double) SMALL(reg_cop1_simple)
SMALL(restore_candidate) SMALL(rounding_modes) SMALL(tlb_e)
MEDIUM(invalid_code) MEDIUM(readmem) MEDIUM(readmem_dword) MEDIUM(readmemb) MEDIUM(readmemd) MEDIUM(readmemh)
MEDIUM(writemem) MEDIUM(writememb) MEDIUM(writememd) MEDIUM(writememh)
LARGE(tlb_LUT_r) LARGE(tlb_LUT_w)
LARGE(g_rdram) LARGE(memory_map)
char extra_memory[33554432] __attribute__((aligned(16384)));
F(breakpoint) F(cc_interrupt) F(do_interrupt) F(fp_exception) F(fp_exception_ds) F(indirect_jump)
F(indirect_jump_indexed) F(jump_eret) F(jump_syscall) F(jump_vaddr_x0) F(jump_vaddr_x1) F(jump_vaddr_x10)
F(jump_vaddr_x11) F(jump_vaddr_x12) F(jump_vaddr_x13) F(jump_vaddr_x14) F(jump_vaddr_x15) F(jump_vaddr_x16)
F(jump_vaddr_x17) F(jump_vaddr_x18) F(jump_vaddr_x19) F(jump_vaddr_x2) F(jump_vaddr_x20) F(jump_vaddr_x21)
F(jump_vaddr_x22) F(jump_vaddr_x23) F(jump_vaddr_x24) F(jump_vaddr_x25) F(jump_vaddr_x26) F(jump_vaddr_x27)
F(jump_vaddr_x28) F(jump_vaddr_x3) F(jump_vaddr_x4) F(jump_vaddr_x5) F(jump_vaddr_x6) F(jump_vaddr_x7)
F(jump_vaddr_x8) F(jump_vaddr_x9) F(read_nomem_new) F(read_nomemb_new) F(read_nomemd_new) F(read_nomemh_new)
F(verify_code) F(verify_code_ds) F(verify_code_vm) F(write_nomem_new) F(write_nomemb_new) F(write_nomemd_new)
F(write_nomemh_new) F(write_rdram_new) F(write_rdramb_new) F(write_rdramd_new) F(write_rdramh_new)
#else
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <spawn.h>
extern char **environ;
/* Every name at the address the linker gave it: no slide */
static void hold_still(char **argv)
{
	posix_spawnattr_t a;
	if (!_dyld_get_image_vmaddr_slide(0)) return;
	if (getenv("N64_CHECK_AGAIN")) exit(5);
	setenv("N64_CHECK_AGAIN", "1", 1);
	posix_spawnattr_init(&a);
	posix_spawnattr_setflags(&a, 0x0040 | 0x0100); /* in this process, without a slide */
	posix_spawn(NULL, argv[0], NULL, &a, argv, environ);
	exit(5);
}
#else
static void hold_still(char **argv) { (void)argv; }
#endif

/* The translator stops the program, or writes through a null pointer, for some
 * programs that no compiler makes. Those are passed over, and must be the
 * same ones. */
static sigjmp_buf passed;
static void pass_over(int n) { (void)n; siglongjmp(passed, 1); }
void translator_exit(int n) { pass_over(n); }
#undef exit
void exit(int);

static uint64_t seed;
static u_int rnd(u_int n)
{
	seed ^= seed << 13;
	seed ^= seed >> 7;
	seed ^= seed << 17;
	return (u_int)(seed >> 32) % n;
}
static uint64_t sum(uint64_t h, const void *p, size_t n)
{
	const u_char *b = p;
	size_t i;
	for (i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
	return h;
}

/* One operation that is not a jump. pool: how many registers this program uses. */
static u_int op(u_int pool)
{
	static const u_char alu[] = {0x20, 0x21, 0x21, 0x21, 0x22, 0x23, 0x23, 0x24, 0x25, 0x25, 0x25, 0x26, 0x27, 0x2a, 0x2b,
		0x2c, 0x2d, 0x2d, 0x2e, 0x2f, 4, 6, 7, 0x14, 0x16, 0x17};
	static const u_char shift[] = {0, 0, 0, 2, 3, 3, 0x38, 0x3a, 0x3b, 0x3c, 0x3e, 0x3f};
	static const u_char immediate[] = {8, 9, 9, 9, 9, 0xa, 0xb, 0xc, 0xc, 0xd, 0xd, 0xe, 0xf, 0xf, 0xf, 0x18, 0x19};
	static const u_char load[] = {0x20, 0x21, 0x22, 0x23, 0x23, 0x23, 0x23, 0x24, 0x25, 0x26, 0x27, 0x37, 0x1a, 0x1b};
	static const u_char store[] = {0x28, 0x29, 0x2a, 0x2b, 0x2b, 0x2b, 0x2b, 0x2e, 0x3f, 0x2c, 0x2d};
	static const u_char move[] = {0x10, 0x11, 0x12, 0x12, 0x13}, real[] = {0x10, 0x10, 0x10, 0x11, 0x14, 0x15};
	static const u_char number[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xc, 0xd, 0xe, 0xf, 0x20, 0x21, 0x24, 0x25, 0x32, 0x3c, 0x3e};
	static const u_char coprocessor[] = {0, 0, 1, 2, 4, 4, 4, 5, 6}, memory[] = {0x31, 0x31, 0x35, 0x39, 0x39, 0x3d};
	u_int s = rnd(pool) << 21, t = rnd(pool) << 16, d = rnd(pool) << 11, a = rnd(32) << 6, k = rnd(100);
	u_int near = rnd(4) ? rnd(64) * 8 : rnd(65536);
#define ONE(x) ((u_int)x[rnd(sizeof x)])
	if (k < 6) return 0;
	if (k < 28) return s | t | d | ONE(alu);
	if (k < 38) return t | d | a | ONE(shift);
	if (k < 58) return ONE(immediate) << 26 | s | t | rnd(65536);
	if (k < 74) return ONE(load) << 26 | s | t | near;
	if (k < 84) return ONE(store) << 26 | s | t | near;
	if (k < 87) return s | t | (0x18 + rnd(8));
	if (k < 89) return s | d | ONE(move);
	if (k < 92) return 0x44000000 | ONE(coprocessor) << 21 | t | rnd(32) << 11;
	if (k < 95) return 0x44000000 | ONE(real) << 21 | rnd(32) << 16 | rnd(32) << 11 | rnd(32) << 6 | ONE(number);
	if (k < 99) return ONE(memory) << 26 | s | rnd(32) << 16 | near;
	return 0x40000000 | t | (rnd(2) ? 9 : 12) << 11; /* the counter, the status */
}

/* A function of n operations: jumps with their delay slots, then its return */
static void program(u_int *w, int n, u_int at)
{
	static const u_char branch[] = {4, 4, 5, 5, 5, 6, 7, 0x14, 0x15, 0x15, 0x16, 0x17};
	u_int pool = rnd(3) ? 4 + rnd(12) : 32, jumps = 4 + rnd(40);
	int i;
	for (i = 0; i < n - 2; i++) {
		if (rnd(jumps) || i > n - 5) {
			w[i] = op(pool);
			continue;
		}
		u_int s = (rnd(8) ? 1 + rnd(pool - 1) : 0) << 21, t = rnd(pool) << 16, k = rnd(20);
		int to = rnd(8) ? (int)rnd(n - 2) : (int)rnd(4 * n) - n; /* one in eight leaves the block */
		u_int distance = (u_int)(to - i - 1) & 0xffff;
		/* r0 gets an upper half when it is tested after a DADDIU into it, with a multiply in the delay slot */
		if (!s && i) w[i - 1] = 0x19 << 26 | rnd(pool) << 21 | rnd(65536);
		if (k < 12) w[i] = (u_int)branch[rnd(sizeof branch)] << 26 | s | t | distance;
		else if (k < 15) w[i] = 1 << 26 | s | (rnd(4) | rnd(2) << 4) << 16 | distance;
		else if (k < 18) w[i] = 0x45000000 | rnd(4) << 16 | distance;
		else if (rnd(4)) w[i] = 3 << 26 /* a call: the block goes on after it */ | (((at + rnd(n) * 4) & 0xfffffff) >> 2);
		else w[i] = rnd(2) ? 2 << 26 | (at & 0xffffff) >> 2 : 0xc; /* the block ends: a jump, a system call */
		w[++i] = s || rnd(2) ? op(pool) : rnd(pool) << 21 | rnd(pool) << 16 | (0x18 + rnd(8));
	}
	w[n - 2] = 0x03e00008;
	w[n - 1] = op(pool);
}

int main(int argc, char **argv)
{
	int programs = argc > 2 ? atoi(argv[2]) : 100, timed = argc > 3, k, i, h, b;
	double t = 0;
	long all = 0;
	hold_still(argv);
	signal(SIGSEGV, pass_over);
	signal(SIGBUS, pass_over);
	seed = strtoull(argv[1], NULL, 0) * 0x9e3779b97f4a7c15ull | 1;
	g_dev.ri.rdram.dram = (uint32_t *)g_rdram;
	invc_ptr = invalid_code;
	new_dynarec_init();
	if (base_addr != (u_char *)extra_memory) return 6;
	for (k = 0; k < programs; k++) {
		u_char *before = out;
		if (sigsetjmp(passed, 1)) {
			if (!timed) printf("%d: passed over\n", k);
			out = before;
			continue;
		}
		int n = 8 + (int)rnd(rnd(4) ? 120 : 1500);
		u_int at = 0x80100000 + k % 0x300 * 0x2000 + rnd(256) * 4;
		struct timespec from, to;
		u_char *made;
		uint64_t s = 0xcbf29ce484222325ull;
		count_per_op = 1 + rnd(3);
		using_tlb = !rnd(4);
		program((u_int *)((u_char *)g_rdram + (at & 0x7fffff)), n, at);
		if ((size_t)(out - (u_char *)base_addr) > (1u << TARGET_SIZE_2) - 4 * MAX_OUTPUT_BLOCK_SIZE) out = base_addr;
		made = out;
		clock_gettime(CLOCK_MONOTONIC, &from);
		new_recompile_block(at | !rnd(8)); /* one in eight starts in a delay slot */
		clock_gettime(CLOCK_MONOTONIC, &to);
		t += (to.tv_sec - from.tv_sec) + (to.tv_nsec - from.tv_nsec) * 1e-9;
		all += slen;
		if (timed) continue;
		s = sum(s, made, out - made);
		s = sum(s, needed_reg, slen * sizeof *needed_reg);
		s = sum(s, requires_32bit, slen * sizeof *requires_32bit);
		s = sum(s, will_dirty, slen * sizeof *will_dirty);
		s = sum(s, wont_dirty, slen * sizeof *wont_dirty);
		s = sum(s, regmap_pre, slen * sizeof *regmap_pre);
		for (i = 0; i < slen; i++) {
			int jump = itype[i] == RJUMP || itype[i] == UJUMP || itype[i] == CJUMP || itype[i] == SJUMP || itype[i] == FJUMP;
			for (b = 0; b <= jump; b++) {
				struct regstat *r = b ? &branch_regs[i] : &regs[i];
				uint64_t v[6] = {r->is32, r->was32, r->wasdirty, r->dirty, r->wasconst, r->isconst};
				if (!b && is_ds[i]) continue;
				s = sum(s, r->regmap_entry, HOST_REGS);
				s = sum(s, r->regmap, HOST_REGS);
				s = sum(s, v, sizeof v);
				for (h = 0; !b && h < HOST_REGS; h++)
					if (r->isconst >> h & 1) s = sum(s, &constmap[i][h], 4);
			}
		}
		printf("%d: %d operations, %ld bytes, %016llx\n", k, slen, (long)(out - made), (unsigned long long)s);
	}
	if (timed) printf("%.3f\n", t * 1e6 / all);
	else printf("%ld operations\n", all);
	return 0;
}
#endif
