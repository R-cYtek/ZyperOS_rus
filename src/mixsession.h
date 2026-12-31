/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MIXSESSION_H
#define ZYPEROS_MIXSESSION_H

#include <stdbool.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

/* zystart's launcher already exists when launch.sh takes it over. The
 * launcher reserves a name before starting threads, without touching the
 * unmounted card. After the gate, only a card with the complete client set
 * enables it. The shell uses the same name even after that launcher exits.
 * Children of the first launcher inherit the reservation, too. */
#ifndef MIX_CARD_MARKER
#define MIX_CARD_MARKER "/mnt/SDCARD/ZyperOS/mix-v1"
#endif
#ifndef MIX_PCM_READY
#define MIX_PCM_READY "/dev/early.mix-pcm"
#endif

static inline const char *mix_name(void)
{
	const char *name = getenv("ZYPEROS_MIX_V1");
	if (name && *name) return name;
	name = getenv("ZYPEROS_EARLY_MIX");
	if (!name || !*name) return NULL;

	/* Read at most once per caller, never stat the card in the audio loop.
	 * The first connection follows the gate. */
	static int enabled;
	int have = __atomic_load_n(&enabled, __ATOMIC_ACQUIRE);
	if (!have) {
		struct stat st;
		have = !stat(MIX_CARD_MARKER, &st) && S_ISREG(st.st_mode) ? 1 : -1;
		__atomic_store_n(&enabled, have, __ATOMIC_RELEASE);
	}
	return have > 0 ? name : NULL;
}

/* Only launch.sh writes the two PCM configurations. No early consumer may
 * use them before both hooks are ready. /dev is new at each power-on. */
static inline bool mix_pcm_enabled(void)
{
	const char *pcm = getenv("ZYPEROS_MIX_PCM");
	if (pcm && *pcm) return true;
	return getenv("ZYPEROS_EARLY_MIX") && mix_name() && !access(MIX_PCM_READY, F_OK);
}

#endif
