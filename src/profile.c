/* SPDX-License-Identifier: GPL-3.0-only */
/* Which device profile is in force (src/device/profile.h). The build names
 * its own: mk/cross.mk the device it builds for (ZYPEROS_PROFILE is
 * device_profile_pixel2 or device_profile_brick), mk/native.mk the host's
 * desktop, with every profile linked (ZYPEROS_PROFILES_ALL) so --device can
 * wear any of them. A device build also links the profiles of the handhelds
 * its image carries (ZYPEROS_IMAGE_CARRIES: the R36S's the R36S Plus's), and
 * the boot's line names which one this is (plat_profile_boot). Plain C, no
 * SDL: the checks link it as it is. */
#include "device/profile.h"
#include "inmodel.h"

#include <dirent.h>
#include <sched.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef ZYPEROS_PROFILE
#error "ZYPEROS_PROFILE names the build's device profile (mk/cross.mk, mk/native.mk)"
#endif

/* The host build links every handheld's, in config/handhelds' order
 * (src/device/handhelds.h), then the host's own */
#define ZY_LINKED(id) &device_profile_##id,
static const device_profile *const linked[] = {
#ifdef ZYPEROS_PROFILES_ALL
	ZY_HANDHELDS(ZY_LINKED) &device_profile_desktop,
#else
	&ZYPEROS_PROFILE,
#ifdef ZYPEROS_IMAGE_CARRIES
	ZYPEROS_IMAGE_CARRIES(ZY_LINKED)
#endif
#endif
};

static const device_profile *active = &ZYPEROS_PROFILE;

const device_profile *plat_profile(void) { return active; }

bool plat_profile_select(const char *id)
{
	size_t i;

	for (i = 0; id && i < sizeof linked / sizeof linked[0]; i++)
		if (!strcmp(linked[i]->id, id)) {
			active = linked[i];
			return true;
		}
	return false;
}

/* The handheld the boot named: "zyperos.handheld=ID", a word of the kernel's
 * line. One image runs more than one handheld where the boards differ by the
 * panel alone (the R36S and the R36S Plus), and the board's boot settings
 * know which (board/r36s/boot-prelude.cmd: zy_panel=plus names r36splus), so
 * the launcher wears that profile before anything is laid out (src/main.c,
 * before canvas_init). Not a guess from the screen's size: a panel the boot
 * drives at another mode, or a new board with the same panel, would pass for
 * another handheld. No word, or a word for no linked profile: the build's own
 * stays (and the line says which, in the log). */
static const char *handheld_word(const char *line)
{
	static const char key[] = "zyperos.handheld=";
	const char *at;

	if (!line) return NULL;
	for (at = strstr(line, key); at; at = strstr(at + 1, key)) {
		const char *id = at + sizeof key - 1;
		if ((at == line || at[-1] == ' ' || at[-1] == '\t') && strcspn(id, " \t\r\n")) return id;
	}
	return NULL;
}

bool plat_profile_from_cmdline(const char *line)
{
	const char *at = handheld_word(line);
	char id[32];
	size_t n;

	if (!at) return false;
	n = strcspn(at, " \t\r\n");
	if (!n || n >= sizeof id) return false;
	memcpy(id, at, n);
	id[n] = 0;
	if (plat_profile_select(id)) {
		fprintf(stderr, "profile: %s, as the boot names it\n", id);
		return true;
	}
	fprintf(stderr, "profile: the boot names \"%s\", which this build has no profile for; %s\n", id, active->id);
	return false;
}

