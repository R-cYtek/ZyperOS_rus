/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-hotfit: what stands on a page with a code to scan (src/hotfit.h,
 * drawn by src/codepage.c) is whole on every handheld's canvas, in all ten
 * languages, for each page that has one; and the line under the title of the
 * list of places and of a TV's page (src/sharepanel.c), with a TV's name as
 * long as one is kept.
 *
 * Its widths are the fonts' own advances (hmtx, by the characters of cmap),
 * times the type's size. The launcher rounds each letter to a pixel, so a line
 * is held to the room less a fiftieth; make check-i18n-shots has the drawn
 * picture. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/canvasfit.h"
#include "../src/hotfit.h"
#include "../src/i18n.h"
#include "../src/linebreak.h"

static int fails;
static void check(bool ok, const char *fmt, ...)
{
	va_list ap;

	if (ok) return;
	fails++;
	printf("  FAIL ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	puts("");
}

/* ---- a font's advances ------------------------------------------------------ */

typedef struct {
	uint8_t *d;
	size_t n;
	uint32_t hmtx, cmap;         /* cmap: its format 4 or 12 table */
	int em, metrics;
} face;

static uint32_t u16(const face *f, size_t at) { return at + 2 <= f->n ? (uint32_t)f->d[at] << 8 | f->d[at + 1] : 0; }
static uint32_t u32(const face *f, size_t at) { return u16(f, at) << 16 | u16(f, at + 2); }

static face face_open(const char *path)
{
	face f = { 0 };
	FILE *in = fopen(path, "rb");
	uint32_t cmap = 0;

	if (!in) { printf("  FAIL no %s\n", path); exit(1); }
	fseek(in, 0, SEEK_END);
	f.n = (size_t)ftell(in);
	rewind(in);
	f.d = malloc(f.n);
	if (!f.d || fread(f.d, 1, f.n, in) != f.n) { printf("  FAIL %s cannot be read\n", path); exit(1); }
	fclose(in);
	for (uint32_t i = 0; i < u16(&f, 4); i++) {
		const size_t t = 12 + 16 * i;
		const uint32_t at = u32(&f, t + 8);

		if (!memcmp(f.d + t, "head", 4)) f.em = (int)u16(&f, at + 18);
		if (!memcmp(f.d + t, "hhea", 4)) f.metrics = (int)u16(&f, at + 34);
		if (!memcmp(f.d + t, "hmtx", 4)) f.hmtx = at;
		if (!memcmp(f.d + t, "cmap", 4)) cmap = at;
	}
	for (uint32_t i = 0; cmap && i < u16(&f, cmap + 2); i++) {
		const uint32_t at = cmap + u32(&f, cmap + 4 + 8 * i + 4), kind = u16(&f, at);

		if (kind == 12 || (kind == 4 && !f.cmap)) f.cmap = at;
	}
	if (!f.em || !f.metrics || !f.hmtx || !f.cmap) { printf("  FAIL %s is no font this reads\n", path); exit(1); }
	return f;
}

static uint32_t glyph(const face *f, uint32_t c)
{
	if (u16(f, f->cmap) == 12) {
		for (uint32_t i = 0; i < u32(f, f->cmap + 12); i++) {
			const size_t g = f->cmap + 16 + 12 * (size_t)i;

			if (c >= u32(f, g) && c <= u32(f, g + 4)) return u32(f, g + 8) + c - u32(f, g);
		}
		return 0;
	}
	for (uint32_t i = 0, n = u16(f, f->cmap + 6) / 2; i < n; i++) {
		const size_t end = f->cmap + 14 + 2 * i, start = end + 2 * n + 2, delta = start + 2 * n, range = delta + 2 * n;

		if (c > u16(f, end)) continue;
		if (c < u16(f, start)) return 0;
		if (!u16(f, range)) return (c + u16(f, delta)) & 0xffff;
		c = u16(f, range + u16(f, range) + 2 * (c - u16(f, start)));
		return c ? (c + u16(f, delta)) & 0xffff : 0;
	}
	return 0;
}

static uint32_t next_char(const char **s)
{
	const uint8_t *p = (const uint8_t *)*s;
	const int more = p[0] >= 0xf0 ? 3 : p[0] >= 0xe0 ? 2 : p[0] >= 0xc0 ? 1 : 0;
	uint32_t c = more ? p[0] & (0x3fu >> more) : p[0];

	for (int i = 1; i <= more; i++) c = c << 6 | (p[i] & 0x3f);
	*s += 1 + more;
	return c;
}

static int advance(const face *f, uint32_t c)
{
	const uint32_t g = glyph(f, c);

	/* One the face has not is drawn by another: a whole em, more than any is */
	if (!g) return f->em;
	return (int)u16(f, f->hmtx + 4 * (size_t)(g < (uint32_t)f->metrics ? g : (uint32_t)f->metrics - 1));
}

typedef struct { const face *f; int size; bool tabular; } type;

static int wide(void *ctx, const char *s)
{
	const type *t = ctx;
	long w = 0;
	int cell = 0;

	for (uint32_t c = '0'; c <= '9'; c++) if (advance(t->f, c) > cell) cell = advance(t->f, c);
	while (*s) {
		const uint32_t c = next_char(&s);

		if (c < ' ') continue;                 /* private_name's tag, which no text shows */
		w += t->tabular && c >= '0' && c <= '9' ? cell : advance(t->f, c);
	}
	return (int)((w * t->size + t->f->em - 1) / t->f->em);
}

/* ---- the address ------------------------------------------------------------- */

static int address_wide(void *ctx, bool small, const char *s)
{
	type t = { ctx, small ? DS_TYPE_META : DS_TYPE_MENU, true };

	return wide(&t, s);
}

static int less(int room) { return room - room / 50; }

/* A handheld's canvas each, and its keys' middle */
static const struct { int w, h; } CANVAS[] = { { 1024, 768 }, { 1024, 1024 }, { 1056, 1056 }, { 1184, 888 }, { 1368, 768 }, { 1624, 912 } };
#define CANVASES (sizeof CANVAS / sizeof CANVAS[0])
static int foot(int h) { return DS_FOOT_Y + h - CANVAS_H; }

/* The column's fonts: the language's, a fiftieth wider than they are */
static int type_of(hotfit_size size) { return size == HOT_MENU ? DS_TYPE_MENU : size == HOT_META ? DS_TYPE_META : DS_TYPE_SUPPORT; }
static int words_wide(void *ctx, hotfit_size size, const char *s)
{
	type t = { ctx, type_of(size), false };
	const int w = wide(&t, s);

	return w + w / 50;
}
static int typed_wide(void *ctx, bool small, const char *s)
{
	const int w = address_wide(ctx, small, s);

	return w + w / 50;
}
static int words_lines(void *ctx, hotfit_size size, const char *text, int room, int cap, char lines[][LB_LINE])
{
	type t = { ctx, type_of(size), false };

	return lb_balance(text, room - room / 50, cap, wide, &t, lines);
}

/* A page's column on every canvas: nothing of it is cut, the parts stand
 * apart, and the last ends at the tile's foot. How many had their words in
 * **support**. */
/* The same in a panel's column `room` wide beside a tile of `tall` */
static int beside(const face *f, const char *page, codepage_part *q, int n, int room, int tall)
{
	const hotfit_face at = { typed_wide, words_wide, words_lines, (void *)f };
	const char *l = lang_code(i18n_lang());
	hotfit_column c;

	hotfit_column_of(q, n, room, tall, &at, &c);
	hotfit_close_up(q, n, &c);
	hotfit_column_of(q, n, room, tall, &at, &c);
	check(c.whole && c.n == n, "%s, %s: a part is cut, left out or too close to the next", l, page);
	check(c.part[n - 1].y + c.part[n - 1].h <= tall + DS_GRID, "%s, %s: the column ends under the tile", l, page);
	for (int k = 0; k < n; k++) {
		if (q[k].kind != CODEPAGE_ROW) continue;
		check(words_wide((void *)f, c.size, q[k].name) + HOT_ROW_GAP + words_wide((void *)f, c.size, q[k].value) <= room,
		      "%s, %s: \"%s\" and \"%s\" are wider than %d", l, page, q[k].name, q[k].value, room);
	}
	return c.size == HOT_SUPPORT;
}

static int column(const face *f, const char *page, const codepage_part *q, int n)
{
	const hotfit_face at = { typed_wide, words_wide, words_lines, (void *)f };
	int smaller = 0;

	for (size_t i = 0; i < CANVASES; i++) {
		const int room = hotfit_room(CANVAS[i].w, foot(CANVAS[i].h)), tall = hotfit_tile(CANVAS[i].w, foot(CANVAS[i].h));
		hotfit_column c;
		const char *l = lang_code(i18n_lang());

		hotfit_column_of(q, n, room, tall, &at, &c);
		if (!c.whole) {
			printf("  %s: room %d x %d, size %d", page, room, tall, c.size);
			for (int k = 0; k < n; k++) printf(" [%d+%d]", c.part[k].y, c.part[k].h);
			printf("\n");
		}
		check(c.whole && c.n == n, "%s, %s on %d x %d: a part is cut, left out or too close to the next", l, page, CANVAS[i].w, CANVAS[i].h);
		if (hotfit_group(q, n)) {
			const int over = c.part[0].y, under = tall - c.part[n - 1].y - c.part[n - 1].h;

			check(over >= -HOT_OVER && over - under <= 1 && under - over <= 1, "%s, %s on %d x %d: the group is not in the middle of the tile", l, page, CANVAS[i].w, CANVAS[i].h);
			for (int k = 1; k < n; k++)
				check(c.part[k].y - c.part[k - 1].y - c.part[k - 1].h <= (q[k].kind == CODEPAGE_ADDRESS ? HOT_GROUP_AT : HOT_GROUP), "%s, %s on %d x %d: a void between two parts of a group", l, page, CANVAS[i].w, CANVAS[i].h);
			if (getenv("HOTFIT_SAY") && i == 0) printf("    %s %s: %s\n", l, page, c.size == HOT_MENU ? "menu" : c.size == HOT_META ? "meta" : "SUPPORT");
		} else check(c.part[n - 1].y + c.part[n - 1].h <= tall + DS_GRID, "%s, %s on %d x %d: the column ends under the tile", l, page, CANVAS[i].w, CANVAS[i].h);
		for (int k = 0; k < n; k++) {
			char all[128] = "";

			/* a row that waits stands still (only the news slides) */
			if (q[k].kind == CODEPAGE_ROW) {
				const int w = words_wide((void *)f, c.size, q[k].name) + HOT_ROW_GAP + words_wide((void *)f, c.size, q[k].value);

				check(w <= room, "%s, %s on %d: \"%s\" and \"%s\" are %d wide, the column %d", l, page, CANVAS[i].w, q[k].name, q[k].value, w, room);
			}
			if (q[k].kind != CODEPAGE_ADDRESS) continue;
			for (int j = 0; j < c.part[k].at.lines; j++) {
				const int w = typed_wide((void *)f, c.part[k].at.small, c.part[k].at.line[j]);

				check(w <= room, "%s on %d: \"%s\" is %d wide, the column %d", page, CANVAS[i].w, c.part[k].at.line[j], w, room);
				strcat(all, c.part[k].at.line[j]);
			}
			check(!strcmp(all, q[k].value), "%s: what stands for \"%s\" is \"%s\"", page, q[k].value, all);
		}
		smaller += c.size == HOT_SUPPORT;
	}
	return smaller;
}

/* The tile: as wide as it is tall, inside the page's edges and over the keys,
 * the code a whole number of units a module and most of the tile */
static void tiles(void)
{
	/* the codes there are: an address, a network, a sign-in and an own server's */
	static const int MODULES[] = { 25, 29, 33, 37, 41 };

	for (size_t i = 0; i < CANVASES; i++) {
		const int w = CANVAS[i].w, y = foot(CANVAS[i].h), side = hotfit_tile(w, y), top = hotfit_tile_y(w, y);

		check(side >= 444, "%d x %d: the tile is %d", w, CANVAS[i].h, side);
		check(hotfit_room(w, y) >= HOT_COLUMN, "%d x %d: the column is %d", w, CANVAS[i].h, hotfit_room(w, y));
		check(top >= HOT_CODE_Y && top + side + HOT_FOOT <= y, "%d x %d: the tile leaves the body", w, CANVAS[i].h);
		for (size_t k = 0; k < sizeof MODULES / sizeof MODULES[0]; k++) {
			const int m = hotfit_module(w, y, MODULES[k]), code = m * (MODULES[k] + 2 * HOT_QUIET);

			check(m >= 9 && code <= side && code >= side * 9 / 10, "%d x %d: a code of %d has %d units a module", w, CANVAS[i].h, MODULES[k], m);
		}
	}
}

/* Every page with a code, in the language that is on */
static int pages(const face *f)
{
	static const char *TYPED[] = { "zyperos.local", "zyperos-99.local:83", "192.168.1.45", "192.168.1.45:81", "255.255.255.255:83" };
	static const str_id NOTE[] = { S_SCREENSHARE_SCAN, S_SCREENSHARE_SCAN_ONLY, S_SCREENSHARE_NEWS_SMALLER };
	static const str_id SECOND[] = { S_MESH_STEP_CONNECT, S_MESH_STEP_THERE };
	char away[96], line[192];
	int smaller = 0;

	for (size_t i = 0; i < sizeof TYPED / sizeof TYPED[0]; i++) {
		snprintf(line, sizeof line, T(S_PLAYER2_CABLE), TYPED[i]);
		smaller += column(f, "Share Screen over USB", (codepage_part[]){
			{ CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), TYPED[i], NULL }, { CODEPAGE_CELLS, "PIN", "4071", NULL },
			{ CODEPAGE_WORDS, NULL, line, NULL } }, 3);
		for (size_t k = 0; k < sizeof NOTE / sizeof NOTE[0]; k++) {
			const codepage_part note = { CODEPAGE_WORDS, NULL, T(NOTE[k]), NULL }, at = { CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), TYPED[i], NULL };

			smaller += column(f, "Share Screen", (codepage_part[]){ at, { CODEPAGE_CELLS, "PIN", "4071", NULL }, note }, 3);
			smaller += column(f, "Share Screen with no PIN", (codepage_part[]){ at, { CODEPAGE_WORDS, NULL, T(S_SCREENSHARE_NEWS_PIN_OFF), NULL }, note }, 3);
		}
		snprintf(away, sizeof away, T(S_XFER_AWAY), "100.124.255.248");
		smaller += column(f, "File Transfer on a network", (codepage_part[]){
			{ CODEPAGE_ADDRESS, T(S_XFER_STEP_ADDRESS), TYPED[i], away }, { CODEPAGE_CELLS, "PIN", "4071", NULL },
			{ CODEPAGE_WORDS, NULL, T(S_MESH_STEP_SCAN), NULL } }, 3);
	}
	snprintf(away, sizeof away, T(S_XFER_AWAY), "100.124.255.248:8080");
	smaller += column(f, "File Transfer with Private Network and a local name", (codepage_part[]){
		{ CODEPAGE_ADDRESS, T(S_XFER_STEP_ADDRESS), "192.168.100.200:8080", "zyperos-99.local:8080" },
		{ CODEPAGE_WORDS, NULL, away, NULL }, { CODEPAGE_CELLS, "PIN", "4071", NULL },
		{ CODEPAGE_WORDS, NULL, T(S_MESH_STEP_SCAN), NULL } }, 4);
	smaller += column(f, "File Transfer with the Wi-Fi gone", (codepage_part[]){
		{ CODEPAGE_ADDRESS, T(S_XFER_STEP_ADDRESS), "", "" }, { CODEPAGE_CELLS, "PIN", "4071", NULL },
		{ CODEPAGE_WORDS, NULL, T(S_PANEL_NEEDS_WIFI), NULL } }, 3);
	smaller += column(f, "File Transfer's own network", (codepage_part[]){
		{ CODEPAGE_NAME, T(S_HOTPANEL_NETWORK), "ZyperOS-7A2B", NULL }, { CODEPAGE_NAME, T(S_PANEL_PASSWORD), "q7mx-3kpa", NULL },
		{ CODEPAGE_CELLS, "PIN", "4071", NULL } }, 3);
	smaller += column(f, "File Transfer hotspot with a local name", (codepage_part[]){
		{ CODEPAGE_NAME, T(S_HOTPANEL_NETWORK), "ZyperOS-7A2B", NULL }, { CODEPAGE_NAME, T(S_PANEL_PASSWORD), "q7mx-3kpa", NULL },
		{ CODEPAGE_CELLS, "PIN", "4071", NULL }, { CODEPAGE_WORDS, NULL, "10.42.1.1:8080", NULL },
		{ CODEPAGE_WORDS, NULL, "zyperos-99.local:8080", NULL } }, 5);
	smaller += column(f, "File Transfer over a phone's tethering", (codepage_part[]){
		{ CODEPAGE_ADDRESS, T(S_XFER_STEP_ADDRESS), "192.168.142.137:8080", T(S_XFER_PHONE_WHERE) }, { CODEPAGE_CELLS, "PIN", "4071", NULL },
		{ CODEPAGE_WORDS, NULL, T(S_MESH_STEP_PHONE), NULL } }, 3);
	for (size_t k = 0; k < 2; k++) {
		snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
		smaller += column(f, "What You Need", (codepage_part[]){
			{ CODEPAGE_STEP, NULL, T(k ? S_IMMICH_NEED_SERVER : S_MESH_NEED_ACCOUNT), NULL },
			{ CODEPAGE_STEP, NULL, T(k ? S_IMMICH_NEED_ACCOUNT : S_MESH_NEED_APP), NULL },
			{ CODEPAGE_STEP, NULL, T(k ? S_IMMICH_NEED_THEN : S_MESH_NEED_THEN), NULL },
			{ CODEPAGE_LINK, line, k ? "zyperos.com/immich" : "zyperos.com/private-network", NULL } }, 4);
	}
	for (size_t k = 0; k < 2; k++) {
		snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
		smaller += column(f, "Tailscale's sign-in", (codepage_part[]){
			{ CODEPAGE_STEP, NULL, T(S_MESH_STEP_PHONE), NULL }, { CODEPAGE_STEP, NULL, T(SECOND[k]), NULL }, { CODEPAGE_STEP, NULL, T(S_MESH_STEP_ON), NULL },
			{ CODEPAGE_LINK, line, k ? "vpn.example.com/register/Ab3xyzAb3xyzAb3xyzAb3xyz" : "login.tailscale.com/a/1a2b3c4d5e6f", NULL } }, 4);
	}
	snprintf(line, sizeof line, T(S_MESH_COMPUTER), "192.168.100.200:8080/mesh", "4821");
	smaller += column(f, "Meshnet's sign-in", (codepage_part[]){
		{ CODEPAGE_STEP, NULL, T(S_MESH_STEP_SCAN), NULL }, { CODEPAGE_STEP, NULL, T(S_MESH_STEP_PASTE), NULL }, { CODEPAGE_STEP, NULL, T(S_MESH_STEP_ON), NULL },
		{ CODEPAGE_WORDS, NULL, line, NULL }, { CODEPAGE_WORDS, NULL, "zyperos-99.local:8080/mesh", NULL } }, 5);
	snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
	for (size_t k = 0; k < 2; k++)
		smaller += column(f, k ? "Suggest an Idea" : "Report a Bug", (codepage_part[]){
			{ CODEPAGE_WORDS, NULL, T(k ? S_REPORT_IDEA_SCAN : S_REPORT_SCAN), NULL }, { CODEPAGE_ADDRESS, line, "zyperos.com/board", NULL } }, 2);
	for (size_t k = 0; k < 2; k++)
		smaller += column(f, k ? "Last Step" : "Test This Build", (codepage_part[]){
			{ CODEPAGE_STEP, NULL, T(S_REPORT_TEST_SCAN), NULL }, { CODEPAGE_STEP, NULL, T(S_REPORT_TEST_TEST), NULL },
			{ CODEPAGE_STEP, NULL, T(k ? S_REPORT_TEST_AGAIN : S_REPORT_TEST_BACK), T(k ? S_REPORT_TEST_BACK : S_REPORT_TEST_AGAIN) } }, 3);
	smaller += column(f, "Pair From Away", (codepage_part[]){
		{ CODEPAGE_STEP, NULL, T(S_SYNC_AWAY_LINE), NULL }, { CODEPAGE_STEP, NULL, T(S_SYNC_AWAY_WAIT), NULL } }, 2);
	smaller += column(f, "Pair From Away, the ID as text", (codepage_part[]){
		{ CODEPAGE_WORDS, NULL, "MFZWI3D-BONSGYC YLTMRWG-C43ENR5 QXGZDMM-FZWI3DP WWWWWWW-WWWWWWW", NULL }, { CODEPAGE_WORDS, NULL, T(S_SYNC_AWAY_WAIT), NULL } }, 2);
	/* Player 2's panel (src/p2panel.c): 944 wide, a tile of 370 and 48 to the column */
	for (int who = 1; who <= 3; who++) {
		for (int net = 0; net < 2; net++) {
			codepage_part q[CODEPAGE_PARTS] = {
				{ CODEPAGE_NAME, T(S_HOTPANEL_NETWORK), "ZyperOS-7A2B", NULL },
				{ net ? CODEPAGE_CELLS : CODEPAGE_NAME, T(net ? S_PLAYER2_PIN : S_PANEL_PASSWORD), net ? "4071" : "q7mx-3kpa", NULL },
				{ CODEPAGE_WORDS, NULL, away, NULL } };
			char name[3][64];

			snprintf(away, sizeof away, T(S_PLAYER2_OR_OPEN), net ? "192.168.100.200/play" : "10.42.1.1/play");
			for (int k = 0; k < who; k++) {
				snprintf(name[k], sizeof name[k], T(S_PLAYER2_PLAYER), k + 2);
				q[3 + k] = (codepage_part){ CODEPAGE_ROW, name[k], T(k ? S_PLAYER2_WAITING : S_PLAYER2_CONNECTED), NULL };
			}
			snprintf(line, sizeof line, "Player 2's panel, %s, %d friends", net ? "a network" : "the hotspot", who);
			smaller += beside(f, line, q, 3 + who, 944 - 2 * 32 - 370 - 48, 370);
			q[0].kind = CODEPAGE_NAME;
			q[2] = (codepage_part){ CODEPAGE_LINK, net ? "192.168.100.200/play/" : "10.42.1.1/play/",
			                        "zyperos-99.local/play/", NULL };
			smaller += beside(f, "Player 2 with a local name", q, 3 + who, 944 - 2 * 32 - 370 - 48, 370);
		}
	}
	return smaller;
}

