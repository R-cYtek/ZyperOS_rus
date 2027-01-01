/* SPDX-License-Identifier: GPL-3.0-only */
/* Which ports can start with Vulkan: src/portvk.h */
#include "portvk.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "card2io.h"
#include "portinfo.h"

#define VULKAN_SYSTEM "/usr/lib/zyperos/vulkan"

/* A program is at most this many folders below the port's own */
#define DEEP 3
#define MAX_ENTRIES 20000
#define MAX_PROGRAMS 16
#define MAX_SCRIPT (32u << 10)     /* PortMaster's longest is 13 KB */
#define MAX_NAMES (8u << 20)     /* a program's symbols, and their names */

typedef struct {
	char path[1024], stem[PI_NAME];
	int  bits;               /* 64 or 32 */
	bool main;               /* the one gptokeyb is told of */
} program;

typedef struct {
	program prog[MAX_PROGRAMS];
	int n, entries;
	char *text;              /* the script, without its comments */
	unsigned char three[1u << 13];   /* each three letters in a row that it has, a bit for each */
	char main[PI_NAME];      /* the program it names to gptokeyb, "" for none known */
} port;

bool portvk_system(bool gl)
{
	const char *dir = getenv("ZYPEROS_VULKAN");
	char path[512];
	struct stat st;

	if (!dir || !dir[0]) dir = VULKAN_SYSTEM;
	snprintf(path, sizeof path, "%s/vulkan.json", dir);
	if (stat(path, &st) != 0 || st.st_size <= 0) return false;
	if (!gl) return true;
	snprintf(path, sizeof path, "%s/egl.json", dir);
	return stat(path, &st) == 0 && st.st_size > 0;
}

static uint64_t rd(const unsigned char *p, int bytes)
{
	uint64_t v = 0;
	int i;

	for (i = bytes - 1; i >= 0; i--) v = v << 8 | p[i];
	return v;
}

static bool at(int fd, void *buf, size_t n, uint64_t off)
{
	return off < (uint64_t)1 << 40 && pread(fd, buf, n, (off_t)off) == (ssize_t)n;
}

static int open_file(const char *path)
{
	/* A pipe with a program's name must not hold the launcher */
	int fd = card2io_open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK, 0);

#ifdef POSIX_FADV_RANDOM
	if (fd >= 0) posix_fadvise(fd, 0, 0, POSIX_FADV_RANDOM);
#endif
	return fd;
}

/* 64 or 32 for an ARM program, 0 for a library and for everything else */
static int program_bits(const char *path)
{
	unsigned char h[64], ph[56];
	int fd = open_file(path), bits = 0, count, i;
	uint64_t phoff;
	size_t one;
	bool wide;

	if (fd < 0) return 0;
	if (!at(fd, h, 52, 0) || memcmp(h, "\177ELF", 4) || h[5] != 1) goto out;
	wide = h[4] == 2;
	if (rd(h + 18, 2) != (wide ? 183u : 40u) || (wide && !at(fd, h, 64, 0))) goto out;
	if (rd(h + 16, 2) == 2) { bits = wide ? 64 : 32; goto out; }              /* ET_EXEC */
	phoff = wide ? rd(h + 32, 8) : rd(h + 28, 4);
	one = (size_t)rd(h + (wide ? 54 : 42), 2);
	count = (int)rd(h + (wide ? 56 : 44), 2);
	if (one != (wide ? 56u : 32u)) goto out;
	for (i = 0; i < count && i < 32 && at(fd, ph, one, phoff + one * (uint64_t)i); i++)
		if (rd(ph, 4) == 3) { bits = wide ? 64 : 32; break; }             /* PT_INTERP */
out:
	close(fd);
	return bits;
}

/* The script's text without its comment lines, which often name what the port
 * does not start. NULL for one longer than any port's: its first part alone
 * could hide what the rest starts */
static char *script_text(const char *dir, const char *script)
{
	char path[1024], *text, *in, *out;
	size_t n;
	FILE *f;

	if (snprintf(path, sizeof path, "%s/%s", dir, script) >= (int)sizeof path ||
	    !(f = card2io_fopen(path, "rb"))) return NULL;
	if (!(text = malloc(MAX_SCRIPT + 1))) { fclose(f); return NULL; }
	n = fread(text, 1, MAX_SCRIPT + 1, f);
	fclose(f);
	if (n > MAX_SCRIPT) { free(text); return NULL; }
	text[n] = '\0';
	for (in = out = text; *in; ) {
		size_t len = strcspn(in, "\n"), blank = strspn(in, " \t");

		len += in[len] == '\n';
		if (in[blank] != '#') { memmove(out, in, len); out += len; }
		in += len;
	}
	*out = '\0';
	return text;
}

/* `$GPTOKEYB "NAME.${DEVICE_ARCH}" -c ...`: the program the buttons are for,
 * which is the one that plays. Empty where the name is a variable */
