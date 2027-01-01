#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check the real L2/R2 dispatcher without a device, music or storage."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
draw = (root / "src/shelf_draw.c").read_text()
start = draw.index("void song_keys(app *a)\n{")
keys = draw[start:draw.index("\n}", start) + 2]
probe = r'''
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "albumgrid.h"
#include "design.h"
enum { IN_L2, IN_R2, SCREEN_GAMES, SCREEN_SYSTEMS };
enum { HOME_SPOTLIGHT, HOME_GALLERY, HOME_GRID };
typedef struct { bool grid; struct { int count; } list; } sysview;
typedef struct { int zoom, grid_ax; } home;
typedef struct { int screen, sys_cursor, grid_zoom, home_layout; home home; sysview view[1];
    struct { bool pressed[2], down[2]; } in; struct { int systems[1], count; } sys; } app;
static bool player, apps, album, mp4, music, empty;
static int tracks, cancels, writes, saved, edges, moves, bad, homes;
#define is_mp4(s) mp4
#define is_apps(s) apps
#define shots_shelf(a, s) album
#define grid_preview_cancel() (cancels++)
#include "gamegrid.h"
#define db_set_int(d, key, z) do { saved=(z); if (!strcmp(key,"home.zoom")) homes++; else { writes++; if (strcmp(key,"grid.zoom")) bad++; } } while (0)
#define HOME_ZOOM_KEY "home.zoom"
#define no_games(a) empty
#define anim_now() 0u
/* the home's rule itself, for `count` systems across the 4:3 canvas */
static bool home_grid_zoom(home *h, int count, int dir, unsigned now) {
    const int z=gh_zoom_step(count,1024-2*64,24,h->zoom,dir);
    if (z<0) return false;
    h->zoom=z;
    return true;
}
#define db_set_str(d, k, t) ((void)0)
#define mp4c_heard() player
#define bgm_audible() music
#define mp4_song_step(a, d) (tracks+=(d))
#define bgm_step(d,t,n) ((void)(t),tracks+=(d),false)
#define uisound_play(s) (edges+=((s)==DS_SOUND_EDGE))
#define moved_sound(a,b) (moves++)
#define step_sound(a,b,f,t) (moves++)
#define redraw_now() ((void)0)
#define jumppop_hide() ((void)0)
#define CHECK(x) do { if (!(x)) {if(bad++<12)fprintf(stderr,"FAIL %s\n",#x);} } while(0)
''' + keys + r'''
static void press(app *a,int b) {
    a->in.pressed[b]=a->in.down[b]=true;
    song_keys(a);
    a->in.pressed[b]=false;
    for(int i=0;i<6;i++) song_keys(a);
    a->in.down[b]=false;
}
static void test_motion(void);
int main(void) {
    app a={.screen=SCREEN_GAMES,.grid_zoom=ALB_ZOOM_SHIPS};
    a.view[0].grid=true;
    a.view[0].list.count=301;
    player=true;
    press(&a,IN_L2);
    CHECK(a.grid_zoom==2 && saved==2 && writes==1 && cancels==1 && tracks==0);
    press(&a,IN_L2);
    press(&a,IN_L2);
    CHECK(a.grid_zoom==3 && saved==3 && writes==2 && edges==1 && cancels==2 && tracks==0);
    player=false; music=true;
    press(&a,IN_R2); press(&a,IN_R2); press(&a,IN_R2); press(&a,IN_R2);
    CHECK(a.grid_zoom==0 && writes==5 && edges==2 && cancels==5 && tracks==0 && moves==5);
    a.screen=SCREEN_SYSTEMS; press(&a,IN_R2);
    a.screen=SCREEN_GAMES; a.view[0].grid=false; press(&a,IN_R2);
    a.view[0].grid=true; apps=true; press(&a,IN_R2); apps=false;
    album=true; press(&a,IN_R2); album=false;
    mp4=true; press(&a,IN_R2); mp4=false;
    CHECK(tracks==5 && writes==5 && cancels==5);
    /* The home's Grid has both triggers too, the press at the last size as
     * well, and its own setting; its other layouts and an empty card's home
     * keep the track */
    a.screen=SCREEN_SYSTEMS; a.home_layout=HOME_GRID; a.sys.count=20; a.home.grid_ax=300;
    press(&a,IN_L2); CHECK(a.home.zoom==0 && homes==0 && tracks==5);
    press(&a,IN_R2); CHECK(a.home.zoom==3 && saved==3 && homes==1 && a.home.grid_ax==-1);
    press(&a,IN_R2); press(&a,IN_R2); press(&a,IN_R2);
    CHECK(a.home.zoom==1 && saved==1 && homes==3 && tracks==5 && writes==5 && cancels==5);
    press(&a,IN_L2); press(&a,IN_L2); press(&a,IN_L2);
    CHECK(a.home.zoom==0 && saved==0 && homes==6 && tracks==5);
    empty=true; press(&a,IN_R2); empty=false;
    a.home_layout=HOME_SPOTLIGHT; press(&a,IN_L2);
    a.home_layout=HOME_GALLERY; press(&a,IN_R2);
    CHECK(tracks==6 && homes==6 && a.home.zoom==0);
    test_motion();
    if (!bad) puts("grid-zoom: direction, bounds, holds, settings, preview cancellation and other screens ok");
    return bad!=0;
}
'''
# The production layout and tween, with a controlled clock and actual Album sizes.
grid = (root / "src/gamegrid.c").read_text()
def section(first, last):
    at = grid.index(first)
    return grid[at:grid.index(last, at)]

