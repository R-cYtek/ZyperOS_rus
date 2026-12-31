/* SPDX-License-Identifier: GPL-3.0-only */
/* What an app's manifest may say it cannot work without (`needs stick`,
 * docs/apps.md), and which of it this handheld has. One list, for all who
 * ask: the store's tabs, an install that waited for the network, and
 * zystore, which the launcher tells in ZYPEROS_STORE_HAS, because it knows
 * no profile. A word that is not here is on no handheld, so the store hides
 * the app that says it.
 *
 *   stick   a stick of either side
 *   video   it was measured to play a video for an app: libzyvideo's
 *           zy_video_can says yes to one at least */
#ifndef ZYPEROS_APPNEEDS_H
#define ZYPEROS_APPNEEDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { APPNEEDS_STICK, APPNEEDS_VIDEO, APPNEEDS };
#define APPNEEDS_ENV "ZYPEROS_STORE_HAS"
#define APPNEEDS_TEXT 64

static const char *const APPNEEDS_WORD[APPNEEDS] = { [APPNEEDS_STICK] = "stick", [APPNEEDS_VIDEO] = "video" };

/* The words a handheld has, as appcat_fits takes them */
typedef struct {
	const char *word[APPNEEDS];
	int n;
} appneeds;

static inline appneeds appneeds_of(const bool has[APPNEEDS])
{
	appneeds h = { .n = 0 };

	for (int i = 0; i < APPNEEDS; i++)
		if (has[i]) h.word[h.n++] = APPNEEDS_WORD[i];
	return h;
}

/* The words as ZYPEROS_STORE_HAS has them, a space between; "" for none */
static inline void appneeds_text(const appneeds *h, char out[APPNEEDS_TEXT])
{
	size_t at = 0;

	out[0] = '\0';
	for (int i = 0; i < h->n && at < APPNEEDS_TEXT; i++)
		at += (size_t)snprintf(out + at, APPNEEDS_TEXT - at, "%s%s", i ? " " : "", h->word[i]);
}

/* And read again: each of them whole, and nothing else. NULL has none. */
static inline appneeds appneeds_read(const char *text)
{
	bool has[APPNEEDS] = { false };

	for (const char *p = text; p && *p; ) {
		const size_t n = strcspn(p, " ");

		for (int i = 0; i < APPNEEDS; i++)
			if (n == strlen(APPNEEDS_WORD[i]) && !memcmp(p, APPNEEDS_WORD[i], n)) has[i] = true;
		p += n + (p[n] == ' ');
	}
	return appneeds_of(has);
}

#endif
