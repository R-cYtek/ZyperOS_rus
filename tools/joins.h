/* SPDX-License-Identifier: GPL-3.0-only */
/* tools/fixtures/phone-joins.txt for the checks in C: what a phone asks as it
 * joins, sent to a server as it is, and the answer held to its bytes. */
#ifndef ZYPEROS_TOOLS_JOINS_H
#define ZYPEROS_TOOLS_JOINS_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifndef JOINS_FILE
#define JOINS_FILE "tools/fixtures/phone-joins.txt"
#endif

static const char *const JOINS_ASKED[] = {
	"iphone-check", "iphone-sheet", "android-check", "android-fallback", "windows-check"
};
#define JOINS_N ((int)(sizeof JOINS_ASKED / sizeof JOINS_ASKED[0]))

static void joins_put(char *out, size_t n, size_t *at, const char *s, size_t k)
{
	if (*at + k >= n) k = n - 1 - *at;
	memcpy(out + *at, s, k);
	out[*at += k] = '\0';
}

/* The part [`kind` `name`] into `out`, its marks filled in: its length, 0
 * where the file has none. A part ends at the next bracket or comment, less
 * the empty line before that, which only ends the head of a part of its own. */
static size_t joins_part(const char *kind, const char *name, const char *addr, int port, char *out, size_t n)
{
	char line[512], want[96], at_text[64], port_text[8];
	bool in = false, head = true;
	size_t at = 0;
	FILE *f = fopen(JOINS_FILE, "r");

	out[0] = '\0';
	if (!f) { printf("joins: no %s\n", JOINS_FILE); return 0; }
	snprintf(want, sizeof want, "[%s %s]", kind, name);
	snprintf(port_text, sizeof port_text, "%d", port);
	snprintf(at_text, sizeof at_text, port == 80 ? "%s" : "%s:%d", addr, port);
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = '\0';
		if (line[0] == '[' || line[0] == '#') {
			if (in) break;
			in = !strcmp(line, want);
			continue;
		}
		if (!in) continue;
		if (!line[0]) {
			/* The end of the head, or the file's own space */
			if (head) joins_put(out, n, &at, "\r\n", 2);
			head = false;
			continue;
		}
		for (const char *p = line; *p;) {
			const char *put = !strncmp(p, "@ADDR@", 6) ? addr : !strncmp(p, "@PORT@", 6) ? port_text
			                : !strncmp(p, "@AT@", 4) ? at_text : NULL;

			if (!put) { joins_put(out, n, &at, p++, 1); continue; }
			joins_put(out, n, &at, put, strlen(put));
			p += put == at_text ? 4 : 6;
		}
		joins_put(out, n, &at, head ? "\r\n" : "\n", head ? 2 : 1);
	}
	fclose(f);
	return at;
}

#endif