motion = (section("#define GG_MARGIN", "/* ---- what is known") +
          section("static gg_geom geom_of(", "/* The cursor moved:") +
          section("static SDL_FRect cell_rect(", "/* Highlight's marks round the focus"))
probe += r'''
#include "gamegrid.h"
#include "canvasfit.h"
#include "design.h"
#include "keyrepeat.h"
#include <math.h>
static int swidth, sheight;
#define ZYPEROS_SCREEN_W swidth
#define ZYPEROS_SCREEN_H sheight
''' + motion + r'''
static bool same_cell(SDL_FRect a,SDL_FRect b) {
    return fabsf(a.x-b.x)<.01f && fabsf(a.y-b.y)<.01f && fabsf(a.w-b.w)<.01f && fabsf(a.h-b.h)<.01f;
}
static SDL_FRect selected(const gg_motion *m, unsigned now) {
    gg_geom g=geom_of(m);
    return zoom_rect(m,cell_rect(&g,m->cursor%g.cols,m->cursor/g.cols,m->top_to),now);
}
static void test_motion(void) {
    const int screens[][2]={{1024,768},{1024,1024},{1368,768},{1184,888}};
    const float shapes[]={.5f,.67f,.7f,1,1.4f,1.78f,2};
    const int count=301;
    int runs=0;
    for (unsigned d=0;d<sizeof screens/sizeof *screens;d++) {
        swidth=screens[d][0]; sheight=screens[d][1];
        for(unsigned sh=0;sh<sizeof shapes/sizeof *shapes;sh++) {
            for(int cur=0;cur<count;cur++) {
                gg_motion m={.shape=shapes[sh],.zoom=-1};
                place(&m,cur,count);
                for(int dir=1;dir>=-1;dir-=2) for(int i=0;i<3;i++) {
                    const unsigned now=1000+200*runs++;
                    SDL_FRect was=selected(&m,now);
                    zoom_to(&m,m.zoom+dir,now);
                    gg_geom g=geom_of(&m);
                    CHECK(g.rows>=1 && g.rows<=GG_ROWS_MAX && g.cols>=1 && g.cols<=12);
                    CHECK(m.cursor==cur && m.top_to<=cur/g.cols && m.top_to+g.rows>cur/g.cols);
                    CHECK(same_cell(was,selected(&m,now)) && gg_moving(&m,now));
                    SDL_FRect half=selected(&m,now+DS_MS_MOVE/2),end=selected(&m,now+DS_MS_MOVE);
                    CHECK(!gg_moving(&m,now+DS_MS_MOVE));
                    if (cur==0 && ((was.w-end.w)*dir<=0 || (was.h-end.h)*dir<=0))
                        fprintf(stderr,"%dx%d %.2f step %d -> %d, %.0fx%.0f -> %.0fx%.0f\n",
                            swidth,sheight,shapes[sh],m.zoom-dir,m.zoom,was.w,was.h,end.w,end.h);
                    CHECK((was.w-end.w)*dir>0 && (was.h-end.h)*dir>0);
                    CHECK(fabsf(half.w-(was.w+(end.w-was.w)*ds_out(.5f)))<.01f);
                    CHECK(end.x>=GG_MARGIN && end.x+end.w<=swidth-GG_MARGIN);
                    CHECK(end.y>=GG_ROOM_TOP && end.y+end.h<=GG_ROOM_FOOT(sheight));
                }
                zoom_to(&m,0,UINT32_MAX-7);
                const SDL_FRect mid=selected(&m,17);
                zoom_to(&m,-1,17);
                CHECK(same_cell(mid,selected(&m,17)) && m.cursor==cur);
            }
        }
    }
    if (!bad) printf("grid-zoom: %d resizes, all rows, both directions, quick reversals and clock rollover ok\n",runs);
}
'''

with tempfile.TemporaryDirectory() as folder:
    path = Path(folder) / "input.c"
    path.write_text(probe)
    flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"], text=True))
    subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-std=gnu11", "-Wall", "-Isrc", str(path), "src/gridrule.c", "src/albumgrid.c", *flags, "-lm",
                    "-o", str(path.with_suffix(""))], check=True, cwd=root)
    raise SystemExit(subprocess.run([str(path.with_suffix(""))], cwd=root).returncode)
