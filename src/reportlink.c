/* SPDX-License-Identifier: GPL-3.0-only */
#include "reportlink.h"

#include <stdio.h>
#include <string.h>

/* A value the link may carry as it is: letters, digits, '.', '_' and '-' */
static int plain(const char *v)
{
	if (!v || !*v) return 0;
	for (; *v; v++)
		if (!((*v >= 'a' && *v <= 'z') || (*v >= 'A' && *v <= 'Z') || (*v >= '0' && *v <= '9') || *v == '.' || *v == '_' || *v == '-'))
			return 0;
	return 1;
}

/* "&key=value" when the value is plain; the length added, or -1 past `n` */
static int add(char *out, size_t n, size_t *at, const char *key, const char *value)
{
	int k;

	if (!plain(value)) return 0;
	k = snprintf(out + *at, n - *at, "%s%s=%s", *at && out[*at - 1] == '?' ? "" : "&", key, value);
	if (k < 0 || (size_t)k >= n - *at) return -1;
	*at += (size_t)k;
	return k;
}

int report_link(const char *base, const report_facts *f, char *out, size_t n)
{
	char word[24];
	size_t at;
	const bool tests = f->page && !strcmp(f->page, "t");
	int k = snprintf(out, n, "%s/%s?", base, tests ? "t" : "r");
	const char *board = f->board, *key = "b";

	if (k < 0 || (size_t)k >= n) return -1;
	at = (size_t)k;
	/* The board: the Installer's id, or an older card's panel or clone;
	 * the tests' page takes the id alone */
	if (board && !strncmp(board, "panel:", 6)) { key = "p"; board += 6; }
	else if (board && !strncmp(board, "clone:", 6)) { key = "c"; board += 6; }
	if (tests && *key != 'b') board = NULL;
	/* The restart code's first word: K1W of "K1W · 0.6 s" (no-break spaces) */
	word[0] = 0;
	if (f->restart) {
		size_t w = strcspn(f->restart, " \xc2");
		if (w < sizeof word) { memcpy(word, f->restart, w); word[w] = 0; }
	}
	if (add(out, n, &at, "h", f->handheld) < 0 || add(out, n, &at, "v", f->version) < 0 || add(out, n, &at, key, board) < 0
	    || add(out, n, &at, "r", word) < 0 || add(out, n, &at, "t", f->ticket) < 0
	    || add(out, n, &at, "k", f->kind) < 0)
		return -1;
	/* No facts at all: the address alone, without its '?' */
	if (out[at - 1] == '?') out[--at] = 0;
	return (int)at;
}

void report_board_from_cmdline(const char *line, char *out, size_t n)
{
	static const char key[] = "zyperos.board=";
	const char *at;
	size_t w;

	if (n) out[0] = 0;
	if (!line || !n) return;
	/* A word of its own: at the start or after a space */
	for (at = strstr(line, key); at; at = strstr(at + 1, key))
		if (at == line || at[-1] == ' ' || at[-1] == '\t') break;
	if (!at) return;
	at += sizeof key - 1;
	w = strcspn(at, " \t\r\n");
	if (!w || w >= n) return;
	memcpy(out, at, w);
	out[w] = 0;
}

bool report_ticket(const char *body, char *out, size_t n)
{
	static const char alpha[] = "abcdefghjkmnpqrstuvwxyz23456789";
	int i;

	if (n) out[0] = 0;
	if (!body || n < 11) return false;
	for (i = 0; i < 10; i++)
		if (!body[i] || !strchr(alpha, body[i])) return false;
	if (strspn(body + 10, "\r\n") != strlen(body + 10)) return false;
	memcpy(out, body, 10);
	out[10] = 0;
	return true;
}

bool report_test_build(const char *version, char *out, size_t n)
{
	const char *pre = version ? strchr(version, '-') : NULL, *last;
	size_t w;

	if (n) out[0] = 0;
	if (!pre || !pre[1]) return false;
	pre++;
	/* Its last word, before the number: "rc" of rc.3, "test" of r36s-test.7 */
	last = strrchr(pre, '-');
	last = last ? last + 1 : pre;
	if (strncmp(pre, "rc.", 3) && strncmp(last, "test.", 5)) return false;
	w = strlen(pre);
	if (!n || w >= n || !(pre[w - 1] >= '0' && pre[w - 1] <= '9')) return false;
	memcpy(out, pre, w + 1);
	return true;
}
