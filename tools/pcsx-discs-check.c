/* A game's discs in a built PCSX ReARMed core (mk/pcsx-discs-check.sh, which
 * mk/build-pcsx-rearmed.sh runs on the core it builds).
 *
 * Upstream keeps eight places for the discs of an .m3u and leaves out the
 * rest without a word; mk/patches/pcsx_rearmed-discs.patch makes them 128,
 * as many names as the launcher reads of a playlist (SHEET_NAMES,
 * src/sheet.h). This writes a disc of its own (an ISO with a PSX.EXE that
 * loops, no game or BIOS needed), names it under many names in playlists,
 * and asks the core as Diatom does (diatom/src/main.c, disc_set):
 *
 *   - twelve discs in the list: twelve in the core, and the twelfth goes in.
 *   - a state made with the twelfth in: the next start has it in again.
 *   - 130 in the list: 128 in the core.
 *   - a state another build made with the third disc in resumes with that one
 *     (other.so, the build without the patches): the state keeps the disc's
 *     number, not the list.
 *   - told the twelfth before the load (libretro's set_initial_image), as
 *     Diatom tells it the disc a game was left on (diatom/src/lastdisc.h):
 *     that one is in from the start, and the state made with it in changes no
 *     disc, so the game sees no lid open. A disc of another name, or one past
 *     the list, is the first one.
 *   - two .pbp files with two discs each, one after the other in a core that
 *     stays open: the second starts on its own first disc where the first was
 *     left on its second (mk/patches/pcsx_rearmed-pbp-first-disc.patch), and
 *     on its second when told so. Which disc is in is read from the program
 *     the core put in the console's memory.
 *   - the second disc put in from the menu and the game reset there, with no
 *     frame between (the menu holds the game), for a playlist and a .pbp: the
 *     game starts from that disc, where without the reset the program that
 *     runs is still the first one's.
 *   - the same with a BIOS file, a made-up one (make_bios) that asks the drive
 *     for its disc as the console's do: a reset after a change of disc starts
 *     the new one, before and after the 2 s in which the core counts the lid
 *     as open, and so does the next game
 *     (mk/patches/pcsx_rearmed-reset.patch). The list, the disc that is in and
 *     the memory card stay as they were.
 *
 * Each in a process of its own. Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libretro.h"

#define SECTORS 32              /* over 2352 * 16 bytes: a smaller file is taken for a sheet */
#define ROOT_AT 20              /* the root directory's sector; it is read as two */
#define EXE_AT  24
#define NAMES   130
#define MARK_AT 16              /* in the program, after its two instructions: which disc it is on */

static char dir[512];
static struct retro_disk_control_ext_callback disc;
static int fails;
static int changes;             /* the discs the core changed, by its own word */
static const char *bios = "HLE"; /* the core's own, or "auto": the file in `dir` */
static unsigned told;           /* set_initial_image's, before the next load; 0 for none */
static char told_name[600];

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	(void)l;
	if (strstr(fmt, "switching to disk")) changes++;
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = dir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:   return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:       *(bool *)data = true; return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)data = 1; return true;
	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
		disc = *(const struct retro_disk_control_ext_callback *)data;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		if (!strcmp(v->key, "pcsx_rearmed_bios")) { v->value = bios; return true; }
		if (!strcmp(v->key, "pcsx_rearmed_memcard1")) { v->value = "libretro"; return true; }
		/* The interpreter: a container may not map code */
		if (!strcmp(v->key, "pcsx_rearmed_drc"))  { v->value = "disabled"; return true; }
		return false;
	}
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; }
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* A directory record (ISO 9660, 9.1), as far as the core reads it */
static uint8_t *record(uint8_t *p, const char *name, size_t len, uint32_t at, uint32_t size, int is_dir)
{
	p[0] = (uint8_t)((33 + len + 1) & ~1u);
	put32(p + 2, at);
	put32(p + 10, size);
	p[25] = is_dir ? 2 : 0;
	p[32] = (uint8_t)len;
	memcpy(p + 33, name, len);
	return p + p[0];
}

