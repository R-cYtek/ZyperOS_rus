/* SPDX-License-Identifier: GPL-3.0-only */
/* Who is in SDL_ttf's library, for tools/desk-fonts-check.py: TTF_Init,
 * TTF_Quit, TTF_OpenFont and TTF_CloseFont are one thread's at a time
 * (src/ui.h, ui_face_open). Each call is watched, and a line added to
 * FONTCALLS_OUT for one that comes while another thread is in one, and for a
 * face closed with the library ended. As the process ends, what it saw:
 * "opened first=N other=N holds=N", the first thread's faces apart from the
 * others', and the holds on the library nobody let go.
 *
 * An open is held for 30 ms, as a slow card holds it, so that two at once
 * meet. Loaded into the launcher, never built into it, as tools/cardlooks.c.
 *
 *   cc -shared -fPIC -o fontcalls.so tools/fontcalls.c -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif

typedef struct _TTF_Font TTF_Font;
int TTF_Init(void);
void TTF_Quit(void);
TTF_Font *TTF_OpenFont(const char *file, int ptsize);
void TTF_CloseFont(TTF_Font *font);

static atomic_int  g_in, g_holds;
static atomic_long g_first, g_other;

static bool first_thread(void)
{
#ifdef __APPLE__
	return pthread_main_np() != 0;
#else
	return syscall(SYS_gettid) == getpid();
#endif
}

static void line(const char *what, const char *call)
{
	const char *out = getenv("FONTCALLS_OUT");
	FILE *f = out ? fopen(out, "a") : NULL;

	if (!f) return;
	fprintf(f, "%s: %s on %s thread\n", what, call, first_thread() ? "the first" : "another");
	fclose(f);
}

static void in(const char *call)
{
	if (atomic_fetch_add(&g_in, 1) > 0) line("two at once", call);
}

static void out(void) { atomic_fetch_sub(&g_in, 1); }

__attribute__((destructor)) static void say(void)
{
	const char *out_path = getenv("FONTCALLS_OUT");
	const long first = atomic_load(&g_first), other = atomic_load(&g_other);
	FILE *f;

	if (!out_path || !(first || other) || !(f = fopen(out_path, "a"))) return;
	fprintf(f, "opened first=%ld other=%ld holds=%d\n", first, other, atomic_load(&g_holds));
	fclose(f);
}

static int watched_init(int (*real)(void))
{
	int r;

	in("TTF_Init");
	r = real();
	if (!r) atomic_fetch_add(&g_holds, 1);
	out();
	return r;
}

static void watched_quit(void (*real)(void))
{
	in("TTF_Quit");
	real();
	atomic_fetch_sub(&g_holds, 1);
	out();
}

static TTF_Font *watched_open(TTF_Font *(*real)(const char *, int), const char *file, int ptsize)
{
	TTF_Font *f;

	in("TTF_OpenFont");
	usleep(30000);
	f = real(file, ptsize);
	if (f) atomic_fetch_add(first_thread() ? &g_first : &g_other, 1);
	out();
	return f;
}

/* A face closed with the library ended is freed already: said, not closed */
static void watched_close(void (*real)(TTF_Font *), TTF_Font *font)
{
	in("TTF_CloseFont");
	if (font && atomic_load(&g_holds) <= 0) line("after the library's end", "TTF_CloseFont");
	else real(font);
	out();
}

#ifdef __APPLE__
static int my_init(void) { return watched_init(TTF_Init); }
static void my_quit(void) { watched_quit(TTF_Quit); }
static TTF_Font *my_open(const char *file, int ptsize) { return watched_open(TTF_OpenFont, file, ptsize); }
static void my_close(TTF_Font *font) { watched_close(TTF_CloseFont, font); }

__attribute__((used)) static const struct { const void *a, *b; } interpose_ttf[]
	__attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)my_init, (const void *)TTF_Init }, { (const void *)my_quit, (const void *)TTF_Quit },
	{ (const void *)my_open, (const void *)TTF_OpenFont }, { (const void *)my_close, (const void *)TTF_CloseFont },
};
#else
int TTF_Init(void) { return watched_init((int (*)(void))dlsym(RTLD_NEXT, "TTF_Init")); }
void TTF_Quit(void) { watched_quit((void (*)(void))dlsym(RTLD_NEXT, "TTF_Quit")); }
TTF_Font *TTF_OpenFont(const char *file, int ptsize)
{
	return watched_open((TTF_Font *(*)(const char *, int))dlsym(RTLD_NEXT, "TTF_OpenFont"), file, ptsize);
}
void TTF_CloseFont(TTF_Font *font) { watched_close((void (*)(TTF_Font *))dlsym(RTLD_NEXT, "TTF_CloseFont"), font); }
#endif
