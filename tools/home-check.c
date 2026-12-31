/* SPDX-License-Identifier: GPL-3.0-only */
#include "home.h"
#include "homerest.h"
#include "design.h"
#include "theme.h"
#include "ui.h"
#include "sys_menu.h"
#include "config.h"
#include "texload.h"
#include "systemart_data.h"
#include "platform.h"
#include "startword.h"
#include "canvas.h"
#include "ds/focus.h"
#include "look.h"
#include <SDL_image.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The middle of what stands on the ground in `band`: of its columns with ink
 * in `share` of the rows at the least, the first and the last. -1 for none. */
static float ink_middle(const SDL_Surface *s, SDL_FRect band, Uint32 ground, float share)
{
    const int x0=(int)lroundf(band.x), x1=(int)lroundf(band.x+band.w);
    const int y0=(int)lroundf(band.y), y1=(int)lroundf(band.y+band.h);
    int first=-1, last=-1;

    for(int x=x0;x<x1;x++) {
        int ink=0;
        for(int y=y0;y<y1;y++)
            ink+=((const Uint32*)((const Uint8*)s->pixels+y*s->pitch))[x]!=ground;
        if(!ink || ink<share*(y1-y0)) continue;
        if(first<0) first=x;
        last=x;
    }
    return first<0 ? -1 : (first+last+1)/2.0f;
}

/* Add your games stands over its name by its cartridge, not by the picture
 * with the plus and the sparks that hang out at its right (sa_asset's mid):
 * in every size of the Grid, in the focus and out of it, on the way into it
 * and in each pose of its loop, and in the Gallery, whose name is under the
 * still too. Measured on the canvas as `device`'s panel has it laid out, in
 * rows of the cartridge that the plus and the sparks do not reach, and told
 * in the panel's pixels. How many were off by more than one and a half. */
static int add_over_its_name(const char *device, const systems_cfg *cfg)
{
    static const int counts[]={3,8,10,12,21};   /* a still of 256, 176, 128 and 104, and the full grid */
    static const lang langs[]={LANG_EN,LANG_DE};
    static const char *const in[]={"English","German"};
    const sa_asset *add=&SA_ASSETS[home_asset("ADD")];
    const look was=*look_now();
    look plain=was;
    home_item items[21];
    int off=0, seen=0;
    float worst=0;

    assert(plat_profile_select(device));
    canvas_init(plat_profile());
    const float k=ds_focus_k();
    SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,ZYPEROS_SCREEN_W,ZYPEROS_SCREEN_H,32,SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *r=SDL_CreateSoftwareRenderer(s);
    const Uint32 ground=SDL_MapRGBA(s->format,71,81,91,255);
    assert(r && ZYPEROS_SCREEN_W==1024 && ZYPEROS_SCREEN_H==768);
    assert(ui_init(r,"design/fonts/menu.ttf") && page_fonts_init("design/fonts/menu.ttf"));
    plain.focus=LOOK_FOCUS_NONE;                /* no shadow and no ring to be taken for it */
    look_set(&plain);
    for(unsigned l=0;l<sizeof langs/sizeof *langs;l++) for(unsigned c=0;c<=sizeof counts/sizeof *counts;c++) {
        const bool gallery=c==sizeof counts/sizeof *counts;
        const int n=gallery ? 5 : counts[c];

        i18n_set(langs[l]);
        for(int i=0;i<n-1;i++) items[i]=(home_item){cfg->systems[i].tag,cfg->systems[i].name,0};
        items[n-1]=(home_item){"ADD",T(S_STARTER_ADD),0};
        /* out of the focus, on the way into it, then each pose of its loop */
        for(int step=gallery?2:0;step<2+add->nframes;step++) {
            const int cur=step ? n-1 : n-2;
            const char *what=step==0 ? "out of the focus" : step==1 ? "coming into it" : "in the focus";
            uint32_t now=add->duration_ms;
            home h={0};
            SDL_FRect body, name;

            home_reset(&h,step==1?n-2:cur,n,0);
            for(int pass=0;pass<4;pass++) home_prepare(&h,r,"design/systems",items,n,cur,0);
            for(int i=2;i<step;i++) now+=add->frames[i-2].ms;
            if(step==1) {
                home_draw(&h,r,HOME_GRID,items,n,n-2,"","Show me how",now,true);
                home_select(&h,n-1,n,1,now);
                now+=DS_MS_QUICK/3;
            }
            SDL_SetRenderDrawColor(r,71,81,91,255);
            SDL_RenderClear(r);
            home_draw(&h,r,gallery?HOME_GALLERY:HOME_GRID,items,n,cur,"","Show me how",now,true);
            SDL_RenderPresent(r);
            if(gallery) {
                body=(SDL_FRect){512-192,120+384*.32f,384,384*.23f};
                name=(SDL_FRect){512-240,562-24,480,48};
            } else {
                const home_tile *t=&h.grid_was[n-1];
                const float out=DS_GRID_GAP/2-2;

                body=(SDL_FRect){t->x-out,t->y+t->s*.32f,t->cw+2*out,t->s*.23f};
                name=(SDL_FRect){t->x-out,t->y+t->ch-28,t->cw+2*out,28+12};
            }
            const float cart=ink_middle(s,body,ground,.8f), word=ink_middle(s,name,ground,0);
            const float by=(cart-word)*k;

            assert(cart>0 && word>0);
            seen++;
            if(fabsf(by)>worst) worst=fabsf(by);
            if(fabsf(by)>1.5f) {
                off++;
                printf("home-check: %s, %s, %s of %d, %s: the cartridge %.1f px %s of its name's middle\n",device,
                       in[l],gallery?"the Gallery":"a Grid",n,what,fabsf(by),by<0?"left":"right");
            }
            home_free(&h);
        }
    }
    printf("home-check: %s, Add your games over its name: %d pictures, %.1f px off at the most\n",device,seen,worst);
    look_set(&was);
    i18n_set(LANG_EN);
    page_fonts_quit(); ui_quit(); SDL_DestroyRenderer(r); SDL_FreeSurface(s);
    return off;
}