/* An address nobody would type is left out and the steps stay as large; and a
 * column with too much is not said to be whole */
static void left_out(const face *f)
{
	const hotfit_face at = { typed_wide, words_wide, words_lines, (void *)f };
	const codepage_part step = { CODEPAGE_STEP, NULL, "Scan the code with your phone.", NULL };
	codepage_part q[CODEPAGE_PARTS] = { step, step, step,
		{ CODEPAGE_LINK, "On a computer:", "vpn.example.com/register/0123456789012345678901234567890123456789012345678901234567890123", NULL } };
	hotfit_column c;

	hotfit_column_of(q, 4, HOT_COLUMN, 444, &at, &c);
	check(c.n == 3 && c.size != HOT_SUPPORT, "an address too long to type: %d parts, size %d", c.n, (int)c.size);
	for (int i = 0; i < CODEPAGE_PARTS; i++) q[i] = (codepage_part){ CODEPAGE_CELLS, "PIN", "4071", NULL };
	hotfit_column_of(q, CODEPAGE_PARTS, HOT_COLUMN, 444, &at, &c);
	check(!c.whole, "a column with more than it holds is not seen");
}

/* A source file; good until the next one */
static const char *source(const char *path)
{
	static char src[128 * 1024];
	FILE *f = fopen(path, "r");
	const size_t n = f ? fread(src, 1, sizeof src - 1, f) : 0;

	if (f) fclose(f);
	check(n > 0 && n < sizeof src - 1, "%s cannot be read whole", path);
	src[n] = '\0';
	return src;
}

