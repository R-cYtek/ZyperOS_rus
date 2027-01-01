/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise the actual cached Home parser before the shell's decision. */
#include "place.h"
#include "i18n.h"
#include "startearly.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool early;
bool start_early_was(void) { return early; }
lang i18n_lang(void) { return (lang)0; }

#define HEAD "ZyperOS home 2\tfixture\t0\t"
#define GAME "GB\tGame Boy\tff\tTwo games\tPlay\n"
#define APPS "APPS\tApps\tab\tOne app\tOpen\n"
#define LAST "SFC\tSNES\tba\tOne game\tPlay\n"

static int trial(bool first, const char *text, int cursor, const char *last, const char *focus, int count)
{
	early = first;
	app *a = home_saved_app(text, cursor, last, "");
	bool ok = !count ? !a : a && a->sys.count == count && a->sys_cursor < count &&
	          !strcmp(a->sys.systems[a->sys_cursor].tag, focus);

	for (int i = 0; first && a && i < a->sys.count; i++)
		if (!strcmp(a->sys.systems[i].tag, "APPS")) ok = false;
	printf("%s %s cached Home, cursor %d, last %s: got %d shelves on %s\n", ok ? "ok" : "FAIL",
	       first ? "early" : "ordinary", cursor, last, a ? a->sys.count : 0,
	       a ? a->sys.systems[a->sys_cursor].tag : "-");
	free(a);
	return !ok;
}

int main(void)
{
	const char *three = HEAD "3\n" GAME APPS LAST;
	int failures = 0;

	failures += trial(false, three, 1, "", "APPS", 3);
	failures += trial(true, three, 0, "", "GB", 2);
	failures += trial(true, three, 1, "", "SFC", 2);
	failures += trial(true, three, 2, "", "SFC", 2);
	failures += trial(true, three, -1, "APPS", "SFC", 2);
	failures += trial(true, three, -1, "SFC", "SFC", 2);
	failures += trial(true, HEAD "2\n" GAME APPS, 1, "", "GB", 1);
	failures += trial(true, HEAD "1\n" APPS, 0, "", "", 0);
	failures += trial(true, HEAD "2\n" GAME LAST, 1, "", "SFC", 2);
	return failures != 0;
}
