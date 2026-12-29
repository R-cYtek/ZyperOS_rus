/* SPDX-License-Identifier: GPL-3.0-only */
/* "This path is now that path" (src/pathmove.h) and MP4's files that
 * listen to it (src/mp4moved.h), on a card made here. An album straight in
 * Music/ goes under its artist, and the playlists, the favorites, the plays
 * and the queue kept for the next start name its songs where they are after
 * it, a computer's own lines and the other songs as they were. The power is
 * cut at each step in turn, and the next start leaves the folder and every
 * store on one side: all as before, or all as after. A listener that cannot
 * write and a card that refuses leave everything as before. A move the card
 * has already is said, said twice, and kept for the next start while a
 * listener cannot write, five starts at the most. Nothing is written over,
 * and a song that goes to another card keeps its line. */
#include <errno.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/mp4hand.h"
#include "../src/mp4moved.h"
#include "../src/mp4plays.h"
#include "../src/mp4resume.h"
#include "../src/pathmove.h"
#include "../src/playlist.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

#define FROM   "Music/Trompe Le Monde"
#define TO     "Music/Pixies/Trompe Le Monde"
#define COVER  "Music/.media/Trompe Le Monde.jpg"
#define COVER2 "Music/Pixies/.media/Trompe Le Monde.jpg"
#define S1     "01 Planet of Sound.mp3"
#define S2     "02 Alec Eiffel.mp3"
/* A folder whose name begins as the album's does, and is another */
#define NEAR   "Music/Trompe Le Monde 2/01 Other.mp3"
#define OTHER  "Music/Low Tide/First Light/01 First Light.mp3"

#define NOTE   ".zyperos/paths-moved"

/* A playlist as a computer's player wrote it: its own notes, a song of the
 * album with a note, a song on the computer's disk, and two other songs */
static const char ROAD[] =
	"#EXTM3U\n"
	"#PLAYLIST:Road\n"
	"#EXTINF:227,Pixies - Planet of Sound\n"
	"../Trompe Le Monde/" S1 "\n"
	"/Users/me/Music/elsewhere.mp3\n"
	"../Trompe Le Monde 2/01 Other.mp3\n"
	"../Low Tide/First Light/01 First Light.mp3\n";
static const char FAVS[]  = "#EXTM3U\n../Trompe Le Monde/" S2 "\n../Low Tide/First Light/01 First Light.mp3\n";
static const char QUIET[] = "#EXTM3U\n../Low Tide/First Light/01 First Light.mp3\n";

static void file(const char *card, const char *rel, const char *text)
{
	char path[1200], *slash;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", card, rel);
	for (slash = path + strlen(card) + 1; (slash = strchr(slash, '/')); slash++) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
	if (!(f = fopen(path, "wb"))) { CHECK(0, "%s was not made", rel); return; }
	fputs(text, f);
	fclose(f);
}

static bool there(const char *card, const char *rel)
{
	char path[1200];

	snprintf(path, sizeof path, "%s/%s", card, rel);
	return access(path, F_OK) == 0;
}

/* The file's text, at most `n - 1` bytes of it; "" for none */
static const char *text(const char *card, const char *rel, char *out, size_t n)
{
	char path[1200];
	size_t got = 0;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", card, rel);
	if ((f = fopen(path, "rb"))) { got = fread(out, 1, n - 1, f); fclose(f); }
	out[got] = '\0';
	return out;
}

static void plays_file(const char *card, char *out, size_t n) { snprintf(out, n, "%s/Music/%s", card, MP_FILE); }

/* A card with the album straight in Music/ and every store naming its songs */
static void card_make(char *card, size_t n)
{
	char path[1200];
	mp_plays p = { 0 };
	mp4hand h;

	static char note[1200], kept[64];

	snprintf(card, n, "/tmp/zyperos-pathmove-XXXXXX");
	if (!mkdtemp(card)) { CHECK(0, "no folder for the card"); exit(1); }
	/* The card these listeners' files are on, and where the note is kept */
	snprintf(kept, sizeof kept, "%s", card);
	mp4moved_card(kept);
	pm_root(NULL);
	pm_root(kept);
	file(card, ".zyperos/here", "");
	snprintf(note, sizeof note, "%s/" NOTE, card);
	pm_note_at(note);
	file(card, FROM "/" S1, "one");
	file(card, FROM "/" S2, "two");
	file(card, NEAR, "near");
	file(card, OTHER, "other");
	file(card, COVER, "cover");
	file(card, PL_DIR "/Road.m3u8", ROAD);
	file(card, PL_DIR "/Favorites.m3u8", FAVS);
	file(card, PL_DIR "/Quiet.m3u8", QUIET);

	plays_file(card, path, sizeof path);
	mp_bump(&p, FROM "/" S1, 1000);
	mp_bump(&p, FROM "/" S1, 2000);
	mp_bump(&p, OTHER, 1500);
	mp_bump(&p, NEAR, 500);
	CHECK(mp_save(path, &p), "the plays were not written");
	mp_free(&p);

	memset(&h, 0, sizeof h);
	h.state = MH_PAUSED;
	h.speed = 1.0;
	h.n = 3;
	h.pos = 1;
	h.order = malloc(3 * sizeof *h.order);
	h.track = malloc(3 * sizeof *h.track);
	h.order[0] = 0; h.order[1] = 1; h.order[2] = 2;
	h.track[0] = strdup(OTHER);
	h.track[1] = strdup(FROM "/" S2);
	h.track[2] = strdup(NEAR);
	snprintf(h.root, sizeof h.root, "%s", card);
	snprintf(path, sizeof path, "%s/%s", card, MP4RESUME_LIST);
	CHECK(mp4hand_write(path, &h), "the queue kept for the next start was not written");
	mp4hand_free(&h);
}

static void card_drop(const char *card)
{
	char cmd[1300];

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
	if (system(cmd) != 0) fprintf(stderr, "note: %s was left\n", card);
}

/* Which side one store is on: 1 it names the album's songs at `TO`, 0 at
 * `FROM`, -1 neither or both. `what` names it in a failure. */
static int side(bool at_from, bool at_to, const char *what, const char *when)
{
	if (at_from != at_to) return at_to ? 1 : 0;
	CHECK(0, "%s: %s names the album's songs %s", when, what, at_from ? "in both places" : "in neither place");
	return -1;
}

/* The card's side: 1 the folder and every store after the move, 0 all
 * before it; -1 (and failures said) when they are not on one side, a song or
 * line that is not the album's changed, or the move is still written down. */
static int card_side(const char *card, const char *when)
{
	char path[1200], buf[4096];
	const int folder = side(there(card, FROM "/" S1), there(card, TO "/" S1), "the card", when);
	int got[5], i, all = folder;
	pl_list l = { 0 };
	mp_plays p = { 0 };
	mp4hand h;
	bool a = false, b = false;

	/* Road: its second line of a song is the album's; the rest as written */
	CHECK(pl_read(card, "Road", &l) && l.n == 3 && !l.part, "%s: Road has %d songs", when, l.n);
	got[0] = l.n == 3 ? side(!strcmp(l.songs[0], FROM "/" S1), !strcmp(l.songs[0], TO "/" S1), "Road", when) : -1;
	CHECK(l.n == 3 && !strcmp(l.songs[1], NEAR) && !strcmp(l.songs[2], OTHER), "%s: Road's other songs changed", when);
	pl_free(&l);
	text(card, PL_DIR "/Road.m3u8", buf, sizeof buf);
	CHECK(strstr(buf, "#PLAYLIST:Road\n#EXTINF:227,Pixies - Planet of Sound\n../") &&
	      strstr(buf, S1 "\n/Users/me/Music/elsewhere.mp3\n../Trompe Le Monde 2/01 Other.mp3\n"),
	      "%s: Road lost a line that is no song of the card:\n%s", when, buf);

	CHECK(pl_read(card, PL_FAVORITES, &l) && l.n == 2, "%s: the favorites have %d songs", when, l.n);
	got[1] = l.n == 2 ? side(!strcmp(l.songs[0], FROM "/" S2), !strcmp(l.songs[0], TO "/" S2), "the favorites", when) : -1;
	CHECK(l.n == 2 && !strcmp(l.songs[1], OTHER), "%s: the favorites' other song changed", when);
	pl_free(&l);

	CHECK(!strcmp(text(card, PL_DIR "/Quiet.m3u8", buf, sizeof buf), QUIET), "%s: a playlist with no song of the album changed", when);

	plays_file(card, path, sizeof path);
	CHECK(mp_load(path, &p) && p.n == 3, "%s: the plays have %d songs", when, p.n);
	for (i = 0; i < p.n; i++) {
		if (!strcmp(p.plays[i].song, FROM "/" S1)) a = true;
		if (!strcmp(p.plays[i].song, TO "/" S1)) b = true;
		if (!strcmp(p.plays[i].song, FROM "/" S1) || !strcmp(p.plays[i].song, TO "/" S1))
			CHECK(p.plays[i].count == 2 && p.plays[i].last == 2000, "%s: the song's plays are %d, last %lld", when,
			      p.plays[i].count, p.plays[i].last);
	}
	got[2] = side(a, b, "the plays", when);
	mp_free(&p);

	snprintf(path, sizeof path, "%s/%s", card, MP4RESUME_LIST);
	if (mp4hand_read(path, &h) && h.n == 3) {
		got[3] = side(!strcmp(h.track[1], FROM "/" S2), !strcmp(h.track[1], TO "/" S2), "the queue kept", when);
		CHECK(!strcmp(h.track[0], OTHER) && !strcmp(h.track[2], NEAR) && h.pos == 1 && h.state == MH_PAUSED,
		      "%s: the queue kept changed where it is not the album's", when);
	} else {
		CHECK(0, "%s: the queue kept for the next start is not read", when);
		got[3] = -1;
	}
	mp4hand_free(&h);

	got[4] = side(there(card, COVER), there(card, COVER2), "the cover", when);
	for (i = 0; i < 5; i++)
		if (got[i] != folder) {
			static const char *const NAME[] = { "Road", "the favorites", "the plays", "the queue kept", "the cover" };

			if (got[i] >= 0 && folder >= 0)
				CHECK(0, "%s: the folder is %s the move and %s is %s it", when, folder ? "after" : "before", NAME[i],
				      got[i] ? "after" : "before");
			all = -1;
		}
	CHECK(!there(card, NOTE), "%s: the move is still written down", when);
	CHECK(there(card, NEAR) && there(card, OTHER), "%s: another folder's song is gone", when);
	return all;
}