/* The function `fn` of `src` (its first words) into `out`, false for none */
static bool function(const char *src, const char *fn, char *out, size_t size)
{
	const char *at = strstr(src, fn), *end = at ? strstr(at, "\n}\n") : NULL;

	if (!end || (size_t)(end - at) >= size) return false;
	snprintf(out, size, "%.*s", (int)(end - at), at);
	return true;
}

/* Text it draws is neither cut nor slid */
static bool draws_whole(const char *body) { return !strstr(body, "marquee") && !strstr(body, "fit_text"); }

/* The line under the title goes through the lines that are whole, never through
 * the lists' words(), which slides; the title may */
static bool sub_whole(const char *body)
{
	const char *w = body;

	if (!draws_whole(body) || !strstr(body, "hotpanel_lines(r, x, ") || !strstr(body, "sub_said(sub, name, ")) return false;
	while ((w = strstr(w, "words("))) {
		if (strncmp(w, "words(r, ft, heading,", 21)) return false;
		w++;
	}
	return true;
}

/* Nothing in the functions that draw them cuts or slides */
static void drawn_whole(void)
{
	static const char *FN[] = { "static void address_draw(", "void codepage_column(" };
	static char body[16 * 1024], bad[16 * 1024];
	const char *src = source("src/codepage.c");
	char *at;

	for (size_t i = 0; i < sizeof FN / sizeof FN[0]; i++) {
		check(function(src, FN[i], body, sizeof body), "src/codepage.c has no %s", FN[i]);
		check(draws_whole(body), "src/codepage.c, %s: it cuts or slides", FN[i]);
	}
	check(strstr(body, "CODEPAGE_ADDRESS) address_draw(r, x, ") != NULL, "src/codepage.c: the address does not go through address_draw");
	check(function(src, "void codepage_draw(", body, sizeof body) && strstr(body, "codepage_column(r, p,"), "src/codepage.c, codepage_draw: its column is not codepage_column");
	check(function(source("src/sharepanel.c"), "static void code_draw(", body, sizeof body) && strstr(body, "{ CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), "),
	      "src/sharepanel.c, code_draw: its address is no CODEPAGE_ADDRESS");
	check(function(source("src/xfer_screen.c"), "void hot_panel(", body, sizeof body) && strstr(body, "net ? CODEPAGE_ADDRESS : CODEPAGE_NAME, "),
	      "src/xfer_screen.c, hot_panel: its address is no CODEPAGE_ADDRESS");
	check(function(source("src/hotpanel.c"), "int hotpanel_lines(", body, sizeof body) && draws_whole(body), "src/hotpanel.c, hotpanel_lines: it cuts or slides");
	check(function(source("src/sharepanel.c"), "static void head_draw(", body, sizeof body), "src/sharepanel.c has no head_draw");
	check(sub_whole(body), "src/sharepanel.c, head_draw: the line under the title is cut or slides");
	/* The row against itself: the same function with that line drawn as a list's row */
	at = strstr(body, "hotpanel_lines(");
	if (at) {
		snprintf(bad, sizeof bad, "%.*swords(%s", (int)(at - body), body, at + strlen("hotpanel_lines("));
		check(!sub_whole(bad), "a line under the title that slides is not seen");
	}
	/* A name goes apart from its sentence, or the sentence would be shortened with it */
	check(function(source("src/shareview_screen.c"), "static void tv_show(", body, sizeof body), "src/shareview_screen.c has no tv_show");
	check(strstr(body, "p.name = v->name;") != NULL && !strstr(body, "snprintf(sub"), "src/shareview_screen.c, tv_show: the TV's name is put into its line there");
}

