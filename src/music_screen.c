/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's music pages (DESIGN.md 11.92, my picks in the Music Player lab,
 * 2026-12-22): the Library, the artists, an artist, the songs, and an
 * album's page.
 *
 * MP4 opened on its shelf of albums, and an album was the only way to a
 * song. With a card of many albums that is a long row of covers, and a
 * song whose album is not remembered is not found at all. So music has a
 * first page, as a music player has: a short list of what there is to browse
 * by, with a picture of each beside it. The shelf is still there, as Albums.
 *
 * Every page is a list on the ground, run by src/mpage.h. What a page shows
 * is src/mp4songs.h's, built from the card's folders and the music index, and
 * built again when either is read again. No page waits for the index: a song
 * it does not have yet is its file's name. */
#include "music_screen.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#endif

#include "app.h"
#include "bgm.h"
#include "aout_route.h"   /* mp4_screen_poll */
#include "confirmq.h"
#include "design.h"
#include "ds/bottom_menu.h"
#include "ds/glyph.h"
#include "ds/layout.h"
#include "hometoast.h"
#include "home.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "fileio.h"
#include "keyboard.h"
#include "levels.h"
#include "textadd.h"
#include "lyrfetch.h"
#include "lyrics.h"
#include "lyrrun.h"
#include "menu_pick.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4idx.h"
#include "mp4plays.h"
#include "mp4sleep.h"
#include "mp4songs.h"
#include "mp4thumb.h"
#include "mpage.h"
#include "musicdl.h"
#include "net.h"
#include "nowplaying_screen.h"
#include "sheetdoor.h"
#include "panel.h"
#include "playlist.h"
#include "platform.h"
#include "private.h"
#include "search.h"
#include "shots.h"
#include "taskhold.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "video_screen.h"
#include "zyperdraw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* ---- the model ------------------------------------------------------------ */

static ms_lib   g_ms;
static bool     g_ms_ok;
static unsigned g_ms_lib, g_ms_idx;
static bool     g_ms_moved;     /* files of it have other paths (music_paths_moved) */

/* MP4's music as the pages browse it, built again when the library or the
 * index was read again; NULL with no memory */
static const ms_lib *music(void)
{
	if (g_ms_ok && g_ms_lib == g_mp4_gen && g_ms_idx == mp4idx_gen() &&
	    (!g_ms_moved || ms_paths_again(&g_mp4, &g_ms))) {
		g_ms_moved = false;
		return &g_ms;
	}
	g_ms_moved = false;
	if (g_ms_ok) ms_free(&g_ms);
	g_ms_ok = ms_build(&g_mp4, mp4idx_get(), &g_ms);
	g_ms_lib = g_mp4_gen;
	g_ms_idx = mp4idx_gen();
	return g_ms_ok ? &g_ms : NULL;
}

/* Play the songs of `m` listed in `songs` from `start`, unless that song
 * plays already; then Now Playing, and how the page goes on */
static bool play_songs(app *a, const ms_lib *m, const int *songs, int n, int start, const char *artist,
                       const char *album, mp4_exit *how)
{
	const char **paths;
	const char *want;
	mp4_exit got;
	int i;

	if (n <= 0 || start < 0 || start >= n) return false;
	want = g_mp4.tracks[m->songs[songs[start]].track].path;
	if (!mpage_loaded() || strcmp(mp4c_path(), want)) {
		if (!(paths = calloc((size_t)n, sizeof *paths))) return false;
		for (i = 0; i < n; i++) paths[i] = g_mp4.tracks[m->songs[songs[i]].track].path;
		mp4_play(paths, n, start, 0, false, 1.0, artist, album);
		free(paths);
	}
	got = mp4_now_screen(a);
	return mpage_after(a, got, how);
}

static bool song_fav(const char *path);

/* A song row's mark: the song that plays, else a favorite's heart */
static int song_mark(const ms_lib *m, int song)
{
	const char *path = g_mp4.tracks[m->songs[song].track].path;

	if (mpage_loaded() && !strcmp(mp4c_path(), path)) return UI_GLYPH_PLAY;
	return song_fav(path) ? UI_GLYPH_HEART : -1;
}

/* ---- the favorites, and what was played ------------------------------------------- */

static pl_list  g_fav;
static bool     g_fav_ok;
static unsigned g_fav_lib;
/* The favorites by their paths (src/playlist.h's pl_index), true of g_fav
 * while g_fav_ix_ok: a page asks of each row it draws, at each frame,
 * whether its song is one, and the list was walked for each */
static pl_index g_fav_ix;
static bool     g_fav_ix_ok;

/* The favorites, a playlist of the card's (src/playlist.h), read again when
 * the library is */
static pl_list *favs(void)
{
	if (!g_fav_ok || g_fav_lib != g_mp4_gen) {
		pl_free(&g_fav);
		pl_read(g_mp4_root, PL_FAVORITES, &g_fav);
		g_fav_ok = true;
		g_fav_lib = g_mp4_gen;
		g_fav_ix_ok = false;
	}
	return &g_fav;
}

/* A playlist's file was written from a copy of its own (a song moved, taken
 * out or added on a list's page): where it is the favorites, the copy kept
 * here is old, and the next favorite would write it over the file */
static void list_written(const char *name)
{
	if (name && !strcmp(name, PL_FAVORITES)) g_fav_ok = false;
}

static bool song_fav(const char *path)
{
	const pl_list *f = favs();

	if (!path) return false;
	/* With no memory for the table, the walk */
	if (!g_fav_ix_ok && !(g_fav_ix_ok = pl_index_make(&g_fav_ix, f))) return pl_find(f, path) >= 0;
	return pl_index_find(&g_fav_ix, f, path) >= 0;
}

/* Y on a song: a favorite made is a reward, one taken away goes back, as a
 * game's is (fav_toggle_heard) */
static void song_fav_flip(const char *path)
{
	pl_list *f = favs();
	int at;

	if (!path || !path[0]) { uisound_play(DS_SOUND_DENY); return; }
	at = pl_find(f, path);
	/* The list changes from here: its table is made again when next asked */
	g_fav_ix_ok = false;
	if (at >= 0) pl_remove(f, at);
	else if (!pl_add(f, path)) { uisound_play(DS_SOUND_DENY); return; }
	/* The card did not take the file (full, or read only): the favorites are
	 * what the file says, read again, and nothing says otherwise */
	if (!pl_write(g_mp4_root, PL_FAVORITES, f)) { g_fav_ok = false; uisound_play(DS_SOUND_DENY); return; }
	uisound_play(at >= 0 ? DS_SOUND_BACK : DS_SOUND_REWARD);
	mpage_say(T(at >= 0 ? S_MP4_SAID_UNFAV : S_MP4_SAID_FAV));
}

static int song_at(const ms_lib *m, const char *path);

static mp_plays g_plays;
static bool     g_plays_ok;
static struct stat g_plays_file;      /* the record's file as this copy was read or written; no file: all 0 */

static void plays_file(char *out, size_t n)
{
	snprintf(out, n, "%s/Music/" MP_FILE, g_mp4_root);
}

/* The record's file as it is on the card now */
static void plays_stat(struct stat *st)
{
	char file[LIB_PATH * 2];

	plays_file(file, sizeof file);
	if (stat(file, st) != 0) memset(st, 0, sizeof *st);
}

static mp_plays *plays(void)
{
	char file[LIB_PATH * 2];

	if (!g_plays_ok) {
		plays_file(file, sizeof file);
		mp_free(&g_plays);
		plays_stat(&g_plays_file);
		mp_load(file, &g_plays);
		g_plays_ok = true;
	}
	return &g_plays;
}

/* A folder or a file of the card has another path (src/pathmove.h), and the
 * card's files say so already: the copies kept here are of the old paths,
 * and the next favorite or the next song heard would write them back */
void music_paths_moved(void)
{
	g_fav_ok = false;
	g_plays_ok = false;
	/* The library has the new paths, and the table of them the old: File
	 * Transfer goes on behind an open page of MP4 */
	g_ms_moved = true;
}

void music_heard(void)
{
	static char last[LIB_PATH];
	const mu_now *mn = mp4c_now();
	const char *path = mp4c_path();
	char file[LIB_PATH * 2];
	struct stat now;
	int al;

	/* A song the daemon plays, not one only asked for: a file that would not
	 * open was counted as played, the queue being on it for a moment */
	if (shot_path || mn->state != MU_PLAYING || !path[0] || !mp4c_named() || !strcmp(path, last)) return;
	snprintf(last, sizeof last, "%s", path);
	al = ml_album_of(&g_mp4, path);
	if (al < 0 || g_mp4.albums[al].kind != ML_MUSIC) return;
	/* Read again first where another process wrote the file since this copy
	 * was read: beside PICO-8 another launcher counts too, and each writes
	 * the whole file. Not at every song: the record of a large card is
	 * megabytes, read on the thread that draws. */
	plays_stat(&now);
	if (now.st_ino != g_plays_file.st_ino || now.st_size != g_plays_file.st_size || now.st_mtime != g_plays_file.st_mtime ||
	    now.st_dev != g_plays_file.st_dev)
		g_plays_ok = false;
	if (!mp_bump(plays(), path, (long long)time(NULL))) return;
	snprintf(file, sizeof file, "%s/Music/.media", g_mp4_root);
	mkdir(file, 0755);
	plays_file(file, sizeof file);
	/* Not written (the card is full, or the record was not read whole): the
	 * record is what the file says, read again at the next song */
	if (mp_save(file, plays())) plays_stat(&g_plays_file);
	else g_plays_ok = false;
}

/* ---- the Sleep Timer (src/mp4sleep.h) ----------------------------------------------- */

static slp_timer g_sleep;

void music_sleep_step(void)
{
	const mu_now *mn = mp4c_now();

	if (g_sleep.kind == SLP_OFF) return;
	/* While the player's connection is being found again the state reads
	 * as not playing: a timer that came due then was used up, and the track
	 * started anew played on with no timer */
	if (mp4c_lost()) return;
	if (!slp_due(&g_sleep, plat_now_ms(), mn->state == MU_PLAYING, mp4c_at_live(), mn->len)) return;
	fprintf(stderr, "mp4: sleep timer, paused\n");
	mp4c_toggle();
}

void music_sleep_turn(int d)
{
	slp_set(&g_sleep, (slp_kind)(((int)g_sleep.kind + d + SLP_KINDS) % SLP_KINDS), plat_now_ms());
}

bool music_sleep_at_end(void) { return g_sleep.kind == SLP_SONG; }
void music_sleep_out(int *kind, long long *left_ms)
{
	*kind = (int)g_sleep.kind;
	*left_ms = slp_left_ms(&g_sleep, plat_now_ms());
}

void music_sleep_in(int kind, long long left_ms)
{
	slp_take(&g_sleep, (slp_kind)kind, plat_now_ms(), left_ms);
}

bool music_sleep_on(void)
{
	return g_sleep.kind != SLP_OFF;
}

const char *music_sleep_text(void)
{
	static char text[48];

	if (g_sleep.kind == SLP_OFF) return T(S_MENU_OFF_TITLE);
	if (g_sleep.kind == SLP_SONG)
		return T(!mpage_loaded() || !mp4c_is_videos() ? S_MP4_SLEEP_SONG
		         : video_is_episode(mp4c_track(mp4c_now()->index)) ? S_MP4_SLEEP_EPISODE : S_MP4_SLEEP_FILM);
	/* The minutes it has left, which are its whole time as it is set */
	snprintf(text, sizeof text, T(S_MP4_LEN_MIN), slp_left_min(&g_sleep, plat_now_ms()));
	return text;
}

/* The song of `m` that the file at `path` is, or -1: its album by its
 * folder, then its place in it (the songs stand album by album, in the
 * library's own order) */
static int song_at(const ms_lib *m, const char *path)
{
	/* By the songs' table of paths (src/mp4songs.h). It was a walk of the
	 * albums and then of the album's files, for each song of a playlist
	 * and three times for each row of Up Next at each frame. */
	return ms_song_at(&g_mp4, m, path);
}

/* ---- a song's details (DESIGN.md 11.92): what can be done with it, on X ------------ */

static mp4_exit artist_page(app *a, int artist);

typedef enum { MORE_UNQUEUE, MORE_NEXT, MORE_ADD, MORE_ADDTO, MORE_FAV, MORE_UNLIST, MORE_UP, MORE_DOWN, MORE_ARTIST, MORE_ALBUM,
               MORE_MODE, MORE_SLEEP, MORE_IDS } more_id;

/* A song moved in its playlist by its details (Move Up, Move Down): how many
 * places, for the page's cursor to go with it */
static int g_more_moved;

/* The play modes' names, in muq_mode's order (Details' Mode row) */
static const str_id MODE_NAME[MUQ_MODES] = { S_MP4_MODE_ORDER, S_MP4_MODE_ALL, S_MP4_MODE_ONE, S_MP4_MODE_SHUFFLE };

/* The song by its path and its title, the list's own copies: the library
 * and the index can be read again while the list is up (the index's run
 * ending), and what the model pointed at is then gone */
typedef struct {
	void     (*under)(app *a, void *ctx);
	void      *under_ctx;
	char       path[LIB_PATH], title[160];
	const char *in_list;      /* the playlist whose page this is, or NULL */
	int        queue_at;      /* on Up Next: the song's place in what plays; else under 0 */
	more_id    id[MORE_IDS];
	int        n, picked;
	/* The bottom menu's rows, and the two lines under the song's name:
	 * who it is by and its album, then its place, length and year */
	ds_bottom_row row[MORE_IDS];
	char       by[320], facts[96];
} more_ctx;