static bool card_rename(const char *card, const char *from, const char *to)
{
	char a[1200], b[1200];

	snprintf(a, sizeof a, "%s/%s", card, from);
	snprintf(b, sizeof b, "%s/%s", card, to);
	return rename(a, b) == 0;
}

static bool song_is(const char *card, const char *list, int i, const char *song)
{
	pl_list l = { 0 };
	bool is;

	pl_read(card, list, &l);
	is = i < l.n && !strcmp(l.songs[i], song);
	pl_free(&l);
	return is;
}

/* The album's move as a go: the folder, then its cover. `back` turns it
 * round. The paths are whole, in `buf`. */
static int album_go(const char *card, pm_pair go[2], char buf[4][1200], bool back)
{
	snprintf(buf[0], 1200, "%s/%s", card, back ? TO : FROM);
	snprintf(buf[1], 1200, "%s/%s", card, back ? FROM : TO);
	snprintf(buf[2], 1200, "%s/%s", card, back ? COVER2 : COVER);
	snprintf(buf[3], 1200, "%s/%s", card, back ? COVER : COVER2);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[2], buf[3] };
	return 2;
}

static int album_move(const char *card, bool back)
{
	char buf[4][1200];
	pm_pair go[2];

	return pm_move(go, album_go(card, go, buf, back));
}

/* The move, whole */
static void whole(void)
{
	char card[64], asked[1200];
	mp_plays misses = { 0 };
	const unsigned long long query = 0xfedcba9876543210ULL;

	card_make(card, sizeof card);
	snprintf(asked, sizeof asked, "%s/Music/" MP_LYR_ASKED, card);
	CHECK(mp_miss(&misses, FROM "/" S1, 1700000000, query) && mp_save(asked, &misses), "the lyrics miss was not written");
	mp_free(&misses);
	CHECK(card_side(card, "a card made") == 0, "the card made here is not all before the move");
	CHECK(pm_recover(), "a card with no move written down has one");
	CHECK(album_move(card, false) == 2, "the album was not moved");
	CHECK(card_side(card, "after the move") == 1, "the move left the card on two sides");
	CHECK(there(card, TO "/" S2) && !there(card, FROM), "the album's folder is not whole in its new place");
	CHECK(mp_load_misses(asked, &misses) && !misses.part && misses.n == 1 &&
	      !strcmp(misses.plays[0].song, TO "/" S1) && misses.plays[0].last == 1700000000 &&
	      misses.plays[0].query == query, "the lyrics miss did not keep its time and request at the new path");
	mp_free(&misses);
	/* Again: there is no such folder now, and nothing changes */
	CHECK(album_move(card, false) == 0 && card_side(card, "asked again") == 1, "a second move changed something");
	/* And back, which is the same call turned round */
	CHECK(album_move(card, true) == 2 && card_side(card, "moved back") == 0, "the move back left the card on two sides");
	card_drop(card);
}

/* The power cut at each step in turn: the next start settles it */
static void cuts(void)
{
	int at, before = 0, after = 0;

	for (at = 1; at < 64; at++) {
		char card[64], when[64];
		int r, s;

		card_make(card, sizeof card);
		snprintf(when, sizeof when, "cut at step %d", at);
		pm_cut = at;
		r = album_move(card, false);
		pm_cut = 0;
		if (r != -2) {
			/* Past its last step: the move ran whole */
			CHECK(r == 2 && at > 4, "the move has %d steps to cut at", at - 1);
			card_drop(card);
			break;
		}
		CHECK(pm_recover(), "%s: the next start did not settle the move", when);
		s = card_side(card, when);
		CHECK(s >= 0, "%s: the card is on two sides after the next start", when);
		if (s == 0) before++;
		if (s == 1) after++;
		/* Settled twice is settled */
		CHECK(pm_recover() && card_side(card, when) == s, "%s: a second start changed it", when);
		/* A move taken back can be made after it */
		if (s == 0)
			CHECK(album_move(card, false) == 2 && card_side(card, when) == 1, "%s: the move could not be made after it", when);
		card_drop(card);
	}
	CHECK(before >= 2 && after >= 1, "the cuts gave %d cards before the move and %d after it", before, after);
}

/* A move the card has, said, and the power cut at each step of the saying:
 * the next start says the rest, and nothing twice that matters */
static void told_cuts(void)
{
	int at, done = 0;

	for (at = 1; at < 64; at++) {
		char card[64], when[64], buf[4][1200], dir[1200];
		pm_pair go[2];
		int r;

		card_make(card, sizeof card);
		snprintf(when, sizeof when, "a said move cut at step %d", at);
		album_go(card, go, buf, false);
		mkdir((snprintf(dir, sizeof dir, "%s/Music/Pixies", card), dir), 0755);
		mkdir((snprintf(dir, sizeof dir, "%s/Music/Pixies/.media", card), dir), 0755);
		CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
		pm_cut = at;
		r = pm_moved(go, 2);
		pm_cut = 0;
		if (r != -2) {
			CHECK(r == 2 && at > 1, "a said move has %d steps to cut at", at - 1);
			CHECK(card_side(card, when) == 1, "a said move left the card on two sides");
			card_drop(card);
			break;
		}
		CHECK(pm_recover() && card_side(card, when) == 1, "%s: the next start did not finish it", when);
		done++;
		card_drop(card);
	}
	CHECK(done >= 1, "a said move was cut at no step");
}

/* A listener of the check's own, told after MP4's files. While `g_refuse`
 * it says no to a go whose first pair leaves FROM; while `g_refuse_all`, to
 * every go. It keeps where each go it took was going, in order. */
static bool g_refuse, g_refuse_all, g_refuse_back, g_lost;
static int  g_asked, g_nheard, g_gone;
static char g_heard[8][1200];
/* Its own store: two whole paths, each moved by a go it takes as a
 * playlist's line is */
static char g_kept[2][1200];
static bool stubborn(const pm_pair *p, int n)
{
	const size_t fl = strlen(p[0].from), el = strlen(FROM);
	char now[2][1200];
	int i;

	g_asked++;
	if (g_refuse_all || (g_refuse && fl >= el && !strcmp(p[0].from + fl - el, FROM))) return false;
	/* A go that brings the album back to FROM */
	if (g_refuse_back && strlen(p[0].to) >= el && !strcmp(p[0].to + strlen(p[0].to) - el, FROM)) return false;
	if (g_nheard < 8) snprintf(g_heard[g_nheard++], sizeof g_heard[0], "%s", p[0].to);
	/* The whole go at once: both by what they were before it */
	for (i = 0; i < 2; i++)
		if (!pm_path(p, n, g_kept[i], now[i], sizeof now[i])) snprintf(now[i], sizeof now[i], "%s", g_kept[i]);
	for (i = 0; i < 2; i++) snprintf(g_kept[i], sizeof g_kept[i], "%s", now[i]);
	return true;
}
static bool stubborn_gone(const char *const *path, int n)
{
	int i;

	g_gone += n;
	/* What it keeps for a place that is gone goes with it */
	for (i = 0; i < 2; i++)
		if (pm_in(path, n, g_kept[i])) g_kept[i][0] = '\0';
	return true;
}
static bool stubborn_lost(void) { return g_lost; }
static const pm_listener STUBBORN = { .name = "a listener of the check's", .moved = stubborn, .removed = stubborn_gone,
                                      .lost = stubborn_lost };

