/* The display's DRM card: the first /dev/dri/cardN with a connected
 * connector that has a mode, as SDL's KMSDRM looks for it.
 *
 * card0 is not always the display. On the RG35XX SP the GPU (Panfrost)
 * registers before the display engine (sun4i-drm), so card0 is the GPU and
 * the panel is card1; on the RK3326 handhelds the display comes first. A
 * program that opened card0 there found no connector and drew nothing:
 * Diatom's "no connected panel", every game back to the shelf.
 *
 * Header only, on libdrm, for Diatom, splash and usbdrive's panel alike. With no card that answers, card0 as before, so a
 * handheld whose card0 is its display opens the same file it always did. */
#ifndef ZYPEROS_DRMCARD_H
#define ZYPEROS_DRMCARD_H

#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define DRMCARD_MAX 8

/* A connector on `fd` connected, with at least one mode, as each of these
 * programs looks for its panel */
static inline bool drmcard_has_panel(int fd)
{
	drmModeRes *res = drmModeGetResources(fd);
	bool found = false;
	int i;

	if (!res) return false;
	for (i = 0; i < res->count_connectors && !found; i++) {
		drmModeConnector *c = drmModeGetConnector(fd, res->connectors[i]);

		found = c && c->connection == DRM_MODE_CONNECTED && c->count_modes > 0;
		drmModeFreeConnector(c);
	}
	drmModeFreeResources(res);
	return found;
}

/* The display's card opened with `flags` (its path in `path` when given),
 * or card0's open as before when no card has a connected panel */
static inline int drmcard_open(int flags, char *path, size_t n)
{
	char p[32];
	int i, fd;

	for (i = 0; i < DRMCARD_MAX; i++) {
		snprintf(p, sizeof p, "/dev/dri/card%d", i);
		if ((fd = open(p, flags)) < 0) continue;
		if (drmcard_has_panel(fd)) {
			if (path && n) snprintf(path, n, "%s", p);
			return fd;
		}
		close(fd);
	}
	if (path && n) snprintf(path, n, "%s", "/dev/dri/card0");
	return open("/dev/dri/card0", flags);
}

#endif
