/* SPDX-License-Identifier: GPL-3.0-only */
/* Whether a core plays a clip as the game was played (mk/clipcores-check.sh):
 * what diatom/src/clipcores.h says of each.
 *
 *   clipcore CORE GAME SYSTEM FOLDER [PICTURES]
 *
 * A clip is the last 30 seconds of a game's rewind: a state a second and the
 * buttons between them, run again by the core (diatom/src/rewind.h). So it is
 * the game only in a core that does the same from the same state twice, which
 * no core says of itself. Here with Diatom's own rewind.c:
 *
 *   1. the game, 40 seconds of it with buttons by chance, each picture kept as
 *      a number, and its last 30 seconds packed as X in a rewind does;
 *   2. the library closed, opened again, and the clip run as Diatom shows it.
 *
 * Each picture of 2 against the one that was on the screen then. One that is
 * not the same is looked for around its place: a core that has no new picture
 * for a frame says so by the clock of its own sound, which is not in its
 * state, and is a picture early or late until the next second. That is no
 * other game. A picture the game never showed is.
 *
 * Exit 0: a clip of it plays as the game was played. 1: not. 2: nothing could
 * be said. */
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "libretro.h"
#include "rewind.h"

#define WARM   5        /* seconds of the game first, CLIPCORE_START's when it is set */
#define FRAMES 2400
#define FAR    4        /* this far from its place a picture is early or late, not another */

static void   (*c_init)(void), (*c_deinit)(void), (*c_run)(void), (*c_unload)(void);
static bool   (*c_load)(const struct retro_game_info *), (*c_ser)(void *, size_t), (*c_unser)(const void *, size_t);
static size_t (*c_size)(void);
static struct retro_game_info game;
static struct retro_system_info info;
static struct retro_system_av_info av;
static void *so;
static const char *stage = "open";
static char sysdir[1024], savedir[1024];   /* FBNeo reads 260 bytes of each, however short it is */
static char core[256];
static bool gpu;
static int bpp = 2, pw, ph;
static size_t pitch;
static const void *pic;
static uint16_t held;

/* A core's options at their first values ("What it is; one|two"), as it has
 * them on a card where nobody changed one. Some fall without an answer. */
static char *opts[512][2];
static int nopts;
static void options(const struct retro_variable *v)
{
	for (; v && v->key && nopts < 512; v++) {
		const char *first = v->value ? strstr(v->value, "; ") : NULL;

		if (!first) continue;
		first += 2;
		opts[nopts][0] = strdup(v->key);
		opts[nopts++][1] = strndup(first, strcspn(first, "|"));
	}
}

/* As Diatom is asked: FBNeo falls in its own writing of the older list */
static void options2(const struct retro_core_options_v2 *o)
{
	const struct retro_core_option_v2_definition *d = o ? o->definitions : NULL;

	for (; d && d->key && nopts < 512; d++) {
		const char *is = d->default_value ? d->default_value : d->values[0].value;

		if (!is) continue;
		opts[nopts][0] = strdup(d->key);
		opts[nopts++][1] = strdup(is);
	}
}

static bool option(struct retro_variable *v)
{
	int i;

	for (i = nopts - 1; i >= 0; i--)
		if (!strcmp(opts[i][0], v->key)) { v->value = opts[i][1]; return true; }
	return false;
}

/* Some cores print without asking whether they can */
static void quiet(enum retro_log_level l, const char *f, ...) { (void)l; (void)f; }