static uint8_t f[SECTORS][2048];

static void make_disc(uint8_t mark)
{
	uint8_t *exe = f[EXE_AT], *p;

	memset(f, 0, sizeof f);
	f[16][0] = 1;                           /* the primary volume descriptor */
	memcpy(f[16] + 1, "CD001", 5);
	memcpy(f[16] + 40, "DISCSCHECK", 10);
	record(f[16] + 156, "\0", 1, ROOT_AT, 2048, 1);
	p = record(f[ROOT_AT], "\0", 1, ROOT_AT, 2048, 1);
	p = record(p, "\1", 1, ROOT_AT, 2048, 1);
	record(p, "PSX.EXE;1", 9, EXE_AT, 2 * 2048, 0);

	memcpy(exe, "PS-X EXE", 8);
	put32(exe + 0x10, 0x80010000);          /* pc0 */
	put32(exe + 0x18, 0x80010000);          /* t_addr */
	put32(exe + 0x1C, 0x800);               /* t_size */
	put32(exe + 0x30, 0x801FFF00);          /* s_addr */
	put32(exe + 2048, 0x08004000);          /* j 0x80010000, and a nop after it */
	exe[2048 + MARK_AT] = mark;
}

static int write_disc(const char *path, uint8_t mark)
{
	FILE *o;

	make_disc(mark);
	o = fopen(path, "wb");
	if (!o || fwrite(f, 1, sizeof f, o) != sizeof f) return -1;
	return fclose(o);
}

/* One disc as a .pbp has it (cdriso.c, handlepbp): its table of contents at
 * 0x800, the places and sizes of its blocks of 16 whole sectors at 0x4000,
 * the blocks from 0x100000 on. As long as a sector's block, they are stored
 * as they are. */
#define RAW       2352
#define BLOCK     (16 * RAW)
#define INNER     (0x100000 + SECTORS * RAW)

static uint8_t bcd(unsigned n) { return (uint8_t)(n / 10 << 4 | n % 10); }

static void inner(uint8_t *d, uint8_t mark)
{
	uint8_t *toc = d + 0x800, *s;
	unsigned i, at;

	make_disc(mark);
	memcpy(d, "PSISOIMG0000", 12);
	toc[7] = 1;                             /* the first track */
	toc[10 + 7] = 1;                        /* the last */
	at = SECTORS + 150;                     /* the end */
	toc[20 + 7] = bcd(at / 75 / 60);
	toc[20 + 8] = bcd(at / 75 % 60);
	toc[20 + 9] = bcd(at % 75);
	toc[30] = 0x41;                         /* track 1: data, from 00:02:00 */
	toc[30 + 2] = 1;
	toc[30 + 8] = 2;
	for (i = 0; i < SECTORS / 16; i++) {
		put32(d + 0x4000 + i * 32, i * BLOCK);
		put32(d + 0x4000 + i * 32 + 4, BLOCK);
	}
	for (i = 0; i < SECTORS; i++) {
		s = d + 0x100000 + i * RAW;
		memset(s + 1, 0xff, 10);
		at = i + 150;
		s[12] = bcd(at / 75 / 60);
		s[13] = bcd(at / 75 % 60);
		s[14] = bcd(at % 75);
		s[15] = 2;
		memcpy(s + 24, f[i], 2048);
	}
}