/* What stops a move leaves everything as it was */
static void refused(void)
{
	char card[64], path[1200], buf[4][1200];
	pm_pair go[2];

	/* A listener that cannot write, asked after the card's own */
	card_make(card, sizeof card);
	g_refuse = true;
	g_asked = 0;
	CHECK(album_move(card, false) == 0 && g_asked == 2, "a listener said no and the move went on (asked %d times)", g_asked);
	CHECK(card_side(card, "a listener that says no") == 0, "a listener said no and something changed");
	g_refuse = false;
	CHECK(album_move(card, false) == 2 && card_side(card, "the listener says yes") == 1, "the move after it failed");
	card_drop(card);

	/* The card refuses: the artist's name is a file's */
	card_make(card, sizeof card);
	file(card, "Music/Pixies", "a file");
	CHECK(album_move(card, false) == 0, "an album moved into a file");
	CHECK(card_side(card, "a card that refuses") == 0, "the card refused and something changed");
	card_drop(card);

	/* A playlist that is not text (a computer's) has the album's song in
	 * what was read. Nothing ever writes such a file, so it is passed over:
	 * the album moves, every other list follows, that file is as it was,
	 * and nothing is kept for a later time. Answered as "could not be
	 * written", it kept every later move from every list, for ever. */
	card_make(card, sizeof card);
	snprintf(path, sizeof path, "%s/" PL_DIR "/Broken.m3u8", card);
	{
		static const char broken[] = "../Trompe Le Monde/" S1 "\n\0../Low Tide/x.mp3\n";
		char got[sizeof broken];
		FILE *f = fopen(path, "wb");
		size_t len = 0;

		if (f) { fwrite(broken, 1, sizeof broken - 1, f); fclose(f); }
		CHECK(album_move(card, false) == 2 && pm_owed() == 0, "a playlist that is never written held the album's move");
		CHECK(card_side(card, "a playlist not read whole") == 1, "the other lists did not follow past a playlist that is never written");
		if ((f = fopen(path, "rb"))) { len = fread(got, 1, sizeof got, f); fclose(f); }
		CHECK(len == sizeof broken - 1 && !memcmp(got, broken, len), "a playlist that was not read whole was written");
		/* A song of it renamed on the page: said, taken by all, nothing kept */
		CHECK(card_rename(card, TO "/" S2, TO "/Renamed.mp3"), "the check could not rename a song");
		snprintf(buf[0], 1200, "%s/" TO "/" S2, card);
		snprintf(buf[1], 1200, "%s/" TO "/Renamed.mp3", card);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(pm_moved(go, 1) == 1 && pm_owed() == 0, "a playlist that is never written kept a go for ever");
	}
	card_drop(card);

	/* A playlist that is there and cannot be opened now may be read later:
	 * the go is kept for the playlists, and taken when the file opens.
	 * (Nothing refuses root a file, so there this row is passed over.) */
	if (geteuid() != 0) {
		card_make(card, sizeof card);
		snprintf(path, sizeof path, "%s/" PL_DIR "/Road.m3u8", card);
		CHECK(chmod(path, 0) == 0, "the check could not close a playlist");
		CHECK(card_rename(card, FROM "/" S1, FROM "/Renamed.mp3"), "the check could not rename a song");
		snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
		snprintf(buf[1], 1200, "%s/" FROM "/Renamed.mp3", card);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "a go was not kept for a playlist that could not be opened");
		CHECK(chmod(path, 0644) == 0 && pm_recover() && pm_owed() == 0, "the kept go was not taken when the playlist opened");
		CHECK(song_is(card, "Road", 0, FROM "/Renamed.mp3"), "a playlist that could not be opened lost the go");
		card_drop(card);
	} else {
		printf("skipped: a playlist that cannot be opened, root opens any\n");
	}

	/* The same for the other files: a record of plays and a kept queue that
	 * are not what they should be hold nothing */
	card_make(card, sizeof card);
	file(card, MP4RESUME_LIST, "not a queue at all\n");
	file(card, "Music/" MP_LYR_ASKED, "not a record\nplay\tx\n");
	CHECK(album_move(card, false) == 2 && pm_owed() == 0 && there(card, TO "/" S1), "a kept queue or a record that is not one held the album's move");
	CHECK(song_is(card, "Road", 0, TO "/" S1) && song_is(card, PL_FAVORITES, 0, TO "/" S2), "the lists did not follow past them");
	card_drop(card);

	/* Where it is going is there, it is not there, it goes into itself */
	card_make(card, sizeof card);
	file(card, TO "/x.mp3", "x");
	CHECK(album_move(card, false) == 0 && there(card, FROM "/" S1), "an album moved over another");
	snprintf(buf[0], 1200, "%s/Music/None", card);
	snprintf(buf[1], 1200, "%s/Music/Pixies/None", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_move(go, 1) == 0, "a folder that is not there moved");
	snprintf(buf[0], 1200, "%s/" FROM, card);
	snprintf(buf[1], 1200, "%s/" FROM "/Inside", card);
	snprintf(buf[2], 1200, "%s/Music/TROMPE LE MONDE/In", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[0], buf[2] };
	CHECK(pm_move(go, 1) == 0 && pm_move(go + 1, 1) == 0 && there(card, FROM "/" S1), "a folder moved into itself");
	go[0] = (pm_pair){ "Music/x", "Music/y" };
	CHECK(pm_move(go, 1) == 0 && pm_moved(go, 1) == -1, "a path that is not whole was taken");
	CHECK(!there(card, NOTE), "a move that never began is written down");
	card_drop(card);

	/* A note that was never written whole: nothing had begun */
	card_make(card, sizeof card);
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/" FROM "\t%s/" TO "\n", card, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && card_side(card, "a note cut short") == 0, "a note cut short changed the card");
	/* A note of a move whose folders the card no longer has */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/Gone\t%s/Music/Away/Gone\nend\n", card, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && card_side(card, "a note of folders that are gone") == 0, "a note of other folders changed the card");
	card_drop(card);
}

/* A move the card has already: said, and the listeners follow */
static void told(void)
{
	char card[64], other[64], buf[4][1200], line[1200], text_[4096];
	pm_pair go[2];
	mp_plays p = { 0 };
	int i, tries;

	card_make(card, sizeof card);
	album_go(card, go, buf, false);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies", card), line), 0755);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies/.media", card), line), 0755);
	CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
	CHECK(pm_moved(go, 2) == 2 && card_side(card, "a move that was said") == 1, "a move that was said left the card on two sides");
	/* Said twice is said once */
	CHECK(pm_moved(go, 2) == 2 && card_side(card, "said twice") == 1, "a move said twice changed something");
	/* A pair whose last place is not on the card is left out */
	snprintf(buf[0], 1200, "%s/" OTHER, card);
	snprintf(buf[1], 1200, "%s/Music/Nowhere/01.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 0 && card_side(card, "a pair with no last place") == 1, "a pair with no last place was said");
	card_drop(card);

	/* A listener that cannot write: the go is kept, said again at each
	 * start, and given up after PM_TRIES of them */
	card_make(card, sizeof card);
	album_go(card, go, buf, false);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies", card), line), 0755);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies/.media", card), line), 0755);
	CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
	g_refuse = true;
	/* Said, and kept for the one that could not write: the answer is the
	 * pairs said, and pm_owed says that a go is kept */
	CHECK(pm_moved(go, 2) == 2 && there(card, NOTE) && pm_owed() == 1, "a go a listener could not write is not kept");
	/* A move of the system's own says what is kept again and is no start:
	 * six of them, as one scan with loose songs makes, give nothing up,
	 * also for a store that is lost */
	g_lost = true;
	for (tries = 0; tries < 6; tries++) CHECK(album_move(card, true) == 0, "a move was made while a go is kept");
	CHECK(pm_owed() == 1 && there(card, NOTE), "a kept go was given up by moves that are no start");
	g_lost = false;
	/* A store that is there and cannot be written is asked at every start,
	 * for as many starts as it takes */
	for (tries = 1; tries < PM_TRIES + 3; tries++)
		CHECK(!pm_recover() && there(card, NOTE), "start %d: a go was given up for a store that is there", tries);
	/* One whose store is lost is given up, the starts counted */
	g_lost = true;
	g_asked = 0;
	CHECK(pm_recover() && !there(card, NOTE) && g_asked == 1 && pm_owed() == 0, "a go is kept for ever for a store that is lost");
	g_lost = false;
	g_refuse = false;
	/* MP4's files heard it each time, the first too */
	CHECK(card_side(card, "a go given up") == 1, "the listeners that could write did not follow the move");
	card_drop(card);

	/* Nothing is written over: a song the plays have at its new path too
	 * keeps both lines as they were */
	card_make(card, sizeof card);
	plays_file(card, line, sizeof line);
	mp_load(line, &p);
	mp_bump(&p, TO "/" S1, 3000);
	CHECK(mp_save(line, &p), "the plays were not written");
	mp_free(&p);
	CHECK(album_move(card, false) == 2, "the album was not moved");
	mp_load(line, &p);
	for (i = 0; i < p.n; i++) {
		if (!strcmp(p.plays[i].song, FROM "/" S1)) CHECK(p.plays[i].count == 2, "the old line's plays changed");
		if (!strcmp(p.plays[i].song, TO "/" S1)) CHECK(p.plays[i].count == 1 && p.plays[i].last == 3000, "the new place's own line was written over");
	}
	CHECK(p.n == 4, "the plays have %d songs where two lines were to stay", p.n);
	mp_free(&p);
	card_drop(card);

	/* A song that goes to another card: the card's lists cannot name it,
	 * and its lines stay as they are */
	card_make(card, sizeof card);
	snprintf(other, sizeof other, "/tmp/zyperos-pathmove-XXXXXX");
	if (mkdtemp(other)) {
		pm_root(other);
		snprintf(buf[0], 1200, "%s/Music/Low Tide", card);
		snprintf(buf[1], 1200, "%s/Low Tide", other);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(rename(buf[0], buf[1]) == 0 || 1, "moved to the other card");
		mkdir(buf[1], 0755);
		CHECK(pm_moved(go, 1) == 1, "a pair that crosses the cards was not said");
		CHECK(!strcmp(text(card, PL_DIR "/Quiet.m3u8", text_, sizeof text_), QUIET) &&
		      !strcmp(text(card, PL_DIR "/Road.m3u8", text_, sizeof text_), ROAD),
		      "a song that left the card lost or changed its line");
		card_drop(other);
	}
	card_drop(card);
}

static int plays_of(const char *card, const char *song)
{
	char file[1200];
	mp_plays p = { 0 };
	int i, n = -1;

	plays_file(card, file, sizeof file);
	mp_load(file, &p);
	for (i = 0; i < p.n; i++)
		if (!strcmp(p.plays[i].song, song)) n = p.plays[i].count;
	mp_free(&p);
	return n;
}

/* A go is told to each listener once, and the goes in their order. Road's
 * first song is the album's first, and the favorites' first is its second. */
