/* SPDX-License-Identifier: GPL-3.0-only */
/* Who looks at a card's files, for the checks (tools/dl-shelf-check.py): each
 * stat of a name under CARDLOOKS_ROOT is counted, the first thread's (the
 * launcher's loop) apart from the others', and a process that made one says
 * both numbers as it ends, a line added to CARDLOOKS_OUT.
 *
 * Loaded into the launcher it watches, never built into it, as
 * tools/slowcard.c is: LD_PRELOAD on Linux, DYLD_INSERT_LIBRARIES on macOS.
 *
 *   cc -shared -fPIC -o cardlooks.so tools/cardlooks.c -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif

static atomic_long g_first, g_other;

static bool first_thread(void)
{
#ifdef __APPLE__
	return pthread_main_np() != 0;
#else
	return syscall(SYS_gettid) == getpid();
#endif
}

static void look(const char *path)
{
	const char *root = getenv("CARDLOOKS_ROOT");
	size_t n = root ? strlen(root) : 0;

	if (!n || !path || strncmp(path, root, n) || path[n] != '/') return;
	atomic_fetch_add(first_thread() ? &g_first : &g_other, 1);
}

__attribute__((destructor)) static void say(void)
{
	const char *out = getenv("CARDLOOKS_OUT");
	const long first = atomic_load(&g_first), other = atomic_load(&g_other);
	FILE *f;

	if (!out || !(first || other) || !(f = fopen(out, "a"))) return;
	fprintf(f, "first=%ld other=%ld\n", first, other);
	fclose(f);
}

#ifdef __APPLE__
static int look_stat(const char *path, struct stat *st)
{
	look(path);
	return stat(path, st);
}

__attribute__((used)) static const struct { const void *a, *b; } interpose_stat
	__attribute__((section("__DATA,__interpose"))) = { (const void *)look_stat, (const void *)stat };
#else
int stat(const char *restrict path, struct stat *restrict st)
{
	int (*real)(const char *, struct stat *) =
		(int (*)(const char *, struct stat *))dlsym(RTLD_NEXT, "stat");

	look(path);
	return real ? real(path, st) : -1;
}
#endif