/* A .pbp of two discs, marked `mark` and one more */
static int write_pbp(const char *name, uint8_t mark)
{
	static uint8_t d[0x1000 + 2 * INNER];
	char path[600];
	FILE *o;
	int i;

	memset(d, 0, sizeof d);
	memcpy(d, "\0PBP", 4);
	put32(d + 36, 0x100);                   /* where the discs are */
	memcpy(d + 0x100, "PSTITLEIMG000000", 16);
	for (i = 0; i < 2; i++) {
		put32(d + 0x100 + 0x200 + i * 4, 0xf00 + i * INNER);
		inner(d + 0x1000 + i * INNER, (uint8_t)(mark + i));
	}
	snprintf(path, sizeof path, "%s/%s", dir, name);
	o = fopen(path, "wb");
	if (!o || fwrite(d, 1, sizeof d, o) != sizeof d) return -1;
	return fclose(o);
}

/* A playlist of the first `n` names (main puts the one disc under all) */
static int write_list(const char *name, int n)
{
	char path[600];
	FILE *o;
	int i;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(o = fopen(path, "w"))) return -1;
	for (i = 1; i <= n; i++) fprintf(o, "disc%03d.iso\n", i);
	return fclose(o);
}

static void check(int ok, const char *fmt, ...)
{
	va_list a;

	printf(ok ? "  ok   " : "  FAIL ");
	va_start(a, fmt);
	vprintf(fmt, a);
	va_end(a);
	printf("\n");
	if (!ok) fails++;
}

static void *h;

#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(h, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return 1; }

/* The game `name` loaded, in the core that is open */
static int load(const char *name)
{
	SYM(bool, retro_load_game, (const struct retro_game_info *))
	struct retro_game_info game;
	char path[600];

	if (told_name[0] && !disc.set_initial_image(told, told_name)) {
		printf("  FAIL the core cannot be told a first disc\n");
		return 1;
	}
	snprintf(path, sizeof path, "%s/%s", dir, name);
	memset(&game, 0, sizeof game);
	game.path = path;
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load %s\n", name); return 1; }
	return 0;
}

static int boot(const char *core, const char *list)
{
	h = dlopen(core, RTLD_NOW);
	if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_init, (void))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	if (load(list)) return 1;
	if (!disc.get_num_images || !disc.set_image_index || !disc.get_image_index ||
	    !disc.set_eject_state || !disc.get_image_label) {
		printf("  FAIL no disc control from the core\n");
		return 1;
	}
	return 0;
}

static int frames(int n)
{
	SYM(void, retro_run, (void))

	while (n-- > 0) retro_run();
	return 0;
}

/* Disc `n` of the list in, as Diatom changes one, and the state kept */
static int put_in(const char *who, unsigned n, const char *state, const char *want)
{
	SYM(size_t, retro_serialize_size, (void))
	SYM(bool, retro_serialize, (void *, size_t))
	char label[256] = "", path[600];
	size_t size;
	uint8_t *s;
	FILE *o;
	bool ok;

	if (frames(10)) return 1;
	disc.set_eject_state(true);
	ok = disc.set_image_index(n - 1);
	disc.set_eject_state(false);
	if (frames(10)) return 1;
	disc.get_image_label(n - 1, label, sizeof label);
	check(ok && disc.get_image_index() == n - 1 && !strcmp(label, want),
	      "%s: disc %u goes in (index %u, \"%s\")", who, n, disc.get_image_index(), label);
	size = retro_serialize_size();
	s = calloc(1, size);
	snprintf(path, sizeof path, "%s/%s", dir, state);
	if (!s || !retro_serialize(s, size) || !(o = fopen(path, "wb")) ||
	    fwrite(s, 1, size, o) != size || fclose(o)) {
		printf("  FAIL no state\n");
		return 1;
	}
	free(s);
	return fails;
}

/* `start`: the disc that is in before the state, and how often the core
 * changes it for the state */
