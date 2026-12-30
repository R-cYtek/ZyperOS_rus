/* SPDX-License-Identifier: GPL-3.0-only */
/* Whether the port could have drawn. See tools/pkdrew.h. */
#include "pkdrew.h"

#ifdef __linux__
#include <errno.h>
#include <stdio.h>
#include <sys/inotify.h>
#include <unistd.h>

bool pk_drew_watch(pk_drew *d, const char *ran, const char *dri, const char *fb)
{
	const unsigned change = IN_MOVE_SELF | IN_DELETE_SELF;
	int card, frame, error;

	d->fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (d->fd < 0) goto fail;
	/* A framebuffer, DRM, or both. A missing node is normal. A watch
	 * refused on either one leaves the whole observation incomplete. */
	card = inotify_add_watch(d->fd, dri, IN_OPEN | IN_ONLYDIR | change);
	if (card < 0 && errno != ENOENT) goto fail;
	frame = inotify_add_watch(d->fd, fb, IN_OPEN | change);
	if (frame < 0 && (errno != ENOENT || card < 0)) goto fail;
	/* Last: no start can be seen before all the graphics watches are up. */
	d->record = inotify_add_watch(d->fd, ran, IN_CLOSE | change);
	if (d->record >= 0) return true;
fail:
	error = errno;
	if (d->fd >= 0) close(d->fd);
	d->fd = -1;
	errno = error;
	return false;
}

/* launch.sh closes the record read-only before starting the script and
 * after writing it once the script has ended. Unlike two identical events
 * these cannot coalesce. One portkeys spans a Vulkan to OpenGL restart. */
static bool last_empty(const pk_drew *d)
{
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	bool running = false, opened = false, empty = false;

	for (;;) {
		ssize_t n = read(d->fd, buf, sizeof buf);

		if (n < 0) {
			if (errno == EAGAIN) return !running && empty;
			perror("portkeys: reading graphics events");
			return false;
		}
		if (!n) return false;
		for (ssize_t i = 0; i < n; ) {
			const struct inotify_event *e = (const struct inotify_event *)(buf + i);

			i += sizeof *e + e->len;
			if (e->wd == d->record && e->mask == IN_CLOSE_NOWRITE && !running) {
				running = true;
				opened = false;
			} else if (e->wd == d->record && e->mask == IN_CLOSE_WRITE && running) {
				empty = !opened;
				running = false;
			} else if (e->mask & IN_OPEN) {
				if (running && !(e->mask & IN_ISDIR)) opened = true;
			} else {
				/* Overflow, a lost watch or an incomplete pair. */
				return false;
			}
		}
	}
}

bool pk_drew_empty(pk_drew *d)
{
	bool empty;

	if (d->fd < 0) return false;
	empty = last_empty(d);
	close(d->fd);
	d->fd = -1;
	return empty;
}
#else
/* The Mac's headless portkeys loop has no Linux device events. */
bool pk_drew_empty(pk_drew *d) { (void)d; return false; }
#endif
