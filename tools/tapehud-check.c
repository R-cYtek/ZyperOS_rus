/* SPDX-License-Identifier: GPL-3.0-only */
/* English, VHS off: say_plain uses the small HUD in the physical panel
 * coordinates. This is independent of the size of the game frame. */
#include "../src/hud.h"
#include "../src/canvasfit.h"
#include "../src/device/profile.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
#define PANEL(id) &device_profile_##id,
	static const device_profile *const panels[] = { ZY_HANDHELDS(PANEL) };
#undef PANEL
	static const char *const lines[] = {
		"Last time on... \xc2\xb7 Any button skips", "Press any button > \xc2\xb7 Abcdefghijklmnopqrstuvwx"
	};
	static uint32_t pixels[1024 * 128];
	hud_style st = hud_default;

	st.corner = HUD_TOP_RIGHT;
	st.size = HUD_SMALL;
	for (unsigned d = 0; d < sizeof panels / sizeof *panels; d++) {
		const device_profile *p = panels[d];
		const bool rotate = p->screen.turn == 90 || p->screen.turn == 270;
		const int sw = rotate ? p->screen.panel_h : p->screen.panel_w;
		const int sh = rotate ? p->screen.panel_w : p->screen.panel_h;
		const float scale = canvasfit_surface_scale(sw, sh, p->screen.active_h_mm);

		for (int k = 0; k < 2; k++) {
			int w, h, x, y;
			hud_size(lines[k], scale, &st, &w, &h);
			hud_place(&st, scale, w, h, sw, sh, &x, &y);
			if (w <= 0 || h <= 0 || w > 1024 || h > 128 || x < 0 || y < 0 || x + w > sw || y + h > sh) {
				fprintf(stderr, "%s, plain recap outside the HUD: %s\n", p->id, lines[k]);
				return 1;
			}
			hud_render(pixels, w, h, w, scale, lines[k], &st, NULL, false);
		}
	}
	return 0;
}
