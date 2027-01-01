/* Which ports can start with Vulkan (src/portvk.h), over made-up ports in a
 * folder of its own: small ELF files made here. No SDL, no device.
 *
 *     make check-portvk */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/portvk.h"

static int fails;
static char dir[] = "/tmp/portvk-check-XXXXXX";

#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL %s\n", what); fails++; } else printf("  ok   %s\n", what); } while (0)

static void bytes(const char *rel, const void *data, size_t n)
{
	char path[1024], *slash;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, rel);
	for (slash = strchr(path + strlen(dir) + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
	if (!(f = fopen(path, "wb"))) { printf("  FAIL cannot write %s\n", path); fails++; return; }
	fwrite(data, 1, n, f);
	fclose(f);
}

static void put(const char *rel, const char *text) { bytes(rel, text, strlen(text)); }

static void wr(unsigned char *p, unsigned long long v, int n)
{
	int i;

	for (i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i));
}

/* An ELF of `bits` for ARM: a program where `interp`, else a library. `names`
 * into its symbols, asked for, or its own with a "=" in front, or a library it
 * asks for with a "@"; NULL ends them */
static void elf(const char *rel, int bits, bool interp, const char *const *names)
{
	static unsigned char b[16384];
	const bool wide = bits == 64;
	unsigned long long str = 0x200, at = 1, sym = 0x1000 + 24, shoff = 0x2000;
	int i;

	memset(b, 0, sizeof b);
	memcpy(b, "\177ELF", 4);
	b[4] = wide ? 2 : 1;
	b[5] = 1;
	wr(b + 16, 3, 2);                                 /* ET_DYN */
	wr(b + 18, wide ? 183 : 40, 2);
	wr(b + (wide ? 32 : 28), 0x80, wide ? 8 : 4);     /* one program header */
	wr(b + (wide ? 54 : 42), wide ? 56 : 32, 2);
	wr(b + (wide ? 56 : 44), 1, 2);
	wr(b + 0x80, interp ? 3 : 1, 4);
	if (wide) {
		wr(b + 40, shoff, 8);
		wr(b + 58, 64, 2);
		wr(b + 60, 3, 2);
	}
	for (i = 0; names && names[i]; i++) {
		const char *n = names[i] + (names[i][0] == '=' || names[i][0] == '@');

		memcpy(b + str + at, n, strlen(n));
		if (names[i][0] != '@') {
			wr(b + sym, at, 4);
			wr(b + sym + 6, names[i][0] == '=', 2);
			sym += 24;
		}
		at += strlen(n) + 1;
	}
	wr(b + shoff + 64 + 4, 11, 4);                    /* SHT_DYNSYM, its names in section 2 */
	wr(b + shoff + 64 + 24, 0x1000, 8);
	wr(b + shoff + 64 + 32, sym - 0x1000, 8);
	wr(b + shoff + 64 + 40, 2, 4);
	wr(b + shoff + 128 + 24, str, 8);
	wr(b + shoff + 128 + 32, at, 8);
	bytes(rel, b, 0x2100);
}

/* A port as PortMaster installs it: its folder, by the name its script gives */
static void port(const char *script, const char *folder, const char *lines)
{
	char text[2048];

	snprintf(text, sizeof text, "#!/bin/bash\nGAMEDIR=\"/$directory/ports/%s\"\ncd $GAMEDIR\n%s", folder, lines);
	put(script, text);
}