static int more_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const str_id NAME[MORE_IDS] = {
		S_MP4_MORE_UNQUEUE,
		S_MP4_MORE_NEXT, S_MP4_MORE_ADD, S_MP4_MORE_ADDTO, S_MP4_MORE_FAV, S_MP4_MORE_UNLIST, S_MP4_MORE_UP,
		S_MP4_MORE_DOWN, S_MP4_MORE_ARTIST, S_MP4_MORE_ALBUM, S_MP4_HINT_MODE, S_MP4_SLEEP,
	};
	more_ctx *c = ctx;
	int i;

	*heading = c->title;
	for (i = 0; i < c->n && i < max; i++) {
		rows[i] = (menu_row){ T(NAME[c->id[i]]), NULL, true };
		if (c->id[i] == MORE_FAV && song_fav(c->path)) rows[i].label = T(S_MP4_MORE_UNFAV);
		if (c->id[i] == MORE_MODE) rows[i].value = T(MODE_NAME[mp4c_mode()]);
		if (c->id[i] == MORE_SLEEP) rows[i].value = music_sleep_text();
	}
	return i;
}

/* The rows as the bottom menu takes them, and the song's name over them */
static void more_rows(bottom_run *b)
{
	more_ctx *c = b->ctx;
	menu_row rows[MORE_IDS];
	const char *heading = "";
	int n = more_build(c, rows, MORE_IDS, &heading), i;

	for (i = 0; i < n; i++)
		c->row[i] = (ds_bottom_row){ .word = rows[i].label, .dead = !rows[i].live, .value = rows[i].value };
	b->m.title = heading;
	b->m.row = c->row;
	b->m.nrows = n;
}

/* The mode and the Sleep Timer turn where they are read, and the menu stays */
static bool more_turn(bottom_run *b, int row, int d)
{
	more_ctx *c = b->ctx;

	if (row < 0 || row >= c->n) return false;
	if (c->id[row] == MORE_MODE) { mp4_turn_mode(d); return true; }
	if (c->id[row] == MORE_SLEEP) { music_sleep_turn(d); return true; }
	return false;
}

/* The list's rows for the song at `path`: false when it has none */
static int song_at(const ms_lib *m, const char *path);
static int artist_of_song(const ms_lib *m, int song);

/* The two lines under a song's name: who it is by and its album; then, for
 * the song that plays, its place in what plays, and its length and its
 * album's year where they are known. No words, so no language. */
static void more_lines(more_ctx *c, const ms_lib *m, int song, bool now)
{
	const ms_song *s = &m->songs[song];
	const char *album = g_mp4.albums[s->album].name;
	char part[48];
	size_t at = 0;

	if (s->artist[0] && album[0]) snprintf(c->by, sizeof c->by, "%s \xc2\xb7 %s", s->artist, album);
	else snprintf(c->by, sizeof c->by, "%s", s->artist[0] ? s->artist : album);
	c->facts[0] = '\0';
	if (now && mp4c_now()->count > 0)
		text_addf(c->facts, sizeof c->facts, &at, "%d / %d", mp4c_now()->index + 1, mp4c_now()->count);
	if (s->ms > 0) {
		mmss(part, sizeof part, s->ms / 1000.0);
		text_addf(c->facts, sizeof c->facts, &at, "%s%s", at ? " \xc2\xb7 " : "", part);
	}
	if (m->albums[s->album].year > 0)
		text_addf(c->facts, sizeof c->facts, &at, "%s%d", at ? " \xc2\xb7 " : "", m->albums[s->album].year);
}

static bool more_fill(more_ctx *c, const ms_lib *m, const char *path, bool now)
{
	const int song = song_at(m, path);

	if (!path || !path[0] || (song < 0 && !now && c->queue_at < 0) || strlen(path) >= sizeof c->path) return false;
	snprintf(c->path, sizeof c->path, "%s", path);
	/* On Up Next, a song that waits: out of the list first, the row the
	 * page is for. It is in the list already, so no Add to Up Next */
	if (c->queue_at >= 0) c->id[c->n++] = MORE_UNQUEUE;
	if (song >= 0) {
		snprintf(c->title, sizeof c->title, "%s", m->songs[song].title);
		if (!now) { c->id[c->n++] = MORE_NEXT; if (c->queue_at < 0) c->id[c->n++] = MORE_ADD; }
		c->id[c->n++] = MORE_ADDTO;
		c->id[c->n++] = MORE_FAV;
		/* On a playlist's own page; the favorites' is Remove Favorite, above */
		if (c->in_list && strcmp(c->in_list, PL_FAVORITES)) c->id[c->n++] = MORE_UNLIST;
		/* ...and its place in the list, the favorites' too: up where a
		 * song is over it, down where one is under it */
		if (c->in_list) {
			pl_list l;
			int at = pl_read(g_mp4_root, c->in_list, &l) ? pl_find(&l, path) : -1;

			if (at > 0) c->id[c->n++] = MORE_UP;
			if (at >= 0 && at < l.n - 1) c->id[c->n++] = MORE_DOWN;
			pl_free(&l);
		}
		if (artist_of_song(m, song) >= 0) c->id[c->n++] = MORE_ARTIST;
		c->id[c->n++] = MORE_ALBUM;
		more_lines(c, m, song, now);
	} else {
		/* The song is from outside the library (Menu Music's): how it
		 * plays, and nothing of a library's song. One that waits has
		 * its file's name, as Up Next's row has */
		if (now) snprintf(c->title, sizeof c->title, "%s", mp4c_now()->title);
		else ml_track_name(path, c->title, sizeof c->title);
	}
	if (now) c->id[c->n++] = MORE_MODE;
	if (now) c->id[c->n++] = MORE_SLEEP;
	return true;
}


/* Who the song `song` of `m` is by, as an artist of `m`: its album's, or for
 * a single the artist of its own name; -1 none */
static int artist_of_song(const ms_lib *m, int song)
{
	int artist = m->albums[m->songs[song].album].artist, i;

	for (i = 0; artist < 0 && i < m->nartists; i++)
		if (!strcmp(m->artists[i].name, m->songs[song].artist)) artist = i;
	return artist;
}

/* The details of the song at `path`, over what `under` draws. `now`: the
 * song is the one playing, on Now Playing, so the rows that put it in the
 * queue are left out. How the page under it goes on. */
/* A new playlist, its name asked: true with the name in `out` (PL_NAME),
 * its file made with no songs */
static bool new_playlist(app *a, char *out)
{
	pl_list none = { 0 };
	char *end;

	for (;;) {
		kb_result kr;

		out[0] = '\0';
		kb_capital_next();
		kr = keyboard_prompt(a, T(S_MP4_PL_NAME), out, PL_NAME - (int)sizeof PL_EXT);
		if (kr == KB_POWER) power_off(a);
		if (kr != KB_ACCEPT) return false;
		for (end = out + strlen(out); end > out && end[-1] == ' '; ) *--end = '\0';
		/* A name a file cannot have, or one a playlist has: said, and asked
		 * again. The list is read only for a name a file can have, so it is
		 * empty until then, and freed whether it was read or not */
		if (pl_name_ok(out)) {
			pl_list was = { 0 };
			/* A file of that name the card would not open is a name taken too */
			const bool taken = pl_read(g_mp4_root, out, &was) || was.part;

			pl_free(&was);
			if (!taken) break;
		}
		if (!result_message(a, T(S_MP4_PL_NEW), T(S_MP4_PL_NAME_BAD)) && !a->running) return false;
	}
	return pl_write(g_mp4_root, out, &none);
}

#define PL_SHOWN 64      /* the playlists a page lists */

/* Add to Playlist: the card's playlists to choose from, New Playlist first,
 * in the bottom menu over the same page, the song under its heading.
 * `again`: B, X or MENU left it, and the song's Details are back. */
static mp4_exit add_to_playlist(app *a, more_ctx *c, bool *again)
{
	static char names[PL_SHOWN][PL_NAME];
	static ds_bottom_row rows[PL_SHOWN + 1];
	bottom_run b = { .under = c->under, .under_ctx = c->under_ctx };
	char made[PL_NAME], said[PL_NAME + 64];
	const char *to;
	pl_list l;
	int n = pl_names(g_mp4_root, names, PL_SHOWN), i, pick;

	rows[0] = (ds_bottom_row){ .word = T(S_MP4_PL_NEW) };
	for (i = 0; i < n; i++) rows[i + 1] = (ds_bottom_row){ .word = names[i] };
	b.m = (ds_bottom_menu){ .title = T(S_MP4_MORE_ADDTO), .line = { c->title }, .nlines = 1,
	                        .row = rows, .nrows = n + 1, .sel = n > 0 ? 1 : 0 };
	pick = bottom_menu_run(a, &b, false);
	if (pick == BOTTOM_GONE || !a->running || g_mp4_gone) return MP4_CLOSE;
	if (pick < 0) { *again = true; return MP4_BACK; }
	if (pick == 0) {
		if (!new_playlist(a, made)) return a->running && !g_mp4_gone ? MP4_BACK : MP4_CLOSE;
		to = made;
	} else {
		to = names[pick - 1];
	}
	pl_read(g_mp4_root, to, &l);
	if (!pl_add(&l, c->path)) {
		snprintf(said, sizeof said, T(S_MP4_SAID_ALREADY), to);
	} else if (pl_write(g_mp4_root, to, &l)) {
		snprintf(said, sizeof said, T(S_MP4_SAID_LISTED), to);
		list_written(to);
	} else {
		/* The card did not take the file (full, or read only): the list is
		 * as it was, and nothing says the song is in it */
		said[0] = '\0';
		uisound_play(DS_SOUND_DENY);
	}
	pl_free(&l);
	if (said[0]) mpage_say(said);
	return MP4_BACK;
}

static mp4_exit more_run(app *a, const char *path, bool now, const char *in_list, int queue_at,
                         void (*under)(app *, void *), void *under_ctx)
{
	more_ctx c = { .under = under, .under_ctx = under_ctx, .picked = -1, .in_list = in_list, .queue_at = queue_at };
	bottom_run b = { .under = under, .under_ctx = under_ctx, .live = now, .rows = more_rows, .turn = more_turn, .ctx = &c };
	const ms_lib *m = music();
	const unsigned gen = g_mp4_gen;
	bool again = false;
	int song;
	const char *one;

	if (!more_fill(&c, m, path, now)) { uisound_play(DS_SOUND_DENY); return MP4_BACK; }
	b.m.line[0] = c.by;
	b.m.line[1] = c.facts;
	b.m.nlines = !c.by[0] ? 0 : c.facts[0] ? 2 : 1;
details:
	c.picked = bottom_menu_run(a, &b, !again);
	again = false;
	if (c.picked == BOTTOM_GONE || !a->running || g_mp4_gone) return MP4_CLOSE;
	/* The library read again under the list: the song may be another, or
	 * gone; the pages under it are told */
	if (gen != g_mp4_gen) return MP4_REBUILT;
	if (c.picked < 0) return MP4_BACK;
	if (c.id[c.picked] == MORE_UNQUEUE) {
		/* Still the same song at that place: the list moved on by itself
		 * while the panel was up, and its places with it */
		const char *at = mp4c_track(c.queue_at);

		if (at && !strcmp(at, c.path) && c.queue_at > mp4c_now()->index && mp4c_queue_remove(c.queue_at)) {
			mp4_queue_edited();
			mpage_say(T(S_MP4_SAID_REMOVED));
		}
		return MP4_BACK;
	}
	/* The song found again by its path: the index may have been read again */
	m = music();
	if ((song = song_at(m, c.path)) < 0) return MP4_BACK;
	switch (c.id[c.picked]) {
	case MORE_NEXT:
	case MORE_ADD: {
		const bool next = c.id[c.picked] == MORE_NEXT;

		/* With nothing playing to put it after, it plays */
		one = c.path;
		if (!mp4c_queue_put(c.path, next)) mp4_play(&one, 1, 0, 0, false, 1.0, NULL, NULL);
		else mp4_queue_edited();
		mpage_say(T(next ? S_MP4_SAID_NEXT : S_MP4_SAID_ADDED));
		return MP4_BACK;
	}
	case MORE_ADDTO: {
		const mp4_exit got = add_to_playlist(a, &c, &again);

		/* Left with B: the song's Details again, on the same row */
		if (again && gen == g_mp4_gen) goto details;
		return got;
	}
	case MORE_FAV:
		song_fav_flip(c.path);
		return MP4_BACK;
	case MORE_UNLIST: {
		char said[PL_NAME + 64];
		pl_list l;

		if (pl_read(g_mp4_root, in_list, &l) && pl_remove(&l, pl_find(&l, c.path)) && pl_write(g_mp4_root, in_list, &l)) {
			list_written(in_list);
			snprintf(said, sizeof said, T(S_MP4_SAID_UNLISTED), in_list);
			mpage_say(said);
		}
		pl_free(&l);
		return MP4_BACK;
	}
	case MORE_UP:
	case MORE_DOWN: {
		const int d = c.id[c.picked] == MORE_UP ? -1 : 1;
		pl_list l;

		if (pl_read(g_mp4_root, in_list, &l)) {
			const int at = pl_find(&l, c.path);

			if (pl_move(&l, at, at + d) && pl_write(g_mp4_root, in_list, &l)) {
				list_written(in_list);
				g_more_moved = d;
				uisound_play(DS_SOUND_MOVE);
			}
		}
		pl_free(&l);
		return MP4_BACK;
	}
	case MORE_ARTIST: return artist_page(a, artist_of_song(m, song));
	case MORE_ALBUM:  return music_album_page(a, m->songs[song].album);
	default: break;
	}
	return MP4_BACK;
}

