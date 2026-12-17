/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * make check-pmdevice's facts: for every handheld (src/device/handhelds.h),
 * what its profile says PortMaster must be told, one line each:
 *
 *     id|image|name|width|height|sticks
 *
 * its id, the image that runs it (its own, or the one that carries it), its
 * name, its screen as a port draws on it (the panel as it scans, turned:
 * the Smart Pro's 720 x 1280 is 1280 x 720) and how many sticks its input
 * table has. tools/pmdevice-check.py holds PortMaster's files to these.
 */
#include "../src/device/profile.h"
#include "../src/device/handhelds.h"

#include <stdio.h>
#include <string.h>

/* Each handheld's image (src/device/handhelds.h, ZY_CARRIED_BY_*) */
static struct { const char *id, *image; } g_img[32];
static int g_imgs;
static const char *g_image;

static void add(const char *id, const char *image)
{
	if (g_imgs < (int)(sizeof g_img / sizeof g_img[0])) {
		g_img[g_imgs].id = id;
		g_img[g_imgs++].image = image;
	}
}
static void carried(const char *id) { add(id, g_image); }
#define CAR(id) carried(#id);
#define IMG(img) g_image = #img; add(#img, #img); ZY_CARRIED_BY_##img(CAR)

static const char *image_of(const char *id)
{
	for (int i = 0; i < g_imgs; i++)
		if (!strcmp(g_img[i].id, id)) return g_img[i].image;
	return NULL;
}

int main(void)
{
	const device_profile *p;
	int bad = 0;

	ZY_IMAGES(IMG)
	for (int i = 0; (p = plat_profile_at(i)); i++) {
		const char *image = image_of(p->id);
		int w = p->screen.panel_w, h = p->screen.panel_h, sticks = 0;

		if (!image) continue;   /* the host's own desktop: no handheld */
		if (p->screen.turn == 90 || p->screen.turn == 270) {
			w = p->screen.panel_h;
			h = p->screen.panel_w;
		}
		for (int s = 0; s < DEV_STICKS; s++)
			if (p->input.stick[s].present) sticks++;
		if (!p->name || strchr(p->name, '|')) {
			fprintf(stderr, "pmdevice-facts: %s has no name to print\n", p->id);
			bad = 1;
			continue;
		}
		printf("%s|%s|%s|%d|%d|%d\n", p->id, image, p->name, w, h, sticks);
	}
	return bad;
}
