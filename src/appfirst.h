/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_APPFIRST_H
#define ZYPEROS_APPFIRST_H

#include "appcat.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Same bound as APPS_FIRST_MOST in launch.sh. */
#define APPFIRST_MAX (16 << 20)

/* An unset list means normal catalog rules. An empty list grants no app.
 * Each word is one exact id=digest pair. Multiple builds of the same app
 * can coexist while a release candidate is being tried. */
static inline bool appfirst_allows(const char *list, const char *id, const char *hex, long bytes)
{
	const char *p;
	size_t n;

	if (!list) return true;
	if (!id || !*id || !hex || bytes < 1 || bytes > APPFIRST_MAX) return false;
	if (strlen(hex) != 64 || strspn(hex, "0123456789abcdef") != 64) return false;
	n = strlen(id);
	for (p = list; *p; ) {
		size_t len = strcspn(p, " ");
		if (len == n + 65 && !memcmp(p, id, n) && p[n] == '=' && !memcmp(p + n + 1, hex, 64))
			return true;
		p += len;
		if (*p) p++;
	}
	return false;
}

/* An installed app can still be managed even without an eligible offer. */
static inline bool appfirst_offers(const char *list, const appcat_app *rec, int level, const char *const *has, int nhas)
{
	return appcat_fits(rec, level, has, nhas) && !strcmp(rec->runtime, "native") &&
	       appfirst_allows(list, rec->id, rec->sha256, rec->size);
}

#endif