/* ---- the words ---------------------------------------------------------------- */

static int lines_of(const face *f, const char *s, int room, int most)
{
	char l[LB_MAX_LINES][LB_LINE];
	type t = { f, DS_TYPE_META, false };
	const int n = lb_fill(s, less(room), LB_MAX_LINES, wide, &t, l);

	check(n <= most, "%s: \"%s\" takes %d lines of %d, %d at most", lang_code(i18n_lang()), s, n, room, most);
	/* one word wider than the room would be cut */
	check(hotfit_all(s, l, n), "%s: \"%s\" has a word wider than %d", lang_code(i18n_lang()), s, room);
	return n;
}

/* ---- the line under the title of the other pages ------------------------------- */

/* DS_RING_WAIT_D, the ring before "Asking ...": src/ds/gauge.h needs SDL */
static int ring(void)
{
	const char *at = strstr(source("src/ds/gauge.h"), "#define DS_RING_WAIT_D");
	const int d = at ? atoi(at + strlen("#define DS_RING_WAIT_D")) : 0;

	check(d > 0, "src/ds/gauge.h has no DS_RING_WAIT_D");
	return d;
}

/* `id` with a TV's name in it, as private_name gives it, its tag first: on two
 * lines at most, the words round the name whole, and the name whole unless it is
 * `may_cut` */