/* X on a page's song: its details, and how the page goes on */
static bool more_on_page(app *a, mpage *p, const char *path, const char *in_list, mp4_exit *how)
{
	mp4_exit got;

	g_more_moved = 0;
	got = more_run(a, path, false, in_list, -1, mpage_under, p);
	/* The cursor with the song that moved */
	if (g_more_moved && p->cursor + g_more_moved >= 0) p->cursor += g_more_moved;
	g_more_moved = 0;
	return mpage_after(a, got, how);
}

mp4_exit music_more_now(app *a, void (*under)(app *a, void *ctx), void *ctx)
{
	return more_run(a, mp4c_track(mp4c_now()->index), true, NULL, -1, under, ctx);
}

/* ---- an album, or any list of songs --------------------------------------------- */

typedef struct {
	int   album;            /* the album, or -1 for a list of songs (an artist's) */
	int   artist;           /* that list's artist */
	int  *songs;            /* the list's songs, the page's own */
	int   n;
	char  name[160], by[160], facts[160];
	char  length[48];       /* how long it plays, the facts' last words: "" not known */
	char  end[24], no[16];
	/* A playlist's page: its name (the favorites' PL_FAVORITES), read again
	 * after a song may have left it; "" for any other list */
	char  list[PL_NAME];
	int   cover;            /* the album whose cover was drawn last, plus one: 0 none */
	unsigned left;          /* when the cursor left it for one not in yet, 0 not */
	int   at;               /* the row the cursor was on, and since when */
	unsigned at_ms;
} album_ctx;

static void album_facts(album_ctx *c, int year, int n, long long ms);

/* The songs of the playlist `name` that are on the card, into `out` */
static int list_songs(const char *name, int *out, int max)
{
	const ms_lib *m = music();
	pl_list l;
	int n = 0, i, s;

	if (!m || !pl_read(g_mp4_root, name, &l)) return 0;
	for (i = 0; i < l.n && n < max; i++)
		if ((s = song_at(m, l.songs[i])) >= 0) out[n++] = s;
	pl_free(&l);
	return n;
}

/* A page's own songs and the words under its cover, from its songs' lengths */
static void album_set(album_ctx *c, int n)
{
	const ms_lib *m = music();
	/* A list of ten thousand songs plays for more hours than an int has
	 * milliseconds for */
	long long ms = 0;
	int i;

	c->n = n;
	for (i = 0; m && i < n; i++) {
		if (m->songs[c->songs[i]].ms <= 0) { ms = 0; break; }
		ms += m->songs[c->songs[i]].ms;
	}
	album_facts(c, 0, n, ms);
}

/* A playlist's page after a song may have left the playlist */
static void album_relist(album_ctx *c)
{
	const ms_lib *m = music();

	if (c->list[0] && m && c->songs) album_set(c, list_songs(c->list, c->songs, m->nsongs));
}

static const int *album_songs(album_ctx *c, int *n)
{
	const ms_lib *m = music();

	if (!m) { *n = 0; return NULL; }
	if (c->album < 0) { *n = c->n; return c->songs; }
	*n = m->albums[c->album].n;
	return &m->order[m->albums[c->album].first];
}

static int album_count(mpage *p)
{
	int n;

	album_songs(p->ctx, &n);
	return n;
}

static const char *album_name_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? music()->songs[s[i]].title : "";
}

static const char *album_end_of(void *ctx, int i)
{
	album_ctx *c = ctx;
	int n;
	const int *s = album_songs(c, &n);

	c->end[0] = '\0';
	if (s && i < n && music()->songs[s[i]].ms > 0) mmss(c->end, sizeof c->end, music()->songs[s[i]].ms / 1000.0);
	return c->end;
}

static int album_mark_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? song_mark(music(), s[i]) : -1;
}

/* A song's place in the list, at the end of its box */
static void album_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	album_ctx *c = ctx;
	TTF_Font *f = page_font(PAGE_CHROME);
	int n;
	const int *s = album_songs(c, &n);
	int no = s && i < n && c->album >= 0 && music()->songs[s[i]].no > 0 ? music()->songs[s[i]].no : i + 1;

	(void)focus;
	snprintf(c->no, sizeof c->no, "%d", no);
	ink.a = (Uint8)(ink.a * 2 / 3);
	ui_text_tabular(r, f, c->no, box.x + DS_LOOK_LIST_NUM, ui_cap_y(f, box.y + box.h / 2), 1, ink);
}

static void album_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	const int x = sf->sys.x + DS_MUSIC_COVER + DS_SECTION + DS_ROWS_PLATE_OUT;

	p->col = (SDL_Rect){ x, b->list.y, sf->sys.x + sf->sys.w - x, 0 };
	p->rows = b->media.h / p->row_h;
}

/* Whether the cursor goes by itself, a key held that steps it: the pace of
 * its steps, 0 once it rests (a tap rests at once). A key held on at the
 * list's end steps nothing, and rests there. */
static unsigned album_going(const app *a, album_ctx *c, int cursor, unsigned now)
{
	static const in_button KEY[] = { IN_UP, IN_DOWN, IN_L1, IN_R1 };
	unsigned every = 0;
	size_t i;

	if (cursor != c->at) { c->at = cursor; c->at_ms = now; }
	for (i = 0; i < sizeof KEY / sizeof KEY[0]; i++)
		if (a->in.down[KEY[i]] && a->in.repeat_every[KEY[i]] > every) every = a->in.repeat_every[KEY[i]];
	return every && now - c->at_ms < every + DS_MS_QUICK ? every : 0;
}

/* The cover of album `al` in `cov`, the one of the row under the cursor. It
 * is asked for where the cursor rests, never for each row a held key passes:
 * each is a file read and decoded. Until it is in, the cover before stays
 * for a moment, so a step from album to album has no blank between; then the
 * empty tile, so no row stands beside another album's cover. */
static void album_cover(app *a, album_ctx *c, int al, int cursor, SDL_Rect cov, uint32_t *wait)
{
	const unsigned now = plat_now_ms();
	const unsigned going = album_going(a, c, cursor, now);
	SDL_Texture *t = going ? mp4thumb_in(al, MPAGE_COVER_PX) : mp4thumb(a, al, MPAGE_COVER_PX);

	/* Drawn again once the key may be up: a let-go alone draws nothing */
	if (going && *wait > DS_MS_PRESS) *wait = DS_MS_PRESS;
	if (t) {
		c->cover = al + 1;
		c->left = 0;
	} else if (c->cover && c->cover != al + 1) {
		if (!c->left) c->left = now ? now : 1;
		if (now - c->left < DS_MS_TURN && (t = mp4thumb_in(c->cover - 1, MPAGE_COVER_PX))) {
			if (*wait > DS_MS_TURN - (now - c->left)) *wait = DS_MS_TURN - (now - c->left);
		} else {
			c->cover = 0;
		}
	}
	if (t) SDL_RenderCopy(a->r, t, NULL, &cov);
	else   ui_round_rect(a->r, &cov, DS_RELATED, ui_col(theme()->track, 255));
}

/* The cover and, under it, the album, who it is by, and its facts. A list
 * of many albums' songs has the cover of the song under the cursor, and its
 * own words under it */
static void album_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	album_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	SDL_Rect cov = { sf->sys.x, b->list.y, DS_MUSIC_COVER, DS_MUSIC_COVER };
	const ms_lib *m = music();
	char fit[LB_LINE];
	int y = cov.y + cov.h + DS_RELATED, al = c->album;

	if (al < 0 && m && c->n > 0) al = m->songs[c->songs[p->cursor < c->n ? p->cursor : c->n - 1]].album;
	ui_lift(r, &cov, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (al >= 0) {
		album_cover(a, c, al, p->cursor, cov, wait);
	} else {
		/* A list with no song yet has no cover to take: its mark on the
		 * tile the playlists' rows have */
		ui_round_rect(r, &cov, DS_RELATED, ui_col(theme()->raised, 255));
		ui_glyph_draw(r, !strcmp(c->list, PL_FAVORITES) ? UI_GLYPH_HEART : UI_GLYPH_LIST, cov.x + cov.w / 2,
		              cov.y + cov.h / 2, DS_ROWS_THUMB, UI_TEXT_DIM);
	}
	if (ui_text_width(meta, c->name) > cov.w) {
		unsigned phase = mq_phase(MQ_HEAD, c->album, c->artist), next;

		ui_text_marquee(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), cov.w, phase, UI_TEXT);
		next = ui_pingpong_wait(ui_text_width(meta, c->name) - cov.w, phase);
		if (next < *wait) *wait = next;
	} else {
		ui_text(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), -1, UI_TEXT);
	}
	y += DS_LINE_META;
	if (c->by[0]) {
		ui_fit_text(chrome, c->by, fit, sizeof fit, cov.w);
		ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_SOFT);
		y += DS_LINE_CHROME;
	}
	/* The year and the songs, then how long they play: on one line where
	 * it holds them, and the length on a line of its own where it does not
	 * ("2010 · 16 músicas · 2 h 1 min" under a cover), never cut */
	if (c->length[0]) {
		char both[sizeof c->facts + sizeof c->length + 8];

		snprintf(both, sizeof both, "%s \xc2\xb7 %s", c->facts, c->length);
		if (ui_text_width(chrome, both) <= cov.w) {
			ui_text(r, chrome, both, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
			return;
		}
	}
	ui_fit_text(chrome, c->facts, fit, sizeof fit, cov.w);
	ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	if (c->length[0]) {
		y += DS_LINE_CHROME;
		ui_text(r, chrome, c->length, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	}
}

static int album_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[1] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[2] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return 3;
}

static bool album_x(app *a, mpage *p, mp4_exit *how)
{
	album_ctx *c = p->ctx;
	const ms_lib *m = music();
	int n;
	const int *s = album_songs(c, &n);
	bool leave;

	if (!m || !s || p->cursor >= n) return false;
	leave = more_on_page(a, p, g_mp4.tracks[m->songs[s[p->cursor]].track].path, c->list[0] ? c->list : NULL, how);
	if (!leave) album_relist(c);
	return leave;
}


static bool album_accept(app *a, mpage *p, mp4_exit *how)
{
	album_ctx *c = p->ctx;
	const ms_lib *m = music();
	int n;
	const int *s = album_songs(c, &n);

	if (!m || !s) return false;
	/* An album names itself once; a list of many albums' songs lets each
	 * song say its own (mp4c_names_by) */
	if (c->album >= 0)
		return play_songs(a, m, s, n, p->cursor, c->by, g_mp4.albums[c->album].name, how);
	return play_songs(a, m, s, n, p->cursor, NULL, NULL, how);
}

/* The words under the cover: "2021 · 9 songs · 36 min" */
static void album_facts(album_ctx *c, int year, int n, long long ms)
{
	char songs[64];
	size_t k = 0;

	mpage_length(ms, c->length, sizeof c->length);
	snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, n), n);
	c->facts[0] = '\0';
	if (year > 0) text_addf(c->facts, sizeof c->facts, &k, "%d \xc2\xb7 ", year);
	text_addf(c->facts, sizeof c->facts, &k, "%s", songs);
}

static mpage songs_list(album_ctx *c, const char *heading, int at)
{
	mpage p = {
		.ctx = c, .count = album_count, .name_of = album_name_of, .end_of = album_end_of,
		.lead = album_lead, .mark_of = album_mark_of, .layout = album_layout, .side = album_side,
		.hints = album_hints, .accept = album_accept, .x_key = album_x,
		.empty = T(S_MP4_PL_EMPTY),
		.row_h = DS_LOOK_LIST_ROW, .lead_w = DS_LOOK_LIST_NUM + DS_ROWS_LEAD_GAP, .cursor = at,
	};

	snprintf(p.heading, sizeof p.heading, "%s", heading);
	return p;
}

static mp4_exit songs_page(app *a, album_ctx *c, const char *heading, int at)
{
	mpage p = songs_list(c, heading, at);

	return mpage_run(a, &p);
}

mp4_exit music_album_page(app *a, int album)
{
	const ms_lib *m = music();
	album_ctx c = { .album = album, .artist = -1 };
	char heading[300];
	int i, at = 0, n;
	const int *s;

	if (!m || album < 0 || album >= m->nalbums || m->albums[album].n <= 0) return MP4_BACK;
	snprintf(c.name, sizeof c.name, "%s", g_mp4.albums[album].name);
	if (m->albums[album].artist >= 0) snprintf(c.by, sizeof c.by, "%s", m->artists[m->albums[album].artist].name);
	album_facts(&c, m->albums[album].year, m->albums[album].n, m->albums[album].ms);
	if (c.by[0] && strcmp(c.by, c.name)) snprintf(heading, sizeof heading, "%s / %s", c.by, c.name);
	else snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_ALBUMS), c.name);
	/* On the song that plays, when it is one of these: the song itself, not
	 * its mark, which a favorite has too (the page opened on its last
	 * favorite) */
	s = album_songs(&c, &n);
	for (i = 0; s && mpage_loaded() && i < n; i++)
		if (!strcmp(mp4c_path(), g_mp4.tracks[m->songs[s[i]].track].path)) { at = i; break; }
	return songs_page(a, &c, heading, at);
}

/* ---- an artist ------------------------------------------------------------------ */

/* The artist by name: the artists are listed again when the index is read
 * again, and a place in the old list is then another artist's, or none's */
typedef struct { int artist; char name[160], end[80]; } artist_ctx;

static int artist_count(mpage *p)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;
	int i;

	if (!m) return 0;
	if (c->artist < 0 || c->artist >= m->nartists || strcmp(m->artists[c->artist].name, c->name)) {
		c->artist = -1;
		for (i = 0; i < m->nartists; i++)
			if (!strcmp(m->artists[i].name, c->name)) c->artist = i;
	}
	return c->artist >= 0 ? m->artists[c->artist].n + 1 : 0;
}

