/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's playlists (src/playlist.h): .m3u8 files in Music/Playlists. A line
 * is a song by its path from the file's folder, a note and an empty line are
 * passed over, a Windows program's backslashes and its byte order mark are
 * read, and a path that leaves the card is no song; a song is written as the
 * path a computer's player reads; a list written is the list read back; the
 * card's playlists by name, the favorites apart; and the names a file can
 * have. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/playlist.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

static void lines(void)
{
	char o[512];

	CHECK(pl_line(PL_DIR, "../Low Tide/First Light/01 First Light.mp3\n", o, sizeof o) &&
	      !strcmp(o, "Music/Low Tide/First Light/01 First Light.mp3"), "a song from the file's folder: %s", o);
	CHECK(pl_line(PL_DIR, "..\\Low Tide\\Blue Hour\\02 Windows Down.flac\r\n", o, sizeof o) &&
	      !strcmp(o, "Music/Low Tide/Blue Hour/02 Windows Down.flac"), "a Windows line: %s", o);
	CHECK(pl_line(PL_DIR, "\xef\xbb\xbf../a/b.mp3", o, sizeof o) && !strcmp(o, "Music/a/b.mp3"), "after a byte order mark: %s", o);
	CHECK(pl_line(PL_DIR, "  ./Mine/x.mp3  ", o, sizeof o) && !strcmp(o, "Music/Playlists/Mine/x.mp3"), "beside the file: %s", o);
	CHECK(pl_line(PL_DIR, "../../Audiobooks/Book/01.mp3", o, sizeof o) && !strcmp(o, "Audiobooks/Book/01.mp3"),
	      "another folder of the card: %s", o);
	CHECK(!pl_line(PL_DIR, "#EXTM3U", o, sizeof o) && !pl_line(PL_DIR, "#EXTINF:236,Low Tide - First Light", o, sizeof o),
	      "a note is a song");
	CHECK(!pl_line(PL_DIR, "", o, sizeof o) && !pl_line(PL_DIR, "   \r\n", o, sizeof o), "an empty line is a song");
	CHECK(!pl_line(PL_DIR, "../../../etc/passwd", o, sizeof o), "a path out of the card is a song");
	CHECK(!pl_line(PL_DIR, "/Music/a/b.mp3", o, sizeof o) && !pl_line(PL_DIR, "C:\\Music\\a.mp3", o, sizeof o),
	      "a path from the top or a drive is a song");
	CHECK(!pl_line(PL_DIR, "../a/b.mp3", o, 8), "a song that does not fit was given");

	CHECK(pl_path_from(PL_DIR, "Music/Low Tide/First Light/01 First Light.mp3", o, sizeof o) &&
	      !strcmp(o, "../Low Tide/First Light/01 First Light.mp3"), "a song's line: %s", o);
	CHECK(pl_path_from(PL_DIR, "Audiobooks/Book/01.mp3", o, sizeof o) && !strcmp(o, "../../Audiobooks/Book/01.mp3"),
	      "another folder's line: %s", o);
	CHECK(pl_path_from(PL_DIR, "Music/Playlists/Mine/x.mp3", o, sizeof o) && !strcmp(o, "Mine/x.mp3"), "beside the file: %s", o);
	CHECK(pl_path_from(PL_DIR, "Music/Playlist/x.mp3", o, sizeof o) && !strcmp(o, "../Playlist/x.mp3"),
	      "a folder that only begins alike: %s", o);
}

