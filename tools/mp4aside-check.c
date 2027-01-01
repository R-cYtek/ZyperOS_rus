/* SPDX-License-Identifier: GPL-3.0-only */
/* A video beside MP4's queue (src/mp4c.h, mp4c_aside), which Album's viewer
 * plays a recording by: src/mp4c.c against a stand-in for its daemon on a
 * socket of the check's own, in FOLDER. What was playing comes back where it
 * was.
 *
 *     mp4aside-check FOLDER */
#include "../src/mp4c.h"
#include "../src/mp4lib.h"
#include "../src/platform.h"

#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) { printf("  FAIL %s\n", what); fails++; }
}

/* ---- what mp4c.c needs of the launcher ---- */

static unsigned g_ms = 1000;
unsigned plat_now_ms(void) { return g_ms; }
bool plat_spawn_detached(char *const argv[], const char *const envkv[], const char *workdir)
{
	(void)argv; (void)envkv; (void)workdir;
	return true;
}
void ml_track_name(const char *file, char *out, int n) { snprintf(out, (size_t)n, "%s", file); }

/* ---- the daemon ---- */

static int g_ls = -1, g_c = -1;
static char g_in[8192], g_file[512], g_said[8192];
static size_t g_have;
static const char *g_state = "stopped";
static double g_at;
static unsigned g_play;
static bool g_slow;              /* a PLAY's file is not open until opens() */

static void say(const char *l)
{
	if (g_c >= 0 && send(g_c, l, strlen(l), 0) < 0) return;
}

static void state(void)
{
	char l[700];

	snprintf(l, sizeof l, "STATE\tstate=%s\tpath=%s\nPOS\tat=%.1f\tlen=100.0\n", g_state, g_file, g_at);
	say(l);
}

static void heard(const char *l)
{
	const char *at = strstr(l, "\tat="), *path = strstr(l, "path=");

	/* What is asked of it as it connects is not what this is about */
	if (!strncmp(l, "SINK", 4) || !strncmp(l, "CHANNELS", 8) || !strncmp(l, "VIDEO", 5) || !strncmp(l, "BANDS", 5)) return;
	snprintf(g_said + strlen(g_said), sizeof g_said - strlen(g_said), "%s\n", l);
	if (!strncmp(l, "PLAY", 4) && path) {
		const char *id = strstr(l, "\tplay=");
		g_play = id ? (unsigned)strtoul(id + 6, NULL, 10) : 0;
		snprintf(g_file, sizeof g_file, "%.*s", (int)strcspn(path + 5, "\t"), path + 5);
		g_at = at ? atof(at + 4) : 0;
		g_state = strstr(l, "\tpaused=1") ? "paused" : "playing";
		if (!g_slow) state();
	} else if (!strcmp(l, "PAUSE") || !strcmp(l, "RESUME") || !strcmp(l, "STOP")) {
		g_state = l[0] == 'P' ? "paused" : l[0] == 'R' ? "playing" : "stopped";
		if (!g_slow) state();
	}
}

static void daemon_step(void)
{
	int c = accept(g_ls, NULL, NULL);
	ssize_t k;
	char *nl;

	if (c >= 0) {
		if (g_c >= 0) close(g_c);
		g_c = c;
		fcntl(c, F_SETFL, O_NONBLOCK);
		g_have = 0;
		say("READY\tproto=7\n");
		state();
		say("SINK\tdevice=default\n");
	}
	while (g_c >= 0 && (k = recv(g_c, g_in + g_have, sizeof g_in - 1 - g_have, 0)) > 0) {
		g_have += (size_t)k;
		g_in[g_have] = '\0';
		while ((nl = strchr(g_in, '\n'))) {
			*nl = '\0';
			heard(g_in);
			g_have -= (size_t)(nl + 1 - g_in);
			memmove(g_in, nl + 1, g_have + 1);
		}
	}
}