static const char *artist_name_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	if (i == 0 || !m || c->artist < 0 || i > m->artists[c->artist].n) return T(S_MP4_ALL_SONGS);
	return g_mp4.albums[m->albums_of[m->artists[c->artist].first + i - 1]].name;
}

static const char *artist_end_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;
	const ms_artist *ar;
	char songs[64];

	c->end[0] = '\0';
	if (!m || c->artist < 0 || i > m->artists[c->artist].n) return c->end;
	ar = &m->artists[c->artist];
	if (i == 0) {
		snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	} else {
		const ms_album *al = &m->albums[m->albums_of[ar->first + i - 1]];

		snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, al->n), al->n);
		if (al->year > 0) snprintf(c->end, sizeof c->end, "%d \xc2\xb7 %s", al->year, songs);
		else snprintf(c->end, sizeof c->end, "%s", songs);
	}
	return c->end;
}

static void artist_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	(void)ink;
	if (i == 0 || !m || c->artist < 0 || i > m->artists[c->artist].n) mpage_thumb_mark(r, box, UI_GLYPH_NOTE, focus);
	else mpage_cover(g_mpage_app, m->albums_of[m->artists[c->artist].first + i - 1], MPAGE_THUMB_PX, mpage_thumb_box(box));
}

static int open_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_GAMES_OPEN) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}

static bool artist_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;
	mp4_exit got;

	if (!m || c->artist < 0 || p->cursor > m->artists[c->artist].n) return false;
	if (p->cursor == 0) {
		album_ctx s = { .album = -1, .artist = c->artist };
		char heading[300];
		s.songs = calloc((size_t)m->nsongs + 1, sizeof *s.songs);
		if (!s.songs) return false;
		snprintf(s.name, sizeof s.name, "%s", T(S_MP4_ALL_SONGS));
		snprintf(s.by, sizeof s.by, "%s", m->artists[c->artist].name);
		album_set(&s, ms_songs_by(&g_mp4, m, c->artist, s.songs, m->nsongs));
		snprintf(heading, sizeof heading, "%s / %s", s.by, s.name);
		got = songs_page(a, &s, heading, 0);
		free(s.songs);
	} else {
		got = music_album_page(a, m->albums_of[m->artists[c->artist].first + p->cursor - 1]);
	}
	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artist_page(app *a, int artist)
{
	const ms_lib *lib = music();
	artist_ctx c = { .artist = artist };
	mpage p = {
		.ctx = &c, .count = artist_count, .name_of = artist_name_of, .end_of = artist_end_of,
		.lead = artist_lead, .layout = mpage_wide, .hints = open_hints, .accept = artist_accept,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	if (!lib || artist < 0 || artist >= lib->nartists) return MP4_BACK;
	snprintf(c.name, sizeof c.name, "%s", lib->artists[artist].name);
	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_MP4_LIB_ARTISTS), c.name);
	return mpage_run(a, &p);
}

/* ---- the artists ------------------------------------------------------------------ */

static char g_end[80];

static int artists_count(mpage *p) { (void)p; return music() ? music()->nartists : 0; }
/* The artist at row `i`, or NULL: the list may have been made again since
 * the rows were counted */
static const ms_artist *artist_row(int i)
{
	const ms_lib *m = music();

	return m && i >= 0 && i < m->nartists ? &m->artists[i] : NULL;
}

static const char *artists_name_of(void *ctx, int i)
{
	const ms_artist *ar = artist_row(i);

	(void)ctx;
	return ar ? ar->name : "";
}

static const char *artists_end_of(void *ctx, int i)
{
	const ms_artist *ar = artist_row(i);

	(void)ctx;
	if (!ar) return "";
	if (ar->n > 0) snprintf(g_end, sizeof g_end, TN(S_MP4_N_ALBUMS, ar->n), ar->n);
	else           snprintf(g_end, sizeof g_end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	return g_end;
}

static void artists_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	const ms_artist *ar = artist_row(i);

	(void)ctx; (void)ink;
	if (!ar) return;
	/* The artist's latest album's cover; one with singles alone has no
	 * record, and gets the mark */
	if (ar->n > 0) mpage_cover(g_mpage_app, m->albums_of[ar->first + ar->n - 1], MPAGE_THUMB_PX, mpage_thumb_box(box));
	else mpage_thumb_mark(r, box, UI_GLYPH_PERSON, focus);
}

static bool artists_accept(app *a, mpage *p, mp4_exit *how)
{
	mp4_exit got = artist_page(a, p->cursor);

	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artists_page(app *a)
{
	mpage p = {
		.count = artists_count, .name_of = artists_name_of, .end_of = artists_end_of, .lead = artists_lead,
		.layout = mpage_wide, .hints = open_hints, .accept = artists_accept, .letter_of = artists_name_of,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_ARTISTS));
	return mpage_run(a, &p);
}

/* ---- the songs ---------------------------------------------------------------------- */

static int all_count(mpage *p) { (void)p; return music() ? music()->nsongs : 0; }
/* The song at row `i` of every song by title, or NULL */
static const ms_song *all_row(int i)
{
	const ms_lib *m = music();

	return m && i >= 0 && i < m->nsongs ? &m->songs[m->az[i]] : NULL;
}

static const char *all_name_of(void *ctx, int i) { (void)ctx; return all_row(i) ? all_row(i)->title : ""; }
static const char *all_end_of(void *ctx, int i) { (void)ctx; return all_row(i) ? all_row(i)->artist : ""; }
static int all_mark_of(void *ctx, int i) { (void)ctx; return all_row(i) ? song_mark(music(), music()->az[i]) : -1; }

static int play_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}


static bool all_x(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();

	if (!m || p->cursor >= m->nsongs) return false;
	return more_on_page(a, p, g_mp4.tracks[m->songs[m->az[p->cursor]].track].path, NULL, how);
}

static bool all_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();

	return m ? play_songs(a, m, m->az, m->nsongs, p->cursor, NULL, NULL, how) : false;
}

static mp4_exit all_songs_page(app *a)
{
	mpage p = {
		.count = all_count, .name_of = all_name_of, .end_of = all_end_of, .mark_of = all_mark_of,
		.layout = mpage_wide, .hints = play_hints, .accept = all_accept, .letter_of = all_name_of,
		.x_key = all_x,
		.row_h = DS_LOOK_LIST_ROW,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_SONGS));
	return mpage_run(a, &p);
}

/* ---- the playlists (DESIGN.md 11.92) ---------------------------------------------------- */

/* The lists ZyperOS keeps by itself, before the card's own */
typedef enum { KL_FAV, KL_ADDED, KL_PLAYED, KL_MOST, KL_KEPT } kept_id;
#define KEPT_SONGS 50     /* the most a kept list holds, the favorites apart */

static const str_id KEPT_NAME[KL_KEPT] = { S_MP4_PL_FAVORITES, S_MP4_PL_ADDED, S_MP4_PL_PLAYED, S_MP4_PL_MOST };

/* qsort has no context: the songs' times stand here */
static const long long *g_added_at;

static int by_added(const void *a, const void *b)
{
	const long long x = g_added_at[*(const int *)a], y = g_added_at[*(const int *)b];

	if (x != y) return x > y ? -1 : 1;
	return *(const int *)a - *(const int *)b;
}

/* A kept list's songs into `out` (room for every song): how many */
static int kept_songs(kept_id k, int *out)
{
	const ms_lib *m = music();
	int n = 0, i, s;

	if (!m) return 0;
	if (k == KL_FAV) return list_songs(PL_FAVORITES, out, m->nsongs);
	if (k == KL_ADDED) {
		/* By the time each file has in the index, the newest first; a
		 * song the index has not read yet has no time, and is last */
		long long *at = calloc((size_t)m->nsongs + 1, sizeof *at);

		if (!at) return 0;
		for (i = 0; i < m->nsongs; i++) {
			const mi_song *g = mp4idx_song(g_mp4.tracks[m->songs[i].track].path);

			at[i] = g ? g->mtime : 0;
			out[i] = i;
		}
		g_added_at = at;
		qsort(out, (size_t)m->nsongs, sizeof *out, by_added);
		for (n = 0; n < m->nsongs && n < KEPT_SONGS && at[out[n]] > 0; n++) { }
		free(at);
		return n;
	}
	{
		const mp_plays *p = plays();
		int *top = malloc(sizeof *top * (size_t)(p->n ? p->n : 1)), got;

		if (!top) return 0;
		/* The whole record in its order, walked until the page is full. Its
		 * first fifty alone were taken before, and those that are no songs
		 * of the card any more (deleted, renamed, filed under their artist)
		 * took places: the page could be empty with thousands of plays of
		 * songs the card has. */
		got = k == KL_PLAYED ? mp_recent(p, top, p->n) : mp_most(p, top, p->n);
		for (i = 0; i < got && n < KEPT_SONGS && n < m->nsongs; i++)
			if ((s = song_at(m, p->plays[top[i]].song)) >= 0) out[n++] = s;
		free(top);
	}
	return n;
}

/* Menu Music's row, under the card's playlists (Board 18): the songs of the
 * card's Menu Music folder (src/bgm.h), which play behind the menus, played
 * in the player as they are, so they need not be in Music too. They are no
 * songs of the library: no page lists them, A plays them from the first. */
typedef struct {
	char names[PL_SHOWN][PL_NAME];
	int  n;
	int  tunes;                         /* Menu Music's songs: 0, no row */
	int  songs[KL_KEPT + PL_SHOWN];     /* how many songs each has */
	bool fresh;                         /* read since the card's playlists last changed */
	char end[64];
} lists_ctx;

/* Menu Music's songs as the player takes them, by their paths from the
 * card, into `out` (the caller's to free with tunes_free; NULL to count) */
static int tunes_list(char ***out)
{
	char dir[LIB_PATH * 2], **paths;
	bgm_list l = { 0 };
	int n, i;

	snprintf(dir, sizeof dir, "%s/" BGM_CARD_DIR, g_mp4_root);
	bgm_scan(dir, &l);
	n = l.n;
	if (out) {
		*out = paths = n > 0 ? calloc((size_t)n, sizeof *paths) : NULL;
		for (i = 0; paths && i < n; i++) {
			size_t len = strlen(BGM_CARD_DIR) + strlen(l.names[i]) + 2;

			if ((paths[i] = malloc(len))) snprintf(paths[i], len, BGM_CARD_DIR "/%s", l.names[i]);
		}
		if (!paths) n = 0;
	}
	bgm_free(&l);
	return n;
}

static void tunes_free(char **paths, int n)
{
	int i;

	for (i = 0; paths && i < n; i++) free(paths[i]);
	free(paths);
}

static int lists_count(mpage *p)
{
	lists_ctx *c = p->ctx;
	const ms_lib *m = music();
	int *tmp, i;

	if (!c->fresh && m && (tmp = calloc((size_t)m->nsongs + 1, sizeof *tmp))) {
		c->n = pl_names(g_mp4_root, c->names, PL_SHOWN);
		for (i = 0; i < KL_KEPT; i++) c->songs[i] = kept_songs((kept_id)i, tmp);
		for (i = 0; i < c->n; i++) c->songs[KL_KEPT + i] = list_songs(c->names[i], tmp, m->nsongs);
		free(tmp);
		c->tunes = tunes_list(NULL);
		c->fresh = true;
	}
	return KL_KEPT + c->n + (c->tunes > 0) + 1;
}

static const char *lists_name_of(void *ctx, int i)
{
	lists_ctx *c = ctx;

	if (i < KL_KEPT) return T(KEPT_NAME[i]);
	if (i < KL_KEPT + c->n) return c->names[i - KL_KEPT];
	return c->tunes > 0 && i == KL_KEPT + c->n ? T(S_SYSMENU_MENU_MUSIC) : T(S_MP4_PL_NEW);
}

static const char *lists_end_of(void *ctx, int i)
{
	lists_ctx *c = ctx;

	c->end[0] = '\0';
	if (i < KL_KEPT + c->n) snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, c->songs[i]), c->songs[i]);
	else if (c->tunes > 0 && i == KL_KEPT + c->n) snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, c->tunes), c->tunes);
	return c->end;
}

static void lists_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	static const ui_glyph MARK[KL_KEPT] = { UI_GLYPH_HEART, UI_GLYPH_DISC, UI_GLYPH_CLOCK, UI_GLYPH_TROPHY };
	lists_ctx *c = ctx;

	(void)ink;
	mpage_thumb_mark(r, box, i < KL_KEPT ? MARK[i] : i < KL_KEPT + c->n ? UI_GLYPH_LIST
	           : c->tunes > 0 && i == KL_KEPT + c->n ? UI_GLYPH_NOTE : UI_GLYPH_PLUS, focus);
}