static void order(void)
{
	char card[64], buf[4][1200], line[1200];
	pm_pair go[2];
	mp_plays p = { 0 };

	/* The second song gets a new name, then the first takes the second's
	 * old name; a listener can write neither. When it can, the two goes
	 * are said to it alone, in their order: MP4's files, which took both,
	 * are not told the first again, which would send the first song's
	 * lines (at the second's old path by then) after the second song */
	card_make(card, sizeof card);
	g_refuse_all = true;
	g_nheard = 0;
	CHECK(card_rename(card, FROM "/" S2, FROM "/03 New.mp3"), "the check could not rename a song");
	snprintf(buf[0], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[1], 1200, "%s/" FROM "/03 New.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "the first go was not said and kept");
	CHECK(card_rename(card, FROM "/" S1, FROM "/" S2), "the check could not rename a song");
	snprintf(buf[2], 1200, "%s/" FROM "/" S1, card);
	go[1] = (pm_pair){ buf[2], buf[0] };
	CHECK(pm_moved(go + 1, 1) == 1 && pm_owed() == 2, "the second go was not said and kept");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/03 New.mp3"),
	      "the lists did not follow the two renames");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0, "the two goes were not said to the listener that could not write");
	CHECK(g_nheard == 2 && !strcmp(g_heard[0], buf[1]) && !strcmp(g_heard[1], buf[0]), "the listener did not take the two goes in their order");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/03 New.mp3"),
	      "a go said again moved another song's lines");
	card_drop(card);

	/* A go kept, and the same file renamed again, and again: the listener
	 * that is owed takes the three in their order, and its line is at the
	 * last name. Six goes on the page count no start: none is given up. */
	card_make(card, sizeof card);
	g_refuse_all = true;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S2, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S1, card);
	{
		static const char *const NAME[] = { S2, "B.mp3", "C.mp3", "D.mp3" };
		int step;

		for (step = 0; step < 3; step++) {
			char a[200], b[200];

			snprintf(a, sizeof a, FROM "/%s", NAME[step]);
			snprintf(b, sizeof b, FROM "/%s", NAME[step + 1]);
			CHECK(card_rename(card, a, b), "the check could not rename a song");
			snprintf(buf[0], 1200, "%s/%s", card, a);
			snprintf(buf[1], 1200, "%s/%s", card, b);
			go[0] = (pm_pair){ buf[0], buf[1] };
			CHECK(pm_moved(go, 1) == 1 && pm_owed() == step + 1, "rename %d of a chain was not said and kept", step + 1);
		}
	}
	CHECK(song_is(card, PL_FAVORITES, 0, FROM "/D.mp3"), "the favorites did not follow a song renamed three times");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0, "the chain was not said to the listener that could not write");
	snprintf(line, sizeof line, "%s/" FROM "/D.mp3", card);
	CHECK(!strcmp(g_kept[0], line), "a kept go was dropped when a later go moved its file on: the line is at %s", g_kept[0]);
	CHECK(song_is(card, PL_FAVORITES, 0, FROM "/D.mp3") && song_is(card, "Road", 0, FROM "/" S1), "the chain said again moved a line");
	card_drop(card);

	/* Two songs swapped by three renames (A to T, B to A, T to B), the
	 * listener failing at the first two: A's line is at B and B's at A */
	card_make(card, sizeof card);
	g_refuse_all = true;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S1, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S2, card);
	{
		static const char *const STEP[3][2] = { { S1, "T.mp3" }, { S2, S1 }, { "T.mp3", S2 } };
		int step;

		for (step = 0; step < 3; step++) {
			char a[200], b[200];

			snprintf(a, sizeof a, FROM "/%s", STEP[step][0]);
			snprintf(b, sizeof b, FROM "/%s", STEP[step][1]);
			CHECK(card_rename(card, a, b), "the check could not rename a song");
			snprintf(buf[0], 1200, "%s/%s", card, a);
			snprintf(buf[1], 1200, "%s/%s", card, b);
			go[0] = (pm_pair){ buf[0], buf[1] };
			/* It cannot write the first two; with the third it can, and
			 * takes the two it is owed before it */
			if (step == 2) g_refuse_all = false;
			CHECK(pm_moved(go, 1) == 1, "rename %d of a swap was not said", step + 1);
			CHECK(pm_owed() == (step < 2 ? step + 1 : 0), "after rename %d of a swap %d goes are kept", step + 1, pm_owed());
		}
	}
	CHECK(pm_recover() && pm_owed() == 0, "the swap was not said to the listener that could not write");
	snprintf(buf[2], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[3], 1200, "%s/" FROM "/" S1, card);
	CHECK(!strcmp(g_kept[0], buf[2]) && !strcmp(g_kept[1], buf[3]), "the listener's two lines did not swap: %s and %s", g_kept[0], g_kept[1]);
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1), "the lists' two lines did not swap");
	card_drop(card);

	/* Two songs swap their paths in one go: their lines and their plays swap */
	card_make(card, sizeof card);
	plays_file(card, line, sizeof line);
	mp_load(line, &p);
	mp_bump(&p, FROM "/" S2, 3000);
	mp_bump(&p, FROM "/" S2, 3001);
	mp_bump(&p, FROM "/" S2, 3002);
	CHECK(mp_save(line, &p), "the plays were not written");
	mp_free(&p);
	CHECK(card_rename(card, FROM "/" S1, FROM "/t") && card_rename(card, FROM "/" S2, FROM "/" S1) &&
	      card_rename(card, FROM "/t", FROM "/" S2), "the check could not swap two songs");
	snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
	snprintf(buf[1], 1200, "%s/" FROM "/" S2, card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[1], buf[0] };
	CHECK(pm_moved(go, 2) == 2 && pm_owed() == 0, "the swap was not said");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1), "the two songs' lines did not swap");
	CHECK(plays_of(card, FROM "/" S2) == 2 && plays_of(card, FROM "/" S1) == 3, "the two songs' plays did not swap: %d and %d",
	      plays_of(card, FROM "/" S2), plays_of(card, FROM "/" S1));
	card_drop(card);

	/* A delete waits its turn: the listener is owed "S2 to B", then B is
	 * deleted. Said at once, the delete finds nothing (its line is still at
	 * S2) and the move, said late, puts the line on the place of a file
	 * that is gone. In their order the line goes with the file. */
	card_make(card, sizeof card);
	g_refuse_all = true;
	g_gone = 0;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S2, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S1, card);
	CHECK(card_rename(card, FROM "/" S2, FROM "/B.mp3"), "the check could not rename a song");
	snprintf(buf[0], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[1], 1200, "%s/" FROM "/B.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "the go was not said and kept");
	unlink(buf[1]);
	CHECK(pm_removed(&(const char *){ buf[1] }, 1) == 1 && g_gone == 0 && pm_owed() == 2, "a delete was said before the move it is behind");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0 && g_gone == 1, "the move and the delete were not said to the listener");
	CHECK(!g_kept[0][0] && g_kept[1][0], "a line was left on the place of a file that is gone: %s", g_kept[0]);
	card_drop(card);

	/* A move of the system's own taken back, and a listener that took it
	 * cannot write the turning back; then the album gets another name. The
	 * turning back is owed as it was said, and is heard before the rename */
	card_make(card, sizeof card);
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S1, card);
	file(card, "Music/Pixies", "a file");
	g_refuse_back = true;
	CHECK(album_move(card, false) == 0 && pm_owed() == 1, "a move taken back that a listener could not write is not kept");
	g_refuse_back = false;
	CHECK(card_rename(card, FROM, "Music/Renamed"), "the check could not rename the album");
	snprintf(buf[0], 1200, "%s/" FROM, card);
	snprintf(buf[1], 1200, "%s/Music/Renamed", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 0, "the rename was not said");
	snprintf(line, sizeof line, "%s/Music/Renamed/" S1, card);
	CHECK(!strcmp(g_kept[0], line), "a move taken back was dropped when its album was renamed: the line is at %s", g_kept[0]);
	CHECK(song_is(card, "Road", 0, "Music/Renamed/" S1), "the lists did not follow the album");
	card_drop(card);

	/* Two songs swap in one go, the power cut at each step of the saying:
	 * each listener swaps once */
	{
		int at, cuts_ = 0;

		for (at = 1; at < 64; at++) {
			int r;

			card_make(card, sizeof card);
			CHECK(card_rename(card, FROM "/" S1, FROM "/t") && card_rename(card, FROM "/" S2, FROM "/" S1) &&
			      card_rename(card, FROM "/t", FROM "/" S2), "the check could not swap two songs");
			snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
			snprintf(buf[1], 1200, "%s/" FROM "/" S2, card);
			snprintf(g_kept[0], sizeof g_kept[0], "%s", buf[0]);
			snprintf(g_kept[1], sizeof g_kept[1], "%s", buf[1]);
			go[0] = (pm_pair){ buf[0], buf[1] };
			go[1] = (pm_pair){ buf[1], buf[0] };
			pm_cut = at;
			r = pm_moved(go, 2);
			pm_cut = 0;
			if (r == -2) { cuts_++; CHECK(pm_recover(), "a swap cut at step %d was not finished", at); }
			CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1),
			      "a swap cut at step %d: the lists' lines are not swapped once", at);
			CHECK(plays_of(card, FROM "/" S2) == 2, "a swap cut at step %d: the plays are not swapped once", at);
			CHECK(!strcmp(g_kept[0], buf[1]) && !strcmp(g_kept[1], buf[0]), "a swap cut at step %d: a listener swapped twice", at);
			card_drop(card);
			if (r != -2) break;
		}
		CHECK(cuts_ >= 4, "a swap in one go was cut at %d steps", cuts_);
	}

	/* Gone for good: said once the card has it no more */
	card_make(card, sizeof card);
	snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
	g_gone = 0;
	CHECK(pm_removed(&(const char *){ buf[0] }, 1) == 0 && g_gone == 0, "a file that is on the card was said gone");
	unlink(buf[0]);
	CHECK(pm_removed(&(const char *){ buf[0] }, 1) == 1 && g_gone == 1, "a file that is gone was not said");
	CHECK(pm_removed(&(const char *){ "Music/x" }, 1) == -1 && g_gone == 1, "a path that is no path of a card was said gone");
	CHECK(pm_in(&(const char *){ buf[0] }, 1, buf[0]) && !pm_in(&(const char *){ buf[0] }, 1, buf[1]), "what is in a place that is gone");
	/* The lists keep the line of a song they do not find */
	CHECK(song_is(card, "Road", 0, FROM "/" S1), "a playlist lost the line of a song that is gone");
	card_drop(card);
}

/* The note is a file of a card, and a card can be written by other hands:
 * a note that names a path off the cards, a path spelled with "..", or a
 * link on the way, moves nothing */
static void forged(void)
{
	char card[64], other[64], path[2600], victim[1200];

	card_make(card, sizeof card);
	snprintf(other, sizeof other, "/tmp/zyperos-pathmove-XXXXXX");
	if (!mkdtemp(other)) { card_drop(card); return; }
	file(other, "victim/file", "mine");
	snprintf(victim, sizeof victim, "%s/victim", other);

	/* A go of no pairs */
	file(card, NOTE, "ZPM2\nmove\t0\nend\n");
	CHECK(pm_recover() && !there(card, NOTE), "a note with a go of no pairs was kept");
	/* A folder that is on no card, asked onto the card */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s\t%s/Music/Taken\nend\n", victim, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note moved a folder that is on no card");
	/* The same, spelled from the card with ".." */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/../../%s/victim\t%s/Music/Taken\nend\n", card,
	         strrchr(other, '/') + 1, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note with .. moved a folder off the card");
	/* A link on the card that leads off it: its second pair would be moved
	 * after the first, which is at its new place */
	snprintf(path, sizeof path, "%s/Music/Door", card);
	if (symlink(other, path) == 0) {
		file(card, "Music/Moved/x.mp3", "x");
		snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/Was\t%s/Music/Moved\n%s/Music/Door/victim\t%s/Music/Taken\nend\n",
		         card, card, card, card);
		file(card, NOTE, path);
		CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note moved a folder through a link");
	}
	CHECK(card_side(card, "notes of other hands") == 0, "a note of other hands changed the card's lists");
	card_drop(other);
	card_drop(card);
}

/* How long a start takes: with nothing written down, and with a go of
 * PM_MAX pairs to say again. This computer's disk, not a handheld's card. */