static void turn(void)
{
	for (int i = 0; i < 20; i++) {
		mp4c_poll();
		daemon_step();
		g_ms += 5;
	}
}

static void ends(void)
{
	char l[700];

	snprintf(l, sizeof l, "END\tpath=%s\n", g_file);
	g_state = "stopped";
	say(l);
	state();
	turn();
}

static void opens(void)
{
	g_slow = false;
	state();
	turn();
}

static bool asked(const char *what)
{
	const bool there = strstr(g_said, what) != NULL;

	if (!there) printf("       not said: %s; said: %s\n", what, g_said);
	g_said[0] = '\0';
	return there;
}

/* The music of Album's slideshow: songs beside the queue, silence in their
 * place, and MP4 asked for a queue of its own over them */
static void beside(const char *const *songs, int n)
{
	static const char *const OTHER[] = { "Music/B/x.mp3", "Music/B/y.mp3" };
	const muq_mode was = mp4c_mode();

	g_slow = false;
	mp4c_play(songs, n, 1, 0, false, 1.0, "An Artist", "An Album");
	turn();
	g_at = 42;
	state();
	turn();
	g_said[0] = '\0';
	mp4c_aside_songs(OTHER, 2, false);
	turn();
	ck(asked("PLAY\tpath=/card/Music/B/x.mp3") && mp4c_aside_on() && !mp4c_is_videos(), "songs beside the queue play");
	ends();
	ends();
	ck(!strcmp(g_file, "/card/Music/B/x.mp3") && mp4c_playing(), "round and round");
	mp4c_aside_songs(OTHER, 2, true);
	turn();
	ck(mp4c_playing() && !strncmp(mp4c_path(), "Music/B/", 8) && mp4c_mode() == was, "a second list, shuffled, and MP4's own mode as it was");
	mp4c_aside_quiet();
	turn();
	ck(mp4c_aside_on() && !mp4c_heard() && !strcmp(g_state, "stopped"), "silence in their place");
	mp4c_aside_end();
	turn();
	ck(mp4c_playing() && !strcmp(mp4c_path(), "Music/A/02.mp3") && mp4c_track(2) && !strcmp(mp4c_track(2), "Music/A/03.mp3") && !mp4c_track(3),
	   "and after them the album is back, on its song");
	ck(fabs(g_at - 42) < 2 && mp4c_mode() == was && !strcmp(mp4c_now()->artist, "An Artist"), "where it was in it, in its mode, with its names");
	/* A queue of its own asked of MP4 over the slideshow stays */
	mp4c_aside_songs(OTHER, 2, false);
	turn();
	mp4c_aside_over();
	mp4c_play(songs, n, 2, 0, false, 1.0, "An Artist", "An Album");
	turn();
	g_said[0] = '\0';
	mp4c_aside_end();
	turn();
	ck(!mp4c_aside_on() && !g_said[0] && mp4c_playing() && !strcmp(mp4c_path(), "Music/A/03.mp3"), "a queue asked for over them stays as they end");
	/* A video of Album's is not ended by it */
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	mp4c_aside_over();
	ck(mp4c_aside_on(), "a video beside the queue is not over by that");
	mp4c_aside_end();
	turn();
	ck(!strcmp(mp4c_path(), "Music/A/03.mp3"), "and gives it back");
}