static bool lists_accept(app *a, mpage *p, mp4_exit *how)
{
	lists_ctx *c = p->ctx;
	const ms_lib *m = music();
	album_ctx s = { .album = -1, .artist = -1 };
	char heading[300], made[PL_NAME];
	mp4_exit got;

	/* Whatever is opened or made, the counts are read again after */
	c->fresh = false;
	if (c->tunes > 0 && p->cursor == KL_KEPT + c->n) {
		/* Menu Music: its songs from the first, unless one of them plays
		 * already, and Now Playing over this page */
		char **paths = NULL;
		int n = tunes_list(&paths);

		if (n <= 0) { tunes_free(paths, n); uisound_play(DS_SOUND_DENY); return false; }
		if (!mpage_loaded() || strncmp(mp4c_path(), BGM_CARD_DIR "/", strlen(BGM_CARD_DIR) + 1))
			mp4_play((const char **)paths, n, 0, 0, false, 1.0, NULL, NULL);
		tunes_free(paths, n);
		/* Nothing of it took: no song to show */
		if (!mp4c_track(mp4c_now()->index)) { uisound_play(DS_SOUND_DENY); return false; }
		got = mp4_now_screen(a);
		return mpage_after(a, got, how);
	}
	if (p->cursor >= KL_KEPT + c->n) {
		if (!new_playlist(a, made)) {
			if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
			return false;
		}
		mpage_say(made);
		return false;
	}
	if (!m || !(s.songs = calloc((size_t)m->nsongs + 1, sizeof *s.songs))) return false;
	if (p->cursor < KL_KEPT) {
		snprintf(s.name, sizeof s.name, "%s", T(KEPT_NAME[p->cursor]));
		if (p->cursor == KL_FAV) snprintf(s.list, sizeof s.list, "%s", PL_FAVORITES);
		album_set(&s, kept_songs((kept_id)p->cursor, s.songs));
	} else {
		snprintf(s.name, sizeof s.name, "%s", c->names[p->cursor - KL_KEPT]);
		snprintf(s.list, sizeof s.list, "%s", s.name);
		album_set(&s, list_songs(s.list, s.songs, m->nsongs));
	}
	snprintf(s.by, sizeof s.by, "%s", T(S_MP4_PL_KIND));
	snprintf(heading, sizeof heading, "%s / %s", T(S_MP4_LIB_PLAYLISTS), s.name);
	got = songs_page(a, &s, heading, 0);
	free(s.songs);
	return mpage_after(a, got, how);
}

/* X on one of the card's own playlists: Rename Playlist and Delete
 * Playlist, in a list under its name. The ones ZyperOS keeps by itself,
 * the favorites and Menu Music have neither. */
static bool lists_own(const mpage *p)
{
	const lists_ctx *c = p->ctx;

	return p->cursor >= KL_KEPT && p->cursor < KL_KEPT + c->n;
}

static int lists_hints(mpage *p, key_hint *h)
{
	int n = open_hints(p, h);

	if (lists_own(p)) h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return n;
}

static bool lists_x(app *a, mpage *p, mp4_exit *how)
{
	lists_ctx *c = p->ctx;
	char name[PL_NAME], to[PL_NAME], q[PL_NAME + 200], *end;
	const ds_bottom_row rows[2] = { { .word = T(S_MP4_PL_RENAME) }, { .word = T(S_MP4_PL_DELETE) } };
	bottom_run b = { .under = mpage_under, .under_ctx = p };
	struct { int picked; } x;

	if (!lists_own(p)) return false;
	/* Its own copy: the page's names are read again under the panels */
	snprintf(name, sizeof name, "%s", c->names[p->cursor - KL_KEPT]);
	/* A playlist's Details: the bottom menu, its name the heading and
	 * how many songs it has under it, as its row says */
	b.m = (ds_bottom_menu){ .title = name, .line = { lists_end_of(p->ctx, p->cursor) }, .nlines = 1, .row = rows, .nrows = 2 };
	if (!b.m.line[0] || !b.m.line[0][0]) b.m.nlines = 0;
	x.picked = bottom_menu_run(a, &b, true);
	if (x.picked == BOTTOM_GONE || !a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
	c->fresh = false;
	if (x.picked == 0) {
		for (;;) {
			snprintf(to, sizeof to, "%s", name);
			const kb_result kr = keyboard_prompt(a, T(S_MP4_PL_RENAME), to, PL_NAME - (int)sizeof PL_EXT);

			if (kr == KB_POWER) power_off(a);
			if (kr != KB_ACCEPT) break;
			for (end = to + strlen(to); end > to && end[-1] == ' '; ) *--end = '\0';
			/* The same name: nothing to do. A name a file cannot have, or
			 * one a playlist has: said, and asked again */
			if (!strcmp(to, name) || pl_rename(g_mp4_root, name, to)) break;
			if (!result_message(a, T(S_MP4_PL_RENAME), T(S_MP4_PL_NAME_BAD)) && !a->running) break;
		}
	} else if (x.picked == 1) {
		cq_text(CQ_PLAYLIST_DELETE, q, sizeof q, name);
		if (confirm_ask(a, CQ_PLAYLIST_DELETE, q) && a->running) pl_delete(g_mp4_root, name);
	}
	if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
	c->fresh = false;
	return false;
}

static mp4_exit playlists_page(app *a)
{
	static lists_ctx c;
	mpage p = {
		.ctx = &c, .count = lists_count, .name_of = lists_name_of, .end_of = lists_end_of, .lead = lists_lead,
		.layout = mpage_wide, .hints = lists_hints, .accept = lists_accept, .x_key = lists_x, .keys_on = lists_own,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	c.fresh = false;
	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_PLAYLISTS));
	return mpage_run(a, &p);
}

/* ---- Up Next: the songs that will play (DESIGN.md 11.92) ------------------------------ */

static char g_q_name[160], g_q_end[200];

/* The rows are the queue from the song playing on, so the list moves up a row
 * each time a song ends. The cursor is on a song, not on a row: it moves with
 * its song, and it is not left on the song that came up under it, which A
 * would play and X would open. The first row is the song playing, whichever
 * song that is, so a cursor there stays there; so does one whose song has
 * played. Another queue in this one's place (Shuffle All in the menu, an
 * album played from a song's Details) moves nothing: the cursor keeps its
 * row, as in any list read again. `ctx` is the page's own: the first row when
 * the rows were last counted. */
typedef struct {
	int  at;                   /* its place in the queue, -1 before the first count */
	char song[LIB_PATH];       /* and its song, which says whether the queue is the same one */
} queue_first;

static int queue_count(mpage *p)
{
	const mu_now *mn = mp4c_now();
	const int n = mpage_loaded() && mn->count > mn->index ? mn->count - mn->index : 0;
	queue_first *first = p->ctx;
	const char *song = first->at >= 0 ? mp4c_track(first->at) : NULL;

	if (n && mn->index != first->at && p->cursor > 0 && song && !strcmp(song, first->song)) {
		const int to = first->at + p->cursor - mn->index;

		p->cursor = to > 0 ? to : 0;
	}
	song = n ? mp4c_track(mn->index) : NULL;
	first->at = song ? mn->index : -1;
	snprintf(first->song, sizeof first->song, "%s", song ? song : "");
	return n;
}

static const char *queue_path(int i) { return mp4c_track(mp4c_now()->index + i); }

static const char *queue_name_of(void *ctx, int i)
{
	const ms_lib *m = music();
	const char *path = queue_path(i), *file;
	int s = song_at(m, path);

	(void)ctx;
	if (s >= 0) return m->songs[s].title;
	if (!path) return "";
	file = strrchr(path, '/');
	ml_track_name(file ? file + 1 : path, g_q_name, sizeof g_q_name);
	return g_q_name;
}

static const char *queue_end_of(void *ctx, int i)
{
	const ms_lib *m = music();
	int s = song_at(m, queue_path(i));

	(void)ctx;
	if (i == 0) return T(mp4c_now()->state == MU_PAUSED ? S_MP4_ROW_PAUSED : S_MP4_ROW_PLAYING);
	snprintf(g_q_end, sizeof g_q_end, "%s", s >= 0 ? m->songs[s].artist : "");
	return g_q_end;
}

static void queue_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const char *path = queue_path(i);
	const ms_lib *m = music();
	const int song = song_at(m, path);
	/* A song's album by the song; a book's or a video's by the albums */
	int al = song >= 0 ? m->songs[song].album : path ? ml_album_of(&g_mp4, path) : -1;

	(void)ctx; (void)ink;
	if (al >= 0) mpage_cover(g_mpage_app, al, MPAGE_THUMB_PX, mpage_thumb_box(box));
	else mpage_thumb_mark(r, box, UI_GLYPH_NOTE, focus);
}

static int queue_mark_of(void *ctx, int i) { (void)ctx; return i == 0 ? UI_GLYPH_PLAY : -1; }

static int queue_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(p->cursor == 0 && mp4c_now()->state == MU_PLAYING ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return n;
}

static bool queue_accept(app *a, mpage *p, mp4_exit *how)
{
	(void)a; (void)how;
	/* The song playing pauses and plays; another is played now, and the
	 * list goes on from it */
	if (p->cursor == 0) mp4c_toggle();
	else if (mp4c_queue_jump(mp4c_now()->index + p->cursor)) p->cursor = 0;
	return false;
}

/* X on Up Next: the song's details, as on every list of songs. The song that
 * plays has Now Playing's; one that waits has Remove from Up Next first. */
static bool queue_x(app *a, mpage *p, mp4_exit *how)
{
	const int at = mp4c_now()->index + p->cursor;

	return mpage_after(a, more_run(a, mp4c_track(at), p->cursor == 0, NULL, p->cursor > 0 ? at : -1, mpage_under, p), how);
}

mp4_exit music_up_next(app *a)
{
	queue_first first = { .at = -1 };
	mpage p = {
		.count = queue_count, .name_of = queue_name_of, .end_of = queue_end_of, .lead = queue_lead,
		.mark_of = queue_mark_of, .layout = mpage_wide, .hints = queue_hints, .accept = queue_accept,
		.x_key = queue_x, .in_now = true,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_MP4_LIB_NOW), T(S_MP4_UP_NEXT));
	p.ctx = &first;
	return mpage_run(a, &p);
}

/* ---- Lyrics: the song's words (DESIGN.md 11.92) ---------------------------------------- */

/* Where MP4 writes the words a song's tags carry, for this to read: off the
 * card, since they are read once and never kept */
#define LYR_TMP    "/tmp/zyperos-lyrics.txt"
#define LYR_MAX    (512L * 1024)
/* How long MP4 has to answer about a song's tags before it has no words */
#define LYR_WAIT   3000

static struct {
	char     song[LIB_PATH];
	lyr_text text;
	bool     have, asked, done;
	unsigned asked_ms;
} g_lyr;

static void lyrics_read(const char *file)
{
	size_t len = 0;
	char *bytes = file_read(file, LYR_MAX, &len), *text;

	if (!bytes) return;
	/* A file that is no text has no words: the song's tags are asked next */
	text = lyr_text_of(bytes, len);
	free(bytes);
	g_lyr.have = text && lyr_parse(text, &g_lyr.text);
	free(text);
}

/* The words of the song that plays, brought up to date: its own .lrc file
 * first (a line a time), then what its tags carry, which MP4 reads. True
 * when what the page shows changed. */
static bool lyrics_step(void)
{
	const char *path = mp4c_track(mp4c_now()->index);
	char file[LIB_PATH * 2], lrc[LIB_PATH + 8], got[LIB_PATH];
	const mi_song *g;
	bool ok;

	if (!path) path = "";
	if (strcmp(path, g_lyr.song)) {
		lyr_free(&g_lyr.text);
		g_lyr.have = g_lyr.asked = g_lyr.done = false;
		snprintf(g_lyr.song, sizeof g_lyr.song, "%s", path);
		if (path[0] && lyr_file_for(path, lrc, (int)sizeof lrc)) {
			snprintf(file, sizeof file, "%s/%s", g_mp4_root, lrc);
			lyrics_read(file);
		}
		g = path[0] ? mp4idx_song(path) : NULL;
		/* Its file had them, or the index says its tags have none, or there
		 * is no MP4 to ask (a shot): settled */
		if (g_lyr.have || !path[0] || shot_path || (g && g->lyrics == MI_LYRICS_NONE)) { g_lyr.done = true; return true; }
		g_lyr.asked = mp4c_lyrics_ask(path, LYR_TMP);
		g_lyr.asked_ms = plat_now_ms();
		return true;
	}
	if (g_lyr.done) return false;
	if (mp4c_lyrics_take(got, sizeof got, &ok) && !strcmp(got, g_lyr.song)) {
		if (ok) lyrics_read(LYR_TMP);
		g_lyr.done = true;
		return true;
	}
	/* MP4 was starting: asked again; no answer at all: no words */
	if (!g_lyr.asked && plat_now_ms() - g_lyr.asked_ms > 500) {
		g_lyr.asked = mp4c_lyrics_ask(g_lyr.song, LYR_TMP);
		g_lyr.asked_ms = plat_now_ms();
	} else if (plat_now_ms() - g_lyr.asked_ms > LYR_WAIT) {
		g_lyr.done = true;
		return true;
	}
	return false;
}

/* The page. `pos` is the line in the middle, a fraction while it glides. */
static void lyrics_draw(app *a, float pos, int sung, uint32_t *wait)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME), *big = ui_font(UI_F_MENU);
	const mu_now *mn = mp4c_now();
	const SDL_Rect area = { sf.sys.x, b.list.y, sf.sys.w, b.media.h };
	const int sys_cy = sf.sys.y + sf.sys.h / 2, mid = area.y + area.h / 2;
	const int step = g_lyr.have && g_lyr.text.timed ? DS_LIST_ROW : DS_LOOK_LIST_ROW;
	SDL_Rect bar = { area.x, area.y + area.h + DS_SECTION, area.w, UI_BAR_H };
	char head[300], fit[LB_LINE], t0[16], t1[16], times[40];
	key_hint h[KEYHINTS_MAX];
	unsigned corner;
	int nh = 0, tw, i;

	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - sf.keys.h * 6, ZYPEROS_SCREEN_W, sf.keys.h * 12 },
	        ZYPEROS_ACCENT, UI_LIFT_WASH);

#ifdef ZYPEROS_DESK
	/* What is in front, for tools/desk's `state`: this page has no rows */
	desk_note_focus(T(S_MP4_LYRICS), -1, mn->title);