static bool env(unsigned cmd, void *d)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:         *(bool *)d = true; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:     bpp = *(enum retro_pixel_format *)d == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2; return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)d = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)d = savedir; return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:        options(d); return true;
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)d = 2; return true;
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:  options2(d); return true;
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: options2(((const struct retro_core_options_v2_intl *)d)->us); return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE:         return option(d);
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:    ((struct retro_log_callback *)d)->log = quiet; return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER:        gpu = true; return false;
	default: return false;
	}
}
static void video(const void *p, unsigned w, unsigned h, size_t n) { if (p) { pic = p; pw = (int)w; ph = (int)h; pitch = n; } }
static void sound1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t sound(const int16_t *d, size_t n) { (void)d; return n; }
static void poll(void) {}
static int16_t input(unsigned port, unsigned dev, unsigned ix, unsigned id)
{
	int16_t v = 0;

	if (rw_replaying()) return rw_replay_input();
	if (!port && dev == RETRO_DEVICE_JOYPAD && !ix) v = id == RETRO_DEVICE_ID_JOYPAD_MASK ? (int16_t)held : id < 16 ? held >> id & 1 : 0;
	rw_input(v);
	return v;
}
static uint64_t now_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
static size_t size(void *c) { (void)c; return c_size(); }
static bool take(void *c, void *to, size_t n) { (void)c; memset(to, 0, n); return c_ser(to, n); }
static bool put(void *c, const void *from, size_t n) { (void)c; return c_unser(from, n); }

/* What is on the screen: a frame with no picture of its own leaves the last */
static uint32_t screen(void)
{
	static uint32_t h;
	int x, y;

	if (!pic) return h;
	h = 2166136261u;
	for (y = 0; y < ph; y++) {
		const uint8_t *row = (const uint8_t *)pic + (size_t)y * pitch;

		for (x = 0; x < pw * bpp; x++) h = (h ^ row[x]) * 16777619u;
	}
	return h;
}

static void keep(const char *dir, const char *which)
{
	char path[1200];
	FILE *f;
	int x, y;

	if (!dir || !pic) return;
	snprintf(path, sizeof path, "%s/%s-%s.ppm", dir, core, which);
	if (!(f = fopen(path, "wb"))) return;
	fprintf(f, "P6 %d %d 255\n", pw, ph);
	for (y = 0; y < ph; y++) for (x = 0; x < pw; x++) {
		const uint8_t *q = (const uint8_t *)pic + (size_t)y * pitch + (size_t)(x * bpp);
		const unsigned v = q[0] | q[1] << 8;

		if (bpp == 4) { fputc(q[2], f); fputc(q[1], f); fputc(q[0], f); }
		else { fputc((v >> 11) * 255 / 31, f); fputc((v >> 5 & 63) * 255 / 63, f); fputc((v & 31) * 255 / 31, f); }
	}
	fclose(f);
}

static _Noreturn void nothing(const char *why)
{
	printf("%-28s %s\n", core, why);
	fflush(stdout);
	_exit(2);               /* a core may not stand its own end */
}
static void fell(int sig)
{
	char s[400];
	const int n = snprintf(s, sizeof s, "%-28s fell with signal %d (%s)\n", core, sig, stage);

	if (write(1, s, (size_t)n) < 0) {}
	_exit(2);
}

static void *sym(const char *name)
{
	void *p = dlsym(so, name);

	if (!p) nothing(name);
	return p;
}
#define SET(name, fn) ((void (*)(void *))sym(name))((void *)(fn))
#define GET(v, name) *(void **)&(v) = sym(name)
static void begin(const char *path)
{
	stage = "open";
	if (!(so = dlopen(path, RTLD_NOW | RTLD_LOCAL))) nothing(dlerror());
	SET("retro_set_environment", env);
	SET("retro_set_video_refresh", video);
	SET("retro_set_audio_sample", sound1);
	SET("retro_set_audio_sample_batch", sound);
	SET("retro_set_input_poll", poll);
	SET("retro_set_input_state", input);
	GET(c_init, "retro_init"); GET(c_deinit, "retro_deinit"); GET(c_run, "retro_run");
	GET(c_load, "retro_load_game"); GET(c_unload, "retro_unload_game");
	GET(c_ser, "retro_serialize"); GET(c_unser, "retro_unserialize"); GET(c_size, "retro_serialize_size");
	stage = "init"; c_init();
	SET("retro_get_system_info", &info);
	stage = "load";
	if (!c_load(&game)) nothing("refused the game");
	SET("retro_get_system_av_info", &av);
	stage = "run";
}
static void end(void) { stage = "end"; c_unload(); c_deinit(); dlclose(so); so = NULL; pic = NULL; }

