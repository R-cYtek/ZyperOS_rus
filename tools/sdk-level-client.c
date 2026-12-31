/* SPDX-License-Identifier: GPL-3.0-only */
/* Build unchanged against each SDK's own headers and library. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <zyper/zyper.h>

#if ZY_API != EXPECT_HEADER
#error "unexpected SDK header"
#endif

int main(int argc, char **argv)
{
	struct link_map *map = NULL;
	struct stat loaded, want;
	void *lib = dlopen("libzyper.so.1", RTLD_NOW | RTLD_NOLOAD);
	zy_config cfg = { .api = CLIENT_API, .title = "SDK check" };
	zy_app *app;

	if (argc != 3 || !lib || dlinfo(lib, RTLD_DI_LINKMAP, &map) || !map ||
	    stat(map->l_name, &loaded) || stat(argv[1], &want) ||
	    loaded.st_dev != want.st_dev || loaded.st_ino != want.st_ino) return 10;
	if (zy_level() != atoi(argv[2])) return 11;
	app = zy_open(&cfg);
	if (!app) { fprintf(stderr, "%s\n", zy_error()); return 12; }
#if HAVE_SHEET
	{
		const zy_sheet_row rows[] = { { .word = "Size", .value = "Normal" } };
		const zy_sheet sheet = { .title = "Text", .rows = rows, .n = 1, .at = 1, .now = 1001 };
		int x, y, w, h;

		if (zy_sheet_draw(app, &sheet) != 0 ||
		    !zy_sheet_row_box(app, &sheet, 0, &x, &y, &w, &h) ||
		    x < 0 || y < 0 || w <= 0 || h <= 0 ||
		    zy_sheet_row_box(app, &sheet, 1, NULL, NULL, NULL, NULL)) {
			zy_close(app);
			return 13;
		}
	}
#endif
	zy_close(app);
	dlclose(lib);
	return 0;
}