#endif
	/* The song and who it is by on the shelf's line, its time at the end */
	if (mn->artist[0]) snprintf(head, sizeof head, "%s \xc2\xb7 %s", mn->title, mn->artist);
	else snprintf(head, sizeof head, "%s", mn->title);
	mmss(t0, sizeof t0, mn->at);
	mmss(t1, sizeof t1, mn->len);
	snprintf(times, sizeof times, "%s / %s", t0, t1);
	tw = ui_text_tabular_width(chrome, times);
	ui_fit_text(meta, head, fit, sizeof fit, sf.sys.w - tw - DS_HINTS_GAP);
	ui_text(r, meta, fit, sf.sys.x, ui_cap_y(meta, sys_cy), -1, UI_TEXT_SOFT);
	ui_text_tabular(r, chrome, times, sf.sys.x + sf.sys.w, ui_cap_y(chrome, sys_cy), 1, UI_TEXT_DIM);

	if (!g_lyr.have) {
		/* Still asked about: nothing said yet, so no "none" flashes by */
		if (g_lyr.done) {
			ui_text(r, meta, T(S_MP4_LYRICS_NONE), area.x + area.w / 2, ui_cap_y(meta, mid), 0, UI_TEXT_SOFT);
			/* ...and where to get them, on a handheld that can */
			if (plat_has_wifi()) {
				ui_fit_text(meta, T(S_MP4_LYRICS_NONE_HOW), fit, sizeof fit, area.w);
				ui_text(r, meta, fit, area.x + area.w / 2, ui_cap_y(meta, mid + step), 0, UI_TEXT_DIM);
			}
		}
	} else {
		SDL_RenderSetClipRect(r, &area);
		for (i = 0; i < g_lyr.text.n; i++) {
			const int y = mid + (int)lroundf(((float)i - pos) * (float)step);
			const char *line = g_lyr.text.lines[i].text;

			if (y < area.y - step || y > area.y + area.h + step || !line[0]) continue;
			if (i == sung) {
				/* The line that is sung: larger, in **text**, on two lines
				 * where one does not hold it, never cut */
				char two[2][LB_LINE];
				int n = ui_balance_lines(big, line, area.w, 2, two), k;

				for (k = 0; k < n; k++)
					ui_text(r, big, two[k], area.x, ui_cap_y(big, y + (2 * k - (n - 1)) * DS_LINE_MENU / 2), -1, UI_TEXT);
			} else {
				ui_fit_text(meta, line, fit, sizeof fit, area.w);
				ui_text(r, meta, fit, area.x, ui_cap_y(meta, y), -1, g_lyr.text.timed ? UI_TEXT_DIM : UI_TEXT_SOFT);
			}
		}
		SDL_RenderSetClipRect(r, NULL);
	}
	/* Where the song is, under the words */
	ui_round_rect(r, &bar, UI_BAR_H / 2, ui_col(theme()->track, 255));
	if (mn->len > 0) {
		bar.w = (int)(area.w * (mn->at < 0 ? 0 : mn->at > mn->len ? 1 : mn->at / mn->len) + 0.5);
		if (bar.w >= UI_BAR_H) ui_round_rect(r, &bar, UI_BAR_H / 2, ui_col(theme()->accent_ink, 255));
	}
	h[nh++] = (key_hint){ "A", T(mn->state == MU_PLAYING ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	h[nh++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[nh++] = (key_hint){ "L1/R1", T(S_MP4_HINT_TRACK) };
	h[nh++] = (key_hint){ KEYHINT_LEFT_RIGHT, T(S_MP4_HINT_SEEK) };
	nh = keyhints_one_row(h, nh, sf.keys.w, KEYHINTS_GAP_SPREAD, keyhints_width, "B");
	keyhints_draw(r, h, nh, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD, true, 255);
	corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT, *wait <= 50);
	if (corner < *wait) *wait = corner;
}

mp4_exit music_lyrics(app *a)
{
	mp4_exit how = MP4_BACK, got;
	float from = 0, to = 0;
	unsigned moved = 0, due = 0;
	int sung = -2, shown_s = -1, shown_state = -1;
	mp4_quicked quick;
	bool dirty = true;

	if (shot_path) {
		/* A shot: the page as it stands, once */
		uint32_t wait = UINT32_MAX;

		lyrics_step();
		sung = g_lyr.have ? lyr_at(&g_lyr.text, (int)(mp4c_now()->at * 1000)) : -1;
		lyrics_draw(a, (float)(sung < 0 ? 0 : sung), sung, &wait);
		return MP4_BACK;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();

	while (!want_quit && a->running) {
		const mu_now *mn;
		unsigned now;
		float pos;
		int at_ms, i;

		mp4_screen_poll();
		if (lyrics_step()) { dirty = true; sung = -2; }
		mn = mp4c_now();
		mp4_input(a);
		if (!a->running || mp4_display_changed(a)) { how = MP4_CLOSE; break; }
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }
		quick = mp4_quick(a, &how);
		if (quick == MP4Q_LEAVE || quick == MP4Q_NOW) break;   /* the tape is under it */
		if (quick == MP4Q_DRAW) { dirty = true; continue; }
		if (select_waits()) dirty = true;    /* the frame it keeps is drawn now */
		/* Back to the tape it came up from: B, Down, or SELECT over your PICO-8 */
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_DOWN] || mp4_select()) { uisound_play(DS_SOUND_BACK); break; }
		if (a->in.pressed[IN_ACCEPT]) { uisound_play(DS_SOUND_ACCEPT); mp4c_toggle(); }
		if (in_repeat(&a->in, IN_L1))    { moved_sound(a, IN_L1); mp4c_prev(); }
		if (in_repeat(&a->in, IN_R1))    { moved_sound(a, IN_R1); mp4c_next(); }
		if (in_repeat(&a->in, IN_LEFT))  { moved_sound(a, IN_LEFT); mp4c_seek_by(-seek_step(&a->in, IN_LEFT)); }
		if (in_repeat(&a->in, IN_RIGHT)) { moved_sound(a, IN_RIGHT); mp4c_seek_by(+seek_step(&a->in, IN_RIGHT)); }
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_MENU]) {
			got = mp4_menu(a, SMP_PAGE);
			if (got != MP4_BACK) { how = got; break; }
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.presses > 0) dirty = true;

		now = plat_now_ms();
		at_ms = (int)(mp4c_at_live() * 1000);
		if (g_lyr.have && g_lyr.text.timed) {
			/* The sung line glides to the middle (**move**, out) */
			i = lyr_at(&g_lyr.text, at_ms);
			if (i != sung) {
				const float k = moved && now - moved < DS_MS_MOVE ? ds_out((float)(now - moved) / DS_MS_MOVE) : 1;

				from = sung == -2 ? (float)(i < 0 ? 0 : i) : from + (to - from) * k;
				to = (float)(i < 0 ? 0 : i);
				moved = now;
				sung = i;
				dirty = true;
			}
			pos = now - moved < DS_MS_MOVE ? from + (to - from) * ds_out((float)(now - moved) / DS_MS_MOVE) : to;
			if (now - moved < DS_MS_MOVE) dirty = true;
		} else {
			/* Words with no times go by with the song's share played */
			sung = -1;
			pos = g_lyr.have && mn->len > 0 ? (float)(mp4c_at_live() / mn->len) * (float)(g_lyr.text.n - 1) : 0;
		}
		if ((int)mn->at != shown_s || (int)mn->state != shown_state) dirty = true;
		if (tick_theme(a)) dirty = true;
		if (dirty || now >= due) {
			uint32_t wait = UINT32_MAX;

			lyrics_draw(a, pos, sung, &wait);
			plat_draw_osd(a->r);
			plat_present();
			shown_s = (int)mn->at;
			shown_state = (int)mn->state;
			/* Again when the next line is due, a second at most */
			if (g_lyr.have && g_lyr.text.timed && mn->state == MU_PLAYING && sung + 1 < g_lyr.text.n) {
				const int next = g_lyr.text.lines[sung + 1].ms - at_ms;

				if (next >= 0 && (uint32_t)next < wait) wait = (uint32_t)next;
			}
			if (g_lyr.have && !g_lyr.text.timed && mn->state == MU_PLAYING && wait > 100) wait = 100;
			due = now + (wait < 1000 ? wait : 1000);
			dirty = false;
		}
		ui_frame_rest(8);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* ---- Get Lyrics: the words of the songs that have none (DESIGN.md 11.92) ---------------- */

/* A song LRCLIB had no words for is not asked about again for this long:
 * a card of thousands of songs with no lyrics anywhere would otherwise be
 * asked about whole at every run */
#define LYR_ASK_AGAIN_S (30LL * 24 * 3600)
#define LYR_ASKED_FILE  MP_LYR_ASKED    /* under Music/, as the plays' record (src/mp4plays.h) */

static int asked_by_song(const void *a, const void *b)
{
	return strcmp((*(const mp_play *const *)a)->song, (*(const mp_play *const *)b)->song);
}

static int asked_find(const void *song, const void *el)
{
	return strcmp(song, (*(const mp_play *const *)el)->song);
}

bool music_lyrics_file(const char *song, char *out, size_t n)
{
	char lrc[LIB_PATH + 8];

	return lyr_file_for(song, lrc, (int)sizeof lrc) && snprintf(out, n, "%s/%s", g_mp4_root, lrc) < (int)n;
}

/* A folder is a display name. Only an album tag can narrow a search. */
static void lyrics_names(lyrrun_job *j, const ms_song *s, const mi_song *g)
{
	snprintf(j->title, sizeof j->title, "%s", s->title);
	snprintf(j->artist, sizeof j->artist, "%s", s->artist);
	snprintf(j->album, sizeof j->album, "%s", g ? g->album : "");
	j->seconds = (s->ms + 500) / 1000;
}

bool music_lyrics_job(const char *song, lyrrun_job *j)
{
	const ms_lib *m = music();
	const int at = song_at(m, song);
	const mi_song *g;
	const ms_song *s;

	if (at < 0) return false;
	s = &m->songs[at];
	g = mp4idx_song(song);
	memset(j, 0, sizeof *j);
	if ((g && g->lyrics == MI_LYRICS_TAG) || !s->artist[0] || !music_lyrics_file(song, j->lrc, sizeof j->lrc)) return false;
	snprintf(j->song, sizeof j->song, "%s", song);
	lyrics_names(j, s, g);
	return true;
}

/* The songs to ask about, into `out`: every song whose tags carry no words
 * and that was not asked about lately, by its path. One that has its .lrc
 * file is passed over by the run when its turn comes (src/lyrrun.h), and
 * each song's job is made then too (music_lyrics_job).
 *
 * The songs asked about lately are looked up in a list in their paths'
 * order. Each song was compared with every one of them before: ten thousand
 * songs with no words anywhere were a hundred million comparisons, on the
 * thread that draws. */
static bool lyrics_songs(const mp_plays *asked, lyrrun_list *out)
{
	const ms_lib *m = music();
	const long long now = (long long)time(NULL);
	const mp_play **lately;
	char lrc[LIB_PATH + 8];
	int nl = 0, i;

	memset(out, 0, sizeof *out);
	if (!m || !(lately = calloc((size_t)asked->n + 1, sizeof *lately))) return false;
	for (i = 0; i < asked->n; i++)
		if (now - asked->plays[i].last < LYR_ASK_AGAIN_S) lately[nl++] = &asked->plays[i];
	qsort(lately, (size_t)nl, sizeof *lately, asked_by_song);
	for (i = 0; i < m->nsongs; i++) {
		const ms_song *s = &m->songs[m->order[i]];
		const char *path = g_mp4.tracks[s->track].path;
		const mi_song *g = mp4idx_song(path);
		const mp_play **hit;

		if ((g && g->lyrics == MI_LYRICS_TAG) || !s->artist[0] || !lyr_file_for(path, lrc, (int)sizeof lrc)) continue;
		hit = bsearch(path, lately, (size_t)nl, sizeof *lately, asked_find);

		/* The index may have supplied tags since this song was asked
		 * about. A miss for its old names says nothing about the new. */
		if (hit) {
			lyrrun_job j;

			lyrics_names(&j, s, g);
			if ((*hit)->query == lyrrun_key(&j)) continue;
		}
		if (!lyrrun_list_add(out, path)) {
			lyrrun_list_free(out);
			free(lately);
			return false;
		}
	}
	free(lately);
	return true;
}

/* The songs LRCLIB had no words for, kept between runs (LYR_ASKED_FILE):
 * open while a run goes, its screen's or Downloads' lane's */
static mp_plays g_asked;
static bool     g_asked_open;
static int      g_asked_unsaved;

static void asked_file(char *out, size_t n)
{
	snprintf(out, n, "%s/Music/" LYR_ASKED_FILE, g_mp4_root);
}

bool music_lyrics_songs(lyrrun_list *out)
{
	char file[LIB_PATH * 2];

	if (!g_asked_open) {
		asked_file(file, sizeof file);
		mp_load_misses(file, &g_asked);
		g_asked_open = true;
		g_asked_unsaved = 0;
	}
	return lyrics_songs(&g_asked, out);
}

void music_lyrics_took(const lyrrun_status *st)
{
	char file[LIB_PATH * 2];

	/* A song with no words there is remembered, so the next run does not
	 * ask about it again; kept every so often and at the end */
	if (g_asked_open && st->none[0] &&
	    mp_miss(&g_asked, st->none, (long long)time(NULL), st->none_key) && ++g_asked_unsaved >= 25) {
		asked_file(file, sizeof file);
		mp_save(file, &g_asked);
		g_asked_unsaved = 0;
	}
	/* The song on the Lyrics page got its words: read again there */
	if (st->landed) g_lyr.song[0] = '\0';
}

void music_lyrics_end(bool asked_any)
{
	char file[LIB_PATH * 2];

	if (!g_asked_open) return;
	if (g_asked_unsaved || asked_any) {
		snprintf(file, sizeof file, "%s/Music/.media", g_mp4_root);
		mkdir(file, 0755);
		asked_file(file, sizeof file);
		mp_save(file, &g_asked);
	}
	mp_free(&g_asked);
	g_asked_open = false;
	g_asked_unsaved = 0;
}

