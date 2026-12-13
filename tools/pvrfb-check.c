/* SPDX-License-Identifier: GPL-3.0-only */
/* The pvrfb video driver's answer to SDL_GetWindowWMInfo (the Brick's and the
 * Smart Pro's SDL2, plastron's board/brick/patches/sdl2/0001-pvrfb-video-
 * driver.patch), called the way SDL_GetWindowWMInfo calls a driver's. The
 * function itself is cut out of the patch by tools/pvrfb-check.py into
 * pvrfb-wminfo.inc, so what runs here is the driver's own code, built against
 * this computer's SDL 2 headers.
 *
 * SDL 2.32.10's SDL_GetWindowWMInfo (src/video/SDL_video.c) puts
 * SDL_SYSWM_UNKNOWN in info->subsystem, then returns what the driver's
 * GetWindowWMInfo returns. The driver has no window system to describe, so it
 * must answer as SDL's other drivers without one do (raspberry, vita, psp,
 * pandora): yes for a program built with SDL 2, the subsystem left unknown,
 * and not a byte written into info->info, whose size is the one in the
 * headers the program was built with; no, with an error, for a newer major
 * version.
 *
 *   make check-pvrfb
 */
#include <stdio.h>
#include <string.h>

#include "SDL.h"
#include "SDL_syswm.h"

typedef struct SDL_VideoDevice SDL_VideoDevice;
#define _THIS SDL_VideoDevice *_this

#include "pvrfb-wminfo.inc"

static int failures;

static void expect(int ok, const char *what)
{
    if (!ok) {
        printf("  FAIL: %s\n", what);
        failures++;
    }
}

static int untouched(const struct SDL_SysWMinfo *info)
{
    const Uint8 *p = (const Uint8 *)&info->info;
    size_t i;

    for (i = 0; i < sizeof(info->info); i++) {
        if (p[i] != 0xA5) {
            return 0;
        }
    }
    return 1;
}

/* As SDL_GetWindowWMInfo does it, with the union filled with a pattern
 * first, so any byte the driver writes there shows */
static SDL_bool ask(Uint8 major, Uint8 minor, Uint8 patch, struct SDL_SysWMinfo *info)
{
    memset(info, 0xA5, sizeof(*info));
    info->version.major = major;
    info->version.minor = minor;
    info->version.patch = patch;
    info->subsystem = SDL_SYSWM_UNKNOWN;
    SDL_ClearError();
    return PVRFB_WMINFO(NULL, NULL, info);
}

int main(void)
{
    struct SDL_SysWMinfo info;
    SDL_version mine;
    char what[160];
    static const Uint8 olds[][3] = { { 2, 0, 0 }, { 2, 0, 5 }, { 2, 0, 15 }, { 2, 32, 10 } };
    size_t i;

    SDL_VERSION(&mine);
    expect(ask(mine.major, mine.minor, mine.patch, &info) == SDL_TRUE,
           "a program built with these SDL headers is answered");
    expect(info.subsystem == SDL_SYSWM_UNKNOWN, "the subsystem stays SDL_SYSWM_UNKNOWN");
    expect(untouched(&info), "nothing is written into info->info");

    for (i = 0; i < sizeof(olds) / sizeof(olds[0]); i++) {
        snprintf(what, sizeof(what), "a program built with SDL %u.%u.%u is answered, "
                 "the subsystem unknown, info->info untouched",
                 olds[i][0], olds[i][1], olds[i][2]);
        expect(ask(olds[i][0], olds[i][1], olds[i][2], &info) == SDL_TRUE &&
               info.subsystem == SDL_SYSWM_UNKNOWN && untouched(&info), what);
    }

    expect(ask(SDL_MAJOR_VERSION + 1, 0, 0, &info) == SDL_FALSE,
           "a program built with a newer major version is refused");
    expect(SDL_GetError()[0] != '\0', "the refusal says why (SDL_GetError)");
    expect(info.subsystem == SDL_SYSWM_UNKNOWN && untouched(&info),
           "a refusal writes nothing either");

    if (failures) {
        printf("pvrfb's SDL_GetWindowWMInfo: %d failed\n", failures);
        return 1;
    }
    printf("pvrfb's SDL_GetWindowWMInfo: yes for SDL 2 programs (%u.%u.%u and 4 older), "
           "subsystem unknown, info->info untouched; no for SDL %d\n",
           mine.major, mine.minor, mine.patch, SDL_MAJOR_VERSION + 1);
    return 0;
}
