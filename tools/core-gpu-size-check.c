/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-core-gpu-size: a core that draws with OpenGL ES says in the
 * middle of a game that its pictures grow (SET_SYSTEM_AV_INFO with a new
 * max_width and max_height, diatom/src/env.c), and the port's area has that
 * size before the call is answered (diatom/src/hw.c).
 *
 * PPSSPP does it when the player moves Rendering Resolution in a running
 * game, and draws its next picture at the new size. The area kept the size it
 * had as the game started, so a PSP game set from 1x to 2x drew 960x544 into
 * 480x272: a quarter of the picture over the whole screen, until the game was
 * started again (a Smart Pro S's log, "GPU frame 480x272 of 480x272").
 *
 * And a recording that starts after the change holds two of the larger frames,
 * its smallest room (diatom/src/rec.c), not two of the size at the start.
 *
 * Diatom's own files, with a core made here, a port that only notes what it
 * is asked and no encoder. Plain C, no device. The picture itself, on a real OpenGL
 * ES: make check-gpu-upright. */
#include <stdio.h>
#include <string.h>

#include "diatom.h"
#include "autorate.h"
#include "fdsdisk.h"
#include "../diatom/src/rec.c"   /* its ring, and what it dropped */

static int failures;
#define CHECK(c, ...) do { printf(c ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); \
	if (!(c)) failures++; } while (0)

/* The port: its area, and how often it was made, sized and taken down */
static int area_w, area_h, begun, sized, ended;
static bool refuse;
bool diatom_port_gpu_begin(const diatom_gpu_spec *spec)
{
	area_w = spec->max_w;
	area_h = spec->max_h;
	begun++;
	return true;
}
bool diatom_port_gpu_resize(int max_w, int max_h)
{
	sized++;
	if (refuse) return false;
	area_w = max_w;
	area_h = max_h;
	return true;
}
void diatom_port_gpu_end(void) { ended++; area_w = area_h = 0; }
uintptr_t diatom_port_gpu_target(void) { return 1; }
void *diatom_port_gpu_proc(const char *sym) { (void)sym; return NULL; }

/* Vulkan as a port with it answers: ready, and its first images shown */
static bool vulkan;
bool diatom_vk_offered(const diatom_port_caps *caps) { (void)caps; return vulkan; }
bool diatom_vk_ready(const diatom_port_caps *caps) { (void)caps; return vulkan; }
bool diatom_vk_negotiation(const void *iface) { (void)iface; return vulkan; }
bool diatom_vk_images(const struct diatom_vk_images *in) { (void)in; return vulkan; }
bool diatom_vk_start(const diatom_gpu_spec *spec) { return diatom_port_gpu_begin(spec); }
void diatom_vk_frame(void) {}
void diatom_vk_idle(void) {}
void diatom_vk_end(void) {}
bool diatom_vk_shown(void) { return vulkan; }
const void *diatom_vk_interface(void) { return NULL; }

