/* SPDX-License-Identifier: GPL-3.0-only */
/* check-mp4dplace: where a PLAY begins (src/mp4d/mp4d.c), with the daemon's
 * own player thread on a stand-in decoder and output. A place past the file's
 * end, kept from a longer file that had its name, plays it from its start,
 * once; a place in it plays from there; a card that cannot be read, a file
 * with nothing in it and a seek past the end do not start one over. Each wait
 * is for the thread's own word (the pipe it wakes the socket's with). */
#include <poll.h>

#define main mp4d_main
#include "../src/mp4d/mp4d.c"
#undef main

/* Reached only when the word never comes */
#define CEILING_MS 60000

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* ---- the stand-ins ------------------------------------------------------------ */

/* A file is its name: "100" a hundred seconds, "0" nothing in it, "broken" one
 * the card does not give */
struct dec { double at, len; int sound; bool broken, gave, cut, song; };

#define STEP 10.0                    /* seconds of the file a read gives */
static char opened[200];             /* where each open was, "5000 0" */
static double heard;                 /* seconds given since the last clear */

dec *dec_open(const char *path, double at, double speed, int sound, char *err, size_t errn)
{
	dec *d = calloc(1, sizeof *d);

	(void)speed; (void)err; (void)errn;
	snprintf(opened + strlen(opened), sizeof opened - strlen(opened), "%s%.0f", opened[0] ? " " : "", at);
	if (!d) return NULL;
	d->broken = !strcmp(path, "broken");
	d->cut = strstr(path, "-cut") != NULL;
	d->song = strstr(path, "-song") != NULL;
	d->len = d->broken ? 100 : atof(path);
	d->at = at;
	d->sound = sound >= 0 ? sound : 1;
	return d;
}
int dec_read(dec *d, int16_t *buf, int max)
{
	if (d->broken || (d->cut && d->gave)) return -1;
	if (d->at >= d->len) return 0;
	memset(buf, 0, (size_t)max * DEC_CHANNELS * sizeof *buf);
	d->at += STEP;
	d->gave = true;
	heard += STEP;
	return max;
}
bool dec_gave(const dec *d) { return d->gave; }
double dec_pos(const dec *d) { return d->at; }
double dec_len(const dec *d) { return d->len; }
bool dec_video(const dec *d, int *w, int *h) { *w = d->song ? 0 : 640; *h = d->song ? 0 : 360; return !d->song; }
int dec_sound(const dec *d) { return d->sound; }
const char *dec_tag(const dec *d, const char *key) { (void)d; (void)key; return ""; }
int dec_chapters(const dec *d) { (void)d; return 0; }
double dec_chapter_at(const dec *d, int i) { (void)d; (void)i; return 0; }
const char *dec_chapter_title(const dec *d, int i) { (void)d; (void)i; return ""; }
void dec_close(dec *d) { free(d); }

bool pcm_open(const char *device) { (void)device; return true; }
void pcm_close(void) {}
static bool playing;
bool pcm_write(const int16_t *frames, int n) { (void)frames; (void)n; playing = true; return true; }
void pcm_rest(void) { playing = false; }
bool pcm_lost(void) { return false; }
bool pcm_boost(int db) { (void)db; return false; }
void pcm_drop(void) {}
long pcm_queued(void) { return 0; }
/* A command that comes while a file's last sound plays out; the player asks
 * this with its lock held */
static const qcmd *late;
long pcm_ahead(void)
{
	if (!late) return 0;
	q_push(late);
	late = NULL;
	return 1;
}
const char *pcm_error(void) { return ""; }
bool pcm_is_open(void) { return true; }
bool pcm_busy(void) { return false; }
void pcm_note(const char *fmt, ...) { (void)fmt; }
void pcm_trail_dump(int fd) { (void)fd; }
long pcm_in_write_ms(void) { return 0; }

bool vid_init(void (*w)(void)) { (void)w; return true; }
void vid_quit(void) {}
void vid_sync(const char *path, double at, unsigned play) { (void)path; (void)at; (void)play; }
void vid_subs(int stream) { (void)stream; }
bool vid_sub_take(vid_sub *out) { (void)out; return false; }
void vid_close(void) {}
void vid_clock(double at, bool playing, double speed) { (void)at; (void)playing; (void)speed; }
void vid_show(bool on) { (void)on; }
bool vid_ready(void) { return true; }
void vid_wind(double rate, double at, double len) { (void)rate; (void)at; (void)len; }
double vid_wind_at(void) { return 0; }
void vid_step(int by) { (void)by; }
bool vid_stepped(double *at) { (void)at; return false; }
bool far_is(const char *path) { (void)path; return false; }
bool far_waits(void) { return false; }
bool (*dec_stop)(void *ctx);