static int resumes(const char *who, unsigned start, unsigned n, const char *state)
{
	SYM(size_t, retro_serialize_size, (void))
	SYM(bool, retro_unserialize, (const void *, size_t))
	char path[600];
	size_t size = retro_serialize_size();
	uint8_t *s = calloc(1, size);
	bool ok;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, state);
	if (!s || !(f = fopen(path, "rb")) || fread(s, 1, size, f) != size) {
		printf("  FAIL no state to resume\n");
		return 1;
	}
	fclose(f);
	check(disc.get_image_index() == start - 1, "%s: the start has disc %u in (index %u)", who, start,
	      disc.get_image_index());
	changes = 0;
	ok = retro_unserialize(s, size);
	free(s);
	if (frames(10)) return 1;
	check(ok && disc.get_image_index() == n - 1, "%s: resumed with disc %u in (index %u)",
	      who, n, disc.get_image_index());
	check(changes == (start != n), "%s: the state changed the disc %d times, of %d", who, changes, start != n);
	return fails;
}

/* The disc that is in: the tray's word, and the program in memory */
static int is_in(const char *who, unsigned index, uint8_t mark)
{
	SYM(void *, retro_get_memory_data, (unsigned))
	const uint8_t *ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
	uint8_t got = ram ? ram[0x10000 + MARK_AT] : 0;

	check(disc.get_image_index() == index && got == mark, "%s (index %u of %u, the disc marked %02x, of %02x)",
	      who, disc.get_image_index(), index, got, mark);
	return fails;
}

static void tell(unsigned index, const char *name)
{
	told = index;
	snprintf(told_name, sizeof told_name, "%s/%s", dir, name);
}

/* Two .pbp files in a core that stays open between them */
static int pbps(void)
{
	SYM(void, retro_unload_game, (void))

	check(disc.get_num_images() == 2, "a .pbp: %u discs in the core, of 2", disc.get_num_images());
	is_in("a .pbp starts on its first disc", 0, 0xA1);
	if (put_in("a .pbp", 2, "pbp.state", "one #2")) return 1;
	retro_unload_game();
	if (load("two.pbp")) return 1;
	is_in("the next .pbp starts on its own first disc", 0, 0xB1);
	retro_unload_game();
	tell(1, "two.pbp");
	if (load("two.pbp")) return 1;
	is_in("told its second disc, it starts on that", 1, 0xB2);
	retro_unload_game();
	tell(0, "one.pbp");
	if (load("one.pbp")) return 1;
	return is_in("and the first one told its first disc, on that", 0, 0xA1);
}

/* Disc `index` put in while the menu holds the game, and the game reset */
static int reset_on(const char *who, unsigned index, uint8_t was, uint8_t mark)
{
	SYM(void, retro_reset, (void))
	char what[160];

	if (frames(10)) return 1;
	disc.set_eject_state(true);
	disc.set_image_index(index);
	disc.set_eject_state(false);
	snprintf(what, sizeof what, "%s: disc %u goes in, and the game goes on with the other's program", who, index + 1);
	if (frames(10) || is_in(what, index, was)) return 1;
	retro_reset();
	snprintf(what, sizeof what, "%s: reset, it starts from disc %u", who, index + 1);
	if (frames(10)) return 1;
	return is_in(what, index, mark);
}

/* The same with no frame between the disc and the reset, there and back */
static int reset_at_once(const char *who, unsigned index, uint8_t mark)
{
	SYM(void, retro_reset, (void))

	disc.set_eject_state(true);
	disc.set_image_index(index);
	disc.set_eject_state(false);
	retro_reset();
	if (frames(10)) return 1;
	return is_in(who, index, mark);
}

static int resets(const char *who, uint8_t mark)
{
	char what[160];

	if (is_in(who, 0, mark) || reset_on(who, 1, mark, mark + 1)) return 1;
	snprintf(what, sizeof what, "%s: disc 1 and the reset in one menu, it starts from disc 1", who);
	if (reset_at_once(what, 0, mark)) return 1;
	snprintf(what, sizeof what, "%s: disc 2 and the reset in one menu, it starts from disc 2", who);
	return reset_at_once(what, 1, mark + 1);
}

