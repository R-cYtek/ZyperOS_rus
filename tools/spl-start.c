/* SPDX-License-Identifier: GPL-3.0-only */
/* Starts a committed boot loader on this computer: the first stage's own
 * machine code (SPL, the start of u-boot-sunxi-with-spl.bin), one instruction
 * after the other, on a made-up handheld with its memory where the real one
 * has it - SRAM, DRAM, the card's controller with an SD card in it, the power
 * chip on its I2C bus and the serial port. The A133 (the Brick, the Brick Pro,
 * the Smart Pro) and the H700 (the RG35XX SP). A start is good when SPL hands
 * over to the trusted firmware with that and U-Boot in memory as they are on
 * the card.
 *
 * It is for what a check of the source cannot see: 1.1.3-rc.2's boot loader
 * for the Smart Pro started the card before the DRAM was set up for good,
 * U-Boot's card driver left a job of its own that runs every 100 ms, and that
 * job stopped the start (docs/devices/smartpro.md, "The scan, once per unit").
 *
 * What is made up is kinder than a real unit, except where --strict says so:
 *
 *   - DRAM has the size, the address lines and a window of good delays in each
 *     lane, and is off from its reset until the controller says it runs. A
 *     read or write while it is off ends the start with --strict, as nobody
 *     knows what a real one does then, and otherwise works as if it were on.
 *     With --strict what it held is lost at each reset, and is not zeros at
 *     first. With --ideal every delay works, so DRAM never gives back anything
 *     but what was written.
 *   - registers nobody models read back what was written.
 *   - the caches do nothing, and time is counted, not measured: it says nothing
 *     on how long a start takes.
 *   - it ends where SPL does: the trusted firmware and U-Boot do not run.
 *
 * So a start that fails here fails for a reason in the boot loader, and one
 * that passes can still fail on a real unit. It comes before a start on a real
 * unit from a freshly written card, and never in its place.
 *
 *   spl-start [--record] [--ideal | --strict] [--dead-lane N] [--no-call ADDR]
 *             [-v] BOOTLOADER.bin
 *
 * --record holds it to the Smart Pro's record on the card too: the first start
 * scans and saves, the next one takes the saved values, and another handheld
 * with the same card scans again. Without it no start writes to the card.
 * --dead-lane has no delay that works in lane N (0 to 3), to write or to read:
 * no boot loader can start with that, as the memory never gives back what was
 * written. --no-call takes the one call at ADDR out of the machine code first: a check's
 * proof that it sees the fault. -v prints the serial port. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;

/* The boot ROM: a jump there starts the whole boot again or hangs */
#define BROM_END	0x10000u
#define SRAM		0x20000u
#define SRAM_MAX	0x58000u
#define SRAM2		0x100000u
#define SRAM2_END	0x120000u
#define IO		0x02000000u
#define IO_END		0x08000000u
#define DRAM		0x40000000u
#define DRAM_CHIP	0x40000000u	/* 1 GiB, each one's */
#define CCM		0x03001000u
#define SID		0x03006200u
#define WDOG		0x030090a0u
#define SMHC0		0x04020000u
#define COM		0x04810000u	/* the A133's; the H700's are moved here */
#define CTL		0x04820000u
#define PHY		0x04830000u
#define UART0		0x05000000u
#define R_TWI		0x07081400u

#define SPL_ENTRY	0x20060u	/* CONFIG_SPL_TEXT_BASE */
#define REC_LBA		8191u		/* the record's sector */
#define TICKS_US	24u		/* the counter's 24 MHz */
#define MAX_STEPS	3000000000ull

/* The chip's address lines: 10 columns, 3 banks, 15 rows, 32 bits, one rank */
#define CHIP_COLS	10
#define CHIP_BANKS	3
#define CHIP_ROWS	15

static bool strict, ideal, verbose, record;
static unsigned int deadlane = 4;	/* the lane where no delay works; 4 is none */
static const u8 *file;
static size_t file_len;

/* One start, from reset */
static struct {
	u64 x[32], sp, pc;
	bool n, z, c, v;
	u64 steps, ticks;
	u32 sctlr3, scr3;
	bool over, good;
	char why[400];
	/* DRAM */
	bool on;
	u32 key;		/* what each reset does to what it held */
	unsigned int resets, off_uses;
	/* the serial port */
	char text[16384];
	size_t ntext;
	/* I2C */
	int twi_at;		/* 0 idle, 1 address, 2 register, 3 write, 4 read */
	u8 twi_reg, twi_iflg;
	/* the card's controller */
	u32 rint;
	u8 *buf;
	size_t blen, bpos;
	bool bwrite;
	u32 bsect;
	unsigned int card_starts, writes;
	bool acmd;
} m;

/* The unit and its card, which a start leaves for the next one */
static u32 sid[4] = { 0x92c06000, 0x14005012, 0x0301084c, 0x51104c2e };
static u8 rec[512];
static u8 pmic[256];

static u8 *sram, *sram2, *io, *dram;

/* The delays that work, lane by lane: about 20 steps around the values the
 * board's own configuration has, as wide as a Smart Pro's scan finds them */
struct window { u8 lo[4], hi[4]; };

/* What differs between the two chips. Their DRAM controllers are the same one
 * at other addresses, and the rest SPL uses is at the same address in both */
struct soc {
	u32 sram_end, card_lba;
	u8 boot_media;		/* what the boot ROM says of where SPL came from */
	u32 com, ctl, phy;
};
static const struct soc a133 = { 0x40000, 256, 0x10, COM, CTL, PHY };
static const struct soc h700 = { SRAM_MAX, 16, 0x00, 0x047fa000, 0x047fb000, 0x04800000 };

