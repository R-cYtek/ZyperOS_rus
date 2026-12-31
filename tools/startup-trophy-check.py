#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The startup producer, real queue and notice conversion with synthetic set data."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
launch = (root/'src/launch_screen.c').read_text()
main = (root/'src/main.c').read_text()
a = launch.index('if (active[0] || (chv_count() > 0 && !first_play))')
producer = launch[a:launch.index('\n\t}',a)+3]
a = main.index('notice notice_of(const nq_item *it)\n{')
convert = main[a:main.index('\n}',a)+2]
code = r"""
#include <stdio.h>
#include <string.h>
#include "notice.h"
#include "noticeq.h"
static noticeq g_nq;
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL: %s\n",#x); failures++; } } while (0)
#define T(id) "%d of %d unlocked"
#define chv_count() count
#define chv_earned() earned
#define chv_game_title() title
#define look_zyper_off() false
static void start(const char *active, bool first_play, int earned, int count, const char *title)
{
""" + producer + "\n}\n" + convert + r"""
int main(void)
{
 char title[240];
 memset(title,'T',sizeof title-1); title[sizeof title-1]=0;
 nq_item item={0}, alert={.kind=NQ_ALERT,.ms=1000,.art=TOASTART_HOT};
 nq_clear(&g_nq);
 start("",true,0,17,"first play");
 start("",false,0,0,"no set");
 CHECK(g_nq.n==0);
 nq_push(&g_nq,&alert);
 start("active",false,3,17,title);
 start("",false,17,17,"completed");
 CHECK(g_nq.n==3);
 CHECK(nq_next(&g_nq,10,&item) && item.kind==NQ_ALERT && item.art==TOASTART_HOT);
 CHECK(nq_next(&g_nq,1310,&item) && item.kind==NQ_SET && item.ms==3000);
 notice n=notice_of(&item);
 CHECK(!strcmp(n.head,"3 of 17 unlocked"));
 CHECK(strlen(n.body)==sizeof item.body-1 && !strncmp(n.body,title,sizeof item.body-1));
 CHECK(item.art==TOASTART_TROPHY && n.art==TOASTART_TROPHY && toastart(n.art,false)!=NULL);
 CHECK(!n.gray && !n.won && !n.zyper);
 CHECK(!nq_next(&g_nq,4609,&item));
 CHECK(nq_next(&g_nq,4610,&item) && item.ms==3000 && !strcmp(item.head,"17 of 17 unlocked"));
 CHECK(notice_of(&item).art==TOASTART_TROPHY);
 CHECK(notice_of(&(nq_item){.kind=NQ_SET}).art==TOASTART_NONE);
 CHECK(notice_of(&(nq_item){.kind=NQ_SET,.art=TOASTART_PAD}).art==TOASTART_PAD);
 if (!failures) puts("startup count: trophy, first play, long title, all earned, queue and unrelated notices ok");
 return failures!=0;
}
"""
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp)/'count.c'
        src.write_text(code)
        flags = shlex.split(subprocess.check_output(['pkg-config','--cflags','sdl2'],text=True))
        out = Path(tmp)/'count'
        subprocess.run([*shlex.split(os.environ.get('CC','cc')), '-std=gnu11','-Wall','-Isrc',*flags,
                        str(src),'src/noticeq.c','src/toastart.c','-o',str(out)],cwd=root,check=True)
        raise SystemExit(subprocess.run([str(out)],cwd=root).returncode)
