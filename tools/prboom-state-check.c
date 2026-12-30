/* A save state in PrBoom, the Doom shelf's core (mk/prboom-check.sh), loaded
 * the way Diatom loads one: before the first frame, on a core just opened, as
 * Resume and the start after a power-off do. The core opens every game with
 * its title's loop waiting for the first tic, and that tic used to put the
 * title over the level the state had just brought back.
 *
 *   prboom-state-check core.so game.wad dir
 *
 * A new game is started from the menus and walked a little, a state is taken,
 * and the walk goes on. A game that loads the state must go on to the very
 * same view under the same buttons (the status bar's face looks about by a
 * chance of its own, no part of a state):
 *   - on a core just opened,
 *   - on a core that is playing the title's demo, which then must not steer.
 * And a state of the title's demo itself is no game of the player's: on a
 * core just opened it starts the title, as with no state at all.
 *
 * Each is a process of its own, so nothing of one is left in the next. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libretro.h"

#define ON 200                  /* frames after a state: past the melt */
#define DEMO 700                /* frames from the start: in the first demo */
#define W 320
#define H 200
#define VIEW (W * 168 * sizeof(uint16_t))   /* the view, down to the status bar */

static const char *g_dir;
static uint16_t g_pic[W * H];
static unsigned g_held;         /* the button held, as a bit */

static void (*p_run)(void);
static size_t (*p_size)(void);
static bool (*p_take)(void *, size_t), (*p_load)(const void *, size_t);

static void quiet(enum retro_log_level level, const char *fmt, ...) { (void)level; (void)fmt; }

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = g_dir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:   return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:      return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = quiet;
		return true;
	default: return false;
	}
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	unsigned y;

	if (!data) return;
	if (w != W || h != H) { fprintf(stderr, "a picture of %ux%u\n", w, h); exit(2); }
	for (y = 0; y < H; y++)
		memcpy(g_pic + y * W, (const char *)data + y * pitch, W * sizeof *g_pic);
}

static void sample(int16_t left, int16_t right) { (void)left; (void)right; }
static size_t samples(const int16_t *data, size_t frames) { (void)data; return frames; }
static void poll(void) { }
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{
	(void)index;
	return port == 0 && device == RETRO_DEVICE_JOYPAD && id < 16 && (g_held >> id & 1);
}

static void *sym(void *h, const char *name)
{
	void *p = dlsym(h, name);

	if (!p) { fprintf(stderr, "no %s in the core\n", name); exit(2); }
	return p;
}

/* The core opened and the game in it, no frame run yet */
static void start(const char *core, const char *wad)
{
	struct retro_game_info game = { wad, NULL, 0, NULL };
	void *h = dlopen(core, RTLD_NOW);
	void (*set_env)(retro_environment_t), (*init)(void);
	void (*set_video)(retro_video_refresh_t), (*set_sample)(retro_audio_sample_t);
	void (*set_samples)(retro_audio_sample_batch_t), (*set_poll)(retro_input_poll_t);
	void (*set_input)(retro_input_state_t);
	bool (*load)(const struct retro_game_info *);

	if (!h) { fprintf(stderr, "dlopen: %s\n", dlerror()); exit(2); }
	*(void **)&set_env = sym(h, "retro_set_environment");
	*(void **)&init = sym(h, "retro_init");
	*(void **)&set_video = sym(h, "retro_set_video_refresh");
	*(void **)&set_sample = sym(h, "retro_set_audio_sample");
	*(void **)&set_samples = sym(h, "retro_set_audio_sample_batch");
	*(void **)&set_poll = sym(h, "retro_set_input_poll");
	*(void **)&set_input = sym(h, "retro_set_input_state");
	*(void **)&load = sym(h, "retro_load_game");
	*(void **)&p_run = sym(h, "retro_run");
	*(void **)&p_size = sym(h, "retro_serialize_size");
	*(void **)&p_take = sym(h, "retro_serialize");
	*(void **)&p_load = sym(h, "retro_unserialize");
	set_env(env);
	init();
	set_video(video);
	set_sample(sample);
	set_samples(samples);
	set_poll(poll);
	set_input(input);
	if (!load(&game)) { fprintf(stderr, "%s does not load\n", wad); exit(2); }
}

static void frames(int n) { while (n-- > 0) p_run(); }

static void press(unsigned id)
{
	g_held = 1u << id;
	frames(4);
	g_held = 0;
	frames(20);
}