bool plat_profile_boot(void)
{
	const char *path = getenv("ZYPEROS_CMDLINE_FILE");
	char line[4096];
	FILE *f = fopen(path ? path : "/proc/cmdline", "r");
	if (f) {
		bool named = fgets(line, sizeof line, f) && handheld_word(line);
		fclose(f);
		if (named) return plat_profile_from_cmdline(line);
	}

	/* System updates leave the boot script on the card. An older script
	 * still applies the board overlay. Read its exact DT model here so the
	 * early launcher and portkeys make the same choice before the shell. */
	path = getenv("ZYPEROS_MODEL_FILE");
	f = fopen(path ? path : "/proc/device-tree/model", "r");
	if (!f) return false;
	if (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		for (size_t i = 0; i < sizeof linked / sizeof linked[0]; i++) {
			const char *const *names = linked[i]->board_models;
			for (; names && *names; names++) {
				if (strcmp(*names, line)) continue;
				active = linked[i];
				fclose(f);
				return true;
			}
		}
	}
	fclose(f);
	return false;
}

bool plat_profile_panel(int w, int h)
{
	const device_profile *t = active->panel_twin;

	if (w <= 0 || h <= 0) return false;
	if (active->screen.panel_w == w && active->screen.panel_h == h) return false;
	while (t && (t->screen.panel_w != w || t->screen.panel_h != h)) t = t->panel_twin;
	if (!t) return false;
	fprintf(stderr, "profile: %s's panel is %dx%d, not %dx%d: its board's screen\n", t->id, w, h,
	        active->screen.panel_w, active->screen.panel_h);
	active = t;
	return true;
}

const device_profile *plat_profile_at(int i)
{
	return i >= 0 && (size_t)i < sizeof linked / sizeof linked[0] ? linked[i] : NULL;
}

void plat_profile_ids(char *out, size_t n)
{
	size_t i, at = 0;

	if (!n) return;
	out[0] = 0;
	for (i = 0; i < sizeof linked / sizeof linked[0] && at < n; i++) {
		int w = snprintf(out + at, n - at, "%s%s", i ? ", " : "", linked[i]->id);

		if (w < 0) break;
		at += (size_t)w;
	}
}