static const struct board {
	const char *tree;	/* the device tree's name, in SPL's header */
	const struct soc *soc;
	struct window wr, rd;
} boards[] = {
	{ "allwinner/sun50i-a133-trimui-brick", &a133,
	  { { 0x04, 0x02, 0x0c, 0x0e }, { 0x18, 0x16, 0x20, 0x22 } },
	  { { 0x05, 0x06, 0x06, 0x05 }, { 0x19, 0x1a, 0x1a, 0x19 } } },
	{ "allwinner/sun50i-a133-trimui-smartpro", &a133,
	  { { 0x10, 0x0a, 0x0e, 0x14 }, { 0x2a, 0x24, 0x28, 0x2e } },
	  { { 0x08, 0x09, 0x0a, 0x0a }, { 0x20, 0x21, 0x22, 0x22 } } },
	{ "allwinner/sun50i-h700-anbernic-rg35xx-2024", &h700,
	  { { 0x12, 0x14, 0x15, 0x11 }, { 0x26, 0x28, 0x29, 0x25 } },
	  { { 0x00, 0x00, 0x00, 0x00 }, { 0x10, 0x10, 0x10, 0x10 } } },
}, *board;
static const struct soc *soc;

static void stop(bool good, const char *fmt, ...)
{
	va_list ap;

	if (m.over) return;
	m.over = true;
	m.good = good;
	va_start(ap, fmt);
	vsnprintf(m.why, sizeof m.why, fmt, ap);
	va_end(ap);
}

static u32 io32(u32 a)
{
	u32 v;

	memcpy(&v, io + (a - IO), 4);
	return v;
}

static void setio(u32 a, u32 v) { memcpy(io + (a - IO), &v, 4); }

/* ---- DRAM ---- */

static void dram_off(void)
{
	if (m.on) m.key = m.key * 1664525u + 1013904223u;
	if (m.on) m.resets++;
	m.on = false;
}

static unsigned int field(u32 reg, unsigned int shift, unsigned int mask) { return (reg >> shift) & mask; }

/* Where the controller's address map, as SPL wrote it, puts a word: the bits
 * past the chip's own lines go nowhere, so two addresses meet in one cell,
 * which is how SPL finds the size */
static u32 dram_cell(u32 a)
{
	const u32 m1 = io32(CTL + 0x204), m3 = io32(CTL + 0x20c), m4 = io32(CTL + 0x210);
	const u32 m6 = io32(CTL + 0x218), m7 = io32(CTL + 0x21c);
	unsigned int cols = 6, banks = 2, rows = 12, i;
	u32 w = (a - DRAM) >> 2, col, bank, row;

	for (i = 0; i < 4; i++) cols += field(m3, i * 8, 0x1f) != 0x1f;
	for (i = 0; i < 2; i++) cols += field(m4, i * 8, 0x1f) != 0x1f;
	banks += field(m1, 16, 0x1f) != 0x1f;
	for (i = 0; i < 4; i++) rows += field(m6, i * 8, 0xf) != 0xf;
	for (i = 0; i < 2; i++) rows += field(m7, i * 8, 0xf) != 0xf;
	col = w & ((1u << cols) - 1);
	bank = (w >> cols) & ((1u << banks) - 1);
	row = (w >> (cols + banks)) & ((1u << rows) - 1);
	col &= (1u << CHIP_COLS) - 1;
	bank &= (1u << CHIP_BANKS) - 1;
	row &= (1u << CHIP_ROWS) - 1;
	return ((row << (CHIP_COLS + CHIP_BANKS)) | (bank << CHIP_COLS) | col) * 4;
}

/* A lane's delay is what the PHY has for it, whichever values SPL took. wrong
 * is the bits a bad one turns: others to write than to read, or a word both
 * wrote and read wrong would come back right */
static u32 dram_spoil(const u32 *regs, const struct window *w, u32 wrong)
{
	u32 bad = 0;
	unsigned int l;

	if (ideal) return 0;
	for (l = 0; l < 4; l++) {
		const u32 v = io32(regs[l]) & 0x3f;

		if (v < w->lo[l] || v > w->hi[l] || l == deadlane) bad |= wrong << (l * 8);
	}
	return bad;
}

static u32 dram_word(u32 a, bool write, u32 val, u32 mask)
{
	static const u32 wr[4] = { PHY + 0x484, PHY + 0x4d8, PHY + 0x604, PHY + 0x658 };
	static const u32 rd[4] = { PHY + 0x480, PHY + 0x4d4, PHY + 0x600, PHY + 0x654 };
	const u32 key = strict ? m.key : 0;
	u32 cell, v;

	m.ticks += 8;
	if (!m.on) {
		if (!m.off_uses++ && strict)
			stop(false, "the code at 0x%llx %s DRAM (0x%x) while it is off, in its set up",
			     (unsigned long long)m.pc, write ? "writes to" : "reads", a);
		if (m.over) return 0;
	}
	cell = dram_cell(a);
	memcpy(&v, dram + cell, 4);
	v ^= key;
	if (!write) return v ^ dram_spoil(rd, &board->rd, 0x3c);
	v = (v & ~mask) | ((val ^ dram_spoil(wr, &board->wr, 0x5a)) & mask);
	v ^= key;
	memcpy(dram + cell, &v, 4);
	return 0;
}

/* ---- the card ---- */

static void card_read(u32 lba, u8 *to)
{
	const size_t at = lba >= soc->card_lba ? (size_t)(lba - soc->card_lba) * 512 : file_len;

	memset(to, 0, 512);
	if (lba == REC_LBA) memcpy(to, rec, 512);
	else if (at < file_len) memcpy(to, file + at, file_len - at < 512 ? file_len - at : 512);
}

static void smhc_data(const u8 *from, size_t len)
{
	free(m.buf);
	m.buf = calloc(1, len ? len : 1);
	m.blen = len;
	m.bpos = 0;
	m.bwrite = false;
	if (from) memcpy(m.buf, from, len);
}

static void smhc_done(void) { m.rint |= 0x8 | 0x4000; }

