/* SPDX-License-Identifier: GPL-3.0-only */
/* A DS state's BIOS, as the launcher reads it (src/dsbios.h), against a built
 * DSperate core (mk/dsperate-bios-check.sh, which mk/build-dsperate.sh runs on
 * each core it builds). The launcher starts a DS game from its own save,
 * with the reason said, when its resume was made with another BIOS than the
 * card gives the core; that rests on its reading of the state and of the
 * card being the core's own. This loads the core the way Diatom does and
 * boots a ROM it writes itself (tools/dsperate-state-check.c's), then:
 *
 *   - with no dumps in the system folder: the state's BIOS, read from the
 *     state as Diatom writes it (packed), is DSB_FREEBIOS, and so is the
 *     card's;
 *   - with dumps (made-up bytes, the sizes DSperate takes): the state's is
 *     the card's, the dumps' hash, and not DSB_FREEBIOS;
 *   - the core refuses the free BIOS's state with the dumps in, and the
 *     dumps' state without them, and takes each with its own: as the
 *     launcher says.
 *
 * Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"
#include "statefile.h"
#include "../src/dsbios.h"

static char sysdir[512], savedir[512];
static int fails;

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	va_list a;

	(void)l;
	va_start(a, fmt);
	printf("    core: ");
	vprintf(fmt, a);
	va_end(a);
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)data = savedir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:     return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:        return true;
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:      return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		/* the interpreter, as mk/dsperate-rtc-check.sh runs it: a
		 * container may not map code */
		if (!strcmp(v->key, "dsperate_jit")) { v->value = "disabled"; return true; }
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

/* The ARM9's whole program (tools/dsperate-state-check.s): the count at
 * 0x02100000 set to 0, then one more at each VBlank, seen on DISPSTAT. */
static const uint32_t ARM9[] = {
	0xE3A00621, 0xE3A01000, 0xE5801000, 0xE59F2024, 0xE1D230B0, 0xE3130001, 0x1AFFFFFC, 0xE1D230B0,
	0xE3130001, 0x0AFFFFFC, 0xE5901000, 0xE2811001, 0xE5801000, 0xEAFFFFF5, 0x04000004,
};

/* A card: a header, the ARM9's code at 0x8000 (out of the secure area)
 * loaded to main RAM, the ARM7's, one branch to itself, at 0x9000 to its
 * WRAM. DSperate's direct boot needs nothing else. */
static int write_rom(const char *path)
{
	static uint8_t rom[0xA000];
	FILE *f;
	size_t i;

	memcpy(rom, "ZYPEROS STC ZSTC01", 18);
	put32(rom + 0x20, 0x8000);      put32(rom + 0x24, 0x02000000);
	put32(rom + 0x28, 0x02000000);  put32(rom + 0x2C, sizeof ARM9);
	put32(rom + 0x30, 0x9000);      put32(rom + 0x34, 0x037F8000);
	put32(rom + 0x38, 0x037F8000);  put32(rom + 0x3C, 4);
	put32(rom + 0x80, sizeof rom);  put32(rom + 0x84, 0x4000);
	for (i = 0; i < sizeof ARM9 / 4; i++) put32(rom + 0x8000 + 4 * i, ARM9[i]);
	put32(rom + 0x9000, 0xEAFFFFFE);   /* the ARM7: b . */
	f = fopen(path, "wb");
	if (!f || fwrite(rom, 1, sizeof rom, f) != sizeof rom) return -1;
	return fclose(f);
}



#define CHECK(c, ...) do { \
	if (c) printf("  ok   "); else { printf("  FAIL "); fails++; } \
	printf(__VA_ARGS__); \
	putchar('\n'); \
} while (0)

/* The core's state as Diatom writes it: its header, the bytes packed */
static bool diatom_state(const char *path, const uint8_t *s, size_t n)
{
	uint8_t *file = malloc(SF_HEADER + n);
	size_t len = SF_HEADER + n;
	FILE *f;
	bool ok;

	if (!file) return false;
	sf_header(file, "DSperate", "3.4.1", n);
	memcpy(file + SF_HEADER, s, n);
	file = sf_pack(file, &len);
	f = fopen(path, "wb");
	ok = f && fwrite(file, 1, len, f) == len;
	if (f) fclose(f);
	free(file);
	return ok;
}