static void measure(void)
{
	static char from[PM_MAX][96];
	char card[64], to[1200], note[1200 + PM_MAX * 8];
	pm_pair *go = calloc(PM_MAX, sizeof *go);
	struct timespec a, b;
	FILE *f;
	int i;

	if (!go) return;
	card_make(card, sizeof card);
	clock_gettime(CLOCK_MONOTONIC, &a);
	for (i = 0; i < 1000; i++) pm_recover();
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a start with nothing written down: %.1f microseconds\n",
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e3 / 1000);

	/* A told go of PM_MAX pairs, all to a place that is there */
	snprintf(to, sizeof to, "%s/Music/Low Tide", card);
	snprintf(note, sizeof note, "%s/" NOTE, card);
	if ((f = fopen(note, "w"))) {
		fputs("ZPM2\nmoved\t0\n", f);
		for (i = 0; i < PM_MAX; i++) {
			snprintf(from[i], sizeof from[i], "%s/Music/Gone %04d", card, i);
			go[i] = (pm_pair){ from[i], to };
			fprintf(f, "%s\t%s\n", from[i], to);
		}
		fputs("end\n", f);
		fclose(f);
	}
	clock_gettime(CLOCK_MONOTONIC, &a);
	CHECK(pm_recover() && !there(card, NOTE), "a go of %d pairs was not said at the start", PM_MAX);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a start that says a go of %d pairs again to MP4's files: %.1f ms\n", PM_MAX,
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6);
	clock_gettime(CLOCK_MONOTONIC, &a);
	CHECK(pm_moved(go, PM_MAX) == PM_MAX, "a go of %d pairs was not said", PM_MAX);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a go of %d pairs said, with its note: %.1f ms\n", PM_MAX,
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6);
	CHECK(card_side(card, "a go of other folders") == 0, "a go of folders nobody knows changed the card");
	free(go);
	card_drop(card);
}

static void paths(void)
{
	static const pm_pair go[] = { { "/c/" FROM "/" S2, "/c/Music/Pixies/Alec.mp3" }, { "/c/" FROM, "/c/" TO } };
	char o[64];

	CHECK(pm_path(go, 2, "/c/" FROM "/" S1, o, sizeof o) && !strcmp(o, "/c/" TO "/" S1), "a song in the folder: %s", o);
	CHECK(pm_path(go, 2, "/c/" FROM, o, sizeof o) && !strcmp(o, "/c/" TO), "the folder itself: %s", o);
	CHECK(pm_path(go, 2, "/c/" FROM "/" S2, o, sizeof o) && !strcmp(o, "/c/Music/Pixies/Alec.mp3"),
	      "a file with a pair of its own before its folder's: %s", o);
	CHECK(!pm_path(go, 2, "/c/" NEAR, o, sizeof o), "a folder whose name begins the same is in it");
	CHECK(!pm_path(go, 2, "/c/" OTHER, o, sizeof o), "another folder's song is in it");
	CHECK(!pm_path(go, 2, "/c/" FROM "/" S1, o, 20), "a path that does not fit was given");
	CHECK(mp4moved_rel("/c", go, 2, FROM "/" S1, o, sizeof o) == 1 && !strcmp(o, TO "/" S1), "a path from the card: %s", o);
	CHECK(mp4moved_rel("/c", go, 2, OTHER, o, sizeof o) == 0, "a path no pair holds was moved");
	CHECK(mp4moved_rel("/d", go, 2, "x", o, sizeof o) == 0, "another card's path was moved");
}

/* ---- the picture beside a song or an album (src/mp4moved.c) ------------- */

/* The folder lists exactly this name: a card that takes any capitals says
 * "there" for each spelling, and the question is which one it keeps */
static bool listed(const char *card, const char *dir, const char *name)
{
	char path[1200];
	struct dirent *e;
	bool is = false;
	DIR *d;

	snprintf(path, sizeof path, "%s/%s", card, dir);
	if (!(d = opendir(path))) return false;
	while ((e = readdir(d)))
		if (!strcmp(e->d_name, name)) is = true;
	closedir(d);
	return is;
}

/* No picture was left under its waiting name */
static bool none_waits(const char *card, const char *dir)
{
	char path[1200];
	struct dirent *e;
	bool none = true;
	DIR *d;

	snprintf(path, sizeof path, "%s/%s", card, dir);
	if (!(d = opendir(path))) return true;
	while ((e = readdir(d)))
		if (!strncmp(e->d_name, ".zy-moving-", 11)) none = false;
	closedir(d);
	return none;
}

/* A go of `n` pairs of paths from the card, said as one the card already has */
static int say(const char *card, const char *const rel[][2], int n)
{
	static char buf[8][2][1200];
	pm_pair go[8];
	int i;

	for (i = 0; i < n && i < 8; i++) {
		snprintf(buf[i][0], 1200, "%s/%s", card, rel[i][0]);
		snprintf(buf[i][1], 1200, "%s/%s", card, rel[i][1]);
		go[i] = (pm_pair){ buf[i][0], buf[i][1] };
	}
	return pm_moved(go, i);
}

static bool is_text(const char *card, const char *rel, const char *want)
{
	char got[64];

	return there(card, rel) && !strcmp(text(card, rel, got, sizeof got), want);
}

/* The pictures' store alone, asked as the call asks it */
static bool pictures_told(const char *card, const char *from, const char *to)
{
	char buf[2][1200];
	pm_pair go = { buf[0], buf[1] };

	snprintf(buf[0], 1200, "%s/%s", card, from);
	snprintf(buf[1], 1200, "%s/%s", card, to);
	return MP4MOVED[MP4MOVED_N - 1].moved(&go, 1);
}

/* One picture for two things, names that are one to the card, a go cut in
 * its middle, a move before its renames */
static void pictures_kept(void)
{
	char card[64], at[2][1200];

	card_make(card, sizeof card);
	/* A song and another of its name share a picture: it stays with the one
	 * that stays, and goes with the last of them */
	{
		const char *const go[][2] = { { "Music/Two/song.mp3", "Music/Two/tune.mp3" } };
		const char *const go2[][2] = { { "Music/Two/song.flac", "Music/Two/air.flac" } };

		file(card, "Music/Two/song.mp3", "m");
		file(card, "Music/Two/song.flac", "f");
		file(card, "Music/Two/.media/song.jpg", "both");
		CHECK(card_rename(card, "Music/Two/song.mp3", "Music/Two/tune.mp3") && say(card, go, 1) == 1, "the check could not rename the song");
		CHECK(is_text(card, "Music/Two/.media/song.jpg", "both") && !there(card, "Music/Two/.media/tune.jpg"),
		      "a renamed song took the picture of another song of its name");
		CHECK(card_rename(card, "Music/Two/song.flac", "Music/Two/air.flac") && say(card, go2, 1) == 1, "the check could not rename the song");
		CHECK(is_text(card, "Music/Two/.media/air.jpg", "both"), "the last song of a name left its picture behind");
	}
	/* Both of one name renamed in one go: the picture goes, once */
	{
		const char *const go[][2] = { { "Music/Duo/a.mp3", "Music/Duo/b.mp3" }, { "Music/Duo/a.flac", "Music/Duo/b.flac" } };

		file(card, "Music/Duo/a.mp3", "m");
		file(card, "Music/Duo/a.flac", "f");
		file(card, "Music/Duo/.media/a.jpg", "a");
		CHECK(card_rename(card, "Music/Duo/a.mp3", "Music/Duo/b.mp3") && card_rename(card, "Music/Duo/a.flac", "Music/Duo/b.flac") &&
		      say(card, go, 2) == 2, "the check could not rename the two songs");
		CHECK(is_text(card, "Music/Duo/.media/b.jpg", "a") && !there(card, "Music/Duo/.media/a.jpg"),
		      "two songs of one name, both renamed: their picture stayed behind");
	}
	/* What is no song takes none: a song's words, an album's .zip */
	{
		const char *const go[][2] = { { "Music/Two/air.lrc", "Music/Two/words.lrc" }, { "Music/Doolittle.zip", "Music/old.zip" } };

		file(card, "Music/Two/air.lrc", "la");
		file(card, "Music/Doolittle.zip", "z");
		file(card, "Music/Doolittle/1.mp3", "1");
		file(card, "Music/.media/Doolittle.jpg", "d");
		CHECK(card_rename(card, "Music/Two/air.lrc", "Music/Two/words.lrc") && card_rename(card, "Music/Doolittle.zip", "Music/old.zip") &&
		      say(card, go, 2) == 2, "the check could not rename the two files");
		CHECK(is_text(card, "Music/Two/.media/air.jpg", "both") && is_text(card, "Music/.media/Doolittle.jpg", "d"),
		      "a file that is no song took the picture of a song or an album");
	}
	/* Two new names that differ in capitals alone, one name on most cards:
	 * no picture is lost */
	{
		const char *const go[][2] = { { "Music/Caps/1.mp3", "Music/Caps/My Song.mp3" }, { "Music/Caps/2.flac", "Music/Caps/my song.flac" } };

		file(card, "Music/Caps/1.mp3", "1");
		file(card, "Music/Caps/2.flac", "2");
		file(card, "Music/Caps/.media/1.jpg", "one");
		file(card, "Music/Caps/.media/2.jpg", "two");
		CHECK(card_rename(card, "Music/Caps/1.mp3", "Music/Caps/My Song.mp3") && card_rename(card, "Music/Caps/2.flac", "Music/Caps/my song.flac") &&
		      say(card, go, 2) == 2, "the check could not rename the two songs");
		CHECK(is_text(card, "Music/Caps/.media/My Song.jpg", "one") || is_text(card, "Music/Caps/.media/1.jpg", "one"),
		      "two new names in other capitals: the first picture was written over");
		CHECK(is_text(card, "Music/Caps/.media/my song.jpg", "two") || is_text(card, "Music/Caps/.media/2.jpg", "two"),
		      "two new names in other capitals: the second picture is gone");
	}
	card_drop(card);

	/* A swap that the power cut stopped, told again as the next start does:
	 * one aside, both aside, one landed. Each ends with both pictures at
	 * their albums' new names */
	{
		static const char *const HAS[3][2][2] = {
			{ { "Music/.media/.zy-moving-B1.jpg", "a" }, { "Music/.media/B1.jpg", "b" } },
			{ { "Music/.media/.zy-moving-B1.jpg", "a" }, { "Music/.media/.zy-moving-A1.jpg", "b" } },
			{ { "Music/.media/B1.jpg", "a" }, { "Music/.media/.zy-moving-A1.jpg", "b" } },
		};
		const char *const go[][2] = { { "Music/A1", "Music/B1" }, { "Music/B1", "Music/A1" } };
		int k;

		for (k = 0; k < 3; k++) {
			card_make(card, sizeof card);
			file(card, "Music/A1/b.mp3", "b");
			file(card, "Music/B1/a.mp3", "a");
			file(card, HAS[k][0][0], HAS[k][0][1]);
			file(card, HAS[k][1][0], HAS[k][1][1]);
			CHECK(say(card, go, 2) == 2, "the check could not say the swap again");
			CHECK(is_text(card, "Music/.media/A1.jpg", "b") && is_text(card, "Music/.media/B1.jpg", "a") && none_waits(card, "Music/.media"),
			      "a swap cut at step %d and told again: a picture is not at its album's new name", k + 1);
			card_drop(card);
		}
	}

	card_make(card, sizeof card);
	/* A move of the system's own is said before its renames: a loose song's
	 * own picture goes with it */
	{
		pm_pair go = { at[0], at[1] };

		file(card, "Music/loose.mp3", "l");
		file(card, "Music/.media/loose.jpg", "own");
		snprintf(at[0], sizeof at[0], "%s/Music/loose.mp3", card);
		snprintf(at[1], sizeof at[1], "%s/Music/Singles/loose.mp3", card);
		CHECK(pm_move(&go, 1) == 1 && there(card, "Music/Singles/loose.mp3"), "the system's move of a loose song failed");
		CHECK(is_text(card, "Music/Singles/.media/loose.jpg", "own") && !there(card, "Music/.media/loose.jpg"),
		      "a loose song moved into Singles left its own picture behind");
	}
	/* A go kept for this store, whose song has gone on to a third name */
	{
		file(card, "Music/Kept/c.mp3", "c");
		file(card, "Music/Kept/.media/a.jpg", "c");
		CHECK(pictures_told(card, "Music/Kept/a.mp3", "Music/Kept/b.mp3") && pictures_told(card, "Music/Kept/b.mp3", "Music/Kept/c.mp3"),
		      "a kept go was refused");
		CHECK(is_text(card, "Music/Kept/.media/c.jpg", "c") && !there(card, "Music/Kept/.media/a.jpg"),
		      "two goes kept for the pictures: the picture is not at the song's last name");
	}
	/* A .media that cannot be made is no "done": the go is kept */
	if (geteuid() != 0) {
		file(card, "Music/Shut/s.mp3", "s");
		file(card, "Music/Open/.media/s.jpg", "s");
		snprintf(at[0], sizeof at[0], "%s/Music/Shut", card);
		CHECK(chmod(at[0], 0555) == 0, "the check could not close a folder");
		CHECK(!pictures_told(card, "Music/Open/s.mp3", "Music/Shut/s.mp3"), "a picture whose new folder could not be made was said to be done");
		CHECK(chmod(at[0], 0755) == 0 && pictures_told(card, "Music/Open/s.mp3", "Music/Shut/s.mp3") &&
		      is_text(card, "Music/Shut/.media/s.jpg", "s"), "the picture did not follow when the folder could be made");
	}
	card_drop(card);
}

