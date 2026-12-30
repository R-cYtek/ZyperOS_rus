#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Board 513. Exercise the launcher's charge functions and the gauge together.
The card setting, battery files and driver are local to a temporary directory.
Count every successful end write, including a second write of the same value."""
import os
import shlex
import subprocess
import tempfile
from pathlib import Path

root = Path.cwd()
main = (root / 'src/main.c').read_text()
pixel = (root / 'src/device/pixel2.c').read_text()
writer = pixel.index('static bool write_file(')
device = (pixel[writer:pixel.index('\n}', writer) + 2] + '\n' +
          pixel[pixel.index('#define CHARGE_LIMIT '):pixel.index('/* ---- battery ---- */')])
device = device.replace('"/tmp/zyperos_fake_', '"./zyperos_fake_')
launcher = main[main.index('const int CHARGE_LIMITS[]'):main.index('/* ---------- what the account already has')]

test = r"""
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "atomic.h"
#include "charging.h"
#include "fileio.h"

enum fault { MISSING, REFUSED, SHORT, OK };
static enum fault fault;
static int saved, accepted, target;

static ssize_t driver_write(int fd, const void *buf, size_t len)
{
    int pct = atoi(buf);
    if (pct == 80 || pct == 85 || pct == 90 || pct == 100) {
        if (fault == REFUSED) { errno = EIO; return -1; }
        if (fault == SHORT) return len - 1;
        target = pct;
        accepted++;
    }
    return write(fd, buf, len);
}

#define write driver_write
#include "charge_once.h"
#define RK_BATTERY "."
""" + device + r"""
#undef write

static const char *plat_flag(const char *s) { return strrchr(s, '/') + 1; }
static const struct profile { bool no_charge_limit; } board = { false };
static const struct profile *plat_profile(void) { return &board; }
static const char *plat_battery_info_path(void) { return "."; }
static bool plat_charge_read(ch_reading *r) { r->online = true; return true; }
static int db_dev(void) { return 1; }
static int db_get_int(int d, const char *key, int fallback)
{
    assert(d && !strcmp(key, "chargelimit") && !fallback);
    return saved;
}
#define CHARGE_LIMITS_COUNT 4
bool charge_limit_offered(void);
bool charge_full_active(void);
""" + launcher + r"""
static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    assert(f && fputs(text, f) >= 0 && !fclose(f));
}

static void gauge(unsigned long long seq)
{
    charge_restore(CHG_FULL_ONCE, CHG_LOCK, "./status", "online", seq);
}

enum action { GAUGE_FIRST, START_FIRST, SET_OFF, SET_LIMIT, Y_RECORD, Y_DRIVER, SAVE_FAILED, ACTIONS };

static int run(int limit, enum fault err, int menu, enum action action)
{
    int wanted = limit;
    saved = limit;
    fault = OK;
    put("uevent_seqnum", "50\n");
    put("online", "1\n");
    put(CHARGE_LIMIT, "80\n");
    put(CHARGE_START, "78\n");
    g_charge_limit = charge_limit_load();
    charge_full_once();
    assert(target == 100 && charge_full_active());
    accepted = 0;
    g_charge_limit = 0;                 /* --port-menu has no loaded preference */
    fault = err;
    if (err == MISSING) assert(!unlink(CHARGE_LIMIT));
    put("online", "0\n");
    if (menu) charge_full_end(); else gauge(51);
    assert(!charge_full_active() && !accepted);
    g_charge_limit = charge_limit_load();  /* before the driver returns */
    int loaded = g_charge_limit;
    if (err == MISSING) put(CHARGE_LIMIT, "100\n");
    fault = OK;
    put("online", "1\n");
    if (action == GAUGE_FIRST || action == START_FIRST) {
        if (action == GAUGE_FIRST) gauge(0);
        charge_limit_sync(false);
    } else if (action == SET_OFF || action == SET_LIMIT || action == SAVE_FAILED) {
        saved = action == SET_OFF ? 0 : limit == 90 ? 80 : limit + 5;
        wanted = saved ? saved : 100;
        g_charge_limit = saved;
        assert(!mkdir("zyperos_charge_full.restore.new", 0700));
        if (action == SAVE_FAILED) fault = REFUSED;
        charge_limit_reset();
        fault = OK;
        assert(!rmdir("zyperos_charge_full.restore.new"));
        if (action == SAVE_FAILED) { gauge(0); charge_limit_sync(false); }
    } else {
        if (action == Y_RECORD) assert(!mkdir("zyperos_charge_full.new", 0700));
        if (action == Y_DRIVER) fault = REFUSED;
        charge_full_once();
        fault = OK;
        if (action == Y_RECORD) assert(!rmdir("zyperos_charge_full.new"));
    }
    gauge(0);
    gauge(0);
    int ok = loaded == limit && target == wanted && accepted == 1 &&
             !charge_full_active() && access(CHG_RESTORE, F_OK) != 0;
    if (!ok) printf("FAIL limit %d, fault %d, menu first %d, action %d: loaded %d, wanted %d, got %d, writes %d\n",
                    limit, err, menu, action, loaded, wanted, target, accepted);
    return !ok;
}

int main(void)
{
    const char msg[] = "change@/test\0SUBSYSTEM=power_supply\0POWER_SUPPLY_NAME=usb\0POWER_SUPPLY_ONLINE=0\0SEQNUM=51";
    assert(!strcmp(plat_battery_info_path(), "."));
    assert(charge_unplug(msg, sizeof msg, "sys/usb/online") == 51);
    int failed = 0, cases = 0;
    for (int limit = 80; limit <= 90; limit += 5)
        for (int err = MISSING; err < OK; err++)
            for (int menu = 0; menu <= 1; menu++)
                for (int action = 0; action < ACTIONS; action++) {
                    failed += run(limit, err, menu, action);
                    cases++;
                }
    printf("charge restore: %d cases, %d failed\n", cases, failed);
    return failed != 0;
}
"""

with tempfile.TemporaryDirectory(prefix='charge-restore-') as tmp:
    src = Path(tmp) / 'check.c'
    src.write_text(test)
    subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-O1', '-Isrc', '-Iplastron/buildroot/package/gauge/src', str(src), 'src/atomic.c',
                    '-o', str(src.with_suffix(''))], check=True)
    # Expected driver failures go to stderr. Retain the full trace only on failure.
    result = subprocess.run(['./check'], cwd=tmp, stderr=subprocess.PIPE, text=True)
    if result.returncode:
        print(result.stderr)
        result.check_returncode()