bool snap_init(void) { return true; }
void snap_quit(void) {}
void snap_play(const char *path, int vol, bool hold, unsigned request) { (void)path; (void)vol; (void)hold; (void)request; }
void bands_feed(const int16_t *frames, int n, long queued_after) { (void)frames; (void)n; (void)queued_after; }
void bands_drop(void) {}
bool bands_now(uint8_t out[BANDS_N]) { (void)out; return false; }
int cover_extract(const char *path, const char *base, char *out, size_t n) { (void)path; (void)base; (void)out; (void)n; return 0; }
int tags_folder_artist(const char *dir, char *out, size_t n) { (void)dir; (void)out; (void)n; return 0; }
double tags_folder_length(const char *dir) { (void)dir; return 0; }
int tags_lyrics_to(const char *path, const char *file) { (void)path; (void)file; return 0; }
void index_start(const char *card, unsigned asker, void (*w)(void)) { (void)card; (void)asker; (void)w; }
void index_stop(void) {}
bool index_take(index_status *st, bool all) { (void)st; (void)all; return false; }

/* ---- a file, from its PLAY to its last word ------------------------------------- */

static void send_cmd(const qcmd *q)
{
	pthread_mutex_lock(&S.mu);
	q_push(q);
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
}

/* The thread's next word; false at the ceiling */
static bool word(void)
{
	struct pollfd p = { .fd = g_wake[0], .events = POLLIN };
	char b[64];

	if (poll(&p, 1, CEILING_MS) <= 0) return false;
	return read(g_wake[0], b, sizeof b) > 0;
}

/* Until it is stopped (`paused` false) or held: "END", "ERROR" or "held" */
static const char *until(bool paused)
{
	const char *is = NULL;

	while (!is) {
		pthread_mutex_lock(&S.mu);
		if (paused && S.state == ST_PAUSED && q_len == 0) is = "held";
		else if (S.ev_err[0]) is = "ERROR";
		else if (S.ev_end)    is = "END";
		pthread_mutex_unlock(&S.mu);
		if (!is && !word()) is = "nothing";
	}
	return is;
}

static void begin(const char *path, double at, bool paused)
{
	qcmd q = { .c = C_PLAY, .at = at, .speed = 1, .paused = paused, .sound = -1, .subs = -1 };

	pthread_mutex_lock(&S.mu);
	S.ev_end = S.ev_state = S.ev_meta = 0;
	S.ev_err[0] = '\0';
	opened[0] = '\0';
	heard = 0;
	pthread_mutex_unlock(&S.mu);
	snprintf(q.path, sizeof q.path, "%s", path);
	send_cmd(&q);
}

static void ends(const char *what, const char *how, const char *where, double secs)
{
	const char *got = until(false);

	pthread_mutex_lock(&S.mu);
	CHECK(!strcmp(got, how) && !strcmp(opened, where) && heard == secs,
	      "%s: %s after opens at %s and %.0f s heard; want %s, %s, %.0f", what, got, opened, heard, how, where, secs);
	pthread_mutex_unlock(&S.mu);
}