int main(void)
{
	static const char *const ES2[] = { "@libGLESv2.so.2", "glDrawElements", "glClear", NULL };
	static const char *const ES3[] = { "@libGLESv2.so.2", "glDrawElements", "glBindVertexArray", NULL };
	static const char *const ES3_OWN[] = { "@libGLESv2.so.2", "=glBindVertexArray", "glBindVertexArrayOES", NULL };
	static const char *const DESKTOP[] = { "@libGL.so.1", "glBindVertexArray", NULL };
	static const char *const VK[] = { "@libGLESv2.so.2", "vkGetInstanceProcAddr", "glBindVertexArray", NULL };
	static const char *const VK_LIB[] = { "@libvulkan.so.1", NULL };
	static const char *const VK_SDL[] = { "SDL_Vulkan_CreateSurface", NULL };
	static const char *const VK_ITS[] = { "=vkCreateInstance", NULL };
	char sys[1100], cmd[1200];

	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	printf("check-portvk: which ports can start with Vulkan\n");

	snprintf(sys, sizeof sys, "%s/sys", dir);
	setenv("ZYPEROS_VULKAN", sys, 1);
	CHECK(!portvk_system(false) && !portvk_system(true), "a system without the second Mesa has none");
	put("sys/vulkan.json", "");
	CHECK(!portvk_system(false), "nor one where its driver's file is empty");
	put("sys/vulkan.json", "{}");
	CHECK(portvk_system(false) && !portvk_system(true), "with the driver's file: Vulkan, and no OpenGL through it");
	put("sys/egl.json", "{}");
	CHECK(portvk_system(false) && portvk_system(true), "with Zink's file too: both");

	port("Lovely.sh", "lovely", "$GPTOKEYB \"love.${DEVICE_ARCH}\" -c lovely.gptk &\n./love.${DEVICE_ARCH} game\n");
	elf("lovely/love.aarch64", 64, true, ES2);
	elf("lovely/love.armhf", 32, true, ES2);
	CHECK(portvk_port(dir, "Lovely.sh") == PORTVK_GL, "a 64-bit program with OpenGL ES 2: through Zink, its 32-bit twin beside it");
	elf("lovely/love.aarch64", 64, true, ES3);
	CHECK(portvk_port(dir, "Lovely.sh") == PORTVK_NONE, "one that asks the ES library for a function of ES 3 has no choice");
	elf("lovely/love.aarch64", 64, true, ES3_OWN);
	CHECK(portvk_port(dir, "Lovely.sh") == PORTVK_GL, "a function of that name of its own, or an extension's, is none");
	elf("lovely/love.aarch64", 64, true, DESKTOP);
	CHECK(portvk_port(dir, "Lovely.sh") == PORTVK_GL, "nor is one asked of desktop OpenGL, where 2.1 has it");
	unlink(strcat(strcpy(cmd, dir), "/lovely/love.aarch64"));
	CHECK(portvk_port(dir, "Lovely.sh") == PORTVK_NONE, "the 32-bit program alone has no choice");

	port("Andreas.sh", "andreas", "./gta_sa\n");
	elf("andreas/gta_sa", 64, true, VK);
	CHECK(portvk_port(dir, "Andreas.sh") == PORTVK_OWN, "a program that asks for Vulkan has its own, whatever its OpenGL is");
	elf("andreas/gta_sa", 64, true, VK_LIB);
	CHECK(portvk_port(dir, "Andreas.sh") == PORTVK_OWN, "so has one that loads the Vulkan library");
	elf("andreas/gta_sa", 64, true, VK_SDL);
	CHECK(portvk_port(dir, "Andreas.sh") == PORTVK_OWN, "and one that makes its Vulkan surface with SDL");
	elf("andreas/gta_sa", 64, true, VK_ITS);
	CHECK(portvk_port(dir, "Andreas.sh") == PORTVK_GL, "a Vulkan function that it has itself says nothing");

	port("Maker.sh", "maker", "export PORT_32BIT=\"Y\"\n./gmloader game.apk\n");
	elf("maker/gmloader", 64, true, ES2);
	CHECK(portvk_port(dir, "Maker.sh") == PORTVK_NONE, "a port that says it is a 32-bit one has no choice");
	port("Maker.sh", "maker", "# export PORT_32BIT=\"Y\"\n./gmloader game.apk\n");
	CHECK(portvk_port(dir, "Maker.sh") == PORTVK_GL, "a comment that says so does not count");
	port("Maker.sh", "maker", "./splash s.png &\n$GPTOKEYB \"gmloader\" &\n./gmloader game.apk\n");
	elf("maker/splash", 64, true, ES2);
	elf("maker/gmloader", 32, true, ES2);
	CHECK(portvk_port(dir, "Maker.sh") == PORTVK_NONE, "a 64-bit helper beside a 32-bit game has no choice");
	port("Maker.sh", "maker", "./splash s.png &\n./gmloader game.apk\n");
	CHECK(portvk_port(dir, "Maker.sh") == PORTVK_NONE, "nor where the script does not say which of them plays");

	port("Four.sh", "four", "$controlfolder/runtimes/weston_pkg_0.2/westonwrap.sh ./four.aarch64\n");
	elf("four/four.aarch64", 64, true, ES2);
	CHECK(portvk_port(dir, "Four.sh") == PORTVK_NONE, "a port that starts Weston has no choice");

	port("Four.sh", "four", "$raloc/retroarch $raconf -L $GAMEDIR/four_libretro.so\n");
	CHECK(portvk_port(dir, "Four.sh") == PORTVK_NONE, "nor one that asks for RetroArch, which is not here");

	port("Four.sh", "four", "$controlfolder/libs/crusty.squashfs\n./four.aarch64\n");
	CHECK(portvk_port(dir, "Four.sh") == PORTVK_NONE, "nor one that runs in crusty, whose own picture comes first");

	port("Frt.sh", "frt", "runtime=\"frt_3.5.2\"\n\"$runtime\" --main-pack game.pck\n");
	put("frt/game.pck", "GDPC");
	CHECK(portvk_port(dir, "Frt.sh") == PORTVK_GL, "one that runs in PortMaster's runtime, with no program of its own");
	put("Loose.sh", "#!/bin/bash\nexit 0\n");
	CHECK(portvk_port(dir, "Loose.sh") == PORTVK_NONE, "a script with no folder of its own has no choice");
	CHECK(portvk_port(dir, "Gone.sh") == PORTVK_NONE, "nor has one that is not there");
	put("PortMaster.sh", "#!/bin/bash\nGAMEDIR=\"/$directory/ports/lovely\"\n");
	CHECK(portvk_port(dir, "PortMaster.sh") == PORTVK_NONE, "nor PortMaster");

	/* What a card can hold in a program's place */
	port("Broken.sh", "broken", "./broken.bin\n");
	bytes("broken/broken.bin", "\177ELF\2\1", 6);
	CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "a program cut off says nothing, and the start will");
	{
		static unsigned char b[0x2100];
		char path[1024];
		FILE *f;

		elf("broken/broken.bin", 64, true, VK);
		snprintf(path, sizeof path, "%s/broken/broken.bin", dir);
		f = fopen(path, "rb");
		if (!f || fread(b, 1, sizeof b, f) != sizeof b) { printf("  FAIL cannot read %s\n", path); fails++; }
		if (f) fclose(f);
		wr(b + 0x2000 + 64 + 32, 1ull << 40, 8);
		bytes("broken/broken.bin", b, sizeof b);
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "nor does one whose table says it is a terabyte");
		wr(b + 0x2000 + 64 + 32, 24 * 5, 8);
		wr(b + 0x2000 + 64 + 40, 77, 4);
		bytes("broken/broken.bin", b, sizeof b);
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "nor one whose names are in a section that is not there");
		/* The names' own header, whole, one place past the last */
		memcpy(b + 0x2000 + 3 * 64, b + 0x2000 + 2 * 64, 64);
		wr(b + 0x2000 + 64 + 40, 3, 4);
		bytes("broken/broken.bin", b, sizeof b);
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "nor one whose names are in a section past its last");
		wr(b + 0x2000 + 64 + 40, 2, 4);
		bytes("broken/broken.bin", b, sizeof b);
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_OWN, "and with its tables right again it has Vulkan");
		/* Tables that are there, and larger than any program's: not read
		 * into the launcher's memory. The files are mostly a hole */
		wr(b + 0x2000 + 64 + 32, 24 * 400000, 8);
		bytes("broken/broken.bin", b, sizeof b);
		if (truncate(path, 10 << 20)) { printf("  FAIL cannot make %s larger\n", path); fails++; }
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "one with 9 MB of symbols is not read");
		wr(b + 0x2000 + 64 + 32, 24 * 5, 8);
		wr(b + 0x2000 + 128 + 32, 9 << 20, 8);
		bytes("broken/broken.bin", b, sizeof b);
		if (truncate(path, 10 << 20)) { printf("  FAIL cannot make %s larger\n", path); fails++; }
		CHECK(portvk_port(dir, "Broken.sh") == PORTVK_GL, "nor one with 9 MB of names");
	}

	/* The launcher's own thread reads a port: one made to take long must not
	 * hold it. 5000 files whose names are all but in a script as long as is
	 * read; the processor's time, so that other work here does not count */
	{
		static char text[(32 << 10) + 2];
		const char *head = "#!/bin/bash\nGAMEDIR=\"/$directory/ports/long\"\n./long.bin\n";
		char name[1200], stem[64];
		clock_t t;
		size_t i;
		int k;

		memset(text, 'a', sizeof text);
		memcpy(text, head, strlen(head));
		for (i = strlen(head) + 79; i < sizeof text; i += 80) text[i] = '\n';
		memset(stem, 'a', sizeof stem);
		stem[sizeof stem - 1] = '\0';
		elf("long/long.bin", 64, true, ES2);
		for (k = 0; k < 5000; k++) {
			snprintf(name, sizeof name, "long/%sb%05d", stem, k);
			put(name, "");
		}
		text[32 << 10] = '\0';
		put("Long.sh", text);
		t = clock();
		CHECK(portvk_port(dir, "Long.sh") == PORTVK_GL, "a script of 32 KB is read whole");
		t = clock() - t;
		printf("       (%.3f s for 5000 files)\n", (double)t / CLOCKS_PER_SEC);
		CHECK(t < CLOCKS_PER_SEC / 2, "and thousands of files beside it take no time worth a word");
		text[32 << 10] = 'a';
		put("Long.sh", text);
		CHECK(portvk_port(dir, "Long.sh") == PORTVK_NONE, "one letter more, and the port has no choice: no guess from its first part");
	}

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	if (system(cmd) != 0) printf("  (left %s)\n", dir);
	if (fails) { printf("check-portvk: %d failure(s)\n", fails); return 1; }
	printf("check-portvk: ok\n");
	return 0;
}