bool plat_has_bluetooth(void)
{
	DIR *dir;
	struct dirent *d;
	bool present = false;

	if (active->bluetooth) return true;
	if (!active->usb_bluetooth || !getenv("ZYPEROS_USB_BT") || !(dir = opendir("/sys/class/bluetooth"))) return false;
	while ((d = readdir(dir))) {
		/* Connections appear here too, as hciN:handle. Only count controllers. */
		if (!strncmp(d->d_name, "hci", 3) && d->d_name[3] &&
		    !d->d_name[3 + strspn(d->d_name + 3, "0123456789")]) {
			present = true;
			break;
		}
	}
	closedir(dir);
	return present;
}
bool plat_tile_switches_wifi(void)   { return active->tile_switches.wifi; }
bool plat_tile_switches_bt(void)     { return active->tile_switches.bluetooth; }
bool plat_gpu_shaders(void)          { return active->gpu_shaders; }
bool plat_gpu_frames(void)           { return active->gpu_frames; }
bool plat_speaker_mono(void)         { return active->speaker_mono; }
const char *plat_video_big(void)     { return active->video_big; }
/* The numbers of a devfreq file: how many, the highest of them in *most */
static int devfreq_hz(const char *dir, const char *file, long *most)
{
	char path[256], line[256] = "", *at = line, *end;
	int n = 0;
	long hz;
	FILE *f;

	*most = 0;
	snprintf(path, sizeof path, "%s/%s", dir, file);
	if (!(f = fopen(path, "re"))) return 0;
	if (!fgets(line, sizeof line, f)) line[0] = '\0';
	fclose(f);
	for (; (hz = strtol(at, &end, 10)) > 0 && end != at; at = end, n++)
		if (hz > *most) *most = hz;
	return n;
}
bool dev_plays_video(const device_profile *p, char *why, size_t n)
{
	const char *dir = p->video_memory.devfreq;
	const long want = p->video_memory.hz;
	long now = 0;
	int steps;

	snprintf(why, n, "%s", "");
	if (!p->video || !p->video->codec) return false;
	if (!dir && !want) return true;
	if (!dir || want <= 0) {
		snprintf(why, n, "video: off, its profile names half of the memory it was measured with");
		return false;
	}
	/* With one step the memory is where the boot left it, and at that step
	 * only when init's one write moved it there: what it runs at counts, not
	 * what is on the list. Among several the rate goes up and down with the
	 * work, so there it is the highest */
	steps = devfreq_hz(dir, "available_frequencies", &now);
	if (steps == 1) devfreq_hz(dir, "cur_freq", &now);
	if (now >= want) return true;
	if (now > 0)
		snprintf(why, n, "video: off, memory %ld MHz, measured at %ld", now / 1000000, want / 1000000);
	else
		snprintf(why, n, "video: off, the kernel tells no memory clock, measured at %ld MHz", want / 1000000);
	return false;
}
bool plat_plays_video(void)
{
	static char said[96];
	char why[sizeof said];
	const bool plays = dev_plays_video(active, why, sizeof why);

	if (why[0] && strcmp(why, said)) fprintf(stderr, "%s\n", why);
	snprintf(said, sizeof said, "%s", why);
	return plays;
}
appneeds plat_app_needs(void)
{
	return appneeds_of((const bool[APPNEEDS]){
		[APPNEEDS_STICK] = active->input.stick[DEV_STICK_L].present || active->input.stick[DEV_STICK_R].present,
		[APPNEEDS_VIDEO] = plat_plays_video(),
	});
}
int plat_boost_vol_cells(void)       { return active->boost_vol_cells; }
bool plat_has_fn_switch(void)        { return active->fn_switch; }
int plat_fn_switch_job(void)         { return active->fn_switch_job; }
/* A motor the device layer found on the built-in joypad (profile.h) */
static bool motor_found;
void plat_motor_found(bool on)      { motor_found = on; }
bool plat_has_rumble(void)           { return active->rumble || motor_found; }
bool plat_brightness_on_volume(void) { return active->chords.bright == DEV_BRIGHT_MENU_VOL; }
bool plat_battery_lights(void)       { return active->chords.battery_chord; }
unsigned plat_side_light_parts(void) { return active->side_lights; }
bool plat_rgb_lights(void)           { return active->side_lights && active->rgb_lights; }
bool plat_one_light(void)            { return active->side_lights && active->one_light; }
const dev_light_zone *plat_light_zones(void) { return plat_rgb_lights() ? active->light_zones : NULL; }
bool plat_player2(void)              { return active->player2; }
bool plat_link_wifi(void)            { return active->link_wifi; }
bool plat_link_cable(void)           { return active->link_cable; }
bool plat_screen_colors_here(void)   { return active->screen_colors; }
int plat_card_slots(void)            { return active->card_slots; }
const char *plat_slot2_name(void)    { return active->slot2_name ? active->slot2_name : ""; }
bool plat_night_here(void)           { return active->screen_colors; }

/* The image's "has" line (/etc/zyperos/system, written by plastron at the
 * image's build: "has usbdrive hostapd"): 1 when it names `part`, 0 when it
 * does not, -1 where the file has no such line (an image from before it).
 * ZYPEROS_SYSTEM_FILE names another file in its place: the checks' own, and
 * on a handheld the one the card's launch.sh writes at a start whose kernel
 * holds no app's box, which is the image's without `apps` and `store`
 * (sd/zyperos/launch.sh, apps_ask).
 *
 * Read once and kept. The file is the image's own, on a root that is read
 * only, or the one launch.sh wrote before it started the launcher, and the
 * name in the environment is set by then too: neither changes while a launcher
 * runs, and the home asks in every pass of its loop. So the line is kept with
 * the file's name; another name reads again, and plat_system_forget() is for
 * whoever does change the file under a running process (the checks). Asked
 * from the scan's thread too, hence the lock, and no strtok. The lock is a
 * flag and a yield, not a mutex: every tool and check that links this file
 * then links as before, and it is held for a read of the file once and for a
 * few compares after. */
