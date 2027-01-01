/* SPDX-License-Identifier: GPL-3.0-only
 * A deterministic scene selector for the reference. Use the launcher's drawing
 * code, but let readers choose a scene without waiting for a particular date.
 */
#include <emscripten.h>
#define clockmore_setup scheduled_setup
#include "clockmore.c"
#undef clockmore_setup

static int selected;
static int weather, event;

void clockmore_setup(scene *s)
{
    scheduled_setup(s);
    s->egg = selected;
    s->egg_t = s->ms;
    if (weather >= 0) {
        s->wx = weather;
        s->much = weather ? 1 : 0;
    }
    if (event) s->sky = event;
}

#include "clockscene.c"

static uint32_t pixels[CLOCKSCENE_MOST * CLOCKSCENE_ROWS];

EMSCRIPTEN_KEEPALIVE
uint32_t *picture(int egg, int ms, int south, int month, int day, int hour, int min, int wx, int width, int sky_event)
{
    if (width > CLOCKSCENE_MOST || width < 160 || egg >= CLOCKSCENE_EGGS) return NULL;
    const int height = CLOCKSCENE_ROWS;
    clockscene_now now = {
        .tm = { .tm_year = 126, .tm_mon = month - 1, .tm_mday = day,
                .tm_hour = hour, .tm_min = min, .tm_sec = 20 + (ms / 1000) % 40 },
        .ms = ms, .sub = ms % 1000, .south = south, .h24 = true
    };
    selected = egg;
    weather = wx;
    event = sky_event;
    if (width > 160) {
        /* The cover uses only the landscape. Its foreground is a separate strip. */
        scene s = scene_start(pixels, width, height, &now);
        s.stars = 1;
        stars(&s);
        clouds(&s);
        clockplace_draw(&s);
    } else {
        clockscene_draw(pixels, width, height, &now);
    }
    for (int i = 0; i < width * height; i++) {
        uint32_t c = pixels[i];
        pixels[i] = (c & 0xff00ff00) | ((c >> 16) & 255) | ((c & 255) << 16);
    }
    return pixels;
}
