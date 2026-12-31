/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_APPHANDOFF_H
#define ZYPEROS_APPHANDOFF_H
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

enum app_mode { APP_PENDING, APP_HIDDEN, APP_CLOSED, APP_FIRST, APP_OPEN };
#define APP_PAIRS_CAP 2048
typedef struct { enum app_mode mode; char pairs[APP_PAIRS_CAP]; } app_handoff;

static inline bool app_line(const char *path, char *buf, size_t cap, bool private_file)
{
	struct stat st;
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0) return false;
	bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
	          st.st_nlink == 1 && !(st.st_mode & (private_file ? 077 : 022)) &&
	          st.st_size > 1 && st.st_size < (off_t)cap;
	if (ok) {
		ssize_t n = read(fd, buf, cap);
		ok = n == st.st_size && buf[n - 1] == '\n' && !memchr(buf, 0, n) && !memchr(buf,'\n', n - 1);
		if (ok) buf[n - 1] = 0;
	}
	close(fd);
	return ok;
}

static inline bool app_pairs(const char *s)
{
	for (;;) {
		size_t n = strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789-");
		if (s[0] < 'a' || s[0] > 'z' || n < 3 || n > 32 || s[n] != '=') return false;
		s += n + 1;
		if (strspn(s, "0123456789abcdef") != 64) return false;
		s += 64;
		if (!*s) return true;
		if (*s++ != ' ') return false;
	}
}

/* A single early process per boot. All paths are on volatile system mounts. */
static inline bool app_take(app_handoff *h, long pid, const char *pidfile, const char *done, const char *path)
{
	char id[16], writer[16], want[48], buf[APP_PAIRS_CAP + 52];
	if (h->mode != APP_PENDING || !app_line(path, buf, sizeof buf, true) ||
	    !app_line(pidfile, id, sizeof id, false) || !app_line(done, writer, sizeof writer, false)) return false;
	if (writer[0] == '0' || writer[strspn(writer, "0123456789")] || strlen(writer) > 10 || strtoul(writer, NULL, 10) > 2147483647UL) return false;
	int n = snprintf(want, sizeof want, "%ld", pid);
	if (!strcmp(id, writer) || pid <= 0 || n <= 0 || n >= (int)sizeof id || strcmp(want, id)) return false;
	n = snprintf(want, sizeof want, "1 %s %s ", id, writer);
	if (n <= 0 || n >= (int)sizeof want || strncmp(buf, want, n)) return false;
	const char *p = buf + n;
	if (!strcmp(p, "hidden")) h->mode = APP_HIDDEN;
	else if (!strcmp(p, "closed")) h->mode = APP_CLOSED;
	else if (!strcmp(p, "open")) h->mode = APP_OPEN;
	else if (!strncmp(p, "first ", 6) && strlen(p + 6) < sizeof h->pairs && app_pairs(p + 6)) {
		strcpy(h->pairs, p + 6);
		h->mode = APP_FIRST;
	} else return false;
	(void)unlink(path);
	return true;
}
#endif