/* What was written out, in its order, while the check listens; from the
 * write g_sync_bad on, the card says no */
static struct { dev_t dev; ino_t ino; } g_synced[32];
static bool g_sync_seen;
static int g_synced_n, g_sync_bad = -1;

int check_fsync(int fd)
{
	struct stat st;

	if (!g_sync_seen) return fsync(fd);
	if (fstat(fd, &st) == 0 && g_synced_n < 32) {
		g_synced[g_synced_n].dev = st.st_dev;
		g_synced[g_synced_n].ino = st.st_ino;
	}
	if (g_sync_bad < 0 || g_synced_n++ < g_sync_bad) return 0;
	errno = EIO;
	return -1;
}

/* The place of a folder among what was written out, or -1 */
static int synced_at(const char *card, const char *rel)
{
	char path[1200];
	struct stat st;
	int i;

	snprintf(path, sizeof path, "%s/%s", card, rel);
	if (stat(path, &st) != 0) return -1;
	for (i = 0; i < g_synced_n && i < 32; i++)
		if (g_synced[i].dev == st.st_dev && g_synced[i].ino == st.st_ino) return i;
	return -1;
}

/* The pictures' store alone, with the writes seen, the first `good` of them
 * answered well (-1: all) */
static bool told_writes(const char *card, const char *from, const char *to, int good)
{
	bool told;

	g_synced_n = 0;
	g_sync_bad = good < 0 ? 1 << 20 : good;
	g_sync_seen = true;
	told = pictures_told(card, from, to);
	g_sync_seen = false;
	g_sync_bad = -1;
	return told;
}

/* "Done" is said when the pictures' folders are on the card: after it the
 * go's note goes, and nobody would tell a rename that a power cut took back */
static void pictures_written(void)
{
	char card[64];
	struct rlimit was, none;

	card_make(card, sizeof card);
	file(card, "Music/Wb/1.mp3", "1");
	file(card, "Music/.media/Wa.jpg", "w");
	CHECK(told_writes(card, "Music/Wa", "Music/Wb", -1) && is_text(card, "Music/.media/Wb.jpg", "w") && synced_at(card, "Music/.media") >= 0,
	      "an album's picture did not follow, or its folder was not written out");
	CHECK(told_writes(card, "Music/Wa", "Music/Wb", -1) && g_synced_n == 0, "a go that moved no picture wrote %d times", g_synced_n);
	/* To another folder: the new place first, and the folders above a new .media */
	file(card, "Music/Wide/Wb/1.mp3", "1");
	CHECK(told_writes(card, "Music/Wb", "Music/Wide/Wb", -1) && is_text(card, "Music/Wide/.media/Wb.jpg", "w"),
	      "an album's picture did not follow into another folder");
	CHECK(synced_at(card, "Music/Wide/.media") >= 0 && synced_at(card, "Music/Wide") >= 0 &&
	      synced_at(card, "Music/.media") > synced_at(card, "Music/Wide/.media"),
	      "a picture moved to a new folder: the new place was not written out, or not before the old one");
	/* A card that writes nothing: the picture stays, and the go is owed */
	file(card, "Music/Wd/1.mp3", "1");
	file(card, "Music/.media/Wc.jpg", "c");
	CHECK(!told_writes(card, "Music/Wc", "Music/Wd", 0) && is_text(card, "Music/.media/Wc.jpg", "c"),
	      "a card that would write nothing: the go was done, or the picture is gone");
	/* One that stops writing once the picture has its new name: owed, and
	 * again while it does not write, though nothing is left to rename */
	CHECK(!told_writes(card, "Music/Wc", "Music/Wd", 1) && is_text(card, "Music/.media/Wd.jpg", "c"),
	      "a picture renamed and not written out: the go was done, or the picture is not at its new name");
	CHECK(!told_writes(card, "Music/Wc", "Music/Wd", 0), "told again, the folder that was not written out was forgotten");
	CHECK(told_writes(card, "Music/Wc", "Music/Wd", -1) && synced_at(card, "Music/.media") >= 0 && is_text(card, "Music/.media/Wd.jpg", "c"),
	      "the go was not done when the folder could be written out");
	/* No descriptor left: the card was not asked, so nothing is done */
	file(card, "Music/We/1.mp3", "1");
	file(card, "Music/We/.media/a.jpg", "e");
	CHECK(getrlimit(RLIMIT_NOFILE, &was) == 0, "the check could not ask for its limit");
	none = was;
	none.rlim_cur = 3;
	if (setrlimit(RLIMIT_NOFILE, &none) == 0) {
		const bool told = pictures_told(card, "Music/We/a.mp3", "Music/We/b.mp3");

		CHECK(setrlimit(RLIMIT_NOFILE, &was) == 0, "the check could not take its limit back");
		CHECK(!told, "with no descriptor left a go was said to be done");
		CHECK(pictures_told(card, "Music/We/a.mp3", "Music/We/b.mp3") && is_text(card, "Music/We/.media/b.jpg", "e"),
		      "the picture did not follow when the card could be opened");
	}
	card_drop(card);
}