static void dump(const char *name, size_t n, unsigned mul, unsigned add)
{
	char p[700];
	FILE *f;
	size_t i;

	snprintf(p, sizeof p, "%s/%s", sysdir, name);
	f = fopen(p, "wb");
	for (i = 0; f && i < n; i++) fputc((int)((i * mul + add) & 0xFF), f);
	if (f) fclose(f);
}

int main(int argc, char **argv)
{
	char rom[512], st[600];
	void *h;
	struct retro_game_info game;
	uint8_t *s_free, *s_dumps;
	size_t n;
	uint64_t made, card;
	bool dumps;
	int i;

	if (argc != 3) {
		fprintf(stderr, "usage: %s core.so workdir\n", argv[0]);
		return 2;
	}
	snprintf(sysdir, sizeof sysdir, "%s/system", argv[2]);
	snprintf(savedir, sizeof savedir, "%s/saves", argv[2]);
	snprintf(rom, sizeof rom, "%s/count.nds", argv[2]);
	snprintf(st, sizeof st, "%s/count.auto.state", argv[2]);
	mkdir(sysdir, 0755);
	mkdir(savedir, 0755);
	if (write_rom(rom)) { perror(rom); return 2; }

	h = dlopen(argv[1], RTLD_NOW);
	if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(h, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return 1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_init, (void))
	SYM(bool, retro_load_game, (const struct retro_game_info *))
	SYM(void, retro_run, (void))
	SYM(void, retro_unload_game, (void))
	SYM(size_t, retro_serialize_size, (void))
	SYM(bool, retro_serialize, (void *, size_t))
	SYM(bool, retro_unserialize, (const void *, size_t))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	memset(&game, 0, sizeof game);
	game.path = rom;

	printf("a DS state's BIOS, as the launcher reads it, against the core\n");
	/* No dumps: DSperate's free BIOS */
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load the ROM\n"); return 1; }
	for (i = 0; i < 30; i++) retro_run();
	n = retro_serialize_size();
	s_free = calloc(1, n);
	s_dumps = calloc(1, n);
	if (!n || !s_free || !s_dumps || !retro_serialize(s_free, n)) { printf("  FAIL no state\n"); return 1; }
	CHECK(diatom_state(st, s_free, n) && dsb_state_bios(st, &made) && made == DSB_FREEBIOS,
	      "no dumps: the state's BIOS is DSB_FREEBIOS (%016llx)", (unsigned long long)made);
	CHECK(dsb_card_bios(sysdir, &card, &dumps) && card == DSB_FREEBIOS && !dumps, "and the card's");
	retro_unload_game();

	/* Dumps: made-up bytes of the sizes DSperate takes */
	dump("bios9.bin", 4096, 7, 1);
	dump("bios7.bin", 16384, 13, 5);
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load the ROM with dumps\n"); return 1; }
	if (!retro_serialize(s_dumps, n)) { printf("  FAIL no state with dumps\n"); return 1; }
	CHECK(diatom_state(st, s_dumps, n) && dsb_state_bios(st, &made) && dsb_card_bios(sysdir, &card, &dumps) &&
	      dumps && made == card && made != DSB_FREEBIOS,
	      "dumps: the state's BIOS is the card's, the dumps' (%016llx)", (unsigned long long)made);
	CHECK(!retro_unserialize(s_free, n), "the core refuses the free BIOS's state with dumps in: as the launcher says");
	CHECK(retro_unserialize(s_dumps, n), "and takes the dumps' own");
	retro_unload_game();

	/* No dumps again */
	snprintf(st, sizeof st, "%s/bios9.bin", sysdir);
	unlink(st);
	snprintf(st, sizeof st, "%s/bios7.bin", sysdir);
	unlink(st);
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load the ROM again\n"); return 1; }
	CHECK(!retro_unserialize(s_dumps, n), "the core refuses the dumps' state with none: as the launcher says");
	CHECK(retro_unserialize(s_free, n), "and takes the free BIOS's own");
	retro_unload_game();

	printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