static bool g_lyr_panel;

bool music_lyrics_panel(void)
{
	return g_lyr_panel;
}

static void lyrics_get(app *a);

void music_lyrics_get(app *a)
{
	g_lyr_panel = true;
	lyrics_get(a);
	g_lyr_panel = false;
}

static void lyrics_get(app *a)
{
	const char *base = getenv("ZYPEROS_LRCLIB_URL");
	char head[400], fit[200], where[64], counts[160];
	lyrrun_list songs;
	lyrrun_status st;
	menu_row rows[3];
	bool working, done = false;
	int n, lv;
	float k;

	if (!net_online()) {
		menu_row row = { MSG_NEEDS_WIFI, NULL, false };

		timed_message(a, T(S_SYSMENU_MP4_LYRICS), &row, 1, 0, ZYPEROS_ACCENT);
		return;
	}
	/* Downloads' music lane is on behind the screens (src/musicdl.h): its
	 * run is the one. On its lyrics this panel would ask the same songs
	 * beside it; on its covers the lane would start its lyrics under this
	 * panel, and the two would step one run */
	if (g_asked_open || musicdl_running()) { uisound_play(DS_SOUND_DENY); return; }
	/* The system menu can open Get Lyrics before any MP4 page. */
	mp4idx_open();
	if (!music_lyrics_songs(&songs)) { music_lyrics_end(false); return; }
	n = songs.n;
	/* The one async slot, which another screen's request may still hold
	 * (album_art_screen gives it up first too) */
	sync_abandon();
	working = lyrrun_begin(&songs, music_lyrics_job, "/tmp/zyperos-lrclib.json", base && base[0] ? base : LF_BASE,
	                       T(S_MUSICLIB_ART_NO_NETWORK), T(S_MP4_LYR_BUSY));
	memset(&st, 0, sizeof st);
	fprintf(stderr, "lyrics: %d song%s to ask about\n", n, n == 1 ? "" : "s");
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();

	while (!done && !want_quit && a->running) {
		if (working && lyrrun_step(plat_now_ms()) == 0) {
			working = false;
			lyrrun_status_get(&st);
			fprintf(stderr, "lyrics: %d found, %d not found, %d failed\n", st.found, st.missing, st.failed);
		}
		lyrrun_status_get(&st);
		music_lyrics_took(&st);

		ui_fit_text(ui_font(UI_F_LABEL),
		            working ? (st.now[0] ? st.now : T(S_MP4_ART_STARTING))
		            : st.problem[0] ? st.problem
		            : n == 0 ? T(S_MP4_LYR_NONE_LEFT) : T(S_MP4_ART_DONE),
		            fit, sizeof fit, ZYPEROS_SCREEN_W * 3 / 4);
		snprintf(head, sizeof head, "%s\n%s", T(S_SYSMENU_MP4_LYRICS), fit);
		snprintf(where, sizeof where, "%d / %d", st.done, st.n);
		if (st.failed) snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS_FAILED), st.found, st.missing, st.failed);
		else           snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS), st.found, st.missing);
		rows[0] = (menu_row){ T(S_MP4_LIB_SONGS), where, false };
		rows[1] = (menu_row){ T(S_MP4_LYRICS), counts, false };
		rows[2] = (menu_row){ working ? b_legend(S_KEYHINT_STOP) : b_legend(S_KEYHINT_CLOSE), NULL, false };

		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (mp4_display_changed(a)) break;   /* the run is stopped below */
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			lyrrun_cancel();
			music_lyrics_end(true);
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		levels_keys(&a->in, BOOST_OPEN);
		/* MP4 is read under this panel as under a menu (menu_run_body, #45):
		 * the run takes minutes, and the album that played stopped at the
		 * end of its song until the panel was closed. The run holds its
		 * songs by their paths and makes each job at its turn, so a library
		 * read again under it changes nothing it holds. */
		mp4_poll();
		/* Idle does not count while the words are coming (src/taskhold.h) */
		if (working) task_note(TASK_LYRICS, plat_now_ms());

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		menu_draw(a, head, rows, 3, -1, menu_std_width(a), ZYPEROS_ACCENT);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	lyrrun_cancel();
	music_lyrics_end(st.done > 0);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* MENU > Downloads' Music row: the two runs that get what MP4's songs lack */
static int music_dl_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	const bool net = net_online();

	(void)ctx;
	(void)max;
	*heading = T(S_DOWNLOADS_MUSIC);
	rows[0] = (menu_row){ T(S_SYSMENU_MP4_ART), net ? NULL : MSG_NEEDS_WIFI, net };
	rows[1] = (menu_row){ T(S_SYSMENU_MP4_LYRICS), net ? NULL : MSG_NEEDS_WIFI, net };
	return 2;
}

static menu_result music_dl_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (key != IN_ACCEPT) return MENU_STAY;
	if (sel == 0) album_art_screen(a);
	else if (sel == 1) music_lyrics_get(a);
	return MENU_STAY;
}

void music_downloads(app *a)
{
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a) }, music_dl_build, music_dl_key, NULL);
}

/* ---- the Library --------------------------------------------------------------------- */

typedef enum { LIB_NOW, LIB_LISTS, LIB_ARTISTS, LIB_ALBUMS, LIB_SONGS, LIB_BOOKS, LIB_VIDEOS, LIB_SEARCH, LIB_SHUFFLE,
               LIB_ROWS } lib_row;

/* What Search found of songs and what of videos, a tab each on L1 and R1
 * where it found both */
static ds_tabs g_found_tabs;

static const char *found_tab(int i) { return T(i ? S_SYSMENU_MP4_VIDEOS : S_MP4_LIB_SONGS); }

static bool found_turn(mpage *p, int dir)
{
	return p->turned = ds_tabs_turn(&g_found_tabs, dir, plat_now_ms());
}

static void found_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	album_layout(p, sf, b);
	p->col.y += DS_MORE_H;
	p->rows = (b->media.h - DS_MORE_H) / p->row_h;
}

/* Both, or the one there is. A tab turned leaves the one page for the other. */
static mp4_exit found_pages(app *a, album_ctx *s, const char *heading, const char *query, int videos)
{
	const video_tabs vt = { &g_found_tabs, found_turn };
	const unsigned gen = g_mp4_gen;
	mp4_exit got;
	int at;

	if (!videos) return songs_page(a, s, heading, 0);
	if (!s->n) return video_found_page(a, query, NULL);
	g_found_tabs = (ds_tabs){ .count = 2, .name = found_tab, .ends = true };
	do {
		at = g_found_tabs.at;
		if (at) {
			got = video_found_page(a, query, &vt);
		} else {
			mpage p = songs_list(s, heading, 0);

			p.tabs = &g_found_tabs;
			p.turn = found_turn;
			p.title = query;
			p.layout = found_layout;
			got = mpage_run(a, &p);
		}
	} while (got == MP4_BACK && at != g_found_tabs.at && gen == g_mp4_gen);
	return got;
}

/* Search: a song by its title, its artist or its album, a show, a film or an
 * episode by its name, typed on the keyboard (src/search.h: every word typed,
 * accents and case aside), then what it found, best first: a list of songs
 * that plays, has details and takes a favorite as every list of songs does, and
 * a list of videos. B on a list is the keyboard again with the words still
 * in it; B there is the Library. */
static mp4_exit lib_search(app *a)
{
	static char query[64];
	const unsigned gen = g_mp4_gen;
	album_ctx s = { .album = -1, .artist = -1 };
	char heading[200];
	mp4_exit got = MP4_BACK;

	snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_SEARCH));
	while (got == MP4_BACK && a->running && !want_quit && !g_mp4_gone) {
		kb_result kr = keyboard_search(a, T(S_MP4_SEARCH), query, (int)sizeof query);
		const ms_lib *m;
		sr_item *items, *hits;
		char (*words)[400], (*titles)[160];
		int *songs, found = 0, videos, i, n;

		if (kr == KB_POWER) { power_off(a); got = MP4_CLOSE; break; }
		if (kr != KB_ACCEPT || !query[0]) break;
		/* The library read again under the keyboard: the Library builds
		 * itself again */
		if (g_mp4_gen != gen) { got = MP4_REBUILT; break; }
		/* The songs as they are now, read after the keyboard and searched
		 * before anything polls again: the keyboard's loop reads the card's
		 * index (mp4_poll), which makes the songs anew, so nothing of them
		 * is held across it. A song is found by its title, or by its
		 * artist, album and title together: "low tide first" finds First
		 * Light by Low Tide. */
		m = music();
		n = m ? m->nsongs : 0;
		videos = video_found(query);
		items = malloc((size_t)(n + 1) * sizeof *items);
		hits = malloc((size_t)(n + 1) * sizeof *hits);
		words = malloc((size_t)(n + 1) * sizeof *words);
		titles = malloc((size_t)(n + 1) * sizeof *titles);
		songs = calloc((size_t)n + 1, sizeof *songs);
		if (items && hits && words && titles && songs) {
			for (i = 0; i < n; i++) {
				const ms_song *g = &m->songs[m->az[i]];

				snprintf(titles[i], sizeof titles[i], "%s", g->title);
				snprintf(words[i], sizeof words[i], "%s %s %s", g->artist, g_mp4.albums[g->album].name, g->title);
				items[i] = (sr_item){ titles[i], words[i], 0, m->az[i] };
			}
			found = sr_search(query, items, n, hits, n);
			for (i = 0; i < found && i < n; i++) songs[i] = hits[i].game;
		}
		free(titles);
		free(words);
		free(hits);
		free(items);
		if (!songs) break;
		if (!found && !videos) {
			char msg[192];
			const bool both = n > 0 && ml_count_kind(&g_mp4, ML_VIDEOS) > 0;

			free(songs);
			uisound_play(DS_SOUND_DENY);
			snprintf(msg, sizeof msg, T(both ? S_MP4_ALL_SEARCH_NONE : n > 0 ? S_MP4_SEARCH_NONE : S_MP4_VID_SEARCH_NONE), private_name(query));
			result_message(a, T(S_MP4_SEARCH), msg);
			continue;
		}
		s.songs = songs;
		snprintf(s.name, sizeof s.name, "%s", private_name(query));
		snprintf(s.by, sizeof s.by, "%s", T(S_MP4_SEARCH_KIND));
		album_set(&s, found < n ? found : n);
		got = found_pages(a, &s, heading, query, videos);
		s.songs = NULL;
		free(songs);
	}
	return got;
}

typedef struct {
	lib_row row[LIB_ROWS];
	int     n;
	char    end[24], fact[200];
} lib_ctx;

static int lib_count(mpage *p)
{
	lib_ctx *c = p->ctx;
	const ms_lib *m = music();
	lib_row at = c->n > 0 && p->cursor < c->n ? c->row[p->cursor] : LIB_LISTS;
	int i;

	c->n = 0;
	if (mpage_loaded()) c->row[c->n++] = LIB_NOW;
	if (m && m->nsongs > 0) {
		c->row[c->n++] = LIB_LISTS;
		c->row[c->n++] = LIB_ARTISTS;
		c->row[c->n++] = LIB_ALBUMS;
		c->row[c->n++] = LIB_SONGS;
	}
	if (ml_count_kind(&g_mp4, ML_BOOKS) > 0) c->row[c->n++] = LIB_BOOKS;
	if (ml_count_kind(&g_mp4, ML_VIDEOS) > 0) c->row[c->n++] = LIB_VIDEOS;
	if ((m && m->nsongs > 0) || ml_count_kind(&g_mp4, ML_VIDEOS) > 0) c->row[c->n++] = LIB_SEARCH;
	if (m && m->nsongs > 0) c->row[c->n++] = LIB_SHUFFLE;
	/* The row the cursor was on stays under it when Now Playing's comes
	 * or goes above it */
	for (i = 0; i < c->n; i++)
		if (c->row[i] == at) p->cursor = i;
	return c->n;
}

static const char *lib_name_of(void *ctx, int i)
{
	static const str_id NAME[LIB_ROWS] = {
		S_MP4_LIB_NOW, S_MP4_LIB_PLAYLISTS, S_MP4_LIB_ARTISTS, S_SYSMENU_MP4_ALBUMS, S_MP4_LIB_SONGS, S_SYSMENU_MP4_AUDIOBOOKS,
		S_SYSMENU_MP4_VIDEOS, S_MP4_SEARCH, S_SYSMENU_MP4_SHUFFLE,
	};

	return T(NAME[((lib_ctx *)ctx)->row[i]]);
}

static const char *lib_end_of(void *ctx, int i)
{
	lib_ctx *c = ctx;
	const ms_lib *m = music();
	int n = -1;

	switch (c->row[i]) {
	case LIB_ARTISTS: n = m ? m->nartists : 0; break;
	case LIB_ALBUMS:  n = ml_count_kind(&g_mp4, ML_MUSIC); break;
	case LIB_SONGS:   n = m ? m->nsongs : 0; break;
	case LIB_BOOKS:   n = ml_count_kind(&g_mp4, ML_BOOKS); break;
	case LIB_VIDEOS:  n = ml_count_kind(&g_mp4, ML_VIDEOS); break;
	default: break;
	}
	c->end[0] = '\0';
	if (n >= 0) snprintf(c->end, sizeof c->end, "%d", n);
	return c->end;
}

static void lib_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	static const ui_glyph MARK[LIB_ROWS] = {
		UI_GLYPH_PLAY, UI_GLYPH_LIST, UI_GLYPH_PERSON, UI_GLYPH_DISC, UI_GLYPH_NOTE, UI_GLYPH_BOOK, UI_GLYPH_FILM,
		UI_GLYPH_SEARCH, UI_GLYPH_SHUFFLE,
	};

	(void)focus;
	ui_glyph_draw(r, MARK[((lib_ctx *)ctx)->row[i]], box.x + DS_HINT_GLYPH / 2, box.y + box.h / 2,
	              DS_HINT_GLYPH, ink);
}