static char g_sys_busy;
static void sys_lock(void)   { while (__atomic_test_and_set(&g_sys_busy, __ATOMIC_ACQUIRE)) sched_yield(); }
static void sys_unlock(void) { __atomic_clear(&g_sys_busy, __ATOMIC_RELEASE); }
static char g_sys_path[512];     /* the file the kept answer is of */
static char g_sys_has[256];      /* its has line's words, a space between */
static int  g_sys_state;         /* 0 not read, 1 a has line kept, -1 no file or no such line */
static unsigned g_sys_reads;     /* how many times the file was opened */

static void system_read(const char *path)
{
	char line[256];
	FILE *f = fopen(path, "r");

	g_sys_reads++;
	g_sys_state = -1;
	g_sys_has[0] = 0;
	/* A name too long to keep is read at every ask */
	if (snprintf(g_sys_path, sizeof g_sys_path, "%s", path) >= (int)sizeof g_sys_path) g_sys_path[0] = 0;
	if (!f) return;
	while (g_sys_state < 0 && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strncmp(line, "has", 3) || (line[3] && line[3] != ' ')) continue;
		g_sys_state = 1;
		snprintf(g_sys_has, sizeof g_sys_has, "%s", line + 3);
	}
	fclose(f);
}

static int system_has_line(const char *part)
{
	const char *path = getenv("ZYPEROS_SYSTEM_FILE");
	size_t n = strlen(part);
	int said = -1;

	if (!path) path = "/etc/zyperos/system";
	sys_lock();
	if (!g_sys_state || !g_sys_path[0] || strcmp(path, g_sys_path)) system_read(path);
	if (g_sys_state > 0) {
		const char *w = g_sys_has;

		said = 0;
		while (*w && !said) {
			size_t len;

			while (*w == ' ') w++;
			len = strcspn(w, " ");
			if (len == n && !strncmp(w, part, n)) said = 1;
			w += len;
		}
	}
	sys_unlock();
	return said;
}

void plat_system_forget(void)
{
	sys_lock();
	g_sys_state = 0;
	sys_unlock();
}

unsigned plat_system_reads(void)
{
	unsigned n;

	sys_lock();
	n = g_sys_reads;
	sys_unlock();
	return n;
}

bool plat_system_has(const char *part)
{
	static const struct { const char *part, *path; } parts[] = {
		{ "usbdrive", "/usr/sbin/usbdrive" },
		{ "hostapd",  "/usr/sbin/hostapd" },
	};
	size_t i;
	int said;

	if (!part || !*part) return false;
	if ((said = system_has_line(part)) >= 0) return said == 1;
	/* An image from before its has line: the program's file, as then */
	for (i = 0; i < sizeof parts / sizeof parts[0]; i++)
		if (!strcmp(parts[i].part, part)) return access(parts[i].path, X_OK) == 0;
	return false;
}

dev_chords dev_chords_fn_volume(dev_chords base)
{
	base.bright = DEV_BRIGHT_MENU_VOL;
	base.menu_on_release = true;
	base.home_chord = true;
	return base;
}

const td_model *dev_tutorial_model(const device_profile *p, const dev_chords *c)
{
	if (p->model_borrowed) return c->bright == DEV_BRIGHT_MENU_VOL ? p->model : NULL;
	return p->model;
}

const dev_button *dev_button_of(const device_profile *p, in_button b)
{
	int i;

	for (i = 0; p && i < p->n_buttons; i++)
		if (p->buttons[i].id == b) return &p->buttons[i];
	return NULL;
}

bool dev_button_place(const device_profile *p, in_button b, td_face *face, float *x, float *z)
{
	const td_part *part;

	/* The key of the handheld each button is, the input model's */
	if (!p || !p->model || !in_info_of(b)) return false;
	part = td_part_of(p->model, in_info_of(b)->key);
	if (!part) return false;
	*face = part->face;
	*x = part->x;
	*z = part->z;
	return true;
}