/* The rest of Diatom, which these calls do not reach */
diatom_rate *autorate_shared(void) { return NULL; }
void diatom_audio_hold_waits(bool hold) { (void)hold; }
void diatom_cheevos_note_map(const void *map) { (void)map; }
void diatom_cheevos_note_support(bool supported) { (void)supported; }
bool diatom_fast_forwarding(void) { return false; }
void rw_input(int16_t v) { (void)v; }
bool rw_replaying(void) { return false; }
int16_t rw_replay_input(void) { return 0; }
bool diatom_fdsdisk_parse(const char *text, fdsdisk_msg *out) { (void)text; (void)out; return false; }
const char *diatom_fdsdisk_word(fdsdisk_what what) { (void)what; return ""; }
bool diatom_mic_interface(struct retro_microphone_interface *mi) { (void)mi; return false; }
size_t diatom_on_audio_batch_store(const int16_t *data, size_t frames) { (void)data; return frames; }
void diatom_on_video(const void *data, unsigned w, unsigned h, size_t pitch) { (void)data; (void)w; (void)h; (void)pitch; }
void diatom_options_bind(const void *owner) { (void)owner; }
void diatom_options_define(const struct retro_core_option_definition *defs) { (void)defs; }
void diatom_options_define_intl(const struct retro_core_options_intl *in) { (void)in; }
void diatom_options_define_v2(const struct retro_core_options_v2 *v2) { (void)v2; }
void diatom_options_define_v2_intl(const struct retro_core_options_v2 *us, const struct retro_core_options_v2 *local)
{ (void)us; (void)local; }
void diatom_options_define_vars(const struct retro_variable *vars) { (void)vars; }
void diatom_options_display(const struct retro_core_option_display *d) { (void)d; }
const char *diatom_options_get(const char *key) { (void)key; return NULL; }
void diatom_options_on_display(retro_core_options_update_display_callback_t fn) { (void)fn; }
bool diatom_options_take_update(void) { return false; }
bool diatom_port_input_axes(int16_t axes[4]) { (void)axes; return false; }
bool diatom_port_input_lstick(int16_t *x, int16_t *y) { (void)x; (void)y; return false; }
void diatom_port_input_menu(uint32_t also, bool held) { (void)also; (void)held; }
uint64_t diatom_port_input_menu_up(void) { return 0; }
void diatom_port_input_poll(void) {}
uint32_t diatom_port_input_pressed(void) { return 0; }
uint32_t diatom_port_input_state(void) { return 0; }
bool diatom_port_input_sticks_pushed(void) { return false; }
void diatom_port_log(diatom_log_level lvl, const char *msg) { (void)lvl; (void)msg; }
uint64_t diatom_port_now_us(void) { return 0; }
char **pc_environ(void) { return calloc(1, sizeof(char *)); }
bool diatom_port_rumble(uint16_t strong, uint16_t weak, float scale) { (void)strong; (void)weak; (void)scale; return false; }
bool diatom_port_usb(diatom_usb *u) { (void)u; return false; }
void diatom_proto_send(const char *fmt, ...) { (void)fmt; }

/* The core: 480x272 a step of its resolution, as a PSP's */
static retro_environment_t env;
static int  step = 1, resets;
static int  then_w, then_h;     /* the area as the call was answered, inside the core's frame */
static bool answer;
static unsigned say;            /* what the next frame calls: 0, SET_SYSTEM_AV_INFO or SET_GEOMETRY */

static void core_av(struct retro_system_av_info *av)
{
	memset(av, 0, sizeof *av);
	av->geometry.base_width = av->geometry.max_width = 480 * (unsigned)step;
	av->geometry.base_height = av->geometry.max_height = 272 * (unsigned)step;
	av->geometry.aspect_ratio = 480.0f / 272.0f;
	av->timing.fps = 59.94;
	av->timing.sample_rate = 44100;
}
static void core_run(void)
{
	struct retro_system_av_info av;

	if (!say) return;
	core_av(&av);
	answer = say == RETRO_ENVIRONMENT_SET_GEOMETRY ? env(say, &av.geometry) : env(say, &av);
	then_w = area_w;
	then_h = area_h;
	say = 0;
}
static void core_env(retro_environment_t cb) { env = cb; }
static void core_video(retro_video_refresh_t cb) { (void)cb; }
static void core_sample(retro_audio_sample_t cb) { (void)cb; }
static void core_batch(retro_audio_sample_batch_t cb) { (void)cb; }
static void core_poll(retro_input_poll_t cb) { (void)cb; }
static void core_input(retro_input_state_t cb) { (void)cb; }
static void core_unload(void) {}
static void core_reset_context(void) { resets++; }

static diatom_port_caps caps = { .gpu = true };
static diatom_policy policy;
static diatom_core core;

/* A game loaded and started: on the GPU with that context, or drawn by the
 * CPU (RETRO_HW_CONTEXT_NONE) */
