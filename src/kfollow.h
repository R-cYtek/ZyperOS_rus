/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_KFOLLOW_H
#define ZYPEROS_KFOLLOW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* The kernel's log, followed into the start's log (zyperos.log) for the
 * whole session, on every handheld: launch.sh starts this binary with
 * KFOLLOW_ARG once its log is open, and its line goes to that file.
 *
 * Every line the kernel and the system's programs write goes in but the
 * kernel's debug lines, each as "kernel: [   s.us] text", the kernel's time
 * in seconds. One rule for every handheld, not a list of drivers: a list
 * misses whatever prints without the words it names. The R36S's old follow
 * kept the lines that named the USB port, and so the Wi-Fi drivers' own
 * (rtw88's 8821CU, Realtek's 8188eu), the cards' (mmc) and the errors of
 * the rest never reached a tester's log.
 *
 * The kernel keeps its log in a ring (CONFIG_LOG_BUF_SHIFT: 32 KB on the
 * Pixel 2 and the R36S, with their four cores' share), and a burst can go
 * round it before a reader has read it: then /dev/kmsg's read() says EPIPE
 * once and goes on from the oldest line still there (devkmsg_read,
 * Documentation/ABI/testing/dev-kmsg). This follow reads on, and says
 * once how many lines went, from the records' sequence numbers: "kernel
 * log: N lines lost". cat, which the R36S's follow read with, ends at that
 * EPIPE, so a 425-line burst from the USB controller ended its log for the
 * rest of the start, with no word. */

#define KFOLLOW_ARG "--kernel-follow"

typedef struct {
	unsigned long long next;   /* the sequence number expected next */
	bool started;              /* a record read already */
	unsigned long long lost;   /* lines lost in all */
} kfollow;

/* Whether a record of syslog priority `prio` (facility << 3 | level) goes
 * in the log: all but the kernel's debug lines (facility 0, level 7) */
bool kfollow_keep(unsigned prio);

/* One /dev/kmsg record, its header ("prio,seq,usec,flags;text") and the
 * dictionary lines after it (" KEY=value"), as the log's lines into out (n
 * bytes, always ended): first a line for the lines lost before it, if its
 * sequence number says some were, then its own if kfollow_keep keeps it.
 * The length written; 0 for nothing (a record kept out, or not a record). */
size_t kfollow_record(kfollow *k, const char *rec, size_t len, char *out, size_t n);

/* Records from `rd` (one a call, as /dev/kmsg's read() gives them: the
 * length, 0 for no more, or -1 with errno; EPIPE and EINTR are read past)
 * to `out`, a line at a time. 0 when `rd` said no more; 1 on another
 * error, which it says on `out`. */
int kfollow_run(long (*rd)(void *ctx, char *buf, size_t n), void *ctx, FILE *out);

/* KFOLLOW_ARG's main: `path` (NULL: /dev/kmsg) to stdout, for the session */
int kfollow_main(const char *path);

#endif