static void lib_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	(void)sf;
	/* The List view's column: its plate ends where the List's does */
	p->col = (SDL_Rect){ b->list.x, b->list.y, b->list.w - DS_ROWS_PLATE_OUT, 0 };
	p->rows = b->rows;
}

/* Up to four albums of `kind` for a row's picture, spread over the shelf so
 * they are not one artist's; how many */
static int lib_pick(ml_kind kind, int out[4])
{
	int have = ml_count_kind(&g_mp4, kind), n = 0, i, seen = 0;

	for (i = 0; i < g_mp4.nalbums && n < 4 && have > 0; i++) {
		if (g_mp4.albums[i].kind != kind) continue;
		if (have <= 4 || seen % ((have + 3) / 4) == 0) out[n++] = i;
		seen++;
	}
	return n;
}

/* What the focused row holds, in the List view's media box: the cover that
 * plays, or four of the row's covers; over its foot the row's fact and A's
 * word, on the ground so they read over any cover */
static void lib_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	lib_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	const ms_lib *m = music();
	TTF_Font *chrome = page_font(PAGE_CHROME);
	SDL_Rect box = b->media, band;
	lib_row row = p->n > 0 ? c->row[p->cursor] : LIB_ROWS;
	const char *word = T(S_GAMES_OPEN);
	char fit[LB_LINE], len[48];
	int al[4], n = 0, i, aw;

	(void)sf; (void)wait;
	if (row == LIB_ROWS) return;
	c->fact[0] = '\0';
	ui_lift(r, &box, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (row == LIB_NOW) {
		const mu_now *mn = mp4c_now();
		int now_al = ml_album_of(&g_mp4, mp4c_track(mn->index));

		if (now_al >= 0) mpage_cover(a, now_al, MPAGE_COVER_PX, box);
		if (mn->artist[0]) snprintf(c->fact, sizeof c->fact, "%s \xc2\xb7 %s", mn->title, mn->artist);
		else snprintf(c->fact, sizeof c->fact, "%s", mn->title);
	} else {
		n = lib_pick(row == LIB_BOOKS ? ML_BOOKS : row == LIB_VIDEOS ? ML_VIDEOS : ML_MUSIC, al);
		if (n == 1) mpage_cover(a, al[0], MPAGE_COVER_PX, box);
		for (i = 0; i < 4 && n > 1; i++)
			mpage_cover(a, al[i % n], MPAGE_QUAD_PX,
			         (SDL_Rect){ box.x + (i % 2) * (box.w / 2), box.y + (i / 2) * (box.h / 2), box.w / 2, box.h / 2 });
		if (row == LIB_ARTISTS && m) snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ARTISTS, m->nartists), m->nartists);
		if (row == LIB_ALBUMS) {
			n = ml_count_kind(&g_mp4, ML_MUSIC);
			snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ALBUMS, n), n);
		}
		if ((row == LIB_SONGS || row == LIB_SHUFFLE) && m) {
			/* How long they all play, where the index knows: the row has
			 * their count at its end already, and both do not fit beside
			 * A's word in every language */
			mpage_length(m->total_ms, len, sizeof len);
			if (len[0]) snprintf(c->fact, sizeof c->fact, "%s", len);
			else snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_SONGS, m->nsongs), m->nsongs);
		}
		if (row == LIB_SHUFFLE) word = T(S_MP4_HINT_PLAY);
	}
	/* A's word and the fact over the picture's foot */
	band = (SDL_Rect){ box.x, box.y + box.h - DS_LINE_LABEL, box.w, DS_LINE_LABEL };
	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 232);
	SDL_RenderFillRect(r, &band);
	aw = page_hint_width("A", word, true);
	page_hint_fade(r, "A", word, band.x + DS_SECTION, band.y + band.h / 2, true, false, 255);
	if (c->fact[0]) {
		ui_fit_text(chrome, c->fact, fit, sizeof fit, band.w - aw - 3 * DS_SECTION);
		ui_text(r, chrome, fit, band.x + band.w - DS_SECTION, ui_cap_y(chrome, band.y + band.h / 2), 1, UI_TEXT_SOFT);
	}
}

static int lib_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[1] = (key_hint){ "MENU", T(S_HOME_SETTINGS) };
	return 2;
}

static bool lib_accept(app *a, mpage *p, mp4_exit *how)
{
	lib_ctx *c = p->ctx;
	mp4_exit got = MP4_BACK;

	switch (c->row[p->cursor]) {
	case LIB_NOW:     got = mp4_now_screen(a); break;
	case LIB_LISTS:   got = playlists_page(a); break;
	case LIB_ARTISTS: got = artists_page(a); break;
	case LIB_ALBUMS:  got = mp4_shelf_kind(a, ML_MUSIC); break;
	case LIB_SONGS:   got = all_songs_page(a); break;
	case LIB_BOOKS:   got = mp4_shelf_kind(a, ML_BOOKS); break;
	case LIB_VIDEOS:  got = video_library(a, false); break;
	case LIB_SEARCH:  got = lib_search(a); break;
	case LIB_SHUFFLE: if (mp4_shuffle_all()) got = mp4_now_screen(a); break;
	default: break;
	}
	/* A page under this one that was read again is only left: the Library
	 * builds its rows again each pass */
	if (got == MP4_CLOSE) { *how = MP4_CLOSE; return true; }
	return false;
}

mp4_exit music_library(app *a, bool now)
{
	lib_ctx c = { .n = 0 };
	mpage p = {
		.ctx = &c, .count = lib_count, .name_of = lib_name_of, .end_of = lib_end_of, .lead = lib_lead,
		.layout = lib_layout, .side = lib_side, .hints = lib_hints, .accept = lib_accept,
		.row_h = GL_ROW_H, .lead_w = DS_HINT_GLYPH + DS_SECTION,
	};
	mp4_exit how;

	g_mpage_app = a;
	mp4idx_open();
	snprintf(p.heading, sizeof p.heading, "MP4 / %s", T(S_MP4_LIB_TITLE));
	/* Opened on something playing: straight to it, and SELECT there, over
	 * your PICO-8, closes MP4 as it opened it (one button in, the same
	 * button out) */
	g_mp4_paged = false;
	if (now && mpage_loaded()) {
		how = mp4_now_screen(a);
		if (how == MP4_CLOSE) return MP4_CLOSE;
	}
	/* A library read again under the Library is only listed again */
	g_mp4_paged = g_mpage_shot < 0;
	do { how = mpage_run(a, &p); } while (how == MP4_REBUILT && a->running && !want_quit);
	g_mp4_paged = false;
	return how;
}

/* ---- shots (--music PAGE [N [ROW]], tools/i18n-shots.py) ----------------------------- */

/* --nowplaying ALBUM [TRACK [SECONDS]] with --music: that album's song as
 * the one that plays, with no daemon */
static void shot_playing(muq_mode mode)
{
	const ml_album *al;
	const char **paths;
	mu_now mn = { 0 };
	int i, ar, t;

	if (shot_np < 0 || shot_np >= g_mp4.nalbums) return;
	al = &g_mp4.albums[shot_np];
	if (al->n <= 0 || !(paths = calloc((size_t)al->n, sizeof *paths))) return;
	t = shot_np_track < al->n ? shot_np_track : al->n - 1;
	for (i = 0; i < al->n; i++) paths[i] = g_mp4.tracks[al->first + i].path;
	ar = mp4_artist_of(shot_np);
	mn.state = shot_np_paused ? MU_PAUSED : MU_PLAYING;
	if (!video_title(paths[t], mn.title, sizeof mn.title))
		snprintf(mn.title, sizeof mn.title, "%s", g_mp4.tracks[al->first + t].name);
	snprintf(mn.artist, sizeof mn.artist, "%s", g_mp4.artists[ar].name);
	snprintf(mn.album, sizeof mn.album, "%s", al->name);
	mn.at = shot_np_at;
	mn.len = 236.0;
	mp4c_shot_now(paths, al->n, t, mode, &mn);
	free(paths);
}

/* A song's details over the first album's page: `kind` 0 a page's (the song
 * under the cursor), 1 Now Playing's (the song that plays, its Mode
 * `turn` % 4 and its Sleep Timer `turn` / 4), 2 a playlist page's */
static void more_shot(app *a, int kind, int turn)
{
	const ms_lib *m = music();
	more_ctx c = { .picked = -1, .in_list = kind == 2 ? "Road Trip" : NULL, .queue_at = kind == 3 ? 1 : -1 };
	bottom_run b = { .ctx = &c };
	const char *path = kind == 1 ? mp4c_track(mp4c_now()->index) : m && m->nsongs ? g_mp4.tracks[m->songs[m->order[0]].track].path : NULL;

	if (kind == 1) slp_set(&g_sleep, (slp_kind)(turn / MUQ_MODES % SLP_KINDS), plat_now_ms());
	if (!m || !more_fill(&c, m, path, kind == 1)) return;
	more_rows(&b);
	b.m.line[0] = c.by;
	b.m.line[1] = c.facts;
	b.m.nlines = !c.by[0] ? 0 : c.facts[0] ? 2 : 1;
	g_mpage_shot = 0;
	music_album_page(a, 0);
	/* On a playlist's page `turn` is the cursor's row, so the rows past
	 * the sixth (Move Down) come into sight */
	b.m.sel = kind == 1 ? b.m.nrows - 1 : kind == 2 && turn < b.m.nrows ? turn : 0;
	b.m.first = ds_bottom_menu_first(0, b.m.sel, b.m.nrows);
	ds_bottom_menu_draw(a->r, &b.m, anim_now());
}

void music_shot(app *a, const char *page, int arg, int row)
{
	static const str_id SAID[] = {
		S_MP4_SAID_NEXT, S_MP4_SAID_ADDED, S_MP4_SAID_REMOVED, S_MP4_SAID_FAV, S_MP4_SAID_UNFAV,
		S_MP4_SAID_LISTED, S_MP4_SAID_ALREADY, S_MP4_SAID_UNLISTED,
	};
	const ms_lib *m = music();

	g_mpage_shot = row;
	shot_playing(!strcmp(page, "more") && arg == 1 ? (muq_mode)(row % MUQ_MODES) : MUQ_IN_ORDER);
	if (!strncmp(page, "video-", 6)) { video_shot(a, page + 6, arg, row); return; }
	if (!strcmp(page, "library")) music_library(a, false);
	else if (!strcmp(page, "artists")) artists_page(a);
	else if (!strcmp(page, "songs")) all_songs_page(a);
	else if (!strcmp(page, "playlists")) playlists_page(a);
	else if (!strcmp(page, "lyrics")) music_lyrics(a);
	else if (!strcmp(page, "upnext")) music_up_next(a);
	else if (!strcmp(page, "artist") && m && arg < m->nartists) artist_page(a, arg);
	else if (!strcmp(page, "album")) music_album_page(a, arg);
	else if (!strcmp(page, "more")) more_shot(a, arg, row);
	else if (!strcmp(page, "playlist-more")) {
		/* X on one of the card's own playlists: its Rename and Delete,
		 * over the playlists */
		const ds_bottom_row rows[2] = { { .word = T(S_MP4_PL_RENAME) }, { .word = T(S_MP4_PL_DELETE) } };
		const ds_bottom_menu bm = { .title = "Road Trip", .row = rows, .nrows = 2 };

		g_mpage_shot = KL_KEPT;
		playlists_page(a);
		ds_bottom_menu_draw(a->r, &bm, anim_now());
	}
	else if (!strcmp(page, "playlist") && m) {
		/* A list ZyperOS keeps (0 the favorites ... 3 the most played), or
		 * from 4 the card's own, by name */
		static lists_ctx c;
		mpage p = { .ctx = &c, .cursor = arg };
		mp4_exit how;

		lists_count(&p);
		g_mpage_shot = 0;
		if (arg < KL_KEPT + c.n) lists_accept(a, &p, &how);
	} else if (!strcmp(page, "said") && arg >= 0 && arg < (int)(sizeof SAID / sizeof SAID[0])) {
		/* What a key said, in its toast over an album's page */
		char text[PL_NAME + 64];

		snprintf(text, sizeof text, T(SAID[arg]), "Road Trip");
		g_mpage_shot = 0;
		music_album_page(a, 0);
		mpage_say(text);
		hometoast_shot(a->r);
	} else if (!strcmp(page, "search") && m && m->nsongs > 0) {
		/* What Search found for words typed: the first album's songs */
		album_ctx s = { .album = -1, .artist = -1 };
		char heading[200];
		int i, n = m->albums[0].n;

		if ((s.songs = calloc((size_t)n + 1, sizeof *s.songs))) {
			for (i = 0; i < n; i++) s.songs[i] = m->order[m->albums[0].first + i];
			snprintf(s.name, sizeof s.name, "%s", private_name("light"));
			snprintf(s.by, sizeof s.by, "%s", T(S_MP4_SEARCH_KIND));
			album_set(&s, n);
			snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_SEARCH));
			g_mpage_shot = 0;
			/* 1: where it found videos too; 2: on their tab */
			if (arg == 1) found_pages(a, &s, heading, "light", 1);
			else if (arg == 2) {
				const video_tabs vt = { &g_found_tabs, found_turn };

				g_found_tabs = (ds_tabs){ .at = 1, .count = 2, .name = found_tab, .ends = true };
				video_found_page(a, "the", &vt);
			}
			else songs_page(a, &s, heading, 0);
			free(s.songs);
		}
	}
	g_mpage_shot = -1;
}