int main(void)
{
	const qcmd resume = { .c = C_RESUME }, past = { .c = C_SEEK, .at = 5000 };
	pthread_t th;

	(void)mp4d_main;
	if (pipe(g_wake)) return 2;
	S.speed = 1.0;
	if (pthread_create(&th, NULL, player, NULL)) return 2;

	begin("100", 0, false);
	ends("from its start", "END", "0", 100);
	begin("100", 50, false);
	ends("from a place in it", "END", "50", 50);
	begin("100", 5000, false);
	ends("a place past its end: from its start, once", "END", "5000 0", 100);
	begin("0", 5000, false);
	ends("a file with nothing in it does not open for ever: it cannot be played", "ERROR", "5000 0", 0);
	begin("broken", 5000, false);
	ends("a card that cannot be read is an error, not a start over", "ERROR", "5000", 0);

	/* Only the launcher knows whether another song follows a broken one.
	 * A failed video has no next episode, even with a launcher listening. */
	pthread_mutex_lock(&S.mu);
	S.client = true;
	pthread_mutex_unlock(&S.mu);
	begin("100-cut", 0, false);
	ends("a video fails after the first sound", "ERROR", "0", 10);
	CHECK(!playing, "a broken video leaves the next game quiet");
	/* No announce between the failure and the replacement local PLAY.
	 * The daemon must not send the old error with the new file's STATE. */
	command(-1, "PLAY\tpath=50\tpaused=1\tplay=77");
	for (;;) {
		pthread_mutex_lock(&S.mu);
		bool held = S.state == ST_PAUSED && !q_len;
		pthread_mutex_unlock(&S.mu);
		if (held || !word()) break;
	}
	int pair[2];
	char response[4096];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return 2;
	announce(pair[0], 0);
	close(pair[0]);
	ssize_t bytes = read(pair[1], response, sizeof response - 1);
	close(pair[1]);
	if (bytes <= 0) return 2;
	response[bytes] = 0;
	CHECK(strstr(response, "STATE\tstate=paused\tpath=50\tplay=77") && !strstr(response, "ERROR"),
	      "an old error followed a new local PLAY: %s", response);
	begin("100-song-cut", 0, false);
	ends("a song fails after the first sound", "ERROR", "0", 10);
	CHECK(playing, "a broken song lets the game through before the next track");
	pthread_mutex_lock(&S.mu);
	S.client = false;
	pthread_mutex_unlock(&S.mu);
	begin("100-song-cut", 0, false);
	ends("no launcher to advance the song", "ERROR", "0", 10);
	CHECK(!playing, "a broken song with no listener leaves the next game quiet");

	/* Held where it opened (after a power-off), and then let go */
	begin("100", 5000, true);
	CHECK(!strcmp(until(true), "held"), "it never opened held");
	send_cmd(&resume);
	ends("held at a place past its end", "END", "5000 5000 0", 100);

	/* Sent past the end by hand, it is over */
	begin("100", 50, true);
	CHECK(!strcmp(until(true), "held"), "it never opened held");
	send_cmd(&past);
	send_cmd(&resume);
	ends("a seek past the end", "END", "50 5000 5000", 0);

	/* Another language picked: META says the one that plays, not the one
	 * the file was opened with */
	begin("100", 50, true);
	CHECK(!strcmp(until(true), "held"), "it never opened held");
	pthread_mutex_lock(&S.mu);
	CHECK(S.heard_si == 1, "opened with sound %d", S.heard_si);
	pthread_mutex_unlock(&S.mu);
	send_cmd(&(qcmd){ .c = C_SOUND, .sound = 2 });
	send_cmd(&resume);
	ends("another sound", "END", "50 50 50", 50);
	pthread_mutex_lock(&S.mu);
	CHECK(S.heard_si == 2, "another sound picked, and %d is said", S.heard_si);
	pthread_mutex_unlock(&S.mu);

	/* The next one asked for in a file's last half second: that file does
	 * not end over it. Held in that time, it ends once let go */
	{
		const qcmd next = { .c = C_PLAY, .path = "50", .speed = 1, .paused = true, .sound = -1, .subs = -1 };
		const qcmd hold = { .c = C_PAUSE };

		begin("100", 0, true);
		CHECK(!strcmp(until(true), "held"), "it never opened held");
		late = &next;
		send_cmd(&resume);
		CHECK(!strcmp(until(true), "held"), "the next one never opened");
		pthread_mutex_lock(&S.mu);
		CHECK(!S.ev_end && !strcmp(S.path, "50"), "the next one asked for at the end: ended %d, on %s", S.ev_end, S.path);
		pthread_mutex_unlock(&S.mu);
		late = &hold;
		begin("100", 0, false);
		CHECK(!strcmp(until(true), "held"), "held at the end");
		pthread_mutex_lock(&S.mu);
		CHECK(!S.ev_end, "held at the end, and it ended");
		pthread_mutex_unlock(&S.mu);
		send_cmd(&resume);
		/* Opened again where it was heard to, as each RESUME does */
		ends("held at the end and let go", "END", "0 100", 100);
	}

	pthread_mutex_lock(&S.mu);
	g_quit = 1;
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
	pthread_join(th, NULL);
	if (fails) { fprintf(stderr, "mp4dplace-check: %d failed\n", fails); return 1; }
	printf("mp4dplace-check: a place past a file's end plays it from its start, once, and no other end does\n");
	return 0;
}