/* What the player does after a state: forward, then a turn */
static void go_on(void)
{
	g_held = 1u << RETRO_DEVICE_ID_JOYPAD_UP;
	frames(ON / 2);
	g_held = 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
	frames(ON / 4);
	g_held = 0;
	frames(ON / 4);
}

static void file(const char *name, const char *mode, void *data, size_t n)
{
	char  path[1024];
	FILE *f;
	size_t got;

	snprintf(path, sizeof path, "%s/%s", g_dir, name);
	f = fopen(path, mode);
	if (!f) { perror(path); exit(2); }
	got = mode[0] == 'r' ? fread(data, 1, n, f) : fwrite(data, 1, n, f);
	if (fclose(f) != 0 || got != n) { fprintf(stderr, "%s: %zu of %zu bytes\n", path, got, n); exit(2); }
}

static void take(const char *name)
{
	size_t n = p_size();
	void  *st = calloc(1, n);
	char   size[64];

	if (!st || !p_take(st, n)) { fprintf(stderr, "no state taken\n"); exit(2); }
	file(name, "wb", st, n);
	snprintf(size, sizeof size, "%s.size", name);
	file(size, "wb", &n, sizeof n);
	free(st);
}

static void load(const char *name)
{
	size_t n;
	void  *st;
	char   size[64];

	snprintf(size, sizeof size, "%s.size", name);
	file(size, "rb", &n, sizeof n);
	st = malloc(n);
	if (!st) exit(2);
	file(name, "rb", st, n);
	if (!p_load(st, n)) { fprintf(stderr, "the state is refused\n"); exit(2); }
	free(st);
}

static void a_game(void)
{
	int i;

	frames(60);
	press(RETRO_DEVICE_ID_JOYPAD_START);           /* the menu */
	for (i = 0; i < 3; i++) press(RETRO_DEVICE_ID_JOYPAD_A);  /* New Game, the episode, the skill */
	frames(120);
	g_held = 1u << RETRO_DEVICE_ID_JOYPAD_UP;
	frames(40);
	g_held = 0;
	frames(20);
	take("game.state");
	go_on();
}

static void a_title(void)   { go_on(); }
static void a_demo(void)    { frames(DEMO); take("demo.state"); }
static void opened(void)    { load("game.state"); go_on(); }
static void over_demo(void) { frames(DEMO); load("game.state"); go_on(); }
static void demo_back(void) { load("demo.state"); go_on(); }

static const struct { const char *name; void (*play)(void); const char *want, *say; } RUNS[] = {
	{ "game",      a_game,    NULL,    NULL },
	{ "title",     a_title,   NULL,    NULL },
	{ "demo",      a_demo,    NULL,    NULL },
	{ "opened",    opened,    "game",  "a level's state on a core just opened goes on in the level" },
	{ "over_demo", over_demo, "game",  "a level's state over the title's demo goes on under the player's buttons" },
	{ "demo_back", demo_back, "title", "a state of the title's demo starts the title" },
};

static uint16_t *picture(const char *run)
{
	static uint16_t pics[2][W * H];
	static int      n;
	char            name[64];

	n ^= 1;
	snprintf(name, sizeof name, "%s.pic", run);
	file(name, "rb", pics[n], sizeof pics[n]);
	return pics[n];
}

int main(int argc, char **argv)
{
	size_t i;
	int    bad = 0;

	if (argc != 4) { fprintf(stderr, "usage: %s core.so game.wad dir\n", argv[0]); return 2; }
	g_dir = argv[3];
	for (i = 0; i < sizeof RUNS / sizeof *RUNS; i++) {
		int   st;
		pid_t pid = fork();

		if (pid < 0) { perror("fork"); return 2; }
		if (pid == 0) {
			char name[64];

			start(argv[1], argv[2]);
			RUNS[i].play();
			snprintf(name, sizeof name, "%s.pic", RUNS[i].name);
			file(name, "wb", g_pic, sizeof g_pic);
			_exit(0);
		}
		if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
			printf("  FAIL the run '%s' did not end well\n", RUNS[i].name);
			return 1;
		}
	}
	if (memcmp(picture("game"), picture("title"), VIEW) == 0) {
		printf("  FAIL no game was started from the menus\n");
		return 1;
	}
	for (i = 0; i < sizeof RUNS / sizeof *RUNS; i++) {
		if (!RUNS[i].want) continue;
		if (memcmp(picture(RUNS[i].name), picture(RUNS[i].want), VIEW) == 0)
			printf("  ok   %s\n", RUNS[i].say);
		else {
			printf("  FAIL %s\n", RUNS[i].say);
			bad = 1;
		}
	}
	return bad;
}