static void main_name(const char *text, char *out, size_t n)
{
	static const char *const ARCH[] = { "${DEVICE_ARCH}", "$DEVICE_ARCH" };
	const char *p = text;
	size_t o = 0, i;

	out[0] = '\0';
	while ((p = strstr(p, "$GPTOKEYB"))) {
		p += strlen("$GPTOKEYB");
		if (*p == '2') p++;
		if (*p != ' ' && *p != '\t') continue;
		p += strspn(p, " \t\"'");
		for (o = 0; *p && !strchr(" \t\"'\n&", *p) && o + 8 < n; ) {
			for (i = 0; i < 2 && strncmp(p, ARCH[i], strlen(ARCH[i])); i++) {}
			if (i < 2) {
				memcpy(out + o, "aarch64", 7);
				o += 7;
				p += strlen(ARCH[i]);
			} else {
				out[o++] = *p++;
			}
		}
		out[o] = '\0';
		if (o && out[0] != '-' && !strchr(out, '$')) return;
		out[0] = '\0';
	}
}

/* "love" of "love.aarch64" */
static void stem_of(const char *name, char *out, size_t n)
{
	static const char *const TAIL[] = { ".aarch64", ".arm64", ".armhf", ".arm" };
	size_t len, i;

	snprintf(out, n, "%s", name);
	len = strlen(out);
	for (i = 0; i < sizeof TAIL / sizeof *TAIL; i++) {
		size_t t = strlen(TAIL[i]);

		if (len > t && !strcasecmp(out + len - t, TAIL[i])) { out[len - t] = '\0'; return; }
	}
}

/* The bit of three letters in a row */
static unsigned three_bit(const char *s)
{
	const unsigned char *u = (const unsigned char *)s;

	return ((u[0] | (unsigned)u[1] << 8 | (unsigned)u[2] << 16) * 2654435761u) >> 16;
}

static void read_threes(port *p)
{
	const char *s;

	for (s = p->text; s[0] && s[1] && s[2]; s++) p->three[three_bit(s) >> 3] |= 1u << (three_bit(s) & 7);
}

/* Whether the script has `name`, three letters or more, anywhere in it. Asked
 * for each file of the port, of which there can be thousands, on the thread
 * that draws the launcher: a name with three letters in a row that the script
 * has nowhere is not looked for */
static bool in_script(const port *p, const char *name)
{
	const char *s;

	for (s = name; s[2]; s++)
		if (!(p->three[three_bit(s) >> 3] & 1u << (three_bit(s) & 7))) return false;
	return strstr(p->text, name) != NULL;
}