static void files(const char *card)
{
	char names[8][PL_NAME], path[600];
	pl_list l = { 0 }, back;
	FILE *f;
	int n;

	CHECK(!pl_read(card, "Road Trip", &back) && back.n == 0, "a playlist that is not there was read");
	CHECK(pl_names(card, names, 8) == 0, "playlists on a card with none");
	CHECK(pl_add(&l, "Music/Low Tide/First Light/01 First Light.mp3") && pl_add(&l, "Music/S\xc3\xa1" "bado Azul/Mar\xc3\xa9 Alta/03 Janela.ogg") &&
	      !pl_add(&l, "Music/Low Tide/First Light/01 First Light.mp3") && !pl_add(&l, "") && l.n == 2, "adding songs: %d", l.n);
	CHECK(pl_write(card, "Road Trip", &l), "a playlist was not written");
	CHECK(pl_read(card, "Road Trip", &back) && back.n == 2 && !strcmp(back.songs[0], l.songs[0]) && !strcmp(back.songs[1], l.songs[1]),
	      "the playlist read back is not the one written (%d songs)", back.n);
	CHECK(pl_find(&back, l.songs[1]) == 1 && pl_find(&back, "Music/x.mp3") == -1, "finding a song");
	CHECK(pl_remove(&back, 0) && back.n == 1 && !strcmp(back.songs[0], l.songs[1]) && !pl_remove(&back, 5), "taking a song out");
	pl_free(&back);
	/* The file as a computer's player wants it */
	snprintf(path, sizeof path, "%s/" PL_DIR "/Road Trip" PL_EXT, card);
	f = fopen(path, "rb");
	CHECK(f != NULL, "the file is not where a playlist is kept");
	if (f) {
		char text[600] = "";

		n = (int)fread(text, 1, sizeof text - 1, f);
		text[n > 0 ? n : 0] = '\0';
		fclose(f);
		CHECK(!strncmp(text, "#EXTM3U\n../Low Tide/First Light/01 First Light.mp3\n", 50), "the file's lines: %s", text);
	}
	/* A computer's own: an .m3u with notes, a song twice and one off the card */
	snprintf(path, sizeof path, "%s/" PL_DIR "/Focus.m3u", card);
	f = fopen(path, "wb");
	if (f) {
		fputs("#EXTM3U\r\n#EXTINF:120,One\r\n..\\A\\one.mp3\r\n../A/one.mp3\r\n\r\n/Users/me/two.mp3\r\n../B/three.mp3", f);
		fclose(f);
	}
	CHECK(pl_read(card, "Focus", &back) && back.n == 2 && !strcmp(back.songs[0], "Music/A/one.mp3") &&
	      !strcmp(back.songs[1], "Music/B/three.mp3"), "a computer's .m3u: %d songs", back.n);
	pl_free(&back);
	/* The favorites are a playlist, and not in the list of them */
	CHECK(pl_write(card, PL_FAVORITES, &l) && pl_read(card, PL_FAVORITES, &back) && back.n == 2, "the favorites");
	pl_free(&back);
	n = pl_names(card, names, 8);
	CHECK(n == 2 && !strcmp(names[0], "Focus") && !strcmp(names[1], "Road Trip"), "the card's %d playlists by name", n);
	/* An empty list is a playlist of no songs */
	pl_free(&l);
	CHECK(pl_write(card, "Empty", &l) && pl_read(card, "Empty", &back) && back.n == 0, "a playlist of no songs");
	pl_free(&back);
}

static void names(void)
{
	CHECK(pl_name_ok("Road Trip") && pl_name_ok("S\xc3\xa1" "bado") && pl_name_ok("90s"), "a good name refused");
	CHECK(!pl_name_ok("") && !pl_name_ok(NULL) && !pl_name_ok(".hidden") && !pl_name_ok("a/b") && !pl_name_ok("a\\b") &&
	      !pl_name_ok("what?") && !pl_name_ok("x:y") && !pl_name_ok("end.") && !pl_name_ok("end ") && !pl_name_ok(" start"),
	      "a name a file cannot have was taken");
	CHECK(!pl_name_ok("Favorites") && !pl_name_ok("favorites"), "the favorites' name was taken for a playlist");
	{
		char longest[PL_NAME + 8];

		memset(longest, 'a', sizeof longest - 1);
		longest[sizeof longest - 1] = '\0';
		CHECK(!pl_name_ok(longest), "a name too long was taken");
	}
}

int main(void)
{
	char card[128], cmd[300];

	snprintf(card, sizeof card, "/tmp/zyperos-playlist-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s/Music'", card);
	if (system(cmd)) return 2;
	lines();
	files(card);
	names();
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "playlist-check: %d failed\n", fails); return 1; }
	printf("playlist-check: a line as a song and a song as its line, a list written and read back, a computer's "
	       ".m3u, the favorites apart, the names a playlist can have\n");
	return 0;
}