static void named(const face *f, str_id id, const char *name, int room, bool may_cut)
{
	const char *say = T(id), *hole = strstr(say, "%s");
	char tagged[96], out[LB_LINE];
	type t = { f, DS_TYPE_META, false };
	size_t before, after, left;
	bool all;

	check(hole != NULL, "%s: \"%s\" has no place for a name", lang_code(i18n_lang()), say);
	if (!hole) return;
	snprintf(tagged, sizeof tagged, "\x02%s", name);
	all = hotfit_named(out, sizeof out, say, tagged, less(room), HOT_LINES, wide, &t);
	check(all, "%s: \"%s\" is wider than two lines of %d", lang_code(i18n_lang()), out, room);
	before = (size_t)(hole - say);
	after = strlen(hole + 2);
	left = strlen(out);
	check(left > before + after && !strncmp(out, say, before) && !strcmp(out + left - after, hole + 2),
	      "%s: \"%s\": the words round the name are not whole", lang_code(i18n_lang()), out);
	check(out[before] == '\x02', "%s: \"%s\": the name lost its tag", lang_code(i18n_lang()), out);
	check(may_cut || strstr(out, tagged), "%s: \"%s\": the name is cut", lang_code(i18n_lang()), out);
}

static void subs(const face *f, int ring_d)
{
	static const str_id PLAIN[] = { S_SCREENSHARE_TV_SLOW, S_SCREENSHARE_TV_HEADSET, S_SCREENSHARE_TV_NO_SOUND, S_SCREENSHARE_WIFI_GONE };
	static const str_id NAMED[] = { S_SCREENSHARE_TV_ASKING, S_SCREENSHARE_TV_SHOWS, S_SCREENSHARE_TV_CANNOT, S_SCREENSHARE_TV_TAKEN, S_SCREENSHARE_TV_GONE };
	/* 63 bytes, the most src/sharetv.c keeps: words, one word of the widest letter, and three bytes a letter */
	static const char *LONG[] = {
		"The Big Television in the Living Room of the House by the Sea 2",
		"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW",
		"客厅里的那台很大很大的电视机在窗户旁边的墙",
	};
	const int room = CANVAS_W - DS_INSET - DS_PAGE_HEAD_X;
	int two = 0;

	/* The list's first place begins where a second line would be */
	lines_of(f, T(S_SCREENSHARE_WHERE_SUB), room, 1);
	for (size_t i = 0; i < sizeof PLAIN / sizeof PLAIN[0]; i++) two += lines_of(f, T(PLAIN[i]), room, HOT_LINES) == 2;
	for (size_t i = 0; i < sizeof NAMED / sizeof NAMED[0]; i++) {
		const int r = NAMED[i] == S_SCREENSHARE_TV_ASKING ? room - ring_d - DS_HINT_GAP : room;

		named(f, NAMED[i], "Living Room TV", r, false);
		for (size_t k = 0; k < sizeof LONG / sizeof LONG[0]; k++) named(f, NAMED[i], LONG[k], r, true);
	}
	printf("  %-7s under the title of a TV's page: %d of its 4 plain lines on two\n", lang_code(i18n_lang()), two);
}

