#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline only. Exercise the real button branch and shutdown order with
synthetic frames, a virtual clock and fake USB attributes. No device code."""
from pathlib import Path
import os
import subprocess
import tempfile

src = Path(__file__).resolve().parent.parent / 'src'
source = (src / 'usbdrive.c').read_text()


def between(first, last):
    start = source.index(first)
    return source[start:source.index(last, start)]


# Device operations are replaced before compiling. Only the tiny fixture
# below, drive.c, atlas.c, and luns.c with a simulated write are linked.
test = r'''
#include "drive.h"
#include "atlas.h"
#include "luns.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define GADGET "gadget"
#define frames "."
#define DEV_TURNED rotated
#define say(fmt, arg) ((void)0)
#define gauge_say(s) ((void)0)
#define ioctl(...) ((void)0)
#define close(fd) ((void)0)
#define power_off() assert(0)
#define usleep(us) ((void)0)
#define sync() flush_model()
static struct { bool on, covered; at_layout l; uint32_t *page; } live;
static const char *connected = "connected.raw";
static int still, luns, fail_at, calls, failures, clock_ms;
static bool rotated, shown, requested, stopped, flushed, returned, held_back;
static uint32_t pixels[6], picture[6] = {1, 2, 3, 4, 5, 6};
static void show(const char *name) {
    if (!strcmp(name, "finishing.raw")) requested = true;
    /* No immediate splash acknowledgement. The live page must change. */
}
static void panel_update(const uint32_t *p, int x, int y, int w, int h) {
    assert(!x && !y && w == 3 && h == 2);
    shown = !memcmp(p, picture, sizeof picture);
}
static void phase(const char *where) {
    if (!(live.on && still <= 0 ? shown : requested) || returned || flushed) {
        printf("FAIL at %s, t=%d, panel=%d splash=%d returned=%d\n",
               where, clock_ms, shown, requested, returned);
        failures++;
    }
}
ssize_t slow_write(int fd, const void *data, size_t n) {
    (void)fd;
    assert(!stopped && n == 1 && *(const char *)data == '1');
    phase("forced eject");
    clock_ms += 15000;
    phase("waiting for drive");
    if (++calls == fail_at) { errno = EIO; return -1; }
    return 1;
}
static void live_stop(void) { if (requested) shown = true; }
static void export_off(void) { phase("export cleanup"); stopped = true; }
static void flush_model(void) {
    assert(stopped);
    clock_ms += 9000;
    phase("slow flush");
    flushed = true;
}
static void port_let_go(void) { assert(flushed && !held_back); }
static bool mounted(void) { return false; }
static void card_on(void) { assert(flushed && !held_back); returned = true; }
static void second_release(void) { assert(returned && !held_back); }
static void back_to_zyperos(const char *s) { (void)s; assert(returned); }
#define held() do { held_back = true; return; } while (0)
@HOME@
@FRAME@
static void run(drv_act act, drv_end end) {
    int pfd = -1, pad = -1, vol = -1;
    const char *argv[] = {"test", ".", "offline"};
    do {
        if (false) {
        @KEY@
        if (end == DRV_STAY) return;
    } while (0);
    @TAIL@
}
int main(void) {
    drv_keys keys = {0};
    live.l.w = 3; live.l.h = 2; live.page = pixels;
    live.on = true;
    assert(drv_key(&keys, DRV_K_B, true, true) == DRV_A_ASK);
    run(drv_key(&keys, DRV_K_B, true, true), DRV_STAY);
    assert(!keys.asking && !calls && !requested && !stopped && !shown);
    for (int mode = 0; mode < 4; mode++) {
        rotated = mode == 1; live.on = mode != 2; still = mode == 3;
        FILE *frame = fopen("finishing.raw", "wb");
        assert(frame);
        for (int i = 0; i < 6; i++) {
            int k = rotated ? (i % 2) * 3 + 2 - i / 2 : i;
            assert(fwrite(&picture[k], 4, 1, frame) == 1);
        }
        fclose(frame);
        for (luns = 1; luns <= 2; luns++) for (int f = -1; f <= luns; f++) {
            fail_at = f;
            calls = clock_ms = 0;
            shown = requested = stopped = returned = held_back = flushed = false;
            memset(pixels, 0, sizeof pixels);
            for (int i = 0; i < 2; i++) {
                char name[128];
                snprintf(name, sizeof name, GADGET "/functions/mass_storage.0/lun.%d/file", i);
                FILE *medium = fopen(name, "w");
                assert(medium);
                if (i + 1 == fail_at) fputs("held", medium);
                fclose(medium);
            }
            if (f < 0) run(DRV_A_NONE, DRV_EJECTED);
            else if (luns == 1) run(drv_key(&keys, DRV_K_B, true, false), DRV_STAY);
            else {
                assert(drv_key(&keys, DRV_K_B, true, true) == DRV_A_ASK);
                run(drv_key(&keys, DRV_K_A, true, true), DRV_STAY);
            }
            assert(calls == (f < 0 ? 0 : luns));
            assert(flushed && returned == (f <= 0) && held_back == (f > 0));
        }
    }
    printf("eject: 28 paths, B cancel, host, one/two drives, either write refused, held card, slow flush: %d failures\n", failures);
    return failures != 0;
}
'''
frame = 'static void finish_live(void)'
test = (test.replace('@HOME@', between('static void card_home(', '\n/* Nothing was shared'))
        .replace('@FRAME@', between(frame, '\n}') + '\n}' if frame in source else '')
        .replace('@KEY@', between('} else if (act == DRV_A_KEEP)', '\n\t\tbright_follow(now);'))
        .replace('@TAIL@', between('say(end == DRV_EJECTED', '\n\treturn 0;\n}')))
cc = [os.environ.get('CC', 'cc'), '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-I', str(src)]
with tempfile.TemporaryDirectory() as d:
    for k in range(2):
        lun = Path(d) / f'gadget/functions/mass_storage.0/lun.{k}'
        lun.mkdir(parents=True)
        (lun / 'forced_eject').touch()
    (Path(d) / 'order.c').write_text(test)
    subprocess.run(cc + ['-Dwrite=slow_write', '-c', src / 'luns.c', '-o', 'luns.o'], cwd=d, check=True)
    subprocess.run(cc + ['order.c', 'luns.o', src / 'drive.c', src / 'atlas.c', src / 'drivestat.c',
                         '-o', 'order'], cwd=d, check=True)
    raise SystemExit(subprocess.run(['./order'], cwd=d).returncode)
