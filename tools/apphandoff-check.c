/* SPDX-License-Identifier: GPL-3.0-only */
/* The one-time decision and its two process markers, on scratch files. */
#include "apphandoff.h"
#include <assert.h>
#define SUM "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
static void put(const char *name, const char *s)
{
	FILE *f = fopen(name, "w");
	assert(f && fputs(s, f) >= 0 && !fchmod(fileno(f), 0600) && !fclose(f));
}
int main(void)
{
	char tmp[] = "apps.XXXXXX";
	app_handoff h = {0};

	assert(mkdtemp(tmp) && !chdir(tmp));
	const char *bad[] = {"", "1 44 55 open", "1 44 55 open\nx", "1 44 55 open \n",
		"1 44 55 first \n", "1 44 55 first books=abc\n", "1 44 55 closed books=" SUM "\n",
		"1 44 55 first books=" SUM " files=x\n", "1 44 55 first = " SUM "\n",
		"1 45 55 open\n", "1 44 54 open\n", "2 44 55 open\n"};
	put("pid", "44\n"); put("done", "55\n");
#define TAKE() app_take(&h, 44, "pid", "done", "result")
	assert(!TAKE());
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		put("result", bad[i]);
		assert(!TAKE() && h.mode == APP_PENDING);
	}
	put("result", "1 44 55 open\n");
	assert(!chmod("result", 0644) && !TAKE());
	assert(!unlink("result") && !symlink("done", "result") && !TAKE());
	assert(!unlink("result") && !mkfifo("result", 0600) && !TAKE() && !unlink("result"));
	put("result", "1 44 55 open\n");
	assert(!truncate("result", 8192) && !TAKE());
	put("result", "1 44 55 open\n");
	put("pid", "45\n"); assert(!TAKE()); put("pid", "44\n");
	put("done", "56\n"); assert(!TAKE()); put("done", "55\n");
	put("new", "1 44 55 first books=" SUM " files=" SUM "\n");
	assert(!rename("new", "result") && TAKE() && h.mode == APP_FIRST);
	assert(!strcmp(h.pairs, "books=" SUM " files=" SUM) && access("result", F_OK));
	put("result", "1 44 55 open\n");
	assert(!TAKE() && h.mode == APP_FIRST);
	h = (app_handoff){0};
	assert(TAKE() && h.mode == APP_OPEN);
	h = (app_handoff){0}; put("result", "1 44 55 closed\n");
	assert(TAKE() && h.mode == APP_CLOSED);
	h = (app_handoff){0}; put("result", "1 44 55 hidden\n");
	assert(TAKE() && h.mode == APP_HIDDEN);
	assert(!unlink("pid") && !unlink("done") && !chdir("..") && !rmdir(tmp));
	return 0;
}
