#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the production cached HUD and share display handoffs with synthetic inputs."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
draw = (root / 'diatom/port/gles_draw.h').read_text()
main = (root / 'diatom/src/main.c').read_text()
port = (root / 'tools/portkeys.c').read_text()
launcher = (root / 'src/main.c').read_text()

def section(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]

def function(text, start):
    return section(text, start, '\n}') + '\n}\n'

hud = function(draw, 'static void draw_hud(')
game = section(main, 'static int  g_rec_share;', '/* The display takes no pill')
pause = section(main, 'present_stop(DIATOM_PARK_KEEP);', 'g_paused_preview = sn->preview;')
end = section(main, '/* Up through the saves above', '/* The next game is one screen')
port_pill = section(port, "static sharesign port_sign;", "/* How it looks at ")
port_end = function(port, 'static int menu_ended(int how)\n{')
code = r"""
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#define SHARESIGN_TV_HERE false
#define SHARESIGN_STREAM "stream"
#include "sharesign.h"
#include "shareevents.h"
#include "recpill.h"
typedef struct { int corner; } hud_style;
enum { HUD_TOP_LEFT, HUD_TOP_RIGHT };
static int g_surface_w=640, g_surface_h=480, g_rec_under, g_rec_on, got, bad;
#define unit_scale() 0.625f
#define hud_size(t,s,st,w,h) (*(w)=90,*(h)=30)
#define hud_render(...) ((void)0)
#define hud_place(st,s,w,h,sw,sh,x,y) (*(x)=10,*(y)=8)
#define glBindTexture(...) ((void)0)
#define glPixelStorei(...) ((void)0)
#define glTexImage2D(...) ((void)0)
#define glUseProgram(...) ((void)0)
#define glUniform1i(...) ((void)0)
#define glUniform2f(...) ((void)0)
#define draw_quad(x,y,...) (got=(int)(y))
static bool g_rec_pill;
static long clock_ms;
static int count, motion_now;
#define diatom_port_now_us() (clock_ms * 1000)
#define diatom_port_rec_share(n,m) (count=(n), motion_now=(m))
#define present_stop(mode) ((void)0)
#define CHECK(v) do { if (!(v)) { fprintf(stderr,"FAIL %s\n",#v); bad++; } } while (0)
static struct {int motion, share;} P;
static int cues, joins, menu_was, menu_rec;
enum { PORT_MENU_CONTINUE, PORT_MENU_RECORD };
static void pads_free(void) {}
static void viewer_sound(bool joined) { cues++; joins+=joined; }
#define pill_set(...) ((void)0)
""" + port_pill + port_end + hud + game + '\nstatic void pause_game(void){\n' + pause + '}\nstatic void end_game(void){\n' + end + r"""
}
static void say(int viewers, int serial) {
 FILE *f=fopen("stream","w");
 fprintf(f,"pid %d\nviewers %d\nchange %d\n",(int)getpid(),viewers,serial);
 fclose(f);
}
int main(void) {
#ifdef __linux__
 prctl(PR_SET_NAME,"zystream");
#endif
 for (int right=0;right<=1;right++) {
  hud_style st={right};
  g_rec_on=0;
  draw_hud(true,"fps",&st,NULL,false);
  CHECK(got==8);
  /* No repaint: the caller has no current style to give. */
  st.corner=!right;
  g_rec_on=1;
  draw_hud(false,NULL,&st,NULL,false);
  CHECK(got==(right ? recpill_floor(unit_scale()) : 8));
  g_rec_on=0;
  draw_hud(false,NULL,&st,NULL,true);
  CHECK(got==8);
 }
 say(1,1); clock_ms=1000; rec_share_pill();
 CHECK(count==1 && !motion_now);
 pause_game(); say(2,2); clock_ms+=50; rec_share_pill();
 CHECK(count==2 && !motion_now);
 clock_ms+=260; rec_share_pill();
 CHECK(count==2 && !motion_now);
 pause_game(); say(1,-3); clock_ms+=700; rec_share_pill();
 CHECK(count==1 && !motion_now);
 end_game(); unlink("stream"); clock_ms+=10; rec_share_pill();
 CHECK(!count && !motion_now);
 say(0,0); pill_share(100);
 say(1,1); pill_share(350);
 say(2,2); pill_share(600);
 CHECK(cues==2 && joins==2);
 say(1,-3); menu_ended(PORT_MENU_CONTINUE); pill_share(620);
 CHECK(cues==2 && P.share==1 && !P.motion);
 pill_share(900);
 CHECK(cues==2);
 say(0,-4); pill_share(1200);
 CHECK(cues==3 && joins==2 && P.share==RECPILL_EXIT);
 unlink("stream");
 return bad!=0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp)/'handoff.c'
    src.write_text(code)
    subprocess.run([*shlex.split(os.getenv('CC','cc')), '-std=gnu11', '-I'+str(root/'diatom/port'), '-I'+str(root/'src'), str(src), '-o', 'handoff', '-lm'],cwd=tmp,check=True)
    result = subprocess.run(['./handoff'],cwd=tmp)
    failed = result.returncode != 0
for ok, what in [
    ('screenshare_tick(' in function(launcher, 'static void port_menu_poll(void)\n{'), 'menu polls for viewer changes'),
    ('pill_adopt(' in function(port, 'static int menu_ended(int how)\n{'), 'return adopts menu count without replay'),
    ('P.motion != motion' not in function(port, 'static void pill_share(long now)'), 'different serials can have the same motion age')]:
    if not ok:
        print('FAIL',what)
        failed=True
if not failed:
    print('share-handoff: ok')
raise SystemExit(failed)