/* A BIOS of our own, 512 KB with the words the core knows one by. It puts a
 * start screen at 0x80030000 and calls it, as a console's does, and the core
 * skips that call. Then it reads the word that screen leaves its answer in. 0
 * is a start. With anything else there (a game's memory card code has a word
 * of its own in that place) it asks the drive for its disc, and stops at an
 * error. The letter of where it came to stands at SAID_AT: 'B' the start, 'S'
 * the stop, 'M' the start screen itself, 0 none of them yet. */
#define ANSWER_AT 0xDFFC
#define SAID_AT   0x9000

static int make_bios(void)
{
	static const uint32_t screen[] = {
		0x3C08A001,     /* lui   t0, 0xa001 */
		0x2409004D,     /* addiu t1, zero, 'M' */
		0xAD099000,     /* sw    t1, SAID_AT - 0x10000(t0) */
		0x0800C003,     /* j     here */
	};
	static const uint32_t after[] = {
		0x3C0B8003,     /* lui   t3, 0x8003 */
		0x0160F809,     /* jalr  t3: the start screen */
		0,
		0x3C08A001,     /* lui   t0, 0xa001 */
		0x8D09DFFC,     /* lw    t1, ANSWER_AT - 0x10000(t0) */
		0,
		0x11200017,     /* beq   t1, zero, said */
		0x24090042,     /* addiu t1, zero, 'B' */
		0x3C0ABF80,     /* lui   t2, 0xbf80: the drive at 0x1800(t2) */
		0x240B0001,     /* addiu t3, zero, 1 */
		0xA14B1800,     /* sb    t3, 0x1800(t2): its page 1 */
		0x240B001F,     /* addiu t3, zero, 0x1f */
		0xA14B1803,     /* sb    t3, 0x1803(t2): no answer is waiting */
		0xA1401800,     /* sb    zero, 0x1800(t2): page 0 */
		0x240B001A,     /* addiu t3, zero, 0x1a: GetID */
		0xA14B1801,     /* sb    t3, 0x1801(t2) */
		0x240B0001,     /* addiu t3, zero, 1 */
		0xA14B1800,     /* sb    t3, 0x1800(t2): page 1 */
		0x914B1803,     /* wait: lbu t3, 0x1803(t2): which answer */
		0,
		0x316B0007,     /* andi  t3, t3, 7 */
		0x1160FFFC,     /* beq   t3, zero, wait */
		0x240C001F,     /* addiu t4, zero, 0x1f */
		0xA14C1803,     /* sb    t4, 0x1803(t2): heard */
		0x240C0003,     /* addiu t4, zero, 3 */
		0x116CFFF8,     /* beq   t3, t4, wait: 3 is only that it has the command */
		0x240C0005,     /* addiu t4, zero, 5 */
		0x156C0002,     /* bne   t3, t4, said: 5 is an error */
		0x24090042,     /* addiu t1, zero, 'B' */
		0x24090053,     /* addiu t1, zero, 'S' */
		0xAD099000,     /* said: sw t1, SAID_AT - 0x10000(t0) */
	};
	static uint8_t rom[512 * 1024];
	uint8_t *p = rom;
	char path[600];
	unsigned i;
	FILE *o;

	put32(p, 0x3C08A001); p += 4;                   /* lui t0, 0xa001 */
	put32(p, 0xAD009000); p += 4;                   /* sw  zero, SAID_AT - 0x10000(t0) */
	put32(p, 0x3C0AA003); p += 4;                   /* lui t2, 0xa003 */
	for (i = 0; i < 4; i++) {
		put32(p, 0x3C090000 | screen[i] >> 16); p += 4;     /* lui t1 */
		put32(p, 0x35290000 | (screen[i] & 0xffff)); p += 4; /* ori t1, t1 */
		put32(p, 0xAD490000 | i * 4); p += 4;               /* sw  t1, i * 4(t2) */
	}
	put32(p, 0xAD400010); p += 4;                   /* sw zero, 16(t2): after the jump */
	for (i = 0; i < sizeof after / 4; i++) { put32(p, after[i]); p += 4; }
	put32(p, 0x0BF00000 | (uint32_t)(p - rom) / 4); /* j here */
	memcpy(rom + 0x12C, "PS compatible", 13);
	memcpy(rom + 0x7FF51, " A", 2);
	snprintf(path, sizeof path, "%s/made.bin", dir);
	o = fopen(path, "wb");
	if (!o || fwrite(rom, 1, sizeof rom, o) != sizeof rom) return -1;
	return fclose(o);
}