int main(void)
{
    home h = {0};
    home_song song = {0};
    menu_row rows[MENU_MAX_ROWS];
    menu_bufs b;
    const char *heading;
    /* every row of MENU, in the enum's order: no tab (sys_menu.h) */
    sys_ui menu = { .tab = PT_TABS };
    /* These assertions fail if the default changes or the setting row disappears. */
    assert(home_parse(NULL) == HOME_SPOTLIGHT);
    assert(home_parse("gallery") == HOME_GALLERY);
    assert(home_parse("unknown") == HOME_SPOTLIGHT);
    sys_menu_build(&menu, rows, &b, &heading);
    assert(!strcmp(rows[PM_HOME].value, "Spotlight"));
    menu.home = "Gallery";
    sys_menu_build(&menu, rows, &b, &heading);
    assert(!strcmp(rows[PM_HOME].value, "Gallery"));
    assert(!strcmp(rows[PM_APPEARANCE].value, "Light"));
    assert(!strcmp(home_label("GBA", "Game Boy Advance"), "GBA"));
    assert(!strcmp(home_label("N64", "Nintendo 64"), "N64"));
    assert(!strcmp(home_label("FAV", "Favorites"), "Favorites"));
    /* Reversing a move starts at its current rendered position. */
    home_reset(&h, 0, 5, 100);
    home_select(&h, 1, 5, 1, 100);
    float midway = home_position(&h, 140);
    assert(midway > 0 && midway < 1);
    home_select(&h, 0, 5, -1, 140);
    assert(fabsf(home_position(&h, 140) - midway) < .0001f);
    assert(fabsf(home_position(&h, 300)) < .0001f);
    home_select(&h, 4, 5, -1, 300);
    assert(fabsf(home_position(&h, 460) + 1) < .0001f);
    home_reset(&h, 0, 2, 0);
    home_select(&h, 1, 2, -1, 0);
    assert(home_position(&h,160)==-1);
    home_select(&h, 0, 2, -1, 160);
    assert(home_position(&h,320)==-2);
    home_reset(&h, 0, 1, 0);
    home_select(&h, 0, 1, 1, 0);
    assert(home_position(&h, 100) == 0);
    /* L1/R1: three systems, round either end, and the row moves all three
     * the way pressed, through the wrap */
    assert(home_jump(0, 10, 1) == 3 && home_jump(3, 10, -1) == 0);
    assert(home_jump(8, 10, 1) == 1 && home_jump(1, 10, -1) == 8);
    assert(home_jump(2, 4, 1) == 1 && home_jump(1, 4, -1) == 2);
    assert(home_jump(0, 3, 1) == 2 && home_jump(0, 3, -1) == 1);
    assert(home_jump(0, 2, 1) == 1 && home_jump(1, 2, 1) == 0);
    assert(home_jump(0, 1, 1) == 0 && home_jump(0, 1, -1) == 0);
    home_reset(&h, 8, 10, 0);
    home_select(&h, home_jump(8, 10, 1), 10, 1, 0);
    assert(fabsf(home_position(&h, 1000) - 11) < .0001f);
    home_select(&h, home_jump(1, 10, -1), 10, -1, 1000);
    assert(fabsf(home_position(&h, 2000) - 8) < .0001f);
    /* Up/Down on the home: with A to Z, the first system of the next letter, or
     * of its own letter and then the previous; round the ends like L1/R1. */
    {
        /* F A A B B B D, Ports last: groups of 1, 2, 3, 1, 1 */
        const unsigned char k[] = { 1, 'A', 'A', 'B', 'B', 'B', 'D', 2 };
        const int n = sizeof k;
        assert(home_letter_jump(k, n, 0, 1) == 1);          /* off Favorites */
        assert(home_letter_jump(k, n, 1, 1) == 3 && home_letter_jump(k, n, 2, 1) == 3);
        assert(home_letter_jump(k, n, 3, 1) == 6 && home_letter_jump(k, n, 5, 1) == 6);
        assert(home_letter_jump(k, n, 6, 1) == 7);          /* onto Ports */
        assert(home_letter_jump(k, n, 7, 1) == 0);          /* round, as R1 does */
        assert(home_letter_jump(k, n, 5, -1) == 3 && home_letter_jump(k, n, 4, -1) == 3);
        assert(home_letter_jump(k, n, 3, -1) == 1);         /* already first: the previous */
        assert(home_letter_jump(k, n, 2, -1) == 1);
        assert(home_letter_jump(k, n, 1, -1) == 0);
        assert(home_letter_jump(k, n, 0, -1) == 7);         /* round, as L1 does */
        assert(home_letter_jump(k, n, 7, -1) == 6);
        const unsigned char one[] = { 'A', 'A', 'A' };
        assert(home_letter_jump(one, 3, 1, 1) == 1 && home_letter_jump(one, 3, 2, -1) == 0);
        assert(home_letter_jump(one, 3, 0, -1) == 0);       /* one group: nowhere to go */
        assert(home_letter_jump(one, 1, 0, 1) == 0 && home_letter_jump(one, 0, 0, 1) == 0);
        assert(home_group_key("FAV", "x", "Favorites") == 1);
        assert(home_group_key("PRT", "port", "Ports") == 2);
        assert(home_group_key("GB", "gambatte", "game boy") == 'G');
        assert(home_group_key("A", "c", "  3DO") == '3' && home_group_key("A", "c", "...") == '#');
    }
    /* Every combination of the optional shelves. An A or M system
     * next to Apps or MP4 belongs to a separate letter group. */
    {
        static const char *const tag[] = { "FAV", "APPS", "MP4", "SHOT", "PRT", "RECENT", "COLL", "ALL" };
        for (int mask = 0; mask < 256; mask++) {
            unsigned char keys[12];
            int n = 0;
            for (int i = 0; i < 8; i++) if (mask & (1 << i)) {
                const char *name = i == 2 ? "MP4" : "Apps";
                keys[n] = home_group_key(tag[i], i == 4 ? "port" : "", name);
                assert(keys[n] < '0' && keys[n] != '#');
                for (int k = 0; k < n; k++) assert(keys[k] != keys[n]);
                n++;
            }
            int first = n;
            keys[n++] = 'A';
            keys[n++] = 'A';
            keys[n++] = 'M';
            keys[n++] = home_group_key("ADD", "", "Add your games");
            for (int i = 0; i < first; i++) {
                assert(home_letter_jump(keys, n, i, 1) == i + 1);
                assert(home_letter_jump(keys, n, i, -1) == (i + n - 1) % n);
            }
            assert(home_letter_jump(keys, n, first + 1, -1) == first);
            assert(home_letter_jump(keys, n, first, 1) == first + 2);
            assert(home_letter_jump(keys, n, n - 1, 1) == 0);
            assert(home_letter_jump(keys, n, 0, -1) == n - 1);
            for (int i = 0; i < n; i++) {
                assert(home_jump(i, n, 1) == (i + 3) % n);
                assert(home_jump(i, n, -1) == (i + n - 3) % n);
            }
        }
    }
    /* The same on the real list, sorted as A to Z sorts it: every Down lands on
     * the first system of a letter, and ten of them go all the way round. */
    {
        systems_cfg sc;
        unsigned char keys[CFG_MAX_SYSTEMS];
        int cur, groups = 0, i;
        assert(cfg_load_systems("config/systems.cfg", &sc) && sc.count > 10);
        cfg_sort_systems(&sc);
        for (i = 0; i < sc.count; i++)
            keys[i] = home_group_key(sc.systems[i].tag, sc.systems[i].core, sc.systems[i].name);
        for (i = 0; i < sc.count; i++)
            if (i == 0 || keys[i] != keys[i - 1]) groups++;
        /* the letters are in order, so a letter is one run and never two */
        for (i = 1; i < sc.count; i++)
            if (keys[i] != keys[i - 1])
                for (int j = 0; j < i - 1; j++) assert(keys[j] != keys[i]);
        cur = 0;
        for (i = 0; i < groups; i++) {
            int to = home_letter_jump(keys, sc.count, cur, 1);
            assert(to == 0 ? i == groups - 1 : (to > cur && keys[to] != keys[to - 1]));
            cur = to;
        }
        assert(cur == 0);                                   /* all the way round */
        for (i = 0; i < groups; i++) {
            int to = home_letter_jump(keys, sc.count, cur, -1);
            assert(keys[to] != keys[(to + sc.count - 1) % sc.count] || sc.count == 1);
            cur = to;
        }
        assert(cur == 0);
    }
    /* Review P2: visible small-list sprites never teleport across the row. */
    for(int count=2;count<=5;count++) {
        home_reset(&h,0,count,0);
        for(int step=0;step<12;step++) {
            unsigned base=step*DS_MS_MOVE;
            int next=(h.cursor+(step%3==2?-1:1)+count)%count;
            row_slot before[ROW_SLOTS],after[ROW_SLOTS];
            int n=row_sample(&h.motion,base,before);
            home_select(&h,next,count,step%3==2?-1:1,base);
            int m=row_sample(&h.motion,base,after);
            for(int i=0;i<n;i++) for(int j=0;j<m;j++) if(before[i].item==after[j].item) {
                assert(fabsf(before[i].offset-after[j].offset)<.0001f);
                assert(fabsf(before[i].alpha-after[j].alpha)<.0001f);
            }
            for(unsigned t=1;t<=DS_MS_MOVE;t++) {
                n=row_sample(&h.motion,base+t-1,before); m=row_sample(&h.motion,base+t,after);
                for(int i=0;i<n;i++) for(int j=0;j<m;j++) if(before[i].item==after[j].item &&
                    before[i].alpha>.01f && after[j].alpha>.01f)
                    assert(fabsf(before[i].offset-after[j].offset)<.3f);
            }
        }
    }
    /* The header changes on metadata/state, never on playback position. */
    assert(!home_song_update(&song, false, false, ""));
    assert(home_song_update(&song, true, false, "A song"));
    assert(!home_song_update(&song, true, false, "A song"));
    assert(home_song_update(&song, true, true, "A song"));
    assert(home_song_update(&song, true, false, "A song"));
    assert(home_song_update(&song, true, false, "Next song"));
    assert(home_song_update(&song, false, false, "Next song"));
    assert(!song.title[0] && !song.active);
    assert(SDL_Init(SDL_INIT_TIMER) == 0);
    IMG_Init(IMG_INIT_PNG);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0,1024,768,32,SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(surface);
    assert(r);
    theme_set_file(NULL);
    theme_init(APPEAR_LIGHT);
    assert(ui_init(r,"design/fonts/menu.ttf"));
    assert(page_fonts_init("design/fonts/menu.ttf"));
    systems_cfg cfg;
    assert(cfg_load_systems("config/systems.cfg",&cfg));
    for(int i=0;i<cfg.count;i++) {
        const char *label=home_label(cfg.systems[i].tag,cfg.systems[i].name);
        if(ui_text_width(ui_font(UI_F_TITLE),label)>440) fprintf(stderr,"too wide: %s\n",label);
        assert(ui_text_width(ui_font(UI_F_TITLE),label)<=440);
    }
    home_item items[]={{"GB","Game Boy"},{"GBA","Game Boy Advance"},{"SFC","SNES"},
                       {"PS1","PlayStation"},{"N64","Nintendo 64"}};
    home_free(&h);
    home_reset(&h,0,5,0);
    home_prepare(&h,r,"design/systems",items,5,0,0);
    assert(h.atlas.tex);
    for(int n=1;n<=5;n++) {
        home_reset(&h,0,n,0);
        home_prepare(&h,r,"design/systems",items,n,0,0);
        uint32_t delay=home_draw(&h,r,HOME_SPOTLIGHT,items,n,0,"1 game","Open games",0,true);
        assert(delay>0 && delay<UINT32_MAX);
        assert(home_draw(&h,r,HOME_GALLERY,items,n,0,"1 game","Open games",0,false)==UINT32_MAX);
        int resident=0;
        for(int j=0;j<HOME_STILLS;j++) if(h.still[j].tex) resident++;
        assert(resident==n);
    }
    /* A menu owns the key legend. No clipped Home shortcuts can show
     * below it. Once uncovered, the keys must come back on every layout. */
    home preview={0};
    home_reset(&preview,0,5,0);
    home_prepare(&preview,r,"design/systems",items,5,0,0);
    for(int layout=0;layout<HOME_LAYOUTS;layout++) {
        for(int covered=1;covered>=0;covered--) {
            preview.covered=covered;
            SDL_SetRenderDrawColor(r,71,81,91,255);
            SDL_RenderClear(r);
            home_draw(&preview,r,(home_layout)layout,items,5,0,"1 game","Open games",0,false);
            SDL_RenderPresent(r);
            const Uint32 *row=(const Uint32*)((const Uint8*)surface->pixels+720*surface->pitch);
            const Uint32 bg=SDL_MapRGBA(surface->format,71,81,91,255);
            int ink=0;
            for(int x=64;x<260;x++) ink+=row[x]!=bg;
            assert(covered ? ink==0 : ink>0);
        }
    }
    home_free(&preview);
    /* The selected atlas honors every source delay, including its loop seam. */
    home_reset(&h,0,5,0);
    const sa_asset *gb=&SA_ASSETS[h.atlas.asset];
    uint32_t elapsed=0;
    for(unsigned i=0;i<gb->nframes;i++) {
        assert(home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",elapsed,true)==gb->frames[i].ms);
        /* The pose due is the one written into the atlas's texture */
        assert(h.atlas.motion && h.atlas.shown==(int)gb->frames[i].tile);
        assert(home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",elapsed+gb->frames[i].ms-1,true)==1);
        elapsed+=gb->frames[i].ms;
    }
    assert(elapsed==gb->duration_ms);
    assert(home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",elapsed,true)==gb->frames[0].ms);
    /* The sprite at rest (DESIGN.md 11.1, src/homerest.h): nothing pressed for
     * DS_MS_HOME_REST, it plays to its rest pose, the first pose, holds there
     * and asks for no more frames; a press goes on from its rest at once */
    {
        uint32_t now=0, draws=0, w;
        const unsigned rest=hr_tile(gb);

        assert(rest==0 && hr_moves(gb));
        home_reset(&h,0,5,0);
        /* Until a press has been seen the home does not rest: the shots and
         * every caller that only draws */
        for(now=0;now<3*DS_MS_HOME_REST;now+=gb->duration_ms/2)
            assert(home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",now,true)!=UINT32_MAX);
        home_reset(&h,0,5,0);
        home_touch(&h,0);
        /* The caller draws when the last draw said, so this is the launcher's
         * frame loop: its draws until the sprite stops asking for one */
        for(now=0;;) {
            w=home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",now,true);
            draws++;
            if(w==UINT32_MAX) break;
            assert(w>0 && draws<10000);
            now+=w;
        }
        /* It kept playing to the 5 s mark, and rests within one loop of it,
         * on the first pose */
        assert(now>=DS_MS_HOME_REST && now<DS_MS_HOME_REST+gb->duration_ms);
        assert(h.rested && h.atlas.shown==(int)rest);
        printf("home-check: rested after %u ms, %u draws, on tile %d\n",now,draws,h.atlas.shown);
        /* And draws nothing more, for as long as nobody presses: every time
         * it is asked, a minute of them, it says there is no next frame and
         * shows the same pose */
        for(uint32_t t=now;t<now+60000;t+=7) {
            assert(home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",t,true)==UINT32_MAX);
            assert(h.atlas.shown==(int)rest);
        }
        /* A press wakes it at once, with no jump: the pose shown is the rest
         * pose's own next step in its loop, it asks for its next frame, and
         * its loop goes on and rests again DS_MS_HOME_REST later */
        uint32_t press=now+60000;
        home_touch(&h,press);
        assert(!h.rested);
        w=home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",press,true);
        assert(w>0 && w<UINT32_MAX);
        {
            uint32_t at=0, into=hr_wake(gb);
            unsigned want=gb->frames[0].tile;
            for(unsigned i=0;i<gb->nframes;i++) {
                if(into<gb->frames[i].ms) { want=gb->frames[i].tile; assert(w==gb->frames[i].ms-into); break; }
                into-=gb->frames[i].ms; at+=gb->frames[i].ms;
            }
            assert(h.atlas.shown==(int)want && want!=rest);
        }
        for(now=press,draws=0;;) {
            w=home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",now,true);
            if(w==UINT32_MAX) break;
            assert(++draws<10000);
            now+=w;
        }
        assert(now-press>=DS_MS_HOME_REST && now-press<DS_MS_HOME_REST+gb->duration_ms);
        /* A press while it still plays only puts the rest off */
        home_touch(&h,press+1000);
        home_touch(&h,press+2000);
        assert(!h.rested);
    }
    /* All configured systems, through repeated changes, stay within the budget. */
    home_item all[CFG_MAX_SYSTEMS];
    for(int i=0;i<cfg.count;i++) all[i]=(home_item){cfg.systems[i].tag,cfg.systems[i].name};
    for(int i=0;i<cfg.count;i++) {
        home_prepare(&h,r,"design/systems",all,cfg.count,i,1000+i*DS_MS_MOVE);
        size_t bytes=0; int width,height,stills=0;
        home_texture *atlases[]={&h.atlas,&h.near[0],&h.near[1]};
        /* An atlas: its texture, the first pose, and in RAM its regions */
        for(int j=0;j<3;j++) if(atlases[j]->tex) {
            size_t one;
            SDL_QueryTexture(atlases[j]->tex,NULL,NULL,&width,&height);
            assert(width==(int)SA_CELL && height==(int)SA_CELL);
            one=(size_t)width*height*4;
            if(atlases[j]->motion) one=(size_t)atlases[j]->motion->w*atlases[j]->motion->h*4;
            assert(one<=SA_MAX_ATLAS_RGBA_BYTES);
            bytes+=one;
        }
        for(int j=0;j<HOME_STILLS;j++) if(h.still[j].tex) {
            SDL_QueryTexture(h.still[j].tex,NULL,NULL,&width,&height);
            bytes+=(size_t)width*height*4; stills++;
        }
        assert(stills<=HOME_STILLS);
        assert(bytes<=(1+HOME_NEAR)*SA_MAX_ATLAS_RGBA_BYTES+HOME_STILLS*SA_STILL*SA_STILL*4u);
    }
    /* Every configured system's still is resident after a few passes, so a
     * scroll never meets a sprite still loading (2026-11-05). */
    for(int pass=0;pass<8;pass++) home_prepare(&h,r,"design/systems",all,cfg.count,0,20000);
    {
        int stills=0;
        for(int j=0;j<HOME_STILLS;j++) if(h.still[j].tex) stills++;
        assert(stills==cfg.count);
        assert(h.atlas.tex && h.near[0].tex && h.near[1].tex);
    }
    home_prepare(&h,r,"design/systems",items,5,0,10000);
    /* Header pixels must never enter the measured status region. */
    SDL_SetRenderDrawColor(r,71,81,91,255); SDL_RenderClear(r);
    assert(home_song_update(&song,true,false,"A long song title with accents é 日本語 and more words beyond the status corner"));
    /* A name wider than its room slides, so it is due again (after its hold) */
    assert(home_header(r,&song,640,0)!=UINT32_MAX);
    SDL_RenderPresent(r);
    Uint32 untouched=SDL_MapRGBA(surface->format,71,81,91,255);
    for(int y=0;y<80;y++) for(int x=640;x<1024;x++)
        assert(((Uint32*)((Uint8*)surface->pixels+y*surface->pitch))[x]==untouched);
    {
        home_song brief; home_song_update(&brief,true,false,"Night");
        /* One that fits stands still: nothing to wake for */
        assert(home_header(r,&brief,720,0)==UINT32_MAX);
    }
    /* The caller's target, viewport, scale, clip, color and blend all survive. */
    SDL_Texture *target=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,1024,768);
    assert(target); SDL_SetRenderTarget(r,target);
    SDL_RenderSetScale(r,.75f,.75f);
    SDL_Rect viewport={8,16,900,700},clip={24,40,800,600};
    SDL_RenderSetViewport(r,&viewport); SDL_RenderSetClipRect(r,&clip);
    SDL_SetRenderDrawColor(r,10,20,30,40); SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_ADD);
    home_header(r,&song,720,0);
    home_draw(&h,r,HOME_GALLERY,items,5,0,"1 game","Open games",0,false);
    SDL_Rect got; float sx,sy; Uint8 cr,cg,cb,ca; SDL_BlendMode blend;
    assert(SDL_GetRenderTarget(r)==target);
    SDL_RenderGetViewport(r,&got); assert(!memcmp(&got,&viewport,sizeof got));
    SDL_RenderGetClipRect(r,&got); assert(!memcmp(&got,&clip,sizeof got));
    assert(SDL_RenderIsClipEnabled(r)); SDL_RenderGetScale(r,&sx,&sy); assert(sx==.75f && sy==.75f);
    SDL_GetRenderDrawColor(r,&cr,&cg,&cb,&ca); assert(cr==10 && cg==20 && cb==30 && ca==40);
    SDL_GetRenderDrawBlendMode(r,&blend); assert(blend==SDL_BLENDMODE_ADD);
    SDL_SetRenderTarget(r,NULL); SDL_DestroyTexture(target);
    SDL_RenderSetViewport(r,NULL); SDL_RenderSetScale(r,1,1); SDL_RenderSetClipRect(r,NULL);
    /* Home requests must not erase an unrelated game-image request. */
    home_free(&h);
    assert(texload_start());
    assert(texload_want(42,0,"design/systems/system-icons/GB-still.png",NULL));
    home_reset(&h,0,5,0);
    home_prepare(&h,r,"design/systems",items,5,0,0);
    assert(!h.atlas.tex); /* No main-thread decode while workers exist. */
    bool game_landed=false;
    Uint32 until=SDL_GetTicks()+5000;
    while(SDL_GetTicks()<until && (!game_landed || !h.atlas.done || !texload_idle())) {
        texload_got got;
        while(texload_take(&got)) {
            if(got.sys==42) { assert(got.surf); game_landed=true; }
            else assert(home_accept(&h,r,got.sys,got.idx,&got.surf));
            if(got.surf) SDL_FreeSurface(got.surf);
        }
        SDL_Delay(1);
    }
    assert(game_landed && h.atlas.tex);
    /* A late result for another selection never replaces the active atlas. */
    SDL_Texture *kept=h.atlas.tex;
    SDL_Surface *wrong=SDL_CreateRGBSurfaceWithFormat(0,1,1,32,SDL_PIXELFORMAT_ARGB8888);
    assert(home_accept(&h,r,HOME_LOADER_ATLAS,h.atlas.asset+1,&wrong));
    assert(h.atlas.tex==kept);
    SDL_FreeSurface(wrong);
    texload_stop();
    /* Invalid/missing sources produce a neutral placeholder, with no retry loop. */
    home_free(&h); home_reset(&h,0,1,0);
    home_prepare(&h,r,"/no/such/home-art",items,1,0,0);
    assert(h.atlas.done && !h.atlas.tex);
    assert(home_draw(&h,r,HOME_SPOTLIGHT,items,1,0,"No games","Open games",0,true)==UINT32_MAX);
    home_free(&h);
    home_item missing={0};
    missing.key="MISSING"; missing.name="A full name which must remain canonical elsewhere";
    home_reset(&h,0,1,0); home_prepare(&h,r,"design/systems",&missing,1,0,0);
    assert(!h.atlas.tex);
    assert(home_draw(&h,r,HOME_GALLERY,&missing,1,0,"No games","Open games",0,true)==UINT32_MAX);
    assert(home_draw(&h,r,HOME_GALLERY,NULL,0,0,"","",0,true)==UINT32_MAX);
    /* A first picture waits for its icons or is not drawn: one still on its
     * way counts as missing, one with no file does not (it never comes) */
    home_free(&h); home_reset(&h,0,1,0);
    assert(home_stills_in(&h));
    assert(texload_start());
    home_stills_only=home_stills_keep=true;
    home_prepare(&h,r,"design/systems",items,5,0,0);
    assert(!home_stills_in(&h));
    until=SDL_GetTicks()+5000;
    while(SDL_GetTicks()<until && !home_stills_in(&h)) {
        texload_got got;
        while(texload_take(&got)) {
            assert(home_accept(&h,r,got.sys,got.idx,&got.surf));
            if(got.surf) SDL_FreeSurface(got.surf);
        }
        SDL_Delay(1);
    }
    assert(home_stills_in(&h));
    texload_stop();
    home_stills_keep=false;
    home_free(&h); home_reset(&h,0,1,0);
    home_prepare(&h,r,"design/systems",items,5,0,0);     /* the kept ones are given back */
    home_free(&h); home_reset(&h,0,1,0);
    home_prepare(&h,r,"/no/such/home-art",items,1,0,0);
    assert(home_stills_in(&h));
    /* The icons' pixels in an image's empty room, as its first plain start
     * makes them: open and empty, made, and then every one of them without a
     * file; one that is not among them is said to be missed */
    {
        char room[]="/tmp/home-room-XXXXXX";
        int fd=mkstemp(room), ids[4];
        struct room_icons head;

        assert(fd>=0 && !unlink(room) && !ftruncate(fd,(off_t)ROOM_AT(ROOM_ICONS(2))));
        for(int i=0;i<4;i++) ids[i]=home_asset(items[i].key);
        assert(!home_pack_open(dup(fd)));
        assert(home_pack_make("design/systems",ids,4));
        assert(pread(fd,&head,sizeof head,(off_t)ROOM_AT(ROOM_ICONS(0)))==(ssize_t)sizeof head);
        assert(head.magic==ICONS_MAGIC && head.n==4 && head.turn==1);
        assert(home_pack_open(fd));
        assert(!home_pack_make("design/systems",ids,4));  /* the same ones: nothing is written */
        home_stills_keep=home_pack_only=true; home_pack_missed=false;
        home_free(&h); home_reset(&h,0,4,0);
        home_prepare(&h,r,"/no/such/home-art",items,4,0,0);
        assert(!home_pack_missed && home_stills_in(&h) && h.atlas.tex);
        for(int i=0;i<4;i++) assert(h.still[i].tex);
        home_free(&h); home_reset(&h,0,5,0);
        home_prepare(&h,r,"/no/such/home-art",items,5,0,0);
        assert(home_pack_missed && !home_stills_in(&h));
        /* As many shelves as the room names, in one place of its real size:
         * each has its still, also the last one, under the cursor, whose
         * large pose has no room left */
        {
            static home_item many[ICONS_MOST];
            static union { struct { struct room_icons h; struct room_icon it[ICONS_MOST]; } p; char b[4096]; } all;
            int most[ICONS_MOST], n=0, poses=0;

            for(int i=0;i<(int)SA_ASSET_COUNT && n<ICONS_MOST;i++) {
                bool have=false;

                for(int j=0;j<n;j++) if(most[j]==home_asset(SA_ASSETS[i].key)) have=true;
                if(have || !SA_ASSETS[i].still || !*SA_ASSETS[i].still || home_asset(SA_ASSETS[i].key)!=i) continue;
                many[n]=(home_item){SA_ASSETS[i].key,SA_ASSETS[i].key};
                most[n++]=i;
            }
            assert(n==ICONS_MOST);
            assert(home_pack_make("design/systems",most,n));
            assert(pread(fd,&all,sizeof all,(off_t)ROOM_AT(ROOM_ICONS(1)))==(ssize_t)sizeof all);
            assert(all.p.h.magic==ICONS_MAGIC && all.p.h.n==ICONS_MOST && all.p.h.turn==2);
            for(int i=0;i<n;i++) {
                const struct room_icon *it=&all.p.it[i];

                assert(it->id==most[i] && it->words);
                assert(it->at+(off_t)it->words*4<=(off_t)ROOM_AT(ROOM_ICONS_BLOCKS));
                assert(!it->cell || it->pose+(off_t)it->cell*it->cell*4<=(off_t)ROOM_AT(ROOM_ICONS_BLOCKS));
                poses+=it->cell>0;
            }
            assert(poses>0 && poses<n && !all.p.it[n-1].cell);
            assert(home_pack_open(fd));
            home_pack_missed=false;
            home_free(&h); home_reset(&h,n-1,n,0);
            /* Eight a pass, as the launcher's own first picture asks */
            for(int i=0;i<=n/8 && !home_pack_missed;i++) home_prepare(&h,r,"/no/such/home-art",many,n,n-1,0);
            assert(!home_pack_missed && home_stills_in(&h));
        }
        home_stills_only=home_stills_keep=home_pack_only=home_pack_missed=false;
    }
    /* The Brick's screen is the window (src/device/brick.c, the file this
     * host build runs): no frame of the home is drawn over the last one's
     * picture there, as a swap leaves an older page of fb0 under it, so the
     * still home draws whole frames, not focus frames (a Brick tester's
     * flickering menu, 2026-11-21). Only desk mode's screen texture keeps it. */
    assert(!plat_screen_kept());
    home_free(&h); page_fonts_quit(); ui_quit(); SDL_DestroyRenderer(r); SDL_FreeSurface(surface);
    {
        const int off=add_over_its_name("pixel2",&cfg)+add_over_its_name("brick",&cfg);

        assert(!off);
    }
    IMG_Quit(); SDL_Quit();
    puts("ok: home choice, labels, motion, cached music, renderer state, bounded assets, worker isolation, missing art, a first picture with all its icons or none, their pixels made in an empty room, no focus frame on a screen that is not kept, and Add your games over its name by its cartridge");
    return 0;
}
