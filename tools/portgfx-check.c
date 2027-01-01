/* A port's Graphics (src/portgfx.h): which ports have the choice, what each
 * starts with, and the system's library, over made-up ports in a folder of
 * its own. No SDL, no device.
 *
 *     make check-portgfx */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/portgfx.h"

static int fails;

/* A handheld's own list (its profile's vulkan_ports) */
#define FASTER "Celeste.sh|Other.sh"

#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL %s\n", what); fails++; } else printf("  ok   %s\n", what); } while (0)

static void put(const char *dir, const char *rel, const char *text)
{
	char path[1024], *slash;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, rel);
	for (slash = strchr(path + strlen(dir) + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
	if (!(f = fopen(path, "w"))) { printf("  FAIL cannot write %s\n", path); fails++; return; }
	fputs(text, f);
	fclose(f);
}

/* A small ELF (64-bit, little-endian) with a dynamic symbol table: each
 * name defined, but one that starts with "?" (written without it), which
 * is only asked for, as a library names what it takes from another */
static void wr(unsigned char *p, unsigned long long v, int bytes)
{
	int i;

	for (i = 0; i < bytes; i++) p[i] = (unsigned char)(v >> (8 * i));
}

static void put_elf(const char *dir, const char *rel, const char *const *names, int n)
{
	static unsigned char b[8192];
	char path[1024];
	unsigned long long stroff = 64, strlen_ = 1, symoff, shoff;
	FILE *f;
	int i;

	memset(b, 0, sizeof b);
	memcpy(b, "\177ELF", 4);
	b[4] = 2;
	b[5] = 1;
	for (i = 0; i < n; i++) strlen_ += strlen(names[i] + (names[i][0] == '?')) + 1;
	symoff = stroff + strlen_;
	shoff = symoff + 24ull * (unsigned)(n + 1);
	wr(b + 0x28, shoff, 8);
	wr(b + 0x3a, 64, 2);
	wr(b + 0x3c, 3, 2);
	{
		unsigned long long at = 1;

		for (i = 0; i < n; i++) {
			const char *nm = names[i] + (names[i][0] == '?');
			unsigned char *sym = b + symoff + 24ull * (unsigned)(i + 1);

			memcpy(b + stroff + at, nm, strlen(nm));
			wr(sym, at, 4);
			wr(sym + 6, names[i][0] == '?' ? 0 : 1, 2);
			at += strlen(nm) + 1;
		}
	}
	/* section 1: the symbols (type 11), their names in section 2 (type 3) */
	wr(b + shoff + 64 + 4, 11, 4);
	wr(b + shoff + 64 + 0x18, symoff, 8);
	wr(b + shoff + 64 + 0x20, 24ull * (unsigned)(n + 1), 8);
	wr(b + shoff + 64 + 0x28, 2, 4);
	wr(b + shoff + 64 + 0x38, 24, 8);
	wr(b + shoff + 128 + 4, 3, 4);
	wr(b + shoff + 128 + 0x18, stroff, 8);
	wr(b + shoff + 128 + 0x20, strlen_, 8);
	put(dir, rel, "");
	snprintf(path, sizeof path, "%s/%s", dir, rel);
	if (!(f = fopen(path, "wb"))) { printf("  FAIL cannot write %s\n", path); fails++; return; }
	fwrite(b, 1, (size_t)(shoff + 3 * 64), f);
	fclose(f);
}

int main(void)
{
	char dir[] = "/tmp/portgfx-check-XXXXXX", sys[1100], key[128], cmd[1200], lib[2048];

	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	printf("check-portgfx: a port's Graphics row\n");

	/* An FNA port as PortMaster installs it: port.json names its script
	 * and its folder, its FNA3D one folder down */
	put(dir, "Celeste.sh", "#!/bin/bash\n");
	put(dir, "celeste/port.json", "{\"items\": [\"Celeste.sh\", \"celeste/\"], \"attr\": {\"title\": \"Celeste\"}}\n");
	put(dir, "celeste/libs/libFNA3D.so.0", "so");
	/* One with the library at its folder's top, and no port.json: its
	 * script names the folder */
	put(dir, "Brawl.sh", "#!/bin/bash\nGAMEDIR=\"/$directory/ports/brawl\"\n");
	put(dir, "brawl/libFNA3D.so.0", "so");
	/* A port that is no FNA game */
	put(dir, "Star Farm.sh", "#!/bin/bash\n");
	put(dir, "starfarm/port.json", "{\"items\": [\"Star Farm.sh\", \"starfarm/\"], \"attr\": {\"title\": \"Star Farm\"}}\n");
	put(dir, "starfarm/libs/libSDL2-2.0.so.0", "so");
	/* PortMaster's own folder is no port's, whatever is in it */
	put(dir, "PortMaster.sh", "#!/bin/bash\n");
	put(dir, "PortMaster/libs/libFNA3D.so.0", "so");

	CHECK(portgfx_fna(dir, "Celeste.sh", lib, sizeof lib) && strstr(lib, "/celeste/libs/libFNA3D.so.0"), "a port with libFNA3D.so.0 in its libs folder is an FNA game");
	CHECK(portgfx_fna(dir, "Brawl.sh", lib, sizeof lib) && strstr(lib, "/brawl/libFNA3D.so.0"), "one with it at its folder's top, the folder named by its script, too");
	CHECK(!portgfx_fna(dir, "Star Farm.sh", NULL, 0), "a port without one is not");
	CHECK(!portgfx_fna(dir, "PortMaster.sh", NULL, 0), "PortMaster is no port");
	CHECK(!portgfx_fna(dir, "Gone.sh", NULL, 0), "nor a script that is not there");

	CHECK(!strcmp(portgfx_word(NULL, FASTER, "Celeste.sh", true), PORTGFX_VULKAN), "Celeste, measured faster, starts with Vulkan");
	CHECK(!strcmp(portgfx_word(NULL, NULL, "Celeste.sh", true), PORTGFX_OPENGL) && !strcmp(portgfx_word(NULL, "", "Celeste.sh", true), PORTGFX_OPENGL),
	      "and with OpenGL on a handheld where it was not");
	CHECK(!strcmp(portgfx_word("vulkan", NULL, "Celeste.sh", true), PORTGFX_VULKAN), "where the player's Vulkan is kept all the same");
	CHECK(portgfx_measured("A.sh|Celeste.sh", "Celeste.sh") && !portgfx_measured(FASTER, "Celeste") &&
	      !portgfx_measured("Celeste.sh.old", "Celeste.sh") && !portgfx_measured(FASTER, ""), "a whole name of the list, no part of one");
	CHECK(!strcmp(portgfx_word("", FASTER, "Brawl.sh", true), PORTGFX_OPENGL), "a port not measured starts with OpenGL");
	CHECK(!strcmp(portgfx_word("opengl", FASTER, "Celeste.sh", true), PORTGFX_OPENGL), "the player's OpenGL over Celeste's start");
	CHECK(!strcmp(portgfx_word("vulkan", FASTER, "Brawl.sh", true), PORTGFX_VULKAN), "the player's Vulkan for another port");
	CHECK(!strcmp(portgfx_word("metal", FASTER, "Brawl.sh", true), PORTGFX_OPENGL), "a word that is neither is the port's start");
	CHECK(!strcmp(portgfx_word(NULL, FASTER, "Celeste.sh", false), PORTGFX_OPENGL), "a port named as Celeste that is no FNA game starts with OpenGL");
	CHECK(!strcmp(portgfx_word("vulkan", FASTER, "Celeste.sh", false), PORTGFX_VULKAN), "and with Vulkan where the player picked it");
	CHECK(!strcmp(portgfx_other(PORTGFX_OPENGL), PORTGFX_VULKAN) && !strcmp(portgfx_other(PORTGFX_VULKAN), PORTGFX_OPENGL),
	      "each steps to the other");
	CHECK(!strcmp(portgfx_name(PORTGFX_VULKAN), "Vulkan") && !strcmp(portgfx_name(PORTGFX_OPENGL), "OpenGL"), "their names");
	portgfx_key("PRT", "Celeste.sh", key, sizeof key);
	CHECK(!strcmp(key, "graphics.PRT.Celeste.sh"), "kept as graphics.<TAG>.<file>");

	/* The note of a start with Vulkan that drew nothing */
	snprintf(sys, sizeof sys, "%s/failed", dir);
	CHECK(!portgfx_failed_key(sys, key, sizeof key), "no file: no port's Vulkan failed");
	put(dir, "failed", "graphics.PRT.Celeste.sh\n");
	CHECK(portgfx_failed_key(sys, key, sizeof key) && !strcmp(key, "graphics.PRT.Celeste.sh"), "its key, without the line's end");
	put(dir, "failed", "display.PRT\n");
	CHECK(!portgfx_failed_key(sys, key, sizeof key), "a line that is no Graphics key is none");
	put(dir, "failed", "graphics.\n");
	CHECK(!portgfx_failed_key(sys, key, sizeof key), "nor the key's start alone");
	put(dir, "failed", "");
	CHECK(!portgfx_failed_key(sys, key, sizeof key), "nor an empty file");

	/* The system's library, by $ZYPEROS_FNA3D here */
	snprintf(sys, sizeof sys, "%s/sys", dir);
	setenv("ZYPEROS_FNA3D", sys, 1);
	CHECK(!portgfx_system(), "a system without ZyperOS's FNA3D has no choice to offer");
	put(dir, "sys/libFNA3D.so.0", "");
	CHECK(!portgfx_system(), "nor one where the file is empty");
	put(dir, "sys/libFNA3D.so.0", "so");
	CHECK(portgfx_system(), "one with it has");

	/* Whether ZyperOS's FNA3D can stand in for a port's own: by the
	 * functions each has */
	{
		static const char *const OURS[] = { "FNA3D_CreateDevice", "FNA3D_Clear", "FNA3D_SwapBuffers", "SDL_helper",
		                                    "?SDL_Init" };
		static const char *const SAME[] = { "FNA3D_SwapBuffers", "FNA3D_CreateDevice", "FNA3D_Clear", "?SDL_Init" };
		static const char *const OLDER[] = { "FNA3D_CreateDevice", "FNA3D_Clear", "?FNA3D_NotHere" };
		static const char *const NEWER[] = { "FNA3D_CreateDevice", "FNA3D_Clear", "FNA3D_SwapBuffers",
		                                     "FNA3D_NewIn2400" };
		static const char *const NONE[] = { "SDL_Init", "?FNA3D_Clear" };
		char at[1200];

		put_elf(dir, "sys/libFNA3D.so.0", OURS, 5);
		put_elf(dir, "fit/same.so", SAME, 4);
		put_elf(dir, "fit/older.so", OLDER, 3);
		put_elf(dir, "fit/newer.so", NEWER, 4);
		put_elf(dir, "fit/none.so", NONE, 2);
		put(dir, "fit/text.so", "so");
#define FITS(name) (snprintf(at, sizeof at, "%s/fit/" name, dir), portgfx_fits(at))
		CHECK(FITS("same.so"), "a port's FNA3D with the same functions as ZyperOS's fits");
		CHECK(FITS("older.so"), "one with fewer fits (what it only asks for does not count)");
		CHECK(!FITS("newer.so"), "one with a function ZyperOS's lacks does not");
		CHECK(!FITS("none.so"), "a library with no FNA3D function of its own does not");
		CHECK(!FITS("text.so"), "nor a file that is no ELF");
		CHECK(!FITS("gone.so"), "nor one that is not there");
		put(dir, "sys/libFNA3D.so.0", "so");
		CHECK(!FITS("same.so"), "and nothing fits a system library that is no ELF");
	}

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	if (system(cmd) != 0) printf("  (left %s)\n", dir);
	if (fails) { printf("check-portgfx: %d failure(s)\n", fails); return 1; }
	printf("check-portgfx: ok\n");
	return 0;
}