static void smhc_cmd(u32 cmd)
{
	const u32 arg = io32(SMHC0 + 0x1c), bytes = io32(SMHC0 + 0x14);
	const bool acmd = m.acmd;
	u8 d[64] = { 0 };
	u32 r[4] = { 0 }, i;

	if (cmd & (1u << 21)) return;		/* the clock alone */
	m.acmd = false;
	switch (cmd & 0x3f) {
	case 0: m.card_starts++; break;
	case 8: r[0] = arg & 0xfff; break;
	case 55: m.acmd = true; r[0] = 0x120; break;
	case 41:
		if (!acmd) goto none;
		r[0] = 0xc0ff8000;		/* ready, a high capacity card */
		break;
	case 2: r[3] = 0x03534453; r[2] = 0x43333247; r[1] = 0x80123456; r[0] = 0x78018100; break;
	case 3: r[0] = 0x12340500; break;
	case 9: r[3] = 0x400e0032; r[2] = 0x5b590000; r[1] = 0xedc87f80; r[0] = 0x0a404000; break;
	case 7: case 12: case 16: case 23: r[0] = 0x900; break;
	case 13:
		r[0] = 0x900;
		if (acmd) smhc_data(d, 64);
		break;
	case 51:
		if (!acmd) goto none;
		d[0] = 0x02; d[1] = 0x35; d[2] = 0x80;
		r[0] = 0x920;
		smhc_data(d, 8);
		break;
	case 6:
		r[0] = 0x900;
		if (acmd) break;		/* 4 bits wide */
		d[13] = 0x03; d[16] = 0x01;	/* high speed, and it switched */
		smhc_data(d, 64);
		break;
	case 17: case 18:
		r[0] = 0x900;
		smhc_data(NULL, bytes);
		for (i = 0; i < bytes / 512; i++) card_read(arg + i, m.buf + i * 512);
		break;
	case 24: case 25:
		r[0] = 0x900;
		smhc_data(NULL, bytes);
		m.bwrite = true;
		m.bsect = arg;
		break;
	default: none:				/* an MMC's or an SDIO card's */
		m.rint |= 0x100;
		return;
	}
	for (i = 0; i < 4; i++) setio(SMHC0 + 0x20 + i * 4, r[i]);
	m.rint |= 0x4;
}

static u32 smhc_fifo(bool write, u32 v)
{
	if (!m.buf || m.bpos + 4 > m.blen || write != m.bwrite) {
		stop(false, "the card's driver %s its FIFO with nothing there", write ? "writes to" : "reads");
		return 0;
	}
	if (write) memcpy(m.buf + m.bpos, &v, 4);
	else memcpy(&v, m.buf + m.bpos, 4);
	m.bpos += 4;
	if (m.bpos < m.blen) return v;
	if (m.bwrite) {
		m.writes++;
		if (m.bsect != REC_LBA || m.blen != 512)
			stop(false, "SPL writes %zu bytes to the card's sector %u, not one to the record's", m.blen, m.bsect);
		else memcpy(rec, m.buf, 512);
	}
	smhc_done();
	return v;
}

/* ---- the power chip's bus ---- */

static void twi_control(u32 v)
{
	const u8 data = io32(R_TWI + 0x8);
	u32 st = 0;

	setio(R_TWI + 0xc, v & ~0x38u);
	if (!(v & 0x8)) return;
	if (v & 0x10) { m.twi_at = 0; m.twi_iflg = 0; setio(R_TWI + 0x10, 0xf8); return; }
	if (v & 0x20) { st = m.twi_at ? 0x10 : 0x08; m.twi_at = 1; }
	else switch (m.twi_at) {
	case 1:
		if (data >> 1 != 0x34) st = data & 1 ? 0x48 : 0x20;
		else if (data & 1) { st = 0x40; m.twi_at = 4; }
		else { st = 0x18; m.twi_at = 2; }
		break;
	case 2: m.twi_reg = data; st = 0x28; m.twi_at = 3; break;
	case 3: pmic[m.twi_reg++] = data; st = 0x28; break;
	case 4: setio(R_TWI + 0x8, pmic[m.twi_reg++]); st = v & 0x4 ? 0x50 : 0x58; break;
	default: return;
	}
	m.twi_iflg = 8;
	setio(R_TWI + 0x10, st);
}

/* ---- registers ---- */

static u32 io_addr(u32 a)
{
	if (a >= soc->com && a < soc->com + 0x1000) return a - soc->com + COM;
	if (a >= soc->ctl && a < soc->ctl + 0x5000) return a - soc->ctl + CTL;
	if (a >= soc->phy && a < soc->phy + 0x1000) return a - soc->phy + PHY;
	return a;
}

static u32 io_read(u32 a)
{
	const u32 v = io32(a);

	if (a >= CCM && a < CCM + 0x100) return v & (1u << 31) ? v | (1u << 28) : v;	/* a PLL locks */
	if (a >= SID && a < SID + 16) return sid[(a - SID) / 4];
	switch (a) {
	case CTL + 0x004:					/* running, out of self refresh */
		if (io32(CCM + 0x80c) & (1u << 16)) m.on = true;
		return 1;
	case CTL + 0x010: return v & ~(1u << 31);		/* a mode register is written */
	case CTL + 0x324: return io32(CTL + 0x320) & 1;
	case CTL + 0x1bc: return 1;
	case PHY + 0x180: return v | 4;
	case PHY + 0x184: return (io32(PHY + 0x8) & 0x30) == 0x10 ? 0x20 : 0xf;	/* no second rank */
	case UART0 + 0x14: return 0x60;
	case UART0 + 0x7c: return 0x06;
	case R_TWI + 0xc: return v | m.twi_iflg;
	case SMHC0 + 0x38: return m.rint;
	case SMHC0 + 0x3c: {
		const size_t left = m.buf ? (m.blen - m.bpos) / 4 : 0;
		const u32 level = m.bwrite || !left ? 0 : left > 32 ? 32 : (u32)left;

		return level << 17 | (level ? 0 : 1u << 2);
	}
	case SMHC0 + 0x200: return smhc_fifo(false, 0);
	}
	return v;
}