static void pictures(void)
{
	char card[64];

	/* An album that other hands renamed where it is: its picture has the
	 * new name, and told twice is told once */
	card_make(card, sizeof card);
	{
		const char *const go[][2] = { { FROM, "Music/Trompe" } };

		CHECK(card_rename(card, FROM, "Music/Trompe") && say(card, go, 1) == 1, "the check could not rename the album");
		CHECK(!there(card, COVER) && is_text(card, "Music/.media/Trompe.jpg", "cover"),
		      "an album renamed by other hands left its picture under the old name");
		CHECK(say(card, go, 1) == 1 && is_text(card, "Music/.media/Trompe.jpg", "cover") && !there(card, COVER),
		      "the same go said again changed the picture");
	}
	/* Under an artist, where there is no .media yet, and a .png */
	{
		const char *const go[][2] = { { "Music/Low", "Music/Slow Band/Low" } };

		file(card, "Music/Low/1.mp3", "1");
		file(card, "Music/.media/Low.png", "low");
		file(card, "Music/Slow Band/.here", "");
		CHECK(card_rename(card, "Music/Low", "Music/Slow Band/Low") && say(card, go, 1) == 1, "the check could not move the album");
		CHECK(!there(card, "Music/.media/Low.png") && is_text(card, "Music/Slow Band/.media/Low.png", "low"),
		      "an album moved under its artist left its picture behind, or no .media was made for it");
	}
	/* A song with a picture of its own: the name without its ending, the
	 * last ending alone. And an album with a dot in its name: all of it */
	{
		const char *const go[][2] = { { "Music/Loose/song.one.mp3", "Music/Loose/tune.mp3" }, { "Music/Vol. 2", "Music/Vol. 3" } };

		file(card, "Music/Loose/song.one.mp3", "s");
		file(card, "Music/Loose/.media/song.one.jpg", "song");
		file(card, "Music/Vol. 2/1.mp3", "1");
		file(card, "Music/.media/Vol. 2.jpg", "vol");
		CHECK(card_rename(card, "Music/Loose/song.one.mp3", "Music/Loose/tune.mp3") && card_rename(card, "Music/Vol. 2", "Music/Vol. 3") &&
		      say(card, go, 2) == 2, "the check could not rename the song and the album");
		CHECK(is_text(card, "Music/Loose/.media/tune.jpg", "song") && !there(card, "Music/Loose/.media/song.one.jpg"),
		      "a renamed song's own picture did not follow it");
		CHECK(is_text(card, "Music/.media/Vol. 3.jpg", "vol") && !there(card, "Music/.media/Vol. 2.jpg") && !there(card, "Music/.media/Vol.jpg"),
		      "an album with a dot in its name: its picture is named after all of the name");
	}
	/* Nothing is written over: the new place has a picture, and both stay */
	{
		const char *const go[][2] = { { "Music/Xa", "Music/Ya" } };

		file(card, "Music/Xa/1.mp3", "1");
		file(card, "Music/.media/Xa.jpg", "x");
		file(card, "Music/.media/Ya.jpg", "old y");
		CHECK(card_rename(card, "Music/Xa", "Music/Ya") && say(card, go, 1) == 1, "the check could not rename the album");
		CHECK(is_text(card, "Music/.media/Xa.jpg", "x") && is_text(card, "Music/.media/Ya.jpg", "old y"),
		      "a picture was written over, or left its place for one that is taken");
	}
	/* Outside Music nothing is touched: a game's art is not MP4's */
	{
		const char *const go[][2] = { { "Roms/GBA/game.gba", "Roms/GBA/game two.gba" } };

		file(card, "Roms/GBA/game.gba", "g");
		file(card, "Roms/GBA/.media/game.jpg", "art");
		CHECK(card_rename(card, "Roms/GBA/game.gba", "Roms/GBA/game two.gba") && say(card, go, 1) == 1, "the check could not rename the game");
		CHECK(is_text(card, "Roms/GBA/.media/game.jpg", "art") && !there(card, "Roms/GBA/.media/game two.jpg"),
		      "a picture outside Music was moved");
	}
	card_drop(card);

	/* A swap of two albums in one go swaps their pictures, and none is
	 * left under its waiting name */
	card_make(card, sizeof card);
	{
		const char *const go[][2] = { { "Music/A1", "Music/B1" }, { "Music/B1", "Music/A1" } };

		file(card, "Music/A1/a.mp3", "a");
		file(card, "Music/B1/b.mp3", "b");
		file(card, "Music/.media/A1.jpg", "a");
		file(card, "Music/.media/B1.jpg", "b");
		CHECK(card_rename(card, "Music/A1", "Music/T1") && card_rename(card, "Music/B1", "Music/A1") &&
		      card_rename(card, "Music/T1", "Music/B1") && say(card, go, 2) == 2, "the check could not swap the albums");
		CHECK(is_text(card, "Music/.media/A1.jpg", "b") && is_text(card, "Music/.media/B1.jpg", "a") && none_waits(card, "Music/.media"),
		      "a swap of two albums did not swap their pictures, or one was left under its waiting name");
	}
	/* A picture that a cut left under its waiting name, which has its new
	 * name in it: a later go of a thing to that name lands it */
	{
		const char *const go[][2] = { { "Music/Was", "Music/Left" } };

		file(card, "Music/Was/1.mp3", "1");
		file(card, "Music/.media/.zy-moving-Left.jpg", "left");
		CHECK(card_rename(card, "Music/Was", "Music/Left") && say(card, go, 1) == 1, "the check could not rename the album");
		CHECK(is_text(card, "Music/.media/Left.jpg", "left") && !there(card, "Music/.media/.zy-moving-Left.jpg"),
		      "a picture left under its waiting name was not landed for the thing of that name");
	}
	/* A chain: P is Q now and Q is R */
	{
		const char *const go[][2] = { { "Music/P", "Music/Q" }, { "Music/Q", "Music/R" } };

		file(card, "Music/P/p.mp3", "p");
		file(card, "Music/Q/q.mp3", "q");
		file(card, "Music/.media/P.jpg", "p");
		file(card, "Music/.media/Q.jpg", "q");
		CHECK(card_rename(card, "Music/Q", "Music/R") && card_rename(card, "Music/P", "Music/Q") && say(card, go, 2) == 2,
		      "the check could not move the chain");
		CHECK(is_text(card, "Music/.media/Q.jpg", "p") && is_text(card, "Music/.media/R.jpg", "q") && !there(card, "Music/.media/P.jpg") &&
		      none_waits(card, "Music/.media"), "a chain of two albums: each picture is not at its album's new name");
	}
	/* A chain whose end has a picture that stays: nothing of it goes, so
	 * no picture is at a name that is not its album's */
	{
		const char *const go[][2] = { { "Music/Pa", "Music/Qa" }, { "Music/Qa", "Music/Ra" } };

		file(card, "Music/Pa/p.mp3", "p");
		file(card, "Music/Qa/q.mp3", "q");
		file(card, "Music/.media/Pa.jpg", "p");
		file(card, "Music/.media/Qa.jpg", "q");
		file(card, "Music/.media/Ra.jpg", "r");
		CHECK(card_rename(card, "Music/Qa", "Music/Ra") && card_rename(card, "Music/Pa", "Music/Qa") && say(card, go, 2) == 2,
		      "the check could not move the chain");
		CHECK(is_text(card, "Music/.media/Pa.jpg", "p") && is_text(card, "Music/.media/Qa.jpg", "q") && is_text(card, "Music/.media/Ra.jpg", "r") &&
		      none_waits(card, "Music/.media"), "a chain into a place that is taken: a picture was written over or went a step");
	}
	card_drop(card);

	card_make(card, sizeof card);
	/* A go that says where the picture went is not second-guessed */
	{
		const char *const go[][2] = { { "Music/Xb", "Music/Yb" }, { "Music/.media/Xb.jpg", "Music/Kept/xb.jpg" } };

		file(card, "Music/Xb/1.mp3", "1");
		file(card, "Music/.media/Xb.jpg", "x");
		file(card, "Music/Kept/.here", "");
		CHECK(card_rename(card, "Music/Xb", "Music/Yb") && card_rename(card, "Music/.media/Xb.jpg", "Music/Kept/xb.jpg") &&
		      say(card, go, 2) == 2, "the check could not move the album and its picture");
		CHECK(is_text(card, "Music/Kept/xb.jpg", "x") && !there(card, "Music/.media/Yb.jpg"),
		      "a picture that the go itself placed was moved again");
	}
	/* A folder and a song in it with a new name: the song's picture went
	 * with the folder, and is found there. The folder's own follows too */
	{
		const char *const go[][2] = { { "Music/F/x.mp3", "Music/G/y.mp3" }, { "Music/F", "Music/G" } };

		file(card, "Music/F/x.mp3", "x");
		file(card, "Music/F/.media/x.jpg", "x pic");
		file(card, "Music/.media/F.jpg", "f pic");
		CHECK(card_rename(card, "Music/F", "Music/G") && card_rename(card, "Music/G/x.mp3", "Music/G/y.mp3") && say(card, go, 2) == 2,
		      "the check could not move the folder and its song");
		CHECK(is_text(card, "Music/G/.media/y.jpg", "x pic") && !there(card, "Music/G/.media/x.jpg"),
		      "a renamed song in a moved folder: its picture was not found where the folder took it");
		CHECK(is_text(card, "Music/.media/G.jpg", "f pic") && !there(card, "Music/.media/F.jpg"), "the folder's own picture did not follow");
	}
	/* Other capitals alone: the picture's name takes them, on a card that
	 * tells capitals apart and on one that does not. An album that is not
	 * on the card yet: the other name must be free where they are two */
	{
		const char *const go[][2] = { { "Music/quiet bay", "Music/Quiet Bay" } };

		file(card, "Music/quiet bay/1.mp3", "1");
		file(card, "Music/.media/quiet bay.jpg", "bay");
		CHECK(card_rename(card, "Music/quiet bay", "Music/Quiet Bay") && say(card, go, 1) == 1, "the check could not change the capitals");
		CHECK(listed(card, "Music/.media", "Quiet Bay.jpg") && !listed(card, "Music/.media", "quiet bay.jpg") &&
		      is_text(card, "Music/.media/Quiet Bay.jpg", "bay"), "a change of capitals alone: the picture kept the old spelling, or is gone");
	}
	card_drop(card);
}

/* A shield, and a go in its parts with a caller's ids (pm_moved_parts) */
static int  g_hook_asked, g_hook_calls;
static bool g_hook_noted, g_hook_has, g_hook_answer;
static char g_hook_note[1200];
static bool hook(void *ctx)
{
	/* What is true at the moment the caller is told: the note is on the
	 * card with the id in it, and no listener has heard anything */
	g_hook_calls++;
	g_hook_asked = g_asked;
	g_hook_noted = access(g_hook_note, F_OK) == 0;
	g_hook_has = pm_note_has((const char *)ctx);
	return g_hook_answer;
}

