/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36_FAMILY_H
#define ZYPEROS_R36_FAMILY_H

/* Boards carried on the R36S card. The RK3326, RK817, drivers, chords,
 * volume steps and card layout match r36s_profile.c. The board overlays
 * set the analog channels, polarity and amplifier routing before Linux
 * reports the same keys and axes. Keep display, button and GPIO data
 * beside each board. The build tools read panel, radio, USB and card
 * fields straight from the profiles. */
#include "profile.h"
#include "try_rec.h"
#include "pwron_chips.h"
#include "r36s_levels.h"
#include "rk3326_rate.h"
#include "../i18n_ids.h"
#include "../sidelights.h"

extern const dev_default dev_coreopts_r36s[];
static const char *const r36_family_zones[] = { "soc-thermal", "gpu-thermal", NULL };

#define R36_FAMILY_PROFILE \
	.kernel = "ROCKNIX", \
	.userdata = "r36s", \
	.chords = { \
		.bright = DEV_BRIGHT_MENU_VOL, .menu_on_release = true, \
		.home_chord = true, .stick_dpad = true, \
	}, \
	.gpu_frames = true, \
	.coreopts = dev_coreopts_r36s, \
	.rate30 = RK3326_RATE30, \
	.speaker_mono = true, \
	.speaker_quiet = SPEAKER_QUIET_NOT_PROVEN, \
	.boost_vol_cells = R36S_BOOST_VOL_CELLS, \
	.stick_gains = true, \
	.usb_shared_port = true, \
	.usb_5v = "vcc_host", \
	.screen_colors = true, \
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER), \
	.one_light = true, \
	.thermal_zones = r36_family_zones, \
	/* The tree's limit. Only the R36S itself was measured at 90 C. */ \
	.throttle = DEV_THROTTLE_PX30(85), \
	.rec_systems = try_rec, \
	.lid = DEV_LID_NONE

#endif
