/* SPDX-License-Identifier: GPL-3.0-only */
/* See atomic.h. No SDL and no platform header, deliberately: the two files
 * that most need this are cheevos.c, which is kept SDL-free so its checks can
 * link without a window, and rafetch.c, which is checked the same way. */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "atomic.h"

/* Beside the target, not in /tmp: rename cannot cross filesystems, and on this
 * device /tmp is a RAM overlay while everything here is on the card. */
static void tmp_path(const char *path, char *out, size_t n)
{
	snprintf(out, n, "%s.new", path);
}

FILE *atomic_open(const char *path, int mode)
{
	char tmp[1024];
	FILE *f;
	int fd;

	if (!path || !*path) return NULL;
	tmp_path(path, tmp, sizeof tmp);

	/* O_CREAT with the mode rather than chmod after: a file created readable
	 * and tightened afterwards has a window where it is not. */
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, (mode_t)mode);
	if (fd < 0) return NULL;
	f = fdopen(fd, "w");
	if (!f) { close(fd); unlink(tmp); return NULL; }
	return f;
}

bool atomic_card_path(const char *path, char *out, size_t n)
{
	const char *slash, *base;
	char dir[1024];
	struct stat st;
	struct dirent *e;
	DIR *d;
	bool other = false;

	if (!out || !n) return false;
	snprintf(out, n, "%s", path ? path : "");
	/* Nothing of the name there in any case: the name as given */
	if (!path || stat(path, &st)) return false;
	slash = strrchr(path, '/');
	base = slash ? slash + 1 : path;
	if (slash) snprintf(dir, sizeof dir, "%.*s", (int)(slash - path) ? (int)(slash - path) : 1, path);
	else snprintf(dir, sizeof dir, ".");
	if (!(d = opendir(dir))) return false;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, base)) {
			other = false;
			break;
		}
		if (!other && !strcasecmp(e->d_name, base) &&
		    snprintf(out, n, "%.*s%s", (int)(base - path), path, e->d_name) < (int)n)
			other = true;
	}
	closedir(d);
	if (!other) snprintf(out, n, "%s", path);
	return other;
}

bool atomic_commit(FILE *f, const char *path)
{
	char tmp[1024], real[1024];
	bool ok;

	if (!f) return false;
	tmp_path(path, tmp, sizeof tmp);

	/* Flush before renaming. Without this the rename can land while the
	 * contents are still in a buffer, which is the same lost-data window in a
	 * different place. */
	ok = fflush(f) == 0;
	if (ok) ok = fsync(fileno(f)) == 0;
	if (fclose(f) != 0) ok = false;

	atomic_card_path(path, real, sizeof real);
	if (!ok || rename(tmp, real) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

void atomic_abort(FILE *f, const char *path)
{
	char tmp[1024];

	if (f) fclose(f);
	tmp_path(path, tmp, sizeof tmp);
	unlink(tmp);
}
