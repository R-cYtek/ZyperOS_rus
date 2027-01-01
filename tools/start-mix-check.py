#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The early launcher's sound and the resident's, on a scratch card.

Run the actual zystart environment, fork and exec, the launcher gate, and
launch.sh's mixer and start_resident. No display, real ALSA or user files.
"""
import os
from pathlib import Path
import re
import select
import shlex
import subprocess as sp
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))      # python3 -I leaves it off
import scratch  # noqa: E402

Z = ROOT / 'plastron/buildroot/package/zystart/src'
SRC = ROOT / 'src'
LAUNCH = (ROOT / 'sd/zyperos/launch.sh').read_text()
START = (Z / 'zystart.c').read_text()
EARLY = (SRC / 'startearly.c').read_text()


def fn(text, name):
    return re.search(r'^(?:static )?(?:inline )?(?:unsigned |void |int |bool |long |pid_t )\*?' +
                     name + r'\([^\n]*\)\n\{.*?^\}', text, re.M | re.S)[0]


def build(tmp, profile):
    # Graphics, Bluetooth and the operating system's output are not part of
    # the test. The actual launcher is the other side of the FIFO.
    code = r'''
#define _GNU_SOURCE
#include <unistd.h>
#include <stdbool.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include "PROFILE"
#define CARD "ROOTDIR"
#define USERDATA CARD "/.userdata/" DEV
#define ZYPEROS CARD "/ZyperOS"
#define LAUNCHER ZYPEROS "/zyperos.elf"
#define GATE CARD "/gate"
#define SHADERS CARD "/cache"
#define MIX_CARD_MARKER ZYPEROS "/mix-v1"
#define MIX_PCM_READY CARD "/pcm-ready"
#include "mixsession.h"
#include <errno.h>
#define P_ROOT ZYPEROS
#define SDL_SetHint(a,b) ((void)0)
typedef int SDL_Thread;
static SDL_Thread *start_early_thread(int (*fn)(void *),const char *n,void *p) {(void)fn;(void)n;(void)p;return NULL;}
static void SDL_WaitThread(SDL_Thread *t,int *r) {(void)t;(void)r;}
static void start_early_first(int n) {(void)n;}
static void plat_first_panel(void) {}
static void park(void) {}
static bool early,early_was,vid_ok;
static void bt_words_set(void) {}
static long plat_spawn_detached_pid(char *const argv[],const char *const env[],const char *dir) {
    (void)argv;(void)dir;
    printf("restart %s %s\n",env?env[0]:"-",env?env[1]:"-");
    return 2;
}
static const char *g_gate,*g_gate_cwd,*g_gate_log;
static bool warm_on,vid_on,g_want_warm,g_want_vid;
static pthread_t warm,vid;
static void *warm_run(void *p) {return p;}
static void *vid_run(void *p) {return p;}
static void klog_open(void *p) {(void)p;}
static void start_early_mark(const char *s) {(void)s;}
typedef int app;
typedef enum { QUICK_OVER_PORT, QUICK_OVER_GAME } quick_where;
static bool song;
static bool mp4c_playing(void) {return song;}
static bool port_mp4_ready(app *a) {(void)a; return true;}
'''
    code += START[START.index('static const char *const words[][2]'):START.index('/* And with a USB Bluetooth')]
    code += '\n'.join([fn(START, 'words_set'), fn(START, 'launcher_start'),
                       fn(EARLY, 'reserve_mix'), fn(EARLY, 'words_out'), fn(EARLY, 'gate_run'),
                       fn(EARLY, 'start_early'), fn(EARLY, 'start_early_video'),
                       fn((SRC / 'resident.c').read_text(), 'resident_spawn'),
                       fn((SRC / 'mixbus.h').read_text(), 'mix_enabled'),
                       fn((SRC / 'aout_route.c').read_text(), 'aout_game_volume_here'),
                       fn((SRC / 'aout_route.c').read_text(), 'aout_game_quiet'),
                       fn((SRC / 'quick_tiles.c').read_text(), 'gamevol_has')])
    code += r'''
static const char *word(const char *s) {
    const char *v=getenv(s);
    return v && *v ? v : "-";
}
int main(int argc, char **argv) {
    if (argc==2 && !strcmp(argv[1],"start")) {
        int status; words_set();
        pid_t pid=launcher_start();
        if (pid<=1) return 1;
        printf("%ld\n",(long)pid); fflush(stdout);
        return waitpid(pid,&status,0)==pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    }
    if (getenv("ZYPEROS_GATE")) {
        bool ok;
        start_early(NULL);
        start_early_video(&ok);
        int send=atoi(getenv("TEST_SEND")),recv=atoi(getenv("TEST_RECV"));
        char before=mix_enabled()?'1':'0';
        if (mix_pcm_enabled() || write(send,&before,1)!=1 || read(recv,&before,1)!=1) return 3;
    }
    const bool quiet=aout_game_quiet(false);
    song=true;
    printf("route %s %d %d %d %d %s\n",mix_name()?mix_name():"-",mix_pcm_enabled(),
           quiet,gamevol_has(NULL,QUICK_OVER_GAME),aout_game_quiet(true),word("ALSA_CONFIG_PATH"));
    if (argc==1) resident_spawn(argv);
    return 0;
}
'''
    code = code.replace('PROFILE', profile.name).replace('ROOTDIR', str(tmp)).replace('/dev/early.log', str(tmp/'early.log'))
    exe = tmp/'ZyperOS/zyperos.elf'
    sp.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Wextra', '-Werror',
            '-I'+str(Z), '-I'+str(SRC), '-x', 'c', '-', '-o', exe, '-lpthread'], input=code, text=True, check=True)
    (tmp/'ZyperOS/diatom').symlink_to(exe)
    return exe


def shell(tmp, env, early, gone):
    code = LAUNCH[LAUNCH.index('# A complete set of matching audio clients'):LAUNCH.index('# A port from the Ports shelf.')]
    code = code.replace('/tmp/',str(tmp/'tmp')+'/').replace('/usr/lib',str(tmp/'usr/lib'))
    code = code.replace('/dev/early.mix-pcm',str(tmp/'pcm-ready'))
    code = 'diatom_running() { return 1; }\n'+code+'''
start_resident
wait
echo "shell $$"
EARLY=
"$ZYPEROS_DIR/zyperos.elf"
'''
    log = tmp/'resident.log'
    normal = sp.check_output(['/bin/sh','-c',code],cwd=tmp,text=True,timeout=8,
            env=dict(env, EARLY=early, GONE=gone, ZYPEROS_DIR=str(tmp/'ZyperOS'), LOG=str(log),
                     USERDATA_PATH=str(tmp/'user')))
    return log.read_text().split('route ')[-1].split(), normal


def trial(tmp, profile, case):
    folder=tmp/'ZyperOS'
    folder.mkdir()
    user=tmp/'.userdata'/profile.stem
    (user/'logs').mkdir(parents=True)
    (tmp/'tmp').mkdir()
    (folder/'eq-port.sh').write_bytes(b'exit 1\n' if case=='bad-config' else
                                     (ROOT/'sd/zyperos/eq-port.sh').read_bytes())
    if case!='no-plugin':
        for abi in ('lib','lib32'):
            if abi=='lib32' and case=='only64': continue
            plugin=tmp/'usr'/abi/'alsa-lib/libasound_module_pcm_zymix.so'
            plugin.parent.mkdir(parents=True)
            if abi!='lib32' or case!='missing32': plugin.write_text('synthetic\n')
    exe=build(tmp,profile)
    env=dict(PATH='/usr/bin:/bin',HOME=str(tmp),ZYPEROS_MIX_V1='stale',ZYPEROS_MIX_PCM='1',
             ZYPEROS_EARLY_MIX='obsolete',ALSA_CONFIG_PATH='base:headset')
    os.mkfifo(tmp/'gate')
    rd,send=os.pipe()
    recv,wr=os.pipe()
    # The card does not yet have a marker when zystart forks the first launcher.
    first=sp.Popen([exe,'start'],cwd=tmp,env=dict(env,TEST_SEND=str(send),TEST_RECV=str(recv)),
                   stdout=sp.PIPE,text=True,pass_fds=(send,recv))
    os.close(send)
    os.close(recv)
    assert select.select([first.stdout],[],[],5)[0]
    pid=first.stdout.readline().strip()
    assert pid.isdecimal()
    marker=case!='absent'
    if marker: (folder/'mix-v1').write_text('1\n')
    gate=os.open(tmp/'gate',os.O_RDWR|os.O_NONBLOCK)
    assert select.select([rd],[],[],5)[0]
    before=os.read(rd,1)
    os.close(rd)
    os.close(gate)
    gone=case=='gone'
    def release():
        os.write(wr,b'1')
        os.close(wr)
        assert first.wait(timeout=5)==0
    if gone: release()
    resident,normal=shell(tmp,env,pid,'1' if gone else '')
    if not gone: release()
    early=(user/'logs/zyperos.log').read_text()
    name='zyperos-mix-early-'+pid if marker else '-'
    pcm=case in ('both','only64','gone')
    expected=[name,str(int(pcm)), '0', str(int(marker)), str(int(not marker))]
    hook=str(tmp/'tmp/zyperos_game.hook')
    expected_alsa='base:headset'+(':'+hook if pcm else '')
    for role,line in [('first',early),('replacement',normal)]:
        got=line.split('route ')[-1].splitlines()[0].split()
        # A launcher that ended before setup could not have had the hook.
        ready=pcm and not (role=='first' and gone)
        assert got==[name,str(int(ready))]+expected[2:]+['base:headset'], (profile.name,case,role,got)
        restart=line.split('restart ')[-1].strip()
        want='ZYPEROS_MIX_PCM=1 ALSA_CONFIG_PATH=base:headset:/tmp/zyperos_game.hook' if ready else '- -'
        assert restart==want,(role,restart,want)
    assert before==str(int(marker)).encode(),(before,case)
    assert resident==expected+[expected_alsa],(resident,expected)
    if pcm:
        for which in ('zyperos_game.conf','zyperos_port_eq.conf'):
            assert 'session "' + name + '"' in (tmp/'tmp'/which).read_text()
    # A separate shell startup has its own identity, never the last early one's.
    other,later=shell(tmp,env,'','')
    own='zyperos-mix-'+later.split('shell ')[1].splitlines()[0] if marker else '-'
    assert other==[own]+expected[1:]+[expected_alsa],(other,own)
    assert later.split('route ')[1].splitlines()[0].split()==[own]+expected[1:]+['base:headset']
    print('ok',profile.stem,case,'launcher and resident',name,'PCM',pcm,'ordinary',own)


def main():
    profiles=[p for p in sorted(Z.glob('*.h')) if re.search('^#define DEV "',p.read_text(),re.M)]
    assert profiles
    with tempfile.TemporaryDirectory(prefix='early-audio-') as d:
        for profile in profiles:
            for case in ('no-plugin','absent','both','only64','missing32','bad-config','gone'):
                tmp=Path(d)/(profile.stem+'-'+case)
                tmp.mkdir()
                trial(tmp,profile,case)


if __name__=='__main__':
    scratch.programs()             # those it starts end with it
    main()