static void io_write(u32 a, u32 v)
{
	switch (a) {
	case UART0:
		if (io32(UART0 + 0xc) & 0x80) break;		/* the speed */
		if (verbose) putchar(v & 0x7f);
		if (m.ntext + 1 < sizeof m.text) m.text[m.ntext++] = (char)(v & 0x7f);
		return;
	case R_TWI + 0xc: twi_control(v); return;
	case SMHC0:
		if (v & 7) { free(m.buf); m.buf = NULL; m.blen = m.bpos = 0; }
		if (v & 1) m.rint = 0;
		setio(a, v & ~7u);
		return;
	case SMHC0 + 0x18:
		setio(a, v & ~(1u << 31));
		if (v & (1u << 31)) smhc_cmd(v);
		return;
	case SMHC0 + 0x38: m.rint &= ~v; return;
	case SMHC0 + 0x200: smhc_fifo(true, v); return;
	case CCM + 0x80c:
		if (!(v & (1u << 16))) dram_off();
		break;
	}
	if (a >= WDOG && a < WDOG + 0x20)
		stop(false, "SPL gives up and asks the watchdog for a new start (the code at 0x%llx)", (unsigned long long)m.pc);
	setio(a, v);
}

/* ---- memory ---- */

static u8 *plain(u64 a, unsigned int size)
{
	if (a >= SRAM && a + size <= soc->sram_end) return sram + (a - SRAM);
	if (a >= SRAM2 && a + size <= SRAM2_END) return sram2 + (a - SRAM2);
	return NULL;
}

/* The MMU is off all through SPL, so an access that is not on its own size's
 * boundary is a fault on every address */
static bool placed(u64 a, unsigned int size, const char *what)
{
	if (a < BROM_END && *what == 'r') return !(a & (size - 1));	/* the boot ROM: read as zeros */
	if (a & (size - 1))
		stop(false, "the code at 0x%llx %s 0x%llx, which is not on a %u-byte boundary", (unsigned long long)m.pc, what, (unsigned long long)a, size);
	else if (!(plain(a, size) || (a >= DRAM && a < 0x100000000ull) || (a >= IO && a < IO_END)))
		stop(false, "the code at 0x%llx %s 0x%llx, where there is no memory", (unsigned long long)m.pc, what, (unsigned long long)a);
	return !m.over;
}

static u64 rd(u64 a, unsigned int size)
{
	const u8 *p;
	u64 v = 0;

	if (!placed(a, size, "reads")) return 0;
	if (a < BROM_END) return 0;
	if ((p = plain(a, size))) { memcpy(&v, p, size); return v; }
	if (size == 8) { v = rd(a, 4); return v | rd(a + 4, 4) << 32; }
	v = a >= DRAM ? dram_word((u32)a & ~3u, false, 0, 0) : io_read(io_addr((u32)a & ~3u));
	v >>= (a & 3) * 8;
	return size == 4 ? (u32)v : v & ((1u << (size * 8)) - 1);
}

static void wr(u64 a, unsigned int size, u64 v)
{
	const unsigned int sh = (a & 3) * 8;
	u8 *p;
	u32 mask;

	if (!placed(a, size, "writes to")) return;
	if ((p = plain(a, size))) { memcpy(p, &v, size); return; }
	if (size == 8) { wr(a, 4, (u32)v); wr(a + 4, 4, v >> 32); return; }
	mask = (size == 4 ? 0xffffffffu : (1u << (size * 8)) - 1) << sh;
	if (a >= DRAM) { dram_word((u32)a & ~3u, true, (u32)v << sh, mask); return; }
	a = io_addr((u32)a & ~3u);
	io_write((u32)a, size == 4 ? (u32)v : (io32((u32)a) & ~mask) | ((u32)v << sh & mask));
}

/* ---- the processor: the integer instructions a compiler uses with
 * -mgeneral-regs-only, and the system registers SPL touches. One it does not
 * know ends the start and says so. ---- */

static u64 X(unsigned int r) { return r == 31 ? 0 : m.x[r]; }
static u64 XS(unsigned int r) { return r == 31 ? m.sp : m.x[r]; }
static void W(unsigned int r, u64 v, bool sf) { if (r != 31) m.x[r] = sf ? v : (u32)v; }
static void WS(unsigned int r, u64 v, bool sf) { if (r == 31) m.sp = sf ? v : (u32)v; else W(r, v, sf); }

static s64 sx(u64 v, unsigned int bits) { return (s64)(v << (64 - bits)) >> (64 - bits); }

static u64 ror(u64 v, unsigned int n, unsigned int bits)
{
	const u64 mask = bits == 64 ? ~0ull : (1ull << bits) - 1;

	v &= mask;
	return n ? (v >> n | v << (bits - n)) & mask : v;
}

static u64 shifted(u64 v, unsigned int type, unsigned int n, bool sf)
{
	if (!sf) v = (u32)v;
	switch (type) {
	case 0: v <<= n; break;
	case 1: v >>= n; break;
	case 2: v = sf ? (u64)((s64)v >> n) : (u64)(u32)((s32)v >> n); break;
	default: v = ror(v, n, sf ? 64 : 32); break;
	}
	return sf ? v : (u32)v;
}

static u64 extended(u64 v, unsigned int opt)
{
	switch (opt) {
	case 0: return (u8)v;
	case 1: return (u16)v;
	case 2: return (u32)v;
	case 4: return (u64)sx(v, 8);
	case 5: return (u64)sx(v, 16);
	case 6: return (u64)sx(v, 32);
	}
	return v;
}

static u64 adds(u64 a, u64 b, bool carry, bool sf, bool flags)
{
	u64 r;

	if (sf) {
		r = a + b + carry;
		if (flags) { m.c = r < a || (carry && r == a); m.v = (~(a ^ b) & (a ^ r)) >> 63; m.n = r >> 63; m.z = !r; }
		return r;
	}
	r = (u64)(u32)a + (u32)b + carry;
	if (flags) { m.c = r >> 32; m.v = (~(a ^ b) & (a ^ r)) >> 31 & 1; m.n = r >> 31 & 1; m.z = !(u32)r; }
	return (u32)r;
}

