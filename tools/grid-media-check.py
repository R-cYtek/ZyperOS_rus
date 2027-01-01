#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise Grid's actual lookup, ring and dismissal using a clock and a picture that comes when said."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
draw = (root / 'src/shelf_draw.c').read_text()
settings = (root / 'src/scraper_screen.c').read_text()
start = draw.index('void grid_preview_cancel(void)')
stop = draw.index('req = snapshelf_step(', start)
choices = settings[settings.index('case SN_PLAY:', settings.index('static menu_result snaps_key(')):]
choices = choices[:choices.index('case SN_DELETE:')]
program = r'''
#include "snapshelf.h"
#include "restdemo.h"
#include <stdio.h>
#include <string.h>

typedef struct { int sys_cursor; struct {struct {const char *folder;} systems[1];} sys; int r; } app;
typedef struct { int cursor; } sysview;
typedef struct { int card, sib; const char *file, *name; } game_entry;
typedef struct { void *snap; int snap_w,snap_h,snap_src; float snap_k,snap_wait; } games_info;
static bool g_grid_mode=true, g_snap_lent, g_home_live=true, shot_path, play=true, console=true, requested;
static restdemo g_grid_demo;
static snapshelf g_snap_shelf;
static struct { int sys,cursor,owner,card,sib; unsigned gen; bool es_wait; char file[48],path[48]; } g_snap_focus={.sys=-1};
static unsigned clock_ms=1, picture_at;
static uint32_t g_grid_rest;
static char g_snap_asked[48];
static int errors;
#define CHECK(x) do {if (!(x)) {fprintf(stderr,"FAIL %s\n",#x); errors++;}} while (0)
#define redraw_now() ((void)0)
#define plat_now_ms() clock_ms
#define MEDIA_READ() ((void)0)
#define es_ready(...) false
#define game_roms_root(...) "Roms"
#define game_folder(...) "SFC"
#define snaps_play() play
#define snaps_console_on(f) console
#define snaps_set_play(on) (play=(on))
#define snaps_set_console(f,v) (console=(v))
#define snaps_set_sound(i) ((void)0)
#define snapv_update(r) ((void)0)
#define snap_off() ((void)0)
static bool game_media_stub(char *path) {strcpy(path,"clip.mp4");return true;}
#define game_media(a,b,c,d,e,f,g,h) game_media_stub(g)
static void snap_ask(const char *s,bool hold) {requested=!!*s;strcpy(g_snap_asked,s);}
static void *snapv_texture(int *w,int *h,int *src) {if (clock_ms<picture_at) return NULL; *w=320;*h=180;return (void *)w;}
''' + draw[start:stop] + r'''
}
enum { SN_PLAY,SN_CONSOLE,SN_SOUND };
static void toggle(int choice) {
    struct {struct {bool on;} c[1];} state={{{console}}}, *s=&state;
    int con[1]={0},sel=0;
    switch (choice) {
''' + choices + r'''
    }
}
static app a;
static sysview view={35};
static game_entry game={0,0,"A.sfc","A"};
static games_info frame(unsigned ms, bool settled) {
    games_info info={0};
    clock_ms+=ms;
    shelf_snap(&a,&view,&game,0,settled,true,&info);
    return info;
}
/* From the focus at rest on a new game, its clip's first picture `open` ms
 * later: when the preview began to open, and when it was all there */
static void timed(unsigned open, unsigned *up, unsigned *whole) {
    static char names[8][8];
    static int n;
    unsigned t0, ring=0;
    float line=0;
    snprintf(names[n],sizeof names[n],"T%d.sfc",n); view.cursor++; game.file=names[n++];
    picture_at=clock_ms+200+open;
    for (int i=0;i<20;i++) CHECK(frame(10,false).snap_wait==0);
    frame(0,true); t0=clock_ms; *up=*whole=0;
    while (!*whole && clock_ms-t0<6000) {
        games_info f=frame(10,true);
        if (f.snap_wait>0 && !ring) ring=clock_ms-t0;
        /* the card is the clip's until its picture is in hand, a second at the most */
        CHECK(grid_preview_opens(clock_ms)==(clock_ms<picture_at && clock_ms-t0<1000));
        CHECK(f.snap_wait>=line || f.snap_wait==0); line=f.snap_wait;
        if (restdemo_up(&g_grid_demo) && !*up) *up=clock_ms-t0;
        if (f.snap_k>=1) *whole=clock_ms-t0;
    }
    CHECK(ring>=open);
    printf("Grid: first picture after %u ms: ring from %u, opens at %u, full at %u\n",open,ring,*up,*whole);
    picture_at=0; frame(1,false);
}
int main(void) {
    frame(1,true);frame(2100,true);
    CHECK(grid_preview_back());frame(300,true);
    CHECK(!requested);
    snapshelf_media_changed();frame(1,true);frame(2400,true);
    CHECK(!requested && !restdemo_up(&g_grid_demo));
    grid_preview_cancel(); snapshelf_media_changed();frame(1,false);frame(200,true);frame(2400,true);
    CHECK(!requested && g_grid_demo.seen);
    view.cursor++; game.file="B.sfc";frame(2,true);frame(2200,true);
    CHECK(requested && restdemo_up(&g_grid_demo));
    toggle(SN_PLAY);frame(1,true);CHECK(!requested && !g_grid_demo.can);
    toggle(SN_PLAY);frame(2,true);CHECK(requested);
    toggle(SN_CONSOLE);frame(5,true);CHECK(!requested && !g_grid_demo.can);
    toggle(SN_CONSOLE);frame(5,true);CHECK(requested);
    /* The ring is the cover row's second, counted from the focus at rest, the
     * clip opening under it; never less than half of it on the screen */
    unsigned up, whole;
    timed(0,&up,&whole);   CHECK(up>=1000 && up<=1020); CHECK(whole<=up+330);
    timed(500,&up,&whole); CHECK(up>=1000 && up<=1020); CHECK(whole<=up+330);
    timed(1500,&up,&whole);CHECK(up>=2000 && up<=2020); CHECK(whole<=up+330);
    if (!errors) puts("Grid: refresh keeps dismissal, moving rearms, both playback switches invalidate the same game");
    return !!errors;
}
'''
with tempfile.TemporaryDirectory() as d:
    path=Path(d)/'grid-media'
    subprocess.run([*shlex.split(os.environ.get('CC','cc')), '-std=gnu11','-Isrc','-o',str(path),
                    'src/snapshelf.c','-x','c','-','-lm'],cwd=root,input=program,text=True,check=True)
    raise SystemExit(subprocess.run([str(path)]).returncode)
