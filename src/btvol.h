/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BTVOL_H
#define ZYPEROS_BTVOL_H
#include <stdbool.h>
#include <string.h>

typedef enum { BTV_KEEP, BTV_SOFTWARE, BTV_NATIVE } btvol_mode;

/* Both controls belong to one BlueALSA Volume property. One owner writes
 * them together. A negative level leaves the current gain alone. */
typedef struct {
	int        level;
	btvol_mode mode;
	unsigned   mute;
} btvol_target;

/* The optional third line of usb-bt's sink record. Older USB images
 * supply only a PCM name and a sequence, so use BlueALSA's own gain. */
static inline btvol_mode btvol_route(bool usb, const char *capability)
{
	if (!usb) return BTV_KEEP;
	return capability && !strcmp(capability, "native\n") ? BTV_NATIVE : BTV_SOFTWARE;
}

/* Set the selected A2DP stream's master level, 0..127. USB BlueALSA
 * exposes a per-stream selector. Leave older UART stacks and ports on
 * the mode already configured for their device. The sink is the PCM name
 * launch.sh publishes, bt_AA_BB_CC_DD_EE_FF
 * (bt_pcm_name in bt-alsa.sh), from which the address is read back. False
 * when there is no such control: not connected, or not a headset name.
 *
 * One mixer open per call, so it is for changes, not for every frame. */
bool btvol_apply(const char *sink, btvol_target target);
bool btvol_set(const char *sink, int level, bool mute);

#endif