static bool cond(unsigned int c)
{
	bool r;

	switch (c >> 1) {
	case 0: r = m.z; break;
	case 1: r = m.c; break;
	case 2: r = m.n; break;
	case 3: r = m.v; break;
	case 4: r = m.c && !m.z; break;
	case 5: r = m.n == m.v; break;
	case 6: r = m.n == m.v && !m.z; break;
	default: return true;
	}
	return c & 1 ? !r : r;
}

static bool bitmask(unsigned int n, unsigned int imms, unsigned int immr, u64 *w, u64 *t)
{
	const unsigned int v = n << 6 | (~imms & 0x3f);
	unsigned int len = 6, size, s, r, d, i;
	u64 we, te;

	while (len && !(v >> len & 1)) len--;
	if (!len) return false;
	size = 1u << len;
	s = imms & (size - 1);
	r = immr & (size - 1);
	d = (s - r) & (size - 1);
	we = ror(s == 63 ? ~0ull : (1ull << (s + 1)) - 1, r, size);
	te = d == 63 ? ~0ull : (1ull << (d + 1)) - 1;
	for (i = size; i < 64; i *= 2) { we |= we << i; te |= te << i; }
	*w = we;
	*t = te;
	return true;
}

static void unknown(u32 op) { stop(false, "the code at 0x%llx is 0x%08x, which this program does not know", (unsigned long long)m.pc, op); }

static void logic(unsigned int opc, u64 a, u64 b, unsigned int d, bool sf, bool to_sp)
{
	u64 r = opc == 1 ? a | b : opc == 2 ? a ^ b : a & b;

	if (!sf) r = (u32)r;
	if (opc == 3) { m.n = sf ? r >> 63 : r >> 31 & 1; m.z = !r; m.c = m.v = false; }
	if (to_sp && opc != 3) WS(d, r, sf);
	else W(d, r, sf);
}

static void dp_imm(u32 op)
{
	const bool sf = op >> 31;
	const unsigned int d = op & 31, n = op >> 5 & 31;

	switch (op >> 23 & 7) {
	case 0: case 1: {
		const s64 imm = sx((u64)(op >> 5 & 0x7ffff) << 2 | (op >> 29 & 3), 21);

		W(d, sf ? (m.pc & ~0xfffull) + ((u64)imm << 12) : m.pc + (u64)imm, true);
		return;
	}
	case 2: {
		const u64 imm = (u64)(op >> 10 & 0xfff) << (op >> 22 & 1 ? 12 : 0);
		const bool sub = op >> 30 & 1, flags = op >> 29 & 1;
		const u64 r = adds(XS(n), sub ? ~imm : imm, sub, sf, flags);

		if (flags) W(d, r, sf);
		else WS(d, r, sf);
		return;
	}
	case 4: {
		u64 w, t;

		if ((!sf && (op >> 22 & 1)) || !bitmask(op >> 22 & 1, op >> 10 & 0x3f, op >> 16 & 0x3f, &w, &t)) break;
		logic(op >> 29 & 3, X(n), w, d, sf, true);
		return;
	}
	case 5: {
		const unsigned int sh = (op >> 21 & 3) * 16;
		const u64 imm = (u64)(op >> 5 & 0xffff) << sh;

		switch (op >> 29 & 3) {
		case 0: W(d, ~imm, sf); return;
		case 2: W(d, imm, sf); return;
		case 3: W(d, (X(d) & ~(0xffffull << sh)) | imm, sf); return;
		}
		break;
	}
	case 6: {
		const unsigned int immr = op >> 16 & 0x3f, imms = op >> 10 & 0x3f, bits = sf ? 64 : 32;
		const u64 src = sf ? X(n) : (u32)X(n);
		u64 w, t, r;

		if (!bitmask(op >> 22 & 1, imms, immr, &w, &t)) break;
		r = ror(src, immr, bits) & w;
		switch (op >> 29 & 3) {
		case 0: r = (src >> imms & 1 ? ~t : 0) | (r & t); break;
		case 1: r = (X(d) & ~(w & t)) | (r & t); break;
		case 2: r &= t; break;
		default: unknown(op); return;
		}
		W(d, r, sf);
		return;
	}
	case 7: {
		const unsigned int lsb = op >> 10 & 0x3f;
		const u64 hi = X(n), lo = X(op >> 16 & 31);

		if (sf) W(d, lsb ? lo >> lsb | hi << (64 - lsb) : lo, true);
		else W(d, (hi << 32 | (u32)lo) >> lsb, false);
		return;
	}
	}
	unknown(op);
}

/* What the system registers read as: EL3, a Cortex-A53, all else as written */
static void sysreg(u32 op)
{
	static u64 kept[32768];
	const unsigned int reg = op >> 5 & 0x7fff, t = op & 31;
	const bool read = op >> 21 & 1;

	switch (reg) {
	case 0x4212: if (read) { W(t, 3 << 2, true); return; } break;		/* CurrentEL */
	case 0x4000: if (read) { W(t, 0x410fd034, true); return; } break;	/* MIDR_EL1 */
	case 0x4020: if (read) { W(t, 0x2222, true); return; } break;		/* ID_AA64PFR0_EL1 */
	case 0x5f00: if (read) { W(t, TICKS_US * 1000000, true); return; } break;	/* CNTFRQ_EL0 */
	case 0x5f01: if (read) {						/* CNTPCT_EL0 */
			m.ticks += TICKS_US;
			W(t, m.ticks + m.steps / 16, true);
			return;
		} break;
	case 0x7602: if (!read) { stop(false, "SPL asks for a processor reset (the code at 0x%llx)", (unsigned long long)m.pc); return; } break;
	}
	if (read) W(t, kept[reg], true);
	else kept[reg] = X(t);
}

