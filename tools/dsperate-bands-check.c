/* When a built DSperate core makes the threads that draw a DS game's 3D, and
 * on which cores they may start (mk/dsperate-bands-check.sh, which
 * mk/build-dsperate.sh runs on each core it builds).
 *
 * The core's thread layout ties the emulation thread, the one that calls
 * retro_run, to a core of its own at the first frame. A thread starts on the
 * cores of the one that makes it, so the two 3D workers ("r3d-band0" and
 * "r3d-band1"), made by that thread at the first frame with 3D, could only
 * start on its core, behind it. Where a game kept it from sleeping they never
 * did, and the game stood still in the first pictures after its state was
 * loaded (mk/patches/dsperate-lr-band-pool.patch).
 *
 * This loads the core the way Diatom does and starts a card it writes itself,
 * with no 3D at all, three times on it. Each time:
 *
 *   - the two workers are there once the game has loaded, before any frame;
 *   - after ten frames the emulation thread is on one core, and neither
 *     worker may run on it;
 *   - none is left once the game is unloaded.
 *
 * Exit 0 when all three starts gave that; 2 where the layout does not come on
 * (fewer than four cores), as there is nothing to look at then. */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <sched.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"

#define GAMES 3
#define FRAMES 10
#define BANDS 2

static char sysdir[512], savedir[512];

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	va_list a;

	if (l < RETRO_LOG_WARN) return;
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

/* A card whose two processors each spin on one branch: a header, the ARM9's
 * code at 0x8000 loaded to main RAM, the ARM7's at 0x9000 to its WRAM. */
static int write_rom(const char *path)
{
	static uint8_t rom[0xA000];
	FILE *f;

	memcpy(rom, "ZYPEROS BND ZBND01", 18);
	put32(rom + 0x20, 0x8000);      put32(rom + 0x24, 0x02000000);
	put32(rom + 0x28, 0x02000000);  put32(rom + 0x2C, 0x10);
	put32(rom + 0x30, 0x9000);      put32(rom + 0x34, 0x037F8000);
	put32(rom + 0x38, 0x037F8000);  put32(rom + 0x3C, 0x10);
	put32(rom + 0x80, sizeof rom);  put32(rom + 0x84, 0x4000);
	put32(rom + 0x8000, 0xEAFFFFFE);
	put32(rom + 0x9000, 0xEAFFFFFE);
	f = fopen(path, "wb");
	if (!f || fwrite(rom, 1, sizeof rom, f) != sizeof rom) return -1;
	return fclose(f);
}

/* The 3D workers there are now, and each one's cores (by its number) */
static int bands(cpu_set_t set[BANDS])
{
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d))) {
		char p[300], name[32] = "";
		unsigned k;
		FILE *f;

		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		snprintf(p, sizeof p, "/proc/self/task/%s/comm", e->d_name);
		if (!(f = fopen(p, "r"))) continue;
		if (!fgets(name, sizeof name, f)) name[0] = 0;
		fclose(f);
		if (sscanf(name, "r3d-band%u", &k) != 1) continue;
		n++;
		if (k < BANDS) sched_getaffinity((pid_t)atol(e->d_name), sizeof set[k], &set[k]);
	}
	if (d) closedir(d);
	return n;
}

/* The same, given up to two seconds to be `want`: a thread names itself as it
 * starts, and one that has ended leaves the list a moment later */
static int bands_be(int want, cpu_set_t set[BANDS])
{
	int n = 0;

	for (int i = 0; i < 200; i++) {
		if ((n = bands(set)) == want) break;
		usleep(10000);
	}
	return n;
}

int main(int argc, char **argv)
{
	char rom[512];
	void *h;
	struct retro_game_info game;
	cpu_set_t set[BANDS], mine, all, both;
	int g, i, n, fails = 0;

	if (argc != 3) {
		fprintf(stderr, "usage: %s core.so workdir\n", argv[0]);
		return 2;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	snprintf(sysdir, sizeof sysdir, "%s/system", argv[2]);
	snprintf(savedir, sizeof savedir, "%s/saves", argv[2]);
	snprintf(rom, sizeof rom, "%s/bands.nds", argv[2]);
	mkdir(sysdir, 0755);   /* empty: FreeBIOS and a generated firmware */
	mkdir(savedir, 0755);
	if (write_rom(rom)) { perror(rom); return 2; }
	printf("the threads that draw a DS game's 3D, %d starts\n", GAMES);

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

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	memset(&game, 0, sizeof game);
	game.path = rom;
	sched_getaffinity(0, sizeof all, &all);
	for (g = 1; g <= GAMES; g++) {
		if (!retro_load_game(&game)) { printf("  FAIL the core did not load the card (start %d)\n", g); return 1; }
		if ((n = bands_be(BANDS, set)) != BANDS) {
			printf("  FAIL start %d: %d 3D workers once the game has loaded, not %d\n", g, n, BANDS);
			fails++;
		}
		for (i = 0; i < FRAMES; i++) retro_run();
		sched_getaffinity(0, sizeof mine, &mine);
		if (CPU_COUNT(&mine) != 1) {
			printf("  the emulation thread has %d of %d cores: no thread layout here, nothing to look at\n",
			       CPU_COUNT(&mine), CPU_COUNT(&all));
			return 2;
		}
		n = bands(set);
		for (i = 0; i < BANDS && n == BANDS; i++) {
			CPU_AND(&both, &set[i], &mine);
			if (CPU_COUNT(&both)) {
				printf("  FAIL start %d: 3D worker %d may run on the emulation thread's core\n", g, i);
				fails++;
			}
		}
		retro_unload_game();
		if ((n = bands_be(0, set)) != 0) {
			printf("  FAIL start %d: %d 3D workers left once the game is unloaded\n", g, n);
			fails++;
		}
	}
	if (!fails) printf("  ok   %d starts: both workers there before the first frame, on cores of their own, gone after\n", GAMES);
	printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
