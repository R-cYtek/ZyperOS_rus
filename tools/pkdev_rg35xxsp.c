/* SPDX-License-Identifier: GPL-3.0-only */
/* The H700 shares the DRM path with the other portkeys DRM backends.
 * Its own H616 codec, PWM ladder and AXP717 supply are the launcher's. */
#include "pkdev.h"

#include <stdio.h>

#include "audioout.h"
#include "charging_rule.h"
#include "device/rg35xxsp_levels.h"

#define BACKLIGHT "/sys/class/backlight/backlight/brightness"
#define BATTERY "/sys/class/power_supply/battery"

static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
_Static_assert(sizeof ladder / sizeof ladder[0] == PK_BRIGHT_MAX + 1,
               "portkeys and the launcher use the same brightness rungs");

int pkdev_brightness_raw(int level) { return ladder[level]; }
const char *const pkdev_backlight_file = BACKLIGHT;
const char *const pkdev_menu_fb = NULL;

const bool pkdev_unknown_headphone_gain = false;
const struct pklayer_ops *const pkdev_layer = NULL;
const struct pkmotor_line *const pkdev_motor = NULL;
const struct pkdev_motor_ops *const pkdev_app_motor = NULL;

/* No FN switch on the H700 handhelds: nothing cuts the sound */
bool pkdev_muted(void) { return false; }

void pkdev_volume(int mixer, int vol, bool jack, bool quiet)
{
	/* The launcher's windows, the headphones' with a plug in the jack, and
	 * its separate USB DAC level over a port. The speaker is cut while a TV
	 * plays the sound, a DAC's level never is. */
	const long dac = vol == 0 || quiet ? 0 : RG35XXSP_GAIN_RAW_MAX -
	                 aout_level_to_raw(vol, PK_VOL_MAX, jack ? RG35XXSP_HP_ATT_TOP : RG35XXSP_SPK_ATT_TOP,
	                                   jack ? RG35XXSP_HP_ATT_BOTTOM : RG35XXSP_SPK_ATT_BOTTOM);
	const long usb = vol == 0 ? 0 : RG35XXSP_USB_RAW_MAX -
	                 aout_level_to_raw(vol, PK_VOL_MAX, RG35XXSP_USB_ATT_TOP, RG35XXSP_USB_ATT_BOTTOM);

	pkdev_ctl_write(mixer, RG35XXSP_GAIN_CTL, dac);
	pkdev_ctl_write(mixer, RG35XXSP_USB_CTL, usb);
}

void pkdev_brightness(int level)
{
	FILE *file = fopen(BACKLIGHT, "w");
	if (!file) {
		perror("portkeys: H700 PWM brightness");
		return;
	}
	fprintf(file, "%d\n", ladder[level]);
	if (fclose(file) != 0) perror("portkeys: H700 PWM brightness");
}

bool pkdev_battery(int *pct, bool *charging)
{
	*charging = false;
	int value = pkdev_read_int("/tmp/zyperos_fake_batt");
	if (value >= 0 && value <= 100) {
		*pct = value;
		return true;
	}

	value = pkdev_read_int(BATTERY "/capacity");
	if (value < 0 || value > 100) return false;
	*pct = value;
	const int online = pkdev_read_int(RG35XXSP_CHARGER_ONLINE);
	char status[32] = "";
	if (online != 0 && online != 1) {
		FILE *file = fopen(BATTERY "/status", "r");
		if (file) {
			if (!fgets(status, sizeof status, file)) status[0] = 0;
			fclose(file);
		}
	}
	*charging = charging_from(online, status);
	return true;
}

int pkdev_battery_mv(void)
{
	const int uv = pkdev_read_int(BATTERY "/voltage_now");
	return uv > 0 ? uv / 1000 : 0;
}
