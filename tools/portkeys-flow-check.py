#!/usr/bin/env python3
"""Compile the actual portkeys reader and loop, its menu's and lock's stop and go on a
framebuffer panel (menu_show_fb), the menu over a port still starting (menu_waiting), the
port's pad told to launch.sh (pc_start), an app's pause before the stop (app_pause), the motor run
for an app from the pipe it writes its wishes into (rumble_tick, with the real rules,
tools/pkrumble.c), and the degrees "Getting hot" is said at (heat_trip_c), with deterministic syscall doubles.
And the screenshot's button with the recording it starts and ends (rec_pressed to rec_tick), in a
program of its own (portkeys-rec-check.c), and the holds judged while the joypad is held, START+
SELECT and MENU+START, over a port and over your PICO-8 (portkeys-hold-check.c), how the wait
for a port told to stop ends (portkeys-stop-check.c), and MP4's follower asked to stand for the
menu (portkeys-follow-check.c, on Linux)."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

import scratch

scratch.programs()             # those it starts end with it

root = Path(__file__).resolve().parents[1]
source = (root / 'tools/portkeys.c').read_text()
# Fail loudly if these boundaries move. No copied production statements live here.
start = source.index('/* Devices:')
main = source.index('int main(int argc, char **argv)')
loop = source.index('\n\tfor (;;) {\n\t\tstatic pk_key keys[PK_PASS_MAX];', main)
# And the in-game menu's and MENU's lock's stop and go on a framebuffer panel,
# whole: from menu_show_fb to menu_over
fb = source.index('static int menu_show_fb(const char *extra)\n{')
fb_end = source.index('static int menu_over(const char *extra)\n{', fb)
# And the menu over a port still starting, whole: menu_waiting, to the comment
# over proc_state
wait = source.index('static int menu_waiting(bool lock)\n{')
wait_end = source.index("/* A process's state letter", wait)
# And an app's pause before the stop, whole: app_pause and its switch, to the
# comment over menu_spawn
ended = source.index('/* For rec_tick: a menu was up')
app = source.index('#define APP_PAUSE_MS PK_PAUSE_MS\nstatic bool app_mode;')
app_end = source.index('/* The launcher started for the menu,', app)
# And the degrees "Getting hot" is said at over a port, whole: heat_trip_c
heat = source.index('static int heat_trip_c(int saved, const char *sysroot)\n{')
heat_end = source.index('/* 0xAARRGGBB with straight alpha', heat)
# And the Bluetooth headset's volume, whole: headset_volume
hs = source.index('static const char *headset;')
hs_end = source.index('static void apply_volume_for(int state)', hs)
# And the port's pad made and told to launch.sh, or let go of again, whole:
# pc_drop and pc_start
pad = source.index('static void pc_drop(int pad)\n{')
pad_end = source.index('/* An event of the joypad, read', pad)
# And the screenshot's button and the recording, whole: its state, and from
# the hold to the end of rec_tick, without what the capture is told (cap_tick)
state = source.index('static struct {\n\tchar programs[600];')
state_end = source.index('} RC;\n', state) + len('} RC;\n')
last = 'RC.late_till = now_ms() + REC_LATE_MS;\n}\n'
rec = source.index(last, state_end) + len(last)
rec_end = source.index('/* What the capture may see here (src/capshare.h)', rec)
tick = source.index('/* The chord pressed */\nstatic void shot_pressed(void)', rec_end)
tick_end = source.index("/* ---- MENU's chords over a port", tick)
# And the holds judged while portkeys holds the joypad: their acts and the joypad's events to
# them, the turns that take the joypad and judge, and the same over the port's copy
holds = []
for a, b in (("/* The joypad `fd` held by this program's file of it.", 'static void vpad_let_go(void)\n{'),
             ("/* MENU+START held while the joypad is held", '/* The joypad gone (drop_device): its grab went'),
             ("static int vpad_poll(long now", "/* ---- the port's pad, a copy of the joypad"),
             ('static bool pc_held;', '/* The joypad gone (drop_device): its grab went'),
             ("/* Once a pass: the joypad held again after the launcher was up", "/* The copy's file, for the port's rumble")):
    i = source.index(a)
    holds.append((i, source.index(b, i)))
# And what is asked of a port with save states, from its first frame to the
# menu's end, whole, for the way back into it after a power-off
states = source.index("/* What there is to say of a port's states once in a start")
states_end = source.index('/* A load the port could not go on from, said over', states)
# And the wait for a port told to stop, whole: stopped and stop_waited
stop = source.index("/* The process stopped, as /proc says: state T.")
stop_end = source.index('static bool write_all(', stop)
with tempfile.TemporaryDirectory(prefix='portkeys-flow-') as tmp:
    generated = Path(tmp) / 'portkeys-flow.inc'
    generated.write_text(
        f'#line {source[:start].count(chr(10)) + 1} "tools/portkeys.c"\n'
        + source[start:main]
        + '\nstatic int run_loop(void)\n{\n\tint i;\n'
        + f'#line {source[:loop].count(chr(10)) + 1} "tools/portkeys.c"\n'
        + source[loop:])
    (Path(tmp) / 'portkeys-menu-fb.inc').write_text(
        f'#line {source[:fb].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[fb:fb_end])
    (Path(tmp) / 'portkeys-app-pause.inc').write_text(
        f'#line {source[:app].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[app:app_end]
        + f'#line {source[:ended].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[ended:wait])
    (Path(tmp) / 'portkeys-menu-waiting.inc').write_text(
        f'#line {source[:wait].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[wait:wait_end])
    (Path(tmp) / 'portkeys-heat.inc').write_text(
        f'#line {source[:heat].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[heat:heat_end])
    (Path(tmp) / 'portkeys-headset.inc').write_text(
        f'#line {source[:hs].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[hs:hs_end])
    (Path(tmp) / 'portkeys-pad.inc').write_text(
        f'#line {source[:pad].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[pad:pad_end])
    looks = source.index('#define REC_LOOK_MS')
    (Path(tmp) / 'portkeys-rec.inc').write_text(source[looks:source.index('\n\n', looks)] + '\n' + ''.join(
        f'#line {source[:a].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[a:b]
        for a, b in ((state, state_end), (rec, rec_end), (tick, tick_end))))
    binary = str(Path(tmp) / 'check')
    cc = shlex.split(os.environ.get('CC', 'cc'))
    cc += shlex.split(os.environ.get('PK_FLOW_CFLAGS', '-O2 -Wall -Wextra -Werror'))
    command = list(cc)
    command += ['-std=gnu11', '-I' + tmp, '-I' + str(root / 'src'),
                '-I' + str(root / 'tools'), '-I' + str(root / 'diatom/src'),
                '-I' + str(root / 'diatom/include'), str(root / 'tools/portkeys-flow-check.c'),
                str(root / 'tools/pkkeys.c'), str(root / 'src/powerhold.c'), str(root / 'src/battempty.c'),
                str(root / 'src/status.c'), str(root / 'src/look.c'), str(root / 'src/canvas.c'),
                str(root / 'tools/pkhot.c'), str(root / 'tools/pkdrew.c'), str(root / 'diatom/src/chord.c'), str(root / 'src/idle.c'),
                str(root / 'tools/pkrumble.c'), str(root / 'tools/pkline.c'),
                str(root / 'src/menukeys.c'), str(root / 'src/menubutton.c'), str(root / 'src/hotkeys.c'),
                str(root / 'src/throttle.c'), str(root / 'src/thermal.c'),
                '-lsqlite3', '-lm', '-o', binary]
    subprocess.run(command, check=True)
    subprocess.run([binary], check=True, timeout=15)
    recs = str(Path(tmp) / 'rec-check')
    subprocess.run(cc + ['-std=gnu11', '-I' + tmp, '-I' + str(root / 'src'), '-I' + str(root / 'tools'),
                         str(root / 'tools/portkeys-rec-check.c'), '-o', recs], check=True)
    subprocess.run([recs], check=True, timeout=15)
    (Path(tmp) / 'portkeys-hold.inc').write_text(''.join(
        f'#line {source[:a].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[a:b] for a, b in holds))
    held = str(Path(tmp) / 'hold-check')
    subprocess.run(cc + ['-std=gnu11', '-I' + tmp, '-I' + str(root / 'src'), '-I' + str(root / 'tools'),
                         '-I' + str(root / 'diatom/src'), '-I' + str(root / 'diatom/include'),
                         str(root / 'tools/portkeys-hold-check.c'), str(root / 'src/ctl.c'), '-o', held], check=True)
    subprocess.run([held], check=True, timeout=15)
    (Path(tmp) / 'portkeys-states.inc').write_text(
        f'#line {source[:states].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[states:states_end])
    back = str(Path(tmp) / 'back-check')
    subprocess.run(cc + ['-std=gnu11', '-D_GNU_SOURCE', '-I' + tmp, '-I' + str(root / 'src'), '-I' + str(root / 'tools'),
                         str(root / 'tools/portkeys-back-check.c'), '-o', back], check=True)
    subprocess.run([back], check=True, timeout=15)
    (Path(tmp) / 'portkeys-stop.inc').write_text(
        f'#line {source[:stop].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[stop:stop_end])
    waits = str(Path(tmp) / 'stop-check')
    subprocess.run(cc + ['-std=gnu11', '-D_GNU_SOURCE', '-I' + tmp, str(root / 'tools/portkeys-stop-check.c'), '-o', waits], check=True)
    subprocess.run([waits], check=True, timeout=15)
    follow = source.index('#define FOLLOW_STANDS_MS')
    follow_end = source.index('/* Over your PICO-8 (port_hotkeys): the keyboard for CTRL-R', follow)
    parts = [(follow, follow_end)]
    for name in ('char proc_state(int pid)', 'int pgrp_of(int pid)', 'pid_t port_group(void)', 'pid_t gpu_holder(void)'):
        at = source.index(f'static {name}\n{{')
        parts.append((at, source.index('\n}\n', at) + 3))
    (Path(tmp) / 'portkeys-follow.inc').write_text(''.join(
        f'#line {source[:a].count(chr(10)) + 1} "tools/portkeys.c"\n' + source[a:b] for a, b in parts))
    asked = str(Path(tmp) / 'follow-check')
    subprocess.run(cc + ['-std=gnu11', '-D_GNU_SOURCE', '-I' + tmp, str(root / 'tools/portkeys-follow-check.c'), '-o', asked], check=True)
    subprocess.run([asked], check=True, timeout=30)