static void shields_and_parts(void)
{
	char card[64], b[8][1200], line[1200];
	const char *ids[1] = { "1700000000-ab12" };
	pm_part part[2];
	pm_pair go[3];
	FILE *f;
	int asked;

	card_make(card, sizeof card);
	snprintf(g_hook_note, sizeof g_hook_note, "%s/" NOTE, card);
	file(card, "Music/Home/stays.mp3", "s");
	file(card, "Music/Away/.here", "");
	snprintf(b[0], 1200, "%s/Music/Home/stays.mp3", card);
	snprintf(b[1], 1200, "%s/Music/Home", card);
	snprintf(b[2], 1200, "%s/Music/Away", card);
	snprintf(b[3], 1200, "%s/Music/Home/other.mp3", card);
	snprintf(b[4], 1200, "%s/Music/Away/other.mp3", card);
	snprintf(b[5], 1200, "%s/Music/Away/stays.mp3", card);

	/* A folder's pair with a shield before it: the folder went to Away,
	 * one file of it is at Home (it came home, or never went) */
	go[0] = (pm_pair){ b[0], b[0] };
	go[1] = (pm_pair){ b[1], b[2] };
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	snprintf(g_kept[1], sizeof g_kept[1], "%s", b[3]);
	CHECK(pm_path(go, 2, b[0], line, sizeof line) && !strcmp(line, b[0]), "pm_path does not answer a shielded path itself");
	CHECK(pm_moved(go, 2) == 2 && pm_owed() == 0, "a go with a shield before its folder's pair was not taken");
	CHECK(!strcmp(g_kept[0], b[0]) && !strcmp(g_kept[1], b[4]),
	      "a shield before its folder's pair: the shielded file was carried (%s), or the folder's other file was not (%s)", g_kept[0], g_kept[1]);
	/* The same two pairs the other way round: the order is the caller's,
	 * and the first pair that holds a path moves it */
	go[0] = (pm_pair){ b[1], b[2] };
	go[1] = (pm_pair){ b[0], b[0] };
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	snprintf(g_kept[1], sizeof g_kept[1], "%s", b[3]);
	CHECK(pm_moved(go, 2) == 2 && !strcmp(g_kept[0], b[5]) && !strcmp(g_kept[1], b[4]),
	      "a shield AFTER its folder's pair shields nothing, as the order is the caller's: %s", g_kept[0]);
	/* A shield for a thing that is nowhere (it left its folder to a place
	 * nobody knows): nothing is at its place, and it holds all the same */
	snprintf(b[6], 1200, "%s/Music/Home/lost.mp3", card);
	snprintf(b[7], 1200, "%s/Music/Away/lost.mp3", card);
	go[0] = (pm_pair){ b[6], b[6] };
	go[1] = (pm_pair){ b[1], b[2] };
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[6]);
	snprintf(g_kept[1], sizeof g_kept[1], "%s", b[3]);
	CHECK(access(b[6], F_OK) != 0 && pm_moved(go, 2) == 2 && !strcmp(g_kept[0], b[6]) && !strcmp(g_kept[1], b[4]),
	      "a shield whose own place is empty was left out, and its folder's pair carried it: %s", g_kept[0]);
	/* A go of shields alone: nobody is told, nothing is written down */
	go[0] = (pm_pair){ b[0], b[0] };
	asked = g_asked;
	CHECK(pm_moved(go, 1) == 1 && g_asked == asked && pm_owed() == 0 && access(g_hook_note, F_OK) != 0,
	      "a go of shields alone was said to a listener, or written down");
	/* pm_move renames, and takes no pair that goes nowhere */
	CHECK(pm_move(go, 1) == 0, "pm_move took a pair whose two places are the same");
	/* The files of MP4: a song held by a shield has no line written again */
	CHECK(mp4moved_rel(card, go, 1, "Music/Home/stays.mp3", line, sizeof line) == 0, "a path a shield holds was said to be moved");
	card_drop(card);

	/* A go in two parts, with an id: all written down in one note, then
	 * the caller is told, and only then a listener, a go a call */
	card_make(card, sizeof card);
	snprintf(g_hook_note, sizeof g_hook_note, "%s/" NOTE, card);
	file(card, "Music/B/1.mp3", "1");
	file(card, "Music/D/2.mp3", "2");
	snprintf(b[0], 1200, "%s/Music/A/1.mp3", card);
	snprintf(b[1], 1200, "%s/Music/B/1.mp3", card);
	snprintf(b[2], 1200, "%s/Music/C/2.mp3", card);
	snprintf(b[3], 1200, "%s/Music/D/2.mp3", card);
	go[0] = (pm_pair){ b[0], b[1] };
	go[1] = (pm_pair){ b[2], b[3] };
	part[0] = (pm_part){ &go[0], 1 };
	part[1] = (pm_part){ &go[1], 1 };
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	snprintf(g_kept[1], sizeof g_kept[1], "%s", b[2]);
	g_hook_calls = 0;
	g_hook_answer = true;
	asked = g_asked;
	CHECK(pm_moved_parts(part, 2, ids, 1, hook, (void *)ids[0]) == 2, "a go in two parts was not taken");
	CHECK(g_hook_calls == 1 && g_hook_noted && g_hook_has && g_hook_asked == asked,
	      "the caller was not told once, with the note on the card, its id in it, and before any listener (calls %d, note %d, id %d)",
	      g_hook_calls, g_hook_noted, g_hook_has);
	CHECK(g_asked == asked && pm_owed() == 2 && !pm_note_has(ids[0]) && !strcmp(g_kept[0], b[0]),
	      "after the call: something was said already, or the two goes are not written down, or the id stayed though the caller's list is gone");
	CHECK(pm_say_one() == 1 && !strcmp(g_kept[0], b[1]) && !strcmp(g_kept[1], b[2]), "the first call did not say the first part alone");
	CHECK(pm_say_one() == 0 && !strcmp(g_kept[1], b[3]) && access(g_hook_note, F_OK) != 0, "the second call did not say the second part and end the note");
	CHECK(pm_say_one() == 0, "a call with nothing written down did something");
	/* A listener that cannot write: the go stays, and a call that could
	 * tell nobody says so, so no caller asks for ever */
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	g_refuse_all = true;
	CHECK(pm_moved_parts(part, 1, ids, 1, hook, (void *)ids[0]) == 1 && pm_say_one() == 1 && pm_owed() == 1,
	      "a go that one listener cannot take is not kept for it after the first call");
	asked = g_asked;
	CHECK(pm_say_one() == -1 && g_asked == asked + 1 && pm_owed() == 1,
	      "a call in which the one listener that is owed the go could not take it did not say so: a caller would ask for ever");
	g_lost = false;
	{
		/* Held in the pass that asks it; with the listener not asked at all
		 * (its turn does not come: an earlier go is owed to it) nobody is told */
		pm_part two[2] = { part[0], part[1] };

		snprintf(g_kept[1], sizeof g_kept[1], "%s", b[2]);
		CHECK(pm_moved_parts(two + 1, 1, ids, 1, hook, (void *)ids[0]) == 1 && pm_owed() == 2, "a second go behind the kept one was not written down");
	}
	g_refuse_all = false;
	CHECK(pm_say_one() == 1 && pm_say_one() == 0 && !strcmp(g_kept[0], b[1]) && !strcmp(g_kept[1], b[3]), "the listener that can write again did not take the two goes, a call each");

	/* The caller's list could not be taken away: the id stays in the note
	 * with no go of its own, the goes are said all the same, and nothing
	 * is held up by it */
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	g_hook_answer = false;
	CHECK(pm_moved_parts(part, 1, ids, 1, hook, (void *)ids[0]) == 1 && pm_note_has(ids[0]) && pm_owed() == 1, "a list that stays: the id did not stay with it");
	CHECK(pm_say_one() == 0 && !strcmp(g_kept[0], b[1]) && pm_note_has(ids[0]) && pm_owed() == 0 && access(g_hook_note, F_OK) == 0,
	      "the go is over: the id did not outlive it, or a go is still counted");
	CHECK(pm_recover() && pm_note_has(ids[0]), "a start with only an id in the note took the note away");
	/* The system's own move, with that id in the note: the id holds it up
	 * no more than no note does, and the move does not write the id away */
	CHECK(album_move(card, false) == 2 && pm_note_has(ids[0]) && pm_owed() == 0, "an album moved while an id is kept: not moved, or the id is gone");
	CHECK(album_move(card, true) == 2 && pm_note_has(ids[0]), "the album moved back while an id is kept: not moved, or the id is gone");
	pm_note_forget("1700000000-zz99");
	CHECK(pm_note_has(ids[0]), "another id forgotten took this one");
	pm_note_forget(ids[0]);
	CHECK(!pm_note_has(ids[0]) && access(g_hook_note, F_OK) != 0, "the id forgotten: the note is still there");

	/* The power goes between the note and the caller's own list: at the
	 * next start the note has the id, so the caller knows its list as
	 * said; and the start finishes the two goes */
	snprintf(g_kept[0], sizeof g_kept[0], "%s", b[0]);
	snprintf(g_kept[1], sizeof g_kept[1], "%s", b[2]);
	g_hook_answer = true;
	g_hook_calls = 0;
	pm_cut = 1;
	CHECK(pm_moved_parts(part, 2, ids, 1, hook, (void *)ids[0]) == -2 && g_hook_calls == 0, "the cut after the note did not stop the call before the caller was told");
	pm_cut = 0;
	CHECK(pm_note_has(ids[0]) && pm_owed() == 2 && !strcmp(g_kept[0], b[0]), "after that cut the note has not the id and the two goes, with nobody told");
	CHECK(pm_recover() && !strcmp(g_kept[0], b[1]) && !strcmp(g_kept[1], b[3]) && pm_note_has(ids[0]), "the next start did not finish the two goes and keep the id for the caller");
	pm_note_forget(NULL);
	CHECK(!pm_note_has(ids[0]) && access(g_hook_note, F_OK) != 0, "every id forgotten: the note is still there");

	/* Parts that are none, and ids that are none: nothing is written */
	go[2] = (pm_pair){ "/etc/passwd", b[1] };
	part[1] = (pm_part){ &go[2], 1 };
	CHECK(pm_moved_parts(part, 2, ids, 1, hook, (void *)ids[0]) == -1 && access(g_hook_note, F_OK) != 0, "a part with a pair that is no pair was written down");
	part[1] = (pm_part){ &go[1], 1 };
	{
		const char *bad[1] = { "An Id" };

		CHECK(pm_moved_parts(part, 2, bad, 1, hook, NULL) == -1 && access(g_hook_note, F_OK) != 0, "an id that is none was taken");
	}
	/* A part of shields alone is no go; the caller's list goes all the same */
	go[2] = (pm_pair){ b[1], b[1] };
	part[0] = (pm_part){ &go[2], 1 };
	g_hook_calls = 0;
	asked = g_asked;
	CHECK(pm_moved_parts(part, 1, ids, 1, hook, (void *)ids[0]) == 0 && g_hook_calls == 1 && pm_owed() == 0 && g_asked == asked && !pm_note_has(ids[0]),
	      "a part of shields alone: a go was written, or the caller was not told");
	/* An id in a note that other hands wrote wrong: none of the note is followed */
	if ((f = fopen(g_hook_note, "w"))) {
		fprintf(f, "ZPM2\nkept\tAn Id\nmoved\t0\nowe\t%s\n%s\t%s\nend\n", STUBBORN.name, b[0], b[1]);
		fclose(f);
	}
	CHECK(pm_owed() == 0 && !pm_note_has("An Id"), "a note with an id that is none was followed");
	unlink(g_hook_note);
	card_drop(card);
}

int main(void)
{
	int i;

	for (i = 0; i < MP4MOVED_N; i++) pm_listen(&MP4MOVED[i]);
	pm_listen(&STUBBORN);
	paths();
	whole();
	cuts();
	told_cuts();
	refused();
	told();
	order();
	forged();
	pictures();
	pictures_kept();
	pictures_written();
	shields_and_parts();
	measure();
	if (fails) { fprintf(stderr, "check-pathmove: %d failed\n", fails); return 1; }
	printf("check-pathmove: a path that moves takes its playlists, favorites, plays and kept queue, or nothing moves\n");
	return 0;
}