/* Where the BIOS comes to in ten frames, with disc `index` of two in */
static void comes_to_start(const char *who, unsigned index)
{
	void *(*retro_get_memory_data)(unsigned) = (void *(*)(unsigned))dlsym(h, "retro_get_memory_data");
	void (*retro_run)(void) = (void (*)(void))dlsym(h, "retro_run");
	const uint8_t *ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
	char got;
	int i;

	for (i = 0; i < 10; i++) retro_run();
	got = ram[SAID_AT] ? (char)ram[SAID_AT] : '-';
	check(got == 'B' && disc.get_image_index() == index && disc.get_num_images() == 2 && !disc.get_eject_state(),
	      "a BIOS file: %s (%c: %s; disc %u of %u)", who, got, got == 'B' ? "it starts" :
	      got == 'S' ? "the BIOS stopped" : got == 'M' ? "the BIOS's own screen" : "nowhere",
	      disc.get_image_index() + 1, disc.get_num_images());
}

static int with_bios(void)
{
	SYM(void, retro_reset, (void))
	SYM(void, retro_unload_game, (void))
	SYM(void *, retro_get_memory_data, (unsigned))
	SYM(size_t, retro_get_memory_size, (unsigned))
	const size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
	uint8_t *ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM), *card = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
	uint8_t *kept = malloc(size);
	size_t i;

	if (!ram || !card || !kept || !size) { printf("  FAIL no memory or no memory card from the core\n"); return 1; }
	for (i = 0x2000; i < size; i++) card[i] = (uint8_t)(i * 7 + (i >> 8));
	memcpy(kept, card, size);
	comes_to_start("the start skips its start screen", 0);
	if (fails) return fails;

	/* Before each of these: the last letter away, and the word a game's, as
	 * its memory card code leaves it */
#define PLAYED() (ram[SAID_AT] = 0, put32(ram + ANSWER_AT, 0x6458))
	PLAYED();
	retro_reset();
	comes_to_start("a reset", 0);

	PLAYED();
	disc.set_eject_state(true);
	disc.set_image_index(1);
	disc.set_eject_state(false);
	sleep(3);                                /* in the menu, past the lid's 2 s */
	retro_reset();
	comes_to_start("disc 2, and the reset 3 s later in the same menu", 1);

	PLAYED();
	disc.set_eject_state(true);
	disc.set_image_index(0);
	disc.set_eject_state(false);
	retro_reset();
	comes_to_start("disc 1, and the reset at once", 0);
	check(!memcmp(kept, card, size), "a BIOS file: the memory card is as it was after the resets");
	free(kept);

	PLAYED();
	disc.set_eject_state(true);
	disc.set_image_index(1);
	disc.set_eject_state(false);
	retro_unload_game();
	if (load("pair.m3u")) return 1;
	comes_to_start("disc 2, and the game started again at once", 0);

	return fails;
}

static int count(const char *who, unsigned n)
{
	check(disc.get_num_images() == n, "%s: %u discs in the core, of %u", who, disc.get_num_images(), n);
	return fails;
}

enum { TWELVE, AGAIN, TOLD, NAME, PAST, PBPS, RESET, RESET_PBP, BIOS, MANY, OTHER, OTHERS };

