/* A rewind's picture (src/tapelook.h): its sizes, its speeds, a game's name,
 * and that no strength, size or moment of it reads or writes past a picture
 * (built with the address sanitizer). How it looks is the eye's to judge. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tapelook.h"

static int g_fail, g_pass;
static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}
static void name(const char *path, int most, const char *want)
{
	char got[64];

	tape_name(path, got, sizeof got, most);
	if (strcmp(got, want)) printf("  \"%s\" gave \"%s\"\n", path, got);
	ck(!strcmp(got, want), want);
}

int main(void)
{
	static const int size[][2] = { { 1, 1 }, { 96, 64 }, { 160, 144 }, { 160, 102 }, { 240, 160 }, { 256, 224 }, { 320, 240 }, { 640, 480 }, { 224, 320 } };
	unsigned i, j, w;
	int ow, oh;

	for (i = 0; i < sizeof size / sizeof size[0]; i++)
		for (j = 2; j <= 4; j += 2) {
			const int W = size[i][0], H = size[i][1];
			uint8_t *px = malloc((size_t)(W * H) * j);
			bool all = true;

			memset(px, 0xff, (size_t)(W * H) * j);
			tape_begin();
			for (w = 0; w < 240; w++) {
				const tape_look l = { .k = (w % 9) / 8.0, .worn = (w % 7) / 6.0, .forward = w & 1, .slow = w % 5 == 0, .still = w % 10 ? 0 : 1000, .still_y = (w % 7) / 7.0, .slow_ms = (uint64_t)w * 40, .gone = (w % 11) / 10.0,
				                      .top = "REW <<", .under = "-0:17", .foot = "A GAME WITH A LONG NAME!" };
				const uint32_t *o = tape_draw(px, W, H, (size_t)W * (size_t)j, (int)j, &l, w * 50, &ow, &oh);

				all = all && o && ow % W == 0 && oh == H * (ow / W) && oh >= 200 && !(o[ow * oh - 1] >> 24);
			}
			ck(all, "a picture of every size, look and moment");
			free(px);
		}
	/* A clip's buttons: on every size a picture has, none past its edge, and
	 * the picture no other size once they have faded */
	{
		static const char *const key[8][2] = { { "B", "BACK" }, { "A", "PAUSE" }, { "Y", "NORMAL" }, { "X", "DETAILS" },
			{ "< / >", "SEEK" }, { "L1/R1", "CLIP" }, { "L2/R2", "REWIND" }, { "MENU", "HELP" } };

		for (i = 0; i < sizeof size / sizeof size[0]; i++) {
			const int W = size[i][0], H = size[i][1];
			uint8_t *px = calloc((size_t)(W * H), 4);
			tape_look l = { .gone = 1.0, .foot_gone = 1.0, .bar = 1.0, .keys = key, .nkeys = 8, .keys_on = 1.0 };
			const uint32_t *o = tape_draw(px, W, H, (size_t)W * 4, 4, &l, 1000, &ow, &oh);
			const int was = ow;
			long lit = 0, edge = 0;

			for (int y = 0; o && y < oh; y++)
				for (int x = 0; x < ow; x++)
					if ((o[y * ow + x] & 255) > 60) { lit++; edge += x > ow - 6; }
			ck(o && ow >= 500 && lit > 400 && !edge, "a clip's buttons have room on every picture");
			l.keys_on = 0;
			ck(tape_draw(px, W, H, (size_t)W * 4, 4, &l, 1100, &ow, &oh) && ow == was, "and it stays as large without them");
			free(px);
		}
	}
	/* A picture that stands still is the game's own once its noise has gone,
	 * colors in place, and with no tape at all (a clip a picture at a time) */
	{
		uint32_t px[256 * 224];
		tape_look l = { .k = 1.0, .forward = true, .slow = true, .still = 1000, .still_y = .5, .gone = 1.0, .foot_gone = 1.0, .top = "STILL", .under = "0:01" };
		bool same[3] = { true, true, true };

		for (i = 0; i < 256 * 224; i++) px[i] = (i * 2654435761u >> 7) & 0xffffff;
		for (w = 0; w < 3; w++) {
			static const uint64_t since[3] = { 200, 1400, 0 };
			const uint32_t *o;

			l.slow_ms = since[w];
			l.k = w == 2 ? 0.0 : 1.0;
			o = tape_draw(px, 256, 224, 256 * 4, 4, &l, 5000, &ow, &oh);
			for (i = 0; o && i < (unsigned)(ow * oh); i++)
				same[w] = same[w] && o[i] == px[(i / (unsigned)ow) / (unsigned)(ow / 256) * 256 + (i % (unsigned)ow) / (unsigned)(ow / 256)];
			same[w] = same[w] && o;
		}
		ck(!same[0], "a tape held still has its noise at first");
		ck(same[1], "and then every pixel is the game's");
		ck(same[2], "with no tape on it, from the first");
	}
	tape_free();

	ck(tape_speed(0) == 1.5 && tape_speed(1000) == 1.5, "1.5x for a second");
	ck(tape_speed(3000) == 4.0 && tape_speed(5500) == 6.0 && tape_speed(60000) == 6.0, "4x at 3 s, 6x from 5.5");
	ck(tape_worn(1.5) == 0.0 && tape_worn(6.0) == 1.0, "worn from 2.5x to 6x");

	name("/mnt/SDCARD/Roms/SNES/Donkey Kong Country (USA) (Rev 2).sfc", 24, "DONKEY KONG COUNTRY");
	name("Mega Man X (World) (Rev 1) (Mega Man X Legacy Collection).zip", 24, "MEGA MAN X");
	name("1943 - The Battle of Midway (USA).nes", 19, "1943");
	name("Wario Land 4.hive", 24, "WARIO LAND 4");
	name("A Very Long Name Of A Game.gb", 12, "A VERY LO...");
	name("Pok\xc3\xa9mon Red [!].gb", 24, "POKMON RED");
	name("", 24, "");
	printf("tapelook: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
