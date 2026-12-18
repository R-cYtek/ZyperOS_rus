/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * make check-ingame-colors' facts: for every profile the host build links
 * (every handheld in src/device/handhelds.h and the host's own desktop),
 * whether its display has a table for Screen Colors (the profile's
 * screen_colors), one line each:
 *
 *     id 1      Screen Colors is offered
 *     id 0      it is not (the host's, and a handheld whose kernel has no
 *               gamma table, as the RG35XX SP's)
 *
 * tools/ingame-colors-check.py walks each one by its line, so no device is
 * named in its condition.
 */
#include "../src/device/profile.h"

#include <stdio.h>

int main(void)
{
	const device_profile *p;

	for (int i = 0; (p = plat_profile_at(i)); i++)
		printf("%s %d\n", p->id, p->screen_colors ? 1 : 0);
	return 0;
}