static void branch(u32 op, u64 *next)
{
	const u64 pc = m.pc;
	u64 to = *next;

	if ((op >> 26 & 0x1f) == 5) {
		to = pc + (u64)(sx(op & 0x3ffffff, 26) * 4);
		if (op >> 31) m.x[30] = pc + 4;
	} else if ((op >> 25 & 0x3f) == 0x1a) {
		const bool zero = op >> 31 ? !X(op & 31) : !(u32)X(op & 31);

		if (zero != (op >> 24 & 1)) to = pc + (u64)(sx(op >> 5 & 0x7ffff, 19) * 4);
	} else if ((op >> 25 & 0x3f) == 0x1b) {
		const unsigned int bit = (op >> 31) << 5 | (op >> 19 & 31);

		if ((X(op & 31) >> bit & 1) == (op >> 24 & 1)) to = pc + (u64)(sx(op >> 5 & 0x3fff, 14) * 4);
	} else if (op >> 24 == 0x54) {
		if (cond(op & 15)) to = pc + (u64)(sx(op >> 5 & 0x7ffff, 19) * 4);
	} else if ((op & 0xff9ffc1f) == 0xd61f0000 && (op >> 21 & 3) != 3) {
		to = X(op >> 5 & 31);
		if ((op >> 21 & 3) == 1) m.x[30] = pc + 4;
	} else if (op >> 20 == 0xd51 || op >> 20 == 0xd53) {
		sysreg(op);
	} else if (op == 0xd503207f || op == 0xd503205f) {
		stop(false, "SPL stops: it waits at 0x%llx for something that never comes", (unsigned long long)pc);
	} else if (op >> 12 == 0xd5032 || op >> 12 == 0xd5033 || op >> 19 == 0xd508 >> 3 || (op & 0xfff8f01f) == 0xd500401f) {
		;					/* hints, barriers, caches, PSTATE */
	} else {
		unknown(op);
	}
	if (to == pc) stop(false, "SPL stops: 0x%llx jumps to itself", (unsigned long long)pc);
	*next = to;
}

static void load_store(u32 op)
{
	const unsigned int t = op & 31, n = op >> 5 & 31;
	unsigned int size = op >> 30, opc = op >> 22 & 3, scale;
	u64 a = XS(n), back = a;
	bool wb = false;

	if (op >> 26 & 1) { unknown(op); return; }
	switch (op >> 27 & 7) {
	case 3:							/* a literal */
		if ((op >> 24 & 3) || size == 3) break;
		a = m.pc + (u64)(sx(op >> 5 & 0x7ffff, 19) * 4);
		W(t, size == 0 ? rd(a, 4) : size == 1 ? rd(a, 8) : (u64)sx(rd(a, 4), 32), true);
		return;
	case 5: {						/* a pair */
		const unsigned int t2 = op >> 10 & 31, mode = op >> 23 & 3;
		const bool load = op >> 22 & 1, sw = size == 1;
		const s64 off = sx(op >> 15 & 0x7f, 7) * (size == 2 ? 8 : 4);

		if (size == 3 || (sw && !load)) break;
		scale = size == 2 ? 8 : 4;
		if (mode != 1) a += (u64)off;
		if (load) {
			const u64 v1 = rd(a, scale), v2 = rd(a + scale, scale);

			W(t, sw ? (u64)sx(v1, 32) : v1, true);
			W(t2, sw ? (u64)sx(v2, 32) : v2, true);
		} else { wr(a, scale, X(t)); wr(a + scale, scale, X(t2)); }
		if (mode & 1) WS(n, back + (u64)off, true);
		return;
	}
	case 7:
		scale = 1u << size;
		if (op >> 24 & 1) a += (u64)(op >> 10 & 0xfff) << size;
		else if (op >> 21 & 1) {
			if ((op >> 10 & 3) != 2) goto bad;
			a += extended(X(op >> 16 & 31), op >> 13 & 7) << (op >> 12 & 1 ? size : 0);
		} else {
			const u64 off = (u64)sx(op >> 12 & 0x1ff, 9);

			switch (op >> 10 & 3) {
			case 0: a += off; break;
			case 1: wb = true; back += off; break;
			case 3: wb = true; a += off; back = a; break;
			default: goto bad;
			}
		}
		if (size == 3 && opc == 2) return;		/* a prefetch */
		if (opc == 0) wr(a, scale, X(t));
		else if (opc == 1) W(t, rd(a, scale), true);
		else if (size == 3) goto bad;
		else W(t, (u64)sx(rd(a, scale), scale * 8), opc == 2);
		if (wb) WS(n, back, true);
		return;
	}
bad:
	unknown(op);
}

