/* SPDX-License-Identifier: GPL-3.0-only */
/* The kernel's log into the start's log. See src/kfollow.h. */
#include "kfollow.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool kfollow_keep(unsigned prio)
{
	return (prio >> 3) != 0 || (prio & 7) != 7;
}

size_t kfollow_record(kfollow *k, const char *rec, size_t len, char *out, size_t n)
{
	unsigned long long seq, usec;
	unsigned prio;
	const char *semi, *text, *end;
	char head[96];
	size_t used = 0;
	int got;

	if (!n) return 0;
	out[0] = '\0';
	semi = memchr(rec, ';', len);
	if (!semi || (size_t)(semi - rec) >= sizeof head) return 0;
	memcpy(head, rec, (size_t)(semi - rec));
	head[semi - rec] = '\0';
	if (sscanf(head, "%u,%llu,%llu", &prio, &seq, &usec) != 3) return 0;
	text = semi + 1;
	end = memchr(text, '\n', len - (size_t)(text - rec));
	if (!end) end = rec + len;

	/* A record read already (a reader that started again): not twice */
	if (k->started && seq < k->next) return 0;
#define PUT(...) do { \
	got = snprintf(out + used, n - used, __VA_ARGS__); \
	if (got > 0) used = (size_t)got < n - used ? used + (size_t)got : n - 1; \
} while (0)
	if (seq > k->next) {
		unsigned long long gone = seq - k->next;

		k->lost += gone;
		if (k->started)
			PUT("kernel: [%5llu.%06llu] kernel log: %llu lines lost: the kernel's ring went round "
			    "before they were read\n", usec / 1000000, usec % 1000000, gone);
		else
			PUT("kernel: [%5llu.%06llu] kernel log: its first %llu lines were gone before it was "
			    "followed\n", usec / 1000000, usec % 1000000, gone);
	}
	k->next = seq + 1;
	k->started = true;
	if (kfollow_keep(prio))
		PUT("kernel: [%5llu.%06llu] %.*s\n", usec / 1000000, usec % 1000000, (int)(end - text), text);
#undef PUT
	return used;
}

int kfollow_run(long (*rd)(void *ctx, char *buf, size_t n), void *ctx, FILE *out)
{
	kfollow k = { 0 };
	/* A record is at most 8 KB as /dev/kmsg says it (CONSOLE_EXT_LOG_MAX),
	 * and a read() shorter than the next one fails with EINVAL */
	static char rec[16384], line[16384 + 256];

	for (;;) {
		long got = rd(ctx, rec, sizeof rec);

		if (got == 0) return 0;
		if (got < 0) {
			/* EPIPE: the ring went round; the next read goes on from the
			 * oldest line still there, and its number says how many went */
			if (errno == EPIPE || errno == EINTR) continue;
			fprintf(out, "kernel: kernel log: the follow ended: %s\n", strerror(errno));
			fflush(out);
			return 1;
		}
		if (kfollow_record(&k, rec, (size_t)got, line, sizeof line)) {
			fputs(line, out);
			fflush(out);
		}
	}
}

static long fd_read(void *ctx, char *buf, size_t n)
{
	return (long)read(*(int *)ctx, buf, n);
}

int kfollow_main(const char *path)
{
	int fd;

	if (!path) path = "/dev/kmsg";
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) {
		printf("kernel: kernel log: %s cannot be read: %s\n", path, strerror(errno));
		return 1;
	}
	return kfollow_run(fd_read, &fd, stdout);
}
