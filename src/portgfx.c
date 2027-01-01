/* SPDX-License-Identifier: GPL-3.0-only */
/* Graphics, a port's own row: src/portgfx.h */
#include "portgfx.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "card2io.h"
#include "portinfo.h"

#define FNA3D_LIB "libFNA3D.so.0"
#define FNA3D_SYSTEM "/usr/lib/fna3d"

static void system_lib(char *path, size_t n)
{
	const char *dir = getenv("ZYPEROS_FNA3D");

	snprintf(path, n, "%s/%s", dir && dir[0] ? dir : FNA3D_SYSTEM, FNA3D_LIB);
}

bool portgfx_system(void)
{
	char path[512];
	struct stat st;

	system_lib(path, sizeof path);
	return stat(path, &st) == 0 && st.st_size > 0;
}

/* A library's own FNA3D_ functions: the defined names of its dynamic symbol
 * table. The file whole (an FNA3D is 0.6 to 3 MB), freed by the caller with
 * the names, which point into it. -1 for a file that is not a 64-bit
 * little-endian ELF with one. */
#define FITS_MAX_FILE (16u << 20)
#define FITS_MAX_NAMES 1024
typedef struct {
	unsigned char *file;
	const char *name[FITS_MAX_NAMES];
	int n;
} fna_names;

static uint64_t rd(const unsigned char *p, int bytes)
{
	uint64_t v = 0;
	int i;

	for (i = bytes - 1; i >= 0; i--) v = v << 8 | p[i];
	return v;
}

static int names_read(const char *path, fna_names *out)
{
	FILE *f = card2io_fopen(path, "rb");
	unsigned char *d;
	uint64_t shoff, shentsize, shnum, i;
	long size;

	out->file = NULL;
	out->n = 0;
	if (!f) return -1;
	if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 64 || (unsigned long)size > FITS_MAX_FILE ||
	    fseek(f, 0, SEEK_SET) != 0 || !(d = malloc((size_t)size))) {
		fclose(f);
		return -1;
	}
	if (fread(d, 1, (size_t)size, f) != (size_t)size) { fclose(f); free(d); return -1; }
	fclose(f);
	out->file = d;
	/* \177ELF, 64-bit (class 2), little-endian (data 1) */
	if (memcmp(d, "\177ELF", 4) || d[4] != 2 || d[5] != 1) return -1;
	shoff = rd(d + 0x28, 8);
	shentsize = rd(d + 0x3a, 2);
	shnum = rd(d + 0x3c, 2);
	if (shentsize < 64 || shoff > (uint64_t)size || shnum * shentsize > (uint64_t)size - shoff) return -1;
	for (i = 0; i < shnum; i++) {
		const unsigned char *sh = d + shoff + i * shentsize, *str;
		uint64_t off, len, ent, link, stroff, strlen_, k;

		if (rd(sh + 4, 4) != 11) continue;      /* SHT_DYNSYM */
		off = rd(sh + 0x18, 8);
		len = rd(sh + 0x20, 8);
		link = rd(sh + 0x28, 4);
		ent = rd(sh + 0x38, 8);
		if (ent < 24 || link >= shnum || off > (uint64_t)size || len > (uint64_t)size - off) return -1;
		str = d + shoff + link * shentsize;
		stroff = rd(str + 0x18, 8);
		strlen_ = rd(str + 0x20, 8);
		if (stroff > (uint64_t)size || strlen_ > (uint64_t)size - stroff || !strlen_ ||
		    d[stroff + strlen_ - 1] != '\0') return -1;
		for (k = 0; k + ent <= len; k += ent) {
			const unsigned char *sym = d + off + k;
			uint64_t name = rd(sym, 4);
			const char *s;

			if (rd(sym + 6, 2) == 0 || name >= strlen_) continue;   /* not defined here */
			s = (const char *)d + stroff + name;
			if (strncmp(s, "FNA3D_", 6) || out->n == FITS_MAX_NAMES) continue;
			out->name[out->n++] = s;
		}
		return out->n;
	}
	return -1;
}