static u32 crc32b(u32 c, u8 b)
{
	int i;

	c ^= b;
	for (i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
	return c;
}

static void dp_reg(u32 op)
{
	const bool sf = op >> 31;
	const unsigned int d = op & 31, n = op >> 5 & 31, r = op >> 16 & 31, bits = sf ? 64 : 32;
	const u64 mask = sf ? ~0ull : 0xffffffffull;

	switch (op >> 24 & 0x1f) {
	case 0x0a: {						/* logic */
		u64 b = shifted(X(r), op >> 22 & 3, op >> 10 & 0x3f, sf);

		logic(op >> 29 & 3, X(n), op >> 21 & 1 ? ~b : b, d, sf, false);
		return;
	}
	case 0x0b: {						/* add, subtract */
		const bool sub = op >> 30 & 1, flags = op >> 29 & 1, ext = op >> 21 & 1;
		const u64 b = ext ? extended(X(r), op >> 13 & 7) << (op >> 10 & 7) : shifted(X(r), op >> 22 & 3, op >> 10 & 0x3f, sf);
		const u64 v = adds(ext ? XS(n) : X(n), sub ? ~b : b, sub, sf, flags);

		if (ext && !flags) WS(d, v, sf);
		else W(d, v, sf);
		return;
	}
	case 0x1a:
		if ((op >> 21 & 7) == 2) {			/* a conditional compare */
			const bool sub = op >> 30 & 1;
			const u64 b = op >> 11 & 1 ? r : X(r);

			if (cond(op >> 12 & 15)) adds(X(n), sub ? ~b : b, sub, sf, true);
			else { m.n = op >> 3 & 1; m.z = op >> 2 & 1; m.c = op >> 1 & 1; m.v = op & 1; }
			return;
		}
		if ((op >> 21 & 7) == 4) {			/* a conditional select */
			u64 v = X(n);

			if (!cond(op >> 12 & 15)) {
				v = X(r);
				if (op >> 30 & 1) v = ~v;
				if (op >> 10 & 1) v++;
			}
			W(d, v, sf);
			return;
		}
		if ((op >> 21 & 7) != 6) break;
		if (op >> 30 & 1) {				/* one source */
			const u64 v = X(n) & mask;
			u64 o = 0;
			unsigned int i, unit;

			switch (op >> 10 & 0x3f) {
			case 0: for (i = 0; i < bits; i++) o |= (v >> i & 1) << (bits - 1 - i); break;
			case 1: case 2: case 3:
				unit = 1u << (op >> 10 & 3);
				for (i = 0; i < bits / 8; i++) o |= (v >> (i * 8) & 0xff) << ((i ^ (unit - 1)) * 8);
				break;
			case 4: for (i = 0; i < bits && !(v >> (bits - 1 - i) & 1); i++) ; o = i; break;
			default: unknown(op); return;
			}
			W(d, o, sf);
			return;
		}
		switch (op >> 10 & 0x3f) {			/* two sources */
		case 2: W(d, X(r) & mask ? (X(n) & mask) / (X(r) & mask) : 0, sf); return;
		case 3: {
			const s64 a = sx(X(n), bits), b = sx(X(r), bits);

			W(d, !b ? 0 : b == -1 ? 0 - (u64)a : (u64)(a / b), sf);
			return;
		}
		case 8: case 9: case 10: case 11: W(d, shifted(X(n), op >> 10 & 3, X(r) & (bits - 1), sf), sf); return;
		case 16: W(d, crc32b((u32)X(n), (u8)X(r)), false); return;
		}
		break;
	case 0x1b: {						/* multiply */
		const bool minus = op >> 15 & 1;
		const u64 a = X(op >> 10 & 31);
		u64 p;

		switch (op >> 21 & 7) {
		case 0: p = X(n) * X(r); break;
		case 1: p = (u64)(sx(X(n), 32) * sx(X(r), 32)); break;
		case 5: p = (u64)(u32)X(n) * (u32)X(r); break;
		default: unknown(op); return;
		}
		W(d, minus ? a - p : a + p, sf);
		return;
	}
	}
	unknown(op);
}

static void step(void)
{
	u64 next = m.pc + 4;
	u32 op;

	memcpy(&op, sram + (m.pc - SRAM), 4);
	m.steps++;
	switch (op >> 25 & 15) {
	case 8: case 9: dp_imm(op); break;
	case 10: case 11: branch(op, &next); break;
	case 4: case 6: case 12: case 14: load_store(op); break;
	case 5: case 13: dp_reg(op); break;
	default: unknown(op);
	}
	if (!m.over) m.pc = next;
}

/* ---- what SPL has to leave: the FIT on the card, its parts in place ---- */

static u32 be(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

struct part { char name[32]; u32 load, entry, at, size; bool has_entry; };

/* The parts of the FIT behind SPL: where each lies and where it goes */
static int fit_parts(struct part *out, int max)
{
	size_t fit = 0x8000, p, strs, end;
	int depth = 0, n = 0;
	struct part *cur = NULL;

	while (fit + 40 < file_len && be(file + fit) != 0xd00dfeed) fit += 512;
	if (fit + 40 >= file_len) return 0;
	p = fit + be(file + fit + 8);
	strs = fit + be(file + fit + 12);
	end = fit + be(file + fit + 4);
	if (end > file_len) end = file_len;
	while (p + 4 <= end) {
		const u32 tok = be(file + p);

		p += 4;
		if (tok == 1) {					/* a node: /images/<part> */
			const char *name = (const char *)file + p;

			depth++;
			cur = NULL;
			if (depth == 3 && n < max && strncmp(name, "config", 6)) {
				cur = &out[n++];
				memset(cur, 0, sizeof *cur);
				snprintf(cur->name, sizeof cur->name, "%s", name);
			}
			p += (strlen(name) + 4) & ~3u;
		} else if (tok == 2) {
			depth--;
			cur = NULL;
		} else if (tok == 3) {
			const u32 len = be(file + p);
			const char *key = (const char *)file + strs + be(file + p + 4);
			const u8 *val = file + p + 8;

			if (cur && !strcmp(key, "load")) cur->load = be(val);
			if (cur && !strcmp(key, "entry")) { cur->entry = be(val); cur->has_entry = true; }
			if (cur && !strcmp(key, "data")) { cur->at = (u32)(val - file); cur->size = len; }
			p += 8 + ((len + 3) & ~3u);
		} else if (tok != 4) break;
	}
	return n;
}

static void handed_over(void)
{
	struct part p[8];
	const int n = fit_parts(p, 8);
	bool entry = false, uboot = false;
	int i;
	u32 k;

	for (i = 0; i < n; i++) {
		if (p[i].has_entry && p[i].entry == m.pc) entry = true;
		if (!p[i].load || !p[i].size || p[i].at + p[i].size > file_len) continue;
		for (k = 0; k < p[i].size; k += 4) {
			u32 want = 0, have;

			if (p[i].load < DRAM && !plain(p[i].load + k, 4)) break;
			memcpy(&want, file + p[i].at + k, p[i].size - k < 4 ? p[i].size - k : 4);
			have = (u32)rd(p[i].load + k, 4);
			if (p[i].size - k < 4) have &= (1u << ((p[i].size - k) * 8)) - 1;
			if (m.over) return;
			if (have != want) {
				stop(false, "SPL leaves %s wrong in memory, at 0x%x", p[i].name, p[i].load + k);
				return;
			}
		}
		if (k >= p[i].size && !strncmp(p[i].name, "uboot", 5)) uboot = true;
	}
	if (entry && uboot) stop(true, "SPL hands over at 0x%llx, with every part of U-Boot in memory as on the card", (unsigned long long)m.pc);
	else stop(false, "SPL jumps to 0x%llx, which is no start of a part on the card", (unsigned long long)m.pc);
}

static void start(void)
{
	static u32 powered;
	u32 len;

	memcpy(&len, file + 16, 4);
	free(m.buf);
	memset(&m, 0, sizeof m);
	m.key = 0x9e3779b9 * ++powered;
	memset(sram, 0xa5, SRAM_MAX - SRAM);
	memset(sram2, 0xa5, SRAM2_END - SRAM2);
	madvise(io, IO_END - IO, MADV_DONTNEED);
	memset(io, 0, IO_END - IO);
	/* The boot ROM's work: SPL from the card into SRAM, where it came from in
	 * its header */
	memcpy(sram, file, len);
	sram[0x28] = soc->boot_media;
	m.pc = SPL_ENTRY;
	m.sp = 0;
	while (!m.over) {
		if (m.pc < BROM_END) {
			stop(false, "SPL jumps to 0x%llx, in the boot ROM (from 0x%llx)", (unsigned long long)m.pc, (unsigned long long)m.x[30] - 4);
		} else if (m.pc < SRAM || m.pc >= SRAM + len) {
			handed_over();
		} else if (m.pc & 3) {
			stop(false, "SPL jumps to 0x%llx, which is no instruction", (unsigned long long)m.pc);
		} else if (m.steps > MAX_STEPS) {
			stop(false, "SPL does not come to an end (at 0x%llx)", (unsigned long long)m.pc);
		} else {
			step();
		}
	}
	m.text[m.ntext] = 0;
}

static int fails;

/* One start, and what it had to do with the record's sector */
static void run(const char *what, unsigned int writes, const char *says)
{
	const char *why = m.why;
	char line[200];

	start();
	if (verbose) putchar('\n');
	if (m.good && m.writes != writes) {
		snprintf(line, sizeof line, "it writes the record's sector %u times, not %u", m.writes, writes);
		m.good = false;
		why = line;
	} else if (m.good && says && !strstr(m.text, says)) {
		snprintf(line, sizeof line, "its log does not say \"%s\"", says);
		m.good = false;
		why = line;
	}
	printf("  %-4s %s: %s (%llu million instructions, DRAM set up %u times, the card %u times)\n",
	       m.good ? "ok" : "FAIL", what, why, (unsigned long long)(m.steps / 1000000), m.resets + 1, m.card_starts);
	if (!m.good) fails++;
}

static void *room(size_t len)
{
	void *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);

	if (p == MAP_FAILED) { perror("mmap"); exit(2); }
	return p;
}

int main(int argc, char **argv)
{
	const char *name = NULL;
	char tree[64];
	u64 nocall = 0;
	u8 *b;
	FILE *f;
	long n;
	int i;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--strict")) strict = true;
		else if (!strcmp(argv[i], "--ideal")) ideal = true;
		else if (!strcmp(argv[i], "--record")) record = true;
		else if (!strcmp(argv[i], "-v")) verbose = true;
		else if (!strcmp(argv[i], "--dead-lane") && i + 1 < argc) deadlane = (unsigned int)strtoul(argv[++i], NULL, 0);
		else if (!strcmp(argv[i], "--no-call") && i + 1 < argc) nocall = strtoull(argv[++i], NULL, 0);
		else name = argv[i];
	}
	if (!name || !(f = fopen(name, "rb"))) {
		fprintf(stderr, "use: spl-start [--record] [--ideal | --strict] [--dead-lane N] [--no-call ADDR] [-v] BOOTLOADER.bin\n");
		return 2;
	}
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	b = calloc(1, (size_t)n + 4);
	if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { perror(name); return 2; }
	fclose(f);
	file = b;
	file_len = (size_t)n;
	if (file_len < 0x10000 || memcmp(b + 4, "eGON.BT0", 8)) {
		fprintf(stderr, "%s is no boot loader for this chip\n", name);
		return 2;
	}
	snprintf(tree, sizeof tree, "%s", (char *)b + 0x2c);
	for (board = boards; board < boards + sizeof boards / sizeof *boards; board++)
		if (!strcmp(tree, board->tree)) soc = board->soc;
	if (!soc) {
		fprintf(stderr, "%s is for \"%s\", which this program has no made-up handheld for\n", name, tree);
		return 2;
	}
	for (board = boards; strcmp(tree, board->tree); board++) ;
	if (nocall) {
		const size_t at = nocall - SRAM;
		const u32 nop = 0xd503201f;
		u32 op = 0;

		if (at + 4 <= 0x20000) memcpy(&op, b + at, 4);
		if (op >> 26 != 0x25) { fprintf(stderr, "there is no call at 0x%llx\n", (unsigned long long)nocall); return 2; }
		memcpy(b + at, &nop, 4);
	}
	sram = room(SRAM_MAX - SRAM);
	sram2 = room(SRAM2_END - SRAM2);
	io = room(IO_END - IO);
	dram = room(DRAM_CHIP);

	run("the first start from a freshly written card", record ? 1 : 0, record ? "saved to sector 8191" : NULL);
	run("the second start", 0, record ? ", saved (" : NULL);
	if (record) {
		sid[2] ^= 0x10;
		run("another handheld with the same card", 1, "another unit's");
		run("that one again", 0, ", saved (");
	}
	printf("spl-start: %d failed\n", fails);
	return fails != 0;
}