int main(int argc, char **argv)
{
	static const char *const SONGS[] = { "Music/A/01.mp3", "Music/A/02.mp3", "Music/A/03.mp3" };
	struct sockaddr_un sa = { .sun_family = AF_UNIX };

	if (argc != 2) return 2;
	signal(SIGPIPE, SIG_IGN);      /* the daemon's word to a client that has gone */
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s/mp4aside.sock", argv[1]);
	setenv("ZYPEROS_MP4_SOCKET", sa.sun_path, 1);
	g_ls = socket(AF_UNIX, SOCK_STREAM, 0);
	if (bind(g_ls, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(g_ls, 4) != 0) { perror("socket"); return 1; }
	fcntl(g_ls, F_SETFL, O_NONBLOCK);
	mp4c_init("/nothing", "/card");
	mp4c_set_video_mode(MUQ_REPEAT_ONE);

	/* Nothing before it */
	mp4c_aside("Screenshots/SNES/a.mp4");
	ck(mp4c_aside_on() && (mp4c_waiting() || mp4c_playing()), "a video is asked for");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/a.mp4"), "and plays");
	ck(mp4c_playing() && !mp4c_waiting() && mp4c_is_videos(), "as a video");
	mp4c_toggle();
	turn();
	ck(g_play && mp4c_aside_play() == g_play, "pause keeps the Album PLAY number");
	ck(asked("PAUSE") && mp4c_now()->state == MU_PAUSED, "held");
	mp4c_toggle();
	turn();
	ck(mp4c_aside_play() == g_play, "resume keeps the Album PLAY number");
	ck(asked("RESUME") && mp4c_playing(), "and on");
	ends();
	ck(!mp4c_playing() && !mp4c_waiting() && mp4c_now()->state == MU_STOPPED && !strstr(g_said, "PLAY"),
	   "at its end it stops, whatever Repeat says");
	mp4c_aside_end();
	turn();
	ck(!mp4c_aside_play(), "leaving Album clears the picture owner");
	ck(!mp4c_aside_on() && !mp4c_heard() && !mp4c_track(0) && !strstr(g_said, "PLAY"), "nothing was playing, and nothing is");
	ck(asked("STOP") && !strcmp(g_state, "stopped"), "the daemon is told to stop");
	/* Left in its middle, the same: never a video heard with no screen */
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	mp4c_aside_end();
	turn();
	ck(!strcmp(g_state, "stopped") && !mp4c_heard(), "left in its middle it stops too");
	ck(mp4c_video_mode() == MUQ_REPEAT_ONE, "Repeat is as it was set");
	/* The old ERROR and its STATE can already be in the socket when
	 * another PLAY replaces it, including a replay of the very same file. */
	for (int same = 0; same <= 1; same++) {
		char late[512];
		mp4c_aside("Screenshots/SNES/a.mp4");
		turn();
		unsigned old = g_play;
		mp4c_aside(same ? "Screenshots/SNES/a.mp4" : "Screenshots/SNES/b.mp4");
		snprintf(late, sizeof late, "ERROR\twhy=old\tpath=%s\tplay=%u\nSTATE\tstate=stopped\tpath=%s\tplay=%u\n",
		         "/card/Screenshots/SNES/a.mp4", old, "/card/Screenshots/SNES/a.mp4", old);
		g_said[0] = '\0';
		say(late);
		turn();
		ck(g_play && g_play != old && mp4c_aside_play() == g_play, "replacement has its own PLAY number");
		ck(mp4c_playing() && !mp4c_take_failed() && !strstr(g_said, "STOP"),
		   same ? "a late error cannot stop a replay" : "a late error cannot stop the next video");
		say(late);
		turn();
		ck(mp4c_playing() && !mp4c_take_failed() && !strstr(g_said, "STOP"), "old error after new STATE");
	}
	mp4c_aside_end();
	turn();
	/* A video can fail before the decoder identifies a picture. Only the
	 * launcher knows it is a video, and will not ask for a next track. */
	mp4c_aside("Screenshots/SNES/broken.mp4");
	turn();
	g_said[0] = '\0';
	say("ERROR\twhy=no picture\n");
	turn();
	ck(mp4c_take_failed() && !mp4c_playing() && asked("STOP"), "a failed video releases Game Volume");
	mp4c_aside_end();
	turn();
	g_said[0] = '\0';

	/* A song in its middle */
	mp4c_play(SONGS, 3, 1, 0, false, 1.0, "An Artist", "An Album");
	turn();
	g_at = 42;
	state();
	turn();
	g_said[0] = '\0';
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/a.mp4\tat=0.0") && !strcmp(mp4c_track(0), "Screenshots/SNES/a.mp4") && !mp4c_track(1),
	   "over music, the video alone");
	mp4c_aside("Screenshots/SNES/b.mp4");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/b.mp4"), "another in its place");
	mp4c_aside_end();
	turn();
	ck(!strcmp(g_file, "/card/Music/A/02.mp3"), "the video makes way");
	ck(mp4c_playing() && !strcmp(mp4c_path(), "Music/A/02.mp3") && mp4c_track(2) && !strcmp(mp4c_track(2), "Music/A/03.mp3") &&
	   !mp4c_is_videos(), "and the album is back, on its song");
	ck(fabs(g_at - 42) < 2, "where it was in it");
	ck(!strcmp(mp4c_now()->artist, "An Artist"), "with its names");
	ends();
	ck(!strcmp(g_file, "/card/Music/A/03.mp3") && mp4c_playing(), "and goes on to the next");

	/* Next as a song runs out: its END comes after the next one was asked
	 * for, and moves nothing on */
	mp4c_play(SONGS, 3, 0, 0, false, 1.0, "An Artist", "An Album");
	turn();
	mp4c_next();
	say("END\tpath=/card/Music/A/01.mp3\n");
	turn();
	ck(!strcmp(mp4c_path(), "Music/A/02.mp3") && !strcmp(g_file, "/card/Music/A/02.mp3") && mp4c_playing(),
	   "the end of the song before skips none");
	ends();
	ck(!strcmp(g_file, "/card/Music/A/03.mp3") && mp4c_playing(), "and its own end goes on");

	/* The daemon keeps a game over the music at its level from one song to
	 * the next, so it has to hear that there is none */
	mp4c_play(SONGS, 3, 1, 0, false, 1.0, "An Artist", "An Album");
	turn();
	g_said[0] = '\0';
	ends();
	ck(!strstr(g_said, "STOP") && asked("PLAY\tpath=/card/Music/A/03.mp3"), "between two songs nothing says that the music is over");
	ends();
	ck(asked("STOP") && mp4c_now()->state == MU_STOPPED && mp4c_take_ran_out(), "after the last one the daemon is told that it is");
	mp4c_play(SONGS, 3, 0, 0, false, 1.0, "An Artist", "An Album");
	mp4c_stop_at_end(true);
	turn();
	g_said[0] = '\0';
	ends();
	ck(asked("STOP") && mp4c_now()->state == MU_STOPPED, "and at the end that the sleep timer waits for");
	mp4c_play(SONGS, 3, 2, 0, false, 1.0, "An Artist", "An Album");
	turn();

	/* A song that was paused */
	mp4c_toggle();
	turn();
	g_said[0] = '\0';
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	mp4c_aside_end();
	turn();
	ck(asked("\tpaused=1") && mp4c_now()->state == MU_PAUSED && !mp4c_playing() && !strcmp(mp4c_path(), "Music/A/03.mp3"),
	   "a paused song is back, paused");
	mp4c_aside_end();
	turn();
	ck(!strstr(g_said, "STOP"), "an end with none on does nothing");

	/* A type change can affect a later queue member. A sibling with the
	 * same prefix does not belong to that folder. */
	static const char *const VIDEOS[] = { "Videos/Artist Live/a.mp4", "Videos/Artist/Set/b.mp4" };
	ck(!mp4c_uses_video_folder("Music/A"), "music is independent of video folder types");
	mp4c_play_videos(VIDEOS, 2, 0, 0, 1.0, NULL, NULL);
	turn();
	ck(mp4c_uses_video_folder("Videos/Artist") && mp4c_uses_video_folder("Videos/Artist Live") &&
	   !mp4c_uses_video_folder("Videos/Art"), "a folder boundary on every queued video");
	g_said[0] = '\0';
	unsigned discarded = g_play;
	mp4c_discard_videos();
	turn();
	ck(asked("STOP") && !mp4c_is_videos() && !mp4c_track(0) && !mp4c_track(1) && !mp4c_heard(),
	   "the changed queue cannot restart");
	say("END\tpath=/card/Videos/Artist Live/a.mp4\n");
	turn();
	ck(!strstr(g_said, "PLAY") && !mp4c_playing(), "a late end cannot start the next video");

	/* Preserve the STOP generation across queue disposal. Neither a late
	 * end nor a late state belongs to the empty player or a replay. */
	char late[600], ended[512];
	mp4c_take_ended(ended, sizeof ended); /* the untagged END above */
	snprintf(late, sizeof late, "ERROR\twhy=discarded\tpath=/card/%s\tplay=%u\n"
	         "STATE\tstate=playing\tpath=/card/%s\tplay=%u\nEND\tpath=/card/%s\tplay=%u\n",
	         VIDEOS[0], discarded, VIDEOS[0], discarded, VIDEOS[0], discarded);
	say(late);
	turn();
	ck(!mp4c_take_ended(ended, sizeof ended) && !mp4c_playing() && !mp4c_take_failed(),
	   "discarded play cannot report progress, an end or an error");
	mp4c_play_videos(VIDEOS, 2, 0, 0, 1.0, NULL, NULL);
	turn();
	g_said[0] = '\0';
	say(late);
	turn();
	ck(discarded && g_play != discarded && mp4c_playing() && !mp4c_take_ended(ended, sizeof ended) &&
	   !mp4c_take_failed() && !strstr(g_said, "STOP") && !strstr(g_said, "PLAY"),
	   "discarded ERROR, STATE and END cannot interrupt the same file on replay");

	/* A video that still opens, after a song that was paused: "play" of it
	 * leaves it alone, and the key that holds it lets it go again */
	mp4c_play(SONGS, 3, 0, 0, false, 1.0, "An Artist", "An Album");
	turn();
	mp4c_toggle();
	turn();
	g_slow = true;
	mp4c_play_videos(VIDEOS, 2, 0, 0, 1.0, NULL, NULL);
	turn();
	g_said[0] = '\0';
	mp4c_go_on();
	turn();
	ck(!g_said[0] && mp4c_to_play(), "play again on a video that opens says nothing");
	mp4c_toggle();
	turn();
	ck(asked("PAUSE") && !mp4c_to_play(), "held as it opens");
	mp4c_toggle();
	turn();
	ck(asked("RESUME") && mp4c_to_play(), "and let go by the same key");
	mp4c_toggle();
	turn();
	g_said[0] = '\0';
	mp4c_go_on();
	turn();
	ck(asked("RESUME") && mp4c_to_play(), "or by play again");
	ck(!mp4c_round_of(), "its first round follows none");
	opens();
	ck(mp4c_playing() && !mp4c_now()->index, "it opens, and plays");
	mp4c_go_on();
	turn();
	ck(!strstr(g_said, "PAUSE") && !strstr(g_said, "PLAY"), "play on what plays says nothing");

	/* Repeat One, its next round, and another video after it */
	const unsigned round = g_play;
	g_slow = true;
	ends();
	ck(asked("PLAY\tpath=/card/Videos/Artist Live/a.mp4") && mp4c_round_of() == round, "a round knows the one before it");
	opens();
	ck(mp4c_playing() && mp4c_round_of() == round, "and keeps it as it plays");
	mp4c_next();
	turn();
	ck(asked("PLAY\tpath=/card/Videos/Artist/Set/b.mp4") && !mp4c_round_of(), "another video is no round of it");

	/* Stopped as it opens */
	g_slow = true;
	mp4c_play_videos(VIDEOS, 2, 0, 0, 1.0, NULL, NULL);
	turn();
	mp4c_stop();
	ck(!mp4c_to_play() && !mp4c_heard(), "a video stopped as it opens is not to play");

	beside(SONGS, 3);

	printf("mp4aside: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
