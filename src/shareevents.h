/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHAREEVENTS_H
#define ZYPEROS_SHAREEVENTS_H

#include <string.h>

/* Only the current audio owner queues events. Drain one per 250 ms poll,
 * after both notes finish. Count and sign always use the newest snapshot.
 * No file content here can start capture, or grant permission. */
typedef struct { int n, cue[16]; } share_events;

static inline void share_events_add(share_events *q, int before, int after, int old, int change, const char *events)
{
	const unsigned a = old < 0 ? 0u - (unsigned)old : (unsigned)old;
	const unsigned b = change < 0 ? 0u - (unsigned)change : (unsigned)change;
	const unsigned distance = b >= a ? b - a : 999999999u - a + b;
	const size_t length = strlen(events);
	int count = before;

	if (before == after && (!change || old == change)) return;
	if (distance && distance <= length && distance <= 16 && strspn(events, "+-") == length) {
		const int start = q->n;

		if ((unsigned)start + distance <= 16) {
			for (size_t i = length - distance; i < length; i++) {
				const int sign = events[i] == '+' ? 1 : -1;

				count += sign;
				if (count < 0 || count > 4) break;
				q->cue[q->n++] = sign * (count + 1);
			}
			if (count == after && q->n == start + (int)distance) return;
			q->n = start;
		}
	}
	/* An older sender or an overrun: recover from the current count. */
	if (q->n == 16) q->n = 0;
	if (before || after)
		q->cue[q->n++] = (before == after ? change > 0 : after > before) ? after + 1 : -after - 1;
}

static inline int share_events_take(share_events *q)
{
	if (!q->n) return 0;
	const int cue = q->cue[0];

	q->n--;
	memmove(q->cue, q->cue + 1, (size_t)q->n * sizeof q->cue[0]);
	return cue;
}
#endif