static void start(enum retro_hw_context_type type)
{
	struct retro_hw_render_callback cb = { .context_type = type, .version_major = 3, .depth = true,
	                                       .context_reset = core_reset_context };

	core = (diatom_core){ .initialized = true, .game_loaded = true, .get_system_av_info = core_av,
	                      .unload_game = core_unload, .run = core_run, .set_environment = core_env,
	                      .set_video_refresh = core_video, .set_audio_sample = core_sample,
	                      .set_audio_sample_batch = core_batch, .set_input_poll = core_poll,
	                      .set_input_state = core_input };
	vulkan = type == RETRO_HW_CONTEXT_VULKAN;
	step = 1;
	begun = sized = ended = resets = 0;
	area_w = area_h = 0;
	diatom_hw_load_begin();
	diatom_env_bind(&core, &policy, &caps);
	if (type != RETRO_HW_CONTEXT_NONE && !env(RETRO_ENVIRONMENT_SET_HW_RENDER, &cb))
		CHECK(false, "the made-up core gets its context");
	/* A size said while the game still loads is the start's to take */
	step = 2;
	say = RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO;
	core_run();
	CHECK(answer && !sized, "  said while the game loads: nothing to size yet");
	step = 1;
	if (!diatom_hw_start(&core)) CHECK(false, "the made-up core's game starts");
}
static void frame(int to, unsigned call)
{
	step = to;
	say = call;
	core.run();
}
static void stop(void)
{
	diatom_hw_unload();
	diatom_hw_end();
}

/* No encoder takes them, so the ring keeps what it has room for */
static void recorded(void)
{
	const rec_spec s = { .bin = "build-native/no-encoder", .base = "build-native/no-recording", .rate = 44100, .fps = 60,
	                     .aspect = 16.0 / 9, .w = 1920, .h = 1088, .max_w = 480, .max_h = 272,
	                     .fmt = DIATOM_PIX_XRGB8888 };
	uint32_t *px = calloc((size_t)s.w * (size_t)s.h, sizeof *px);

	if (px && rec_start(&s)) {
		rec_turn(px, s.w, s.h, (size_t)s.w * 4, s.fmt, 735);
		rec_turn(px, s.w, s.h, (size_t)s.w * 4, s.fmt, 735);
		pthread_mutex_lock(&R.mx);
		CHECK(!R.res.dropped, "  two frames of 1920x1088 wait for the encoder, %ld dropped", (long)R.res.dropped);
		pthread_mutex_unlock(&R.mx);
		rec_stop(REC_BY_HAND);
	} else CHECK(false, "  no recording started");
	free(px);
}

int main(void)
{
	printf("a core on OpenGL ES\n");
	start(RETRO_HW_CONTEXT_OPENGLES2);
	CHECK(area_w == 480 && area_h == 272 && begun == 1, "  starts with its own area, %dx%d", area_w, area_h);
	frame(2, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && then_w == 960 && then_h == 544,
	      "  from 1x to 2x: the area is %dx%d when the call is answered, wanted 960x544", then_w, then_h);
	frame(4, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && then_w == 1920 && then_h == 1088, "  to 4x: %dx%d, wanted 1920x1088", then_w, then_h);
	frame(1, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && then_w == 480 && then_h == 272 && sized == 3,
	      "  back to 1x: %dx%d, sized %d times, wanted 480x272 and 3", then_w, then_h, sized);
	CHECK(begun == 1 && !ended && resets == 1,
	      "  its context stays: made %d time(s), ended %d, the core told %d time(s)", begun, ended, resets);
	sized = 0;
	frame(1, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && !sized, "  the size it has, said again (a new frame rate), is nothing to make");
	frame(2, RETRO_ENVIRONMENT_SET_GEOMETRY);
	CHECK(answer && !sized, "  SET_GEOMETRY, a shape inside the area, leaves the area alone");
	step = 1;
	refuse = true;
	frame(3, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(!answer && then_w == 480, "  an area the port cannot make: the core hears no");
	refuse = false;
	stop();
	sized = 0;
	frame(2, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && !sized, "  after the game, nothing is sized");

	/* Its images are the core's own (port/vk_gpu.h): it hands over new ones
	 * when it makes them, and the area is theirs */
	printf("a core on Vulkan\n");
	start(RETRO_HW_CONTEXT_VULKAN);
	frame(2, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && !sized && begun == 1, "  its area stays its images'");
	stop();

	printf("a core drawn by the CPU\n");
	start(RETRO_HW_CONTEXT_NONE);
	frame(2, RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO);
	CHECK(answer && !sized && !begun, "  has no area to size");

	printf("a recording of a game that went from 1x to 4x\n");
	recorded();

	if (failures) {
		printf("core-gpu-size: %d failed\n", failures);
		return 1;
	}
	printf("core-gpu-size: ok\n");
	return 0;
}