static int in_child(const char *core, int what)
{
	pid_t p;
	int st;

	fflush(stdout);
	if ((p = fork()) == 0) {
		int r;

		if (what == TOLD) tell(11, "disc012.iso");
		if (what == NAME) tell(11, "disc011.iso");
		if (what == PAST) tell(12, "disc013.iso");
		if (what == BIOS) bios = "auto";
		r = boot(core, what == MANY ? "many.m3u" : what == PBPS || what == RESET_PBP ? "one.pbp" :
		               what == RESET || what == BIOS ? "pair.m3u" : "twelve.m3u");
		if (!r) switch (what) {
		case TWELVE: r = count("a list of 12", 12); r |= put_in("a list of 12", 12, "core.state", "disc012"); break;
		case AGAIN:  r = resumes("the next start", 1, 12, "core.state"); break;
		case TOLD:   r = resumes("told the twelfth disc", 12, 12, "core.state"); break;
		case NAME:   r = is_in("told a twelfth disc of another name, it starts on the first", 0, 0); break;
		case PAST:   r = is_in("told one past the list, it starts on the first", 0, 0); break;
		case PBPS:   r = pbps(); break;
		case RESET:  r = resets("a playlist", 0xC1); break;
		case RESET_PBP: r = resets("a .pbp", 0xA1); break;
		case BIOS:   r = with_bios(); break;
		case MANY:   r = count("a list of 130", 128); break;
		case OTHER:  r = put_in("the other build", 3, "other.state", "disc003"); break;
		case OTHERS: r = resumes("the other build's state", 1, 3, "other.state"); break;
		}
		fflush(stdout);
		_exit(r != 0);
	}
	if (p < 0 || waitpid(p, &st, 0) != p) return 1;
	if (WIFSIGNALED(st)) printf("  FAIL the core ended with signal %d\n", WTERMSIG(st));
	return !WIFEXITED(st) || WEXITSTATUS(st);
}

int main(int argc, char **argv)
{
	char one[600], link[600], first[600], second[600], pair[600];
	FILE *o;
	int bad = 0, i;

	if (argc != 3 && argc != 4) {
		fprintf(stderr, "usage: %s core.so workdir [other.so]\n", argv[0]);
		return 2;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	snprintf(dir, sizeof dir, "%s", argv[2]);
	snprintf(one, sizeof one, "%s/disc001.iso", dir);
	snprintf(first, sizeof first, "%s/pair1.iso", dir);
	snprintf(second, sizeof second, "%s/pair2.iso", dir);
	snprintf(pair, sizeof pair, "%s/pair.m3u", dir);
	if (!(o = fopen(pair, "w")) || fputs("pair1.iso\npair2.iso\n", o) < 0 || fclose(o) ||
	    write_disc(first, 0xC1) || write_disc(second, 0xC2) ||
	    write_disc(one, 0) || write_list("twelve.m3u", 12) || write_list("many.m3u", NAMES) ||
	    make_bios() || write_pbp("one.pbp", 0xA1) || write_pbp("two.pbp", 0xB1)) {
		perror(dir);
		return 2;
	}
	for (i = 2; i <= NAMES; i++) {
		snprintf(link, sizeof link, "%s/disc%03d.iso", dir, i);
		if (symlink("disc001.iso", link)) { perror(link); return 2; }
	}
	printf("the discs of a playlist, in %s\n", argv[1]);
	bad |= in_child(argv[1], TWELVE);
	bad |= in_child(argv[1], AGAIN);
	bad |= in_child(argv[1], TOLD);
	bad |= in_child(argv[1], NAME);
	bad |= in_child(argv[1], PAST);
	bad |= in_child(argv[1], PBPS);
	bad |= in_child(argv[1], RESET);
	bad |= in_child(argv[1], RESET_PBP);
	bad |= in_child(argv[1], BIOS);
	bad |= in_child(argv[1], MANY);
	if (argc == 4) {
		bad |= in_child(argv[3], OTHER);
		bad |= in_child(argv[1], OTHERS);
	}
	printf(bad ? "FAILED\n" : "all ok\n");
	return bad;
}