int main(void)
{
	static const char *LANGS[] = { "en", "zh-Hans", "es", "pt-BR", "fr", "de", "ja", "it", "vi", "ko", "ru" };
	face lexend = face_open("design/fonts/menu.ttf"), zh = face_open("design/fonts/zh-menu.otf"),
	     ja = face_open("design/fonts/ja-menu.otf"), ko = face_open("design/fonts/ko-menu.ttf"),
	     ru = face_open("design/fonts/ru-menu.ttf");
	const int ring_d = ring();

	tiles();
	left_out(&lexend);
	drawn_whole();
	/* A second line under the title of a TV's page ends over the art, which begins 24 units into the body */
	check(DS_PAGE_SUB_Y + DS_LINE_META + DS_TYPE_META / 2 <= DS_PAGE_BODY_Y + DS_SECTION, "a second line under the title meets the art");
	/* The rows against themselves: English's longest forced to one line does not pass for whole */
	{
		type t = { &lexend, DS_TYPE_META, false };
		char l[LB_MAX_LINES][LB_LINE], out[LB_LINE];
		const int wide_as = less(CANVAS_W - DS_INSET - DS_PAGE_HEAD_X);

		i18n_set(LANG_EN);
		check(!hotfit_named(out, sizeof out, "Waiting", "TV", wide_as, 1, wide, &t) && !out[0],
		      "a missing name slot must leave no stale subtitle");
		check(hotfit_named(out, sizeof out, "On %s", "TV 50%", wide_as, 1, wide, &t) && !strcmp(out, "On TV 50%"),
		      "a percent in a name stays literal");
		check(!hotfit_named(out, 4, "On %s", "TV", wide_as, 1, wide, &t) && !out[0],
		      "a short buffer cannot hold a partial subtitle");
		check(!hotfit_all(T(S_SCREENSHARE_TV_HEADSET), l, lb_fill(T(S_SCREENSHARE_TV_HEADSET), wide_as, 1, wide, &t, l)),
		      "a line cut at the end of one is not seen");
		check(!hotfit_named(out, sizeof out, "%s and a sentence round it that is much too long for the one line that it is given here", "TV", wide_as, 1, wide, &t),
		      "a sentence cut round its name is not seen");
	}

	for (size_t i = 0; i < sizeof LANGS / sizeof LANGS[0]; i++) {
		const face *f = !strcmp(LANGS[i], "zh-Hans") ? &zh : !strcmp(LANGS[i], "ja") ? &ja : !strcmp(LANGS[i], "ko") ? &ko
		              : !strcmp(LANGS[i], "ru") ? &ru : &lexend;
		static const str_id SUB[] = { S_MESH_GETTING_CODE, S_MESH_WAITING };
		static const str_id END[] = { S_MENU_NEEDS_WIFI, S_SCREENSHARE_WIFI_GONE, S_SCREENSHARE_NO_START,
		                              S_SCREENSHARE_NEWS_NO_PICTURE, S_SCREENSHARE_NEWS_STOPPED };
		/* The head's room, Zyper at most 15 grid steps wide; and with the
		 * three dots after its line */
		const int code = CANVAS_W - 2 * HOT_LEFT - 18 * DS_GRID;
		const int dots = 2 * DS_GRID + 3 * (3 * DS_GRID / 2) + 2 * DS_GRID;
		type title = { f, DS_TYPE_TITLE, false }, key = { f, DS_TYPE_SUPPORT, false };
		char who[96];

		i18n_set(lang_parse(LANGS[i]));
		check(!strcmp(lang_code(i18n_lang()), LANGS[i]), "no language %s", LANGS[i]);
		for (size_t k = 0; k < sizeof SUB / sizeof SUB[0]; k++) lines_of(f, T(SUB[k]), code - dots, 1);
		for (int v = 1; v <= 4; v++) {
			snprintf(who, sizeof who, TN(S_SCREENSHARE_VALUE_WATCHING, v), v);
			lines_of(f, who, code - dots, 1);
			snprintf(who, sizeof who, TN(S_HOTPANEL_JOINED, v), v);
			lines_of(f, who, code - dots, 1);
		}
		lines_of(f, T(S_XFER_WIFI_GONE), code, 1);
		lines_of(f, T(S_XFER_CABLE_UNPLUGGED), code, 1);
		/* as large as it fits, and whole in the smaller words */
		check(words_wide((void *)f, HOT_SUPPORT, T(S_MESH_NEED_PRICES)) <= code && words_wide((void *)f, HOT_SUPPORT, T(S_IMMICH_NEED_LINE)) <= code,
		      "%s: the line of What You Need is cut", LANGS[i]);
		{
			static const str_id SAID[] = { S_REPORT_SENDING, S_REPORT_SAVING, S_REPORT_SENT, S_REPORT_SAVED, S_REPORT_SAVED_NO_WIFI,
			                               S_REPORT_NOT_SENT, S_REPORT_NOT_SAVED, S_REPORT_LIMIT, S_XFER_WAITING };

			for (size_t k = 0; k < sizeof SAID / sizeof SAID[0]; k++)
				check(words_wide((void *)f, HOT_SUPPORT, T(SAID[k])) <= code - dots, "%s: \"%s\" is wider than the line under the title", LANGS[i], T(SAID[k]));
			snprintf(who, sizeof who, T(S_REPORT_TEST_SENDING), 100);
			lines_of(f, who, code - dots, 1);
			check(!strstr(T(S_REPORT_SENDING), "\xe2\x80\xa6") && !strstr(T(S_REPORT_SAVING), "\xe2\x80\xa6"),
			      "%s: a line with its dots drawn has them in its words too", LANGS[i]);
		}
		snprintf(who, sizeof who, T(S_MESH_TOKEN_REFUSED), "Nord");
		lines_of(f, who, code, 1);
		printf("  %-7s %d of a page's columns with smaller words\n", LANGS[i], pages(f));
		/* An end's line, on the page with no code any more */
		for (size_t k = 0; k < sizeof END / sizeof END[0]; k++) lines_of(f, T(END[k]), code, HOT_LINES);
		/* The title, and the two keys at the foot: their words, and for each a glyph and
		 * its gaps, an inset and a line of **meta** */
		check(wide(&title, T(S_SCREENSHARE_ROW)) <= less(code) && wide(&title, T(S_SYSMENU_XFER_WIFI)) <= less(code), "%s: the title is wider than the page", LANGS[i]);
		check(wide(&key, T(S_KEYHINT_CLOSE)) + wide(&key, T(S_SCREENSHARE_STOP)) + 2 * (DS_INSET + DS_LINE_META) <= CANVAS_W - 2 * DS_INSET,
		      "%s: the keys are wider than the foot", LANGS[i]);
		subs(f, ring_d);
	}
	free(lexend.d); free(zh.d); free(ja.d); free(ko.d);
	printf(fails ? "check-hotfit: %d FAILED\n" : "check-hotfit: ok\n", fails);
	return fails != 0;
}