bool portgfx_fits(const char *lib)
{
	fna_names *theirs = malloc(sizeof *theirs), *ours = malloc(sizeof *ours);
	char path[512];
	bool fits = false;
	int i, k;

	if (theirs && ours) {
		theirs->file = ours->file = NULL;
		system_lib(path, sizeof path);
		if (names_read(lib, theirs) > 0 && names_read(path, ours) > 0) {
			fits = true;
			for (i = 0; i < theirs->n && fits; i++) {
				for (k = 0; k < ours->n && strcmp(theirs->name[i], ours->name[k]); k++) {}
				if (k == ours->n) fits = false;
			}
		}
		free(theirs->file);
		free(ours->file);
	}
	free(theirs);
	free(ours);
	return fits;
}

static bool has_lib(const char *folder, char *lib, size_t n)
{
	char path[2048];

	snprintf(path, sizeof path, "%s/%s", folder, FNA3D_LIB);
	if (card2io_access(path, F_OK) != 0) return false;
	if (lib) snprintf(lib, n, "%s", path);
	return true;
}

bool portgfx_fna(const char *dir, const char *script, char *lib, size_t n)
{
	char (*mine)[PI_NAME] = malloc(PI_ITEMS * sizeof *mine);
	pi_port *ports = malloc(PI_MAX * sizeof *ports);
	bool found = false;
	int np, nm, i;

	if (mine && ports && !pi_runtime(script)) {
		np = pi_scan(dir, ports, PI_MAX);
		nm = pi_folders(dir, ports, np, script, mine, PI_ITEMS);
		for (i = 0; i < nm && !found; i++) {
			char folder[1024], sub[1024 + 256 + 2];
			struct dirent *e;
			DIR *d;

			snprintf(folder, sizeof folder, "%s/%s", dir, mine[i]);
			if (has_lib(folder, lib, n)) { found = true; break; }
			if (!(d = card2io_opendir(folder))) continue;
			while (!found && (e = readdir(d))) {
				if (e->d_name[0] == '.') continue;
				snprintf(sub, sizeof sub, "%s/%s", folder, e->d_name);
				found = has_lib(sub, lib, n);
			}
			closedir(d);
		}
	}
	free(mine);
	free(ports);
	return found;
}

bool portgfx_measured(const char *faster, const char *script)
{
	size_t len = strlen(script);

	while (faster && *faster) {
		size_t one = strcspn(faster, "|");

		if (len && one == len && !strncmp(faster, script, len)) return true;
		faster += one + (faster[one] == '|');
	}
	return false;
}

const char *portgfx_word(const char *kept, const char *faster, const char *script, bool fna)
{
	if (kept && !strcmp(kept, PORTGFX_VULKAN)) return PORTGFX_VULKAN;
	if (kept && !strcmp(kept, PORTGFX_OPENGL)) return PORTGFX_OPENGL;
	return fna && portgfx_measured(faster, script) ? PORTGFX_VULKAN : PORTGFX_OPENGL;
}

const char *portgfx_other(const char *word)
{
	return !strcmp(word, PORTGFX_VULKAN) ? PORTGFX_OPENGL : PORTGFX_VULKAN;
}

const char *portgfx_name(const char *word)
{
	return !strcmp(word, PORTGFX_VULKAN) ? "Vulkan" : "OpenGL";
}

#define KEY_START "graphics."

void portgfx_key(const char *tag, const char *file, char *out, size_t n)
{
	snprintf(out, n, KEY_START "%s.%s", tag, file);
}

bool portgfx_failed_key(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	bool ok;

	if (!f) return false;
	ok = fgets(out, (int)n, f) != NULL;
	fclose(f);
	if (!ok) return false;
	out[strcspn(out, "\r\n")] = '\0';
	return !strncmp(out, KEY_START, strlen(KEY_START)) && out[strlen(KEY_START)];
}
