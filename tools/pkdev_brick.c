/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick's hardware as portkeys drives it (tools/pkdev.h), as the
 * launcher drives it (src/device/brick.c): the codec's "digital volume" in
 * the window of the output in use, with the cut at 0 and under the mute
 * switch; the display engine's backlight through /dev/disp; and the
 * AXP2202's gauge and USB input. The numbers are src/device/brick_levels.h's,
 * which the launcher and Diatom's Brick port read too. The Smart Pro runs
 * this board's code (its backend is the Brick's). */
#include "pkdev.h"
#include "pklayer.h"
#include "pkmotor.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "audioout.h"            /* aout_level_to_raw, the launcher's */
#include "device/brick_levels.h"
#include "device/brick_motorpin.h"   /* the motor's pin, the launcher's own code */
#include "device/profile.h"
#include "speakerquiet.h"

_Static_assert(VOL_MAX == PK_VOL_MAX && BRIGHT_MAX == PK_BRIGHT_MAX,
               "brick_levels.h's scale is the launcher's (pkkeys.h)");

int pkdev_brightness_raw(int level) { return bright_ladder[level]; }

/* No file: the display engine is asked by ioctl, and the launcher always
 * leaves its rung in the database before a port */
const char *const pkdev_backlight_file = NULL;

/* Its display is fb0 (the display engine's, disp2), which every program's
 * PowerVR display context pans (dc_sunxi; tools/pkfb.h). /dev/dri/card0 is
 * the GPU alone, with no display to set (diatom/port/brick.c) */
const char *const pkdev_menu_fb = "/dev/fb0";

const bool pkdev_unknown_headphone_gain = false;

/* And no cursor window to borrow: the display engine's own layer above fb0's
 * takes the overlay, as TrimUI's system puts its notices there
 * (tools/pklayer_sunxi.c). The panel and its turn are read as portkeys
 * starts, so the Brick, the Brick Pro and the Smart Pro are one code. */
const struct pklayer_ops *const pkdev_layer = &pklayer_sunxi;

/* The motor: PH3 (GPIO 227) on the AXP2202's BLDO3 rail, by the launcher's
 * own code for it (src/device/brick_motorpin.h). For a port it is a line that
 * tools/pkmotor.h's process drives: opened here only with the rail on, which
 * is read and never written, and the pin made an output that starts low in
 * one step. The launcher sets it low again when it takes the display back
 * (motor_safe). */
static int motor_open(void)
{
	const long uv = motor_rail();
	int fd;

	if (uv <= 0) {
		fprintf(stderr, "portkeys: no rumble for the port: axp2202-bldo3 %s\n", uv < 0 ? "not found" : "off");
		return -1;
	}
	if (access(MOTOR_VALUE, F_OK) != 0) motor_put("/sys/class/gpio/export", "227");
	if (motor_put("/sys/class/gpio/gpio227/direction", "low") != 0 ||
	    (fd = open(MOTOR_VALUE, O_WRONLY | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: no rumble for the port: gpio227 would not be an output (%s)\n", strerror(errno));
		return -1;
	}
	fprintf(stderr, "portkeys: the port's rumble on PH3 (gpio227), axp2202-bldo3 at %ld uV\n", uv);
	return fd;
}

static const pkmotor_line motor_line = { motor_open };
const struct pkmotor_line *const pkdev_motor = &motor_line;

/* For an app portkeys runs it itself, on a thread of this file's. A run a
 * buzz can hold ends by itself there; a longer one is held until portkeys
 * says stop, which it does at the run's end, and the pin's own rule turns it
 * off after BM_QUIET_MS whatever happens. Only where the profile has a
 * motor. */
extern const device_profile ZYPEROS_PROFILE;

static bool motor_run_pct(int pct, int ms)
{
	const int duty = bm_duty(0xFFFF, 0xFFFF, (float)pct / 100.0f);

	if (!ZYPEROS_PROFILE.rumble || pct <= 0 || ms <= 0) return false;
	return (unsigned)ms <= BM_BUZZ_MAX_MS ? motor_buzz(duty, (unsigned)ms) : motor_hold(duty);
}

static const struct pkdev_motor_ops brick_motor = { motor_run_pct, motor_off };
const struct pkdev_motor_ops *const pkdev_app_motor = &brick_motor;

/* The FN switch, DOWN (1) on, as the launcher reads it (brick.c's
 * plat_fn_switch): read at every step, so a level set under it stays cut.
 * Only where the profile has one (its fn_switch) and its job is Mute
 * (pkdev_switch_mutes, from MENU > System > FN Switch as portkeys starts):
 * on another job the switch never cuts a port's sound. */
#define MUTE_GPIO "/sys/class/gpio/gpio243/value"
extern const device_profile ZYPEROS_PROFILE;

bool pkdev_muted(void)
{
	return ZYPEROS_PROFILE.fn_switch && pkdev_switch_mutes && pkdev_read_int(MUTE_GPIO) == 1;
}

void pkdev_volume(int mixer, int vol, bool jack, bool quiet)
{
	const bool cut = spkquiet_cut(vol, pkdev_muted(), quiet);
	const long raw = cut ? GAIN_RAW_MAX
	               : aout_level_to_raw(vol, VOL_MAX, jack ? HP_RAW_TOP : SPK_RAW_TOP,
	                                   jack ? HP_RAW_BOTTOM : SPK_RAW_BOTTOM);

	/* As brick.c's apply_volume: the gain, the headphone stage at its quiet
	 * end for the cut (the speaker switch cuts the speaker alone), the
	 * speaker's switch. Never "Headphone Switch": with it and the speaker's
	 * both off the codec stops taking samples */
	pkdev_ctl_write(mixer, GAIN_CTL, raw);
	pkdev_ctl_write(mixer, HP_CTL, cut ? HP_CTL_QUIET : 0);
	pkdev_ctl_write(mixer, SPEAKER_CTL, !cut);
}

/* sunxi_display2.h's command, not _IOWR: a plain number and four unsigned
 * longs, screen 0 first */
#define DISP_LCD_SET_BRIGHTNESS 0x102

void pkdev_brightness(int level)
{
	unsigned long a[4] = { 0, 0, 0, 0 };
	int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);

	if (fd < 0) return;
	a[1] = bright_ladder[level];
	ioctl(fd, DISP_LCD_SET_BRIGHTNESS, a);
	close(fd);
}

/* The AXP2202's, as plastron's kernel names them (its patch 0016), as the
 * launcher reads them (brick.c's plat_charge_read): the level, the USB
 * input's online for the charger. /tmp/zyperos_fake_batt stands in, as for
 * the launcher. */
#define AXP_BATTERY    "/sys/class/power_supply/axp2202-battery"
#define AXP_USB_ONLINE "/sys/class/power_supply/axp2202-usb/online"

bool pkdev_battery(int *pct, bool *charging)
{
	int v = pkdev_read_int("/tmp/zyperos_fake_batt");

	*charging = false;
	if (v >= 0) {
		*pct = v;
		return true;
	}
	if ((*pct = pkdev_read_int(AXP_BATTERY "/capacity")) < 0) return false;
	*charging = pkdev_read_int(AXP_USB_ONLINE) == 1;
	return true;
}

/* The average where the driver gives one, else the reading of the moment,
 * in uV, as the launcher reads it */
int pkdev_battery_mv(void)
{
	int uv = pkdev_read_int(AXP_BATTERY "/voltage_avg");

	if (uv == -1) uv = pkdev_read_int(AXP_BATTERY "/voltage_now");
	return uv > 0 ? uv / 1000 : 0;
}