int main(int argc, char **argv)
{
	const rw_core rw = { size, take, put, NULL, now_us };
	static uint32_t was[FRAMES + 8];
	long i, last, n, at, first, same = 0, late = 0, other = 0, run = 0, longest = 0, from = 0, moves = 0;
	size_t raw_n = 0, thin_n = 0;
	uint8_t *raw, *thin;
	const char *pics, *start = getenv("CLIPCORE_START");
	bool plays;
	int left;
	FILE *f;

	if (argc < 5) { fprintf(stderr, "clipcore CORE GAME SYSTEM FOLDER [PICTURES]\n"); return 2; }
	snprintf(sysdir, sizeof sysdir, "%s", argv[3]); snprintf(savedir, sizeof savedir, "%s", argv[4]);
	pics = argc > 5 ? argv[5] : NULL;
	snprintf(core, sizeof core, "%s", strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1]);
	if (strstr(core, "_libretro")) *strstr(core, "_libretro") = '\0';
	signal(SIGSEGV, fell); signal(SIGBUS, fell); signal(SIGILL, fell); signal(SIGFPE, fell); signal(SIGABRT, fell);
	game.path = argv[2];
	if (!(f = fopen(argv[2], "rb"))) nothing("no such game");
	fseek(f, 0, SEEK_END); game.size = (size_t)ftell(f); rewind(f);
	if (!(raw = malloc(game.size)) || fread(raw, 1, game.size, f) != game.size) nothing("the game cannot be read");
	game.data = raw;
	fclose(f);

	begin(argv[1]);
	if (gpu) nothing("draws with the GPU: no rewind, and no clip");
	for (i = 0; i < (start ? atoi(start) : WARM) * 60L; i++) { held = i % 60 < 5 ? 8 : 0; c_run(); }
	if (!c_size() || !rw_start(&rw, 60, av.timing.fps, 48u << 20)) nothing("no state in memory: no rewind, and no clip");
	srand(3);
	for (i = 0; i < FRAMES; i++) {
		if (i % 7 == 0) held = (uint16_t)(rand() & 0x0ff3);
		if (i % 400 < 5) held |= 8;
		rw_frame_begin(1e9); pic = NULL; c_run(); rw_frame_end(pic, pw, ph, pitch, bpp);
		was[rw_last()] = screen();
		if (i == FRAMES - 700) keep(pics, "game");
	}
	if (!rw_hold() || !(raw = rw_pack_clip(30, &raw_n)) || !(thin = rw_thin(raw, raw_n, 1.0, &thin_n))) nothing("no clip came of it");
	last = rw_last(); n = rw_piece(thin, thin_n);
	rw_stop(); end();

	begin(argv[1]);
	held = 0;
	for (i = 0; i < 60; i++) c_run();
	if (!rw_start(&rw, 60, av.timing.fps, 48u << 20) || !rw_unpack(thin, thin_n) || !rw_began() || !rw_hold()) nothing("its clip did not go in");
	first = rw_first();
	for (at = first; at < rw_last(); at++) {
		const long g = last - n + (at - first) + 1, kept = rw_kept(at);
		uint32_t h;
		long d;

		if (at == kept && !rw_cell(at, &left)) nothing("a state of its clip was refused");
		rw_replay((int)(at - kept)); pic = NULL; c_run(); rw_replay_end();
		h = screen();
		moves += was[g] != was[g - 1];
		if (g == FRAMES - 700 + 1) keep(pics, "clip");
		for (d = 0; d <= FAR; d++) if ((g >= d && was[g - d] == h) || (g + d <= last && was[g + d] == h)) break;
		if (!d) same++; else if (d <= FAR) late++; else other++;
		run = d ? run + 1 : 0;
		if (run > longest) { longest = run; from = at - first + 1 - run; }
	}
	rw_stop();
	if (moves < 60) nothing("its picture hardly moves, which says nothing: take another game");
	/* One in a hundred: a picture half drawn as its second began is of no
	 * weight in a clip, a core that draws another game is far over it */
	plays = other * 100 <= n;
	printf("%-28s %s: %ld of %ld pictures the same, %ld early or late, %ld that the game did not show; longest %ld, from %ld on\n", core,
	       plays ? "plays a clip as the game was played" : "does NOT", same, n, late, other, longest, from);
	fflush(stdout);
	_exit(plays ? 0 : 1);
}
