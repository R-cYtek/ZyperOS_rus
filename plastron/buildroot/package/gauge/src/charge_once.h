/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef GAUGE_CHARGE_ONCE_H
#define GAUGE_CHARGE_ONCE_H

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

/* A power_supply change, not a battery status. Keep the unplug itself even
 * if the next message in the socket is already the next plug. Only the
 * board's own charger counts. The kernel terminates each field with NUL. */
static unsigned long long charge_unplug(const char *buf, size_t len, const char *online)
{
	const char *end = buf + len, *slash = strrchr(online, '/'), *name = slash;
	unsigned long long seq = 0;
	int supply = 0, match = 0, offline = 0;

	if (!slash || strcmp(slash, "/online")) return 0;
	while (name > online && name[-1] != '/') name--;
	if (name == slash) return 0;
	while (buf < end) {
		const char *next = memchr(buf, 0, (size_t)(end - buf));

		if (!next) return 0;
		if (!strcmp(buf, "SUBSYSTEM=power_supply")) supply = 1;
		if (!strcmp(buf, "POWER_SUPPLY_ONLINE=0")) offline = 1;
		if (!strncmp(buf, "POWER_SUPPLY_NAME=", 18)) {
			size_t n = (size_t)(slash - name);

			match = strlen(buf + 18) == n && !memcmp(buf + 18, name, n);
		}
		if (!strncmp(buf, "SEQNUM=", 7)) {
			char *tail;

			if (buf[7] < '0' || buf[7] > '9') return 0;
			errno = 0;
			seq = strtoull(buf + 7, &tail, 10);
			if (errno || *tail) return 0;
		}
		buf = next + 1;
	}
	return supply && match && offline ? seq : 0;
}

/* Both supported drivers set start to end minus two on an end write.
 * No voltage, current or charge-enable control belongs here. */
static int charge_restore(const char *flag, const char *lock, const char *status,
                          const char *online, unsigned long long unplug)
{
	const char *slash = strrchr(status, '/');
	char path[256], pending[512], text[32];
	unsigned long long since;
	int guard, limit, fd, result = 0;
	FILE *f;

	/* Only the open under the shared lock decides whether a record exists. */
	if (!slash) return 0;
	guard = open(lock, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (guard < 0) return -1;
	if (flock(guard, LOCK_EX) < 0) { close(guard); return -1; }
	/* A pending restore belongs to the saved preference, not to a
	 * connection. Even a new online reading must finish it. */
	if (snprintf(pending, sizeof pending, "%s.restore", flag) >= (int)sizeof pending) {
		result = -1;
		goto done;
	}
	fd = open(pending, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
	int restoring = fd >= 0;
	if (!restoring && errno == ENOENT) {
		if (!unplug) {
			f = fopen(online, "r");
			if (!f) goto done;
			int out = fgets(text, sizeof text, f) && (!strcmp(text, "0\n") || !strcmp(text, "0"));
			fclose(f);
			if (!out) goto done;
		}
		fd = open(flag, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
	}
	if (fd < 0) {
		if (errno != ENOENT) result = -1;
		goto done;
	}
	f = fdopen(fd, "r");
	if (!f) { close(fd); result = -1; goto done; }
	int valid = fscanf(f, "%d %llu", &limit, &since) == 2 &&
	            (limit == 80 || limit == 85 || limit == 90 ||
	             (restoring && limit == 100 && since == 0));
	fclose(f);
	/* A queued disconnect from before this Y cannot cancel it. */
	if (!valid || (!restoring && unplug && unplug <= since)) goto done;
	if (snprintf(path, sizeof path, "%.*s/charge_control_end_threshold",
	             (int)(slash - status), status) >= (int)sizeof path) {
		result = -1;
		goto done;
	}
	/* End Y immediately, but retain the saved percentage until the
	 * driver accepts it. The lock serializes this with the launcher. */
	if (!restoring && rename(flag, pending) != 0) {
		result = -1;
		goto done;
	}
	fd = open(path, O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
	int n = snprintf(text, sizeof text, "%d\n", limit);
	result = fd >= 0 && write(fd, text, n) == n ? 1 : -1;
	if (fd >= 0) close(fd);
	if (result == 1 && unlink(pending) != 0) result = -1;
done:
	close(guard);
	return result;
}
#endif