static void walk(port *p, const char *path, int deep)
{
	DIR *d = card2io_opendir(path);
	struct dirent *e;

	if (!d) return;
	while ((e = readdir(d)) && p->entries++ < MAX_ENTRIES && p->n < MAX_PROGRAMS) {
		char sub[1024], stem[PI_NAME];
		struct stat st;
		bool main, named;

		if (e->d_name[0] == '.') continue;
		stem_of(e->d_name, stem, sizeof stem);
		main = p->main[0] && !strcasecmp(e->d_name, p->main);
		named = main || (strlen(stem) > 2 && !strstr(stem, ".so") && in_script(p, stem));
		if (e->d_type == DT_REG && !named) continue;
		if (snprintf(sub, sizeof sub, "%s/%s", path, e->d_name) >= (int)sizeof sub ||
		    card2io_lstat(sub, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (deep < DEEP) walk(p, sub, deep + 1);
		} else if (S_ISREG(st.st_mode) && named) {
			program *g = &p->prog[p->n];

			if (!(g->bits = program_bits(sub))) continue;
			snprintf(g->path, sizeof g->path, "%s", sub);
			snprintf(g->stem, sizeof g->stem, "%s", stem);
			g->main = main;
			p->n++;
		}
	}
	closedir(d);
}

/* Functions of OpenGL ES 3 that ES 2 has under no name, or with its maker's
 * letters behind it alone */
static bool es3_name(const char *s)
{
	static const char *const ES3[] = {
		"glBeginTransformFeedback", "glBindBufferBase", "glBindBufferRange", "glBindSampler", "glBindVertexArray",
		"glBlitFramebuffer", "glClearBufferfv", "glClientWaitSync", "glCopyBufferSubData", "glDrawArraysInstanced",
		"glDrawElementsInstanced", "glFenceSync", "glGenSamplers", "glGenVertexArrays", "glGetStringi",
		"glGetUniformBlockIndex", "glInvalidateFramebuffer", "glMapBufferRange", "glRenderbufferStorageMultisample",
		"glTexStorage2D", "glTexStorage3D", "glUniform1ui", "glUniformBlockBinding", "glVertexAttribDivisor",
		"glVertexAttribIPointer"
	};
	size_t i;

	for (i = 0; i < sizeof ES3 / sizeof *ES3; i++)
		if (!strcmp(s, ES3[i])) return true;
	return false;
}

/* What a 64-bit program takes from libraries, by its symbols that are not
 * defined in it: Vulkan of its own, or ES 3's functions from the ES library.
 * One whose tables are gone or are not whole says nothing, and its start will */
static void read_imports(const char *path, bool *own, bool *es3)
{
	unsigned char h[64], sh[64], *syms = NULL;
	uint64_t shoff, off, len, link, stroff, strsize, k;
	char *names = NULL;
	bool gles = false, new_name = false;
	int fd = open_file(path), i, count;

	if (fd < 0) return;
	if (!at(fd, h, sizeof h, 0) || rd(h + 58, 2) != 64) goto out;
	shoff = rd(h + 40, 8);
	count = (int)rd(h + 60, 2);
	for (i = 0; i < count; i++) {
		if (!at(fd, sh, sizeof sh, shoff + 64 * (uint64_t)i)) goto out;
		if (rd(sh + 4, 4) == 11) break;                                   /* SHT_DYNSYM */
	}
	if (i == count) goto out;
	off = rd(sh + 24, 8);
	len = rd(sh + 32, 8);
	link = rd(sh + 40, 4);
	if (link >= (uint64_t)count || !at(fd, sh, sizeof sh, shoff + 64 * link)) goto out;
	stroff = rd(sh + 24, 8);
	strsize = rd(sh + 32, 8);
	if (len < 24 || len > MAX_NAMES || strsize < 2 || strsize > MAX_NAMES) goto out;
	if (!(syms = malloc(len)) || !(names = malloc(strsize + 1)) || !at(fd, syms, len, off) ||
	    !at(fd, names, strsize, stroff)) goto out;
	names[strsize] = '\0';
	for (k = 0; k + 24 <= len; k += 24) {
		uint64_t name = rd(syms + k, 4);
		const char *s;

		if (rd(syms + k + 6, 2) || name >= strsize) continue;             /* its own */
		s = names + name;
		if (!strncmp(s, "vkCreate", 8) || !strcmp(s, "vkGetInstanceProcAddr") ||
		    !strcmp(s, "SDL_Vulkan_CreateSurface")) *own = true;
		if (es3_name(s)) new_name = true;
	}
	/* The libraries it asks for are names in the same table: "libGLESv2.so.2".
	 * With desktop OpenGL these functions are extensions of 2.1 too */
	for (k = 0; k < strsize; k += strlen(names + k) + 1) {
		if (!strncmp(names + k, "libGLESv2.so", 12)) gles = true;
		if (!strncmp(names + k, "libvulkan.so", 12)) *own = true;
	}
	if (gles && new_name) *es3 = true;
out:
	free(names);
	free(syms);
	close(fd);
}

/* PORT_32BIT="Y", PortMaster's own word for one */
static bool says_32(const char *text)
{
	const char *p = text;

	while ((p = strstr(p, "PORT_32BIT="))) {
		p += strlen("PORT_32BIT=");
		p += strspn(p, "\"'");
		if (*p == 'Y' || *p == 'y' || *p == '1') return true;
	}
	return false;
}

/* The programs that play: the main one where it is known, else each that is
 * named. False when one of them is 32-bit with no 64-bit one of its name */
static bool all_wide(port *p, bool main)
{
	int i, k;

	for (i = 0; i < p->n; i++) {
		if (p->prog[i].bits == 64 || (main && !p->prog[i].main)) continue;
		for (k = 0; k < p->n; k++)
			if (p->prog[k].bits == 64 && !strcasecmp(p->prog[k].stem, p->prog[i].stem)) break;
		if (k == p->n) return false;
	}
	return true;
}

portvk_kind portvk_port(const char *dir, const char *script)
{
	char (*mine)[PI_NAME] = malloc(PI_ITEMS * sizeof *mine);
	pi_port *ports = malloc(PI_MAX * sizeof *ports);
	port *p = calloc(1, sizeof *p);
	portvk_kind kind = PORTVK_NONE;
	bool main = false, own = false, es3 = false;
	int i, n = 0;

	if (mine && ports && p && !pi_runtime(script))
		n = pi_folders(dir, ports, pi_scan(dir, ports, PI_MAX), script, mine, PI_ITEMS);
	/* A script that runs from no folder of its own is not known here */
	if (n <= 0 || !(p->text = script_text(dir, script))) goto out;
	if (strstr(p->text, "weston") || strstr(p->text, "crusty") || strstr(p->text, "retroarch") ||
	    says_32(p->text)) goto out;
	main_name(p->text, p->main, sizeof p->main);
	read_threes(p);
	for (i = 0; i < n; i++) {
		char folder[1024];

		if (snprintf(folder, sizeof folder, "%s/%s", dir, mine[i]) < (int)sizeof folder) walk(p, folder, 0);
	}
	for (i = 0; i < p->n; i++) main |= p->prog[i].main;
	if (!all_wide(p, main)) goto out;
	for (i = 0; i < p->n; i++)
		if (p->prog[i].bits == 64 && (!main || p->prog[i].main)) read_imports(p->prog[i].path, &own, &es3);
	kind = own ? PORTVK_OWN : es3 ? PORTVK_NONE : PORTVK_GL;
out:
	if (p) free(p->text);
	free(p);
	free(ports);
	free(mine);
	return kind;
}
