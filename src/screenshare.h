/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHARE_H
#define ZYPEROS_SHARE_H

/* Share Screen, the launcher's side: what the handheld shows and plays, live,
 * in a browser on the same network.
 *
 *   the capture   gives the pictures and the sound (src/capshare.h), and
 *                 hides what is private before anybody gets it
 *   zystream      serves the page and sends them (src/zystream/main.c)
 *   this file     starts the capture, starts and stops zystream, makes the
 *                 key and the PIN, and says who watches
 *
 * A share never outlives the program that holds it: with no sign of it on the
 * handheld there is no share. The sender has the read end of a pipe whose other
 * end this process holds, so for a launcher that crashes or is killed it ends
 * there, and the sender ends with it. Before a port the launcher hands the share
 * over (screenshare_hand), portkeys holds it for as long as the port is there,
 * and the launcher that starts after it takes it back, with its code, its PIN
 * and who watches (screenshare_tick): src/sharetie.h. One that was never handed
 * over is taken back by nobody: a launcher that starts and finds its files, or a
 * sender that somehow lives, ends it and takes the files away.
 *
 * The in-game menu over a port is a launcher too, while portkeys holds the
 * share: it looks at it, and can stop it (screenshare_beside).
 *
 * zystream keeps its state in SCREENSHARE_STATE, and this file keeps the door
 * (the key and the PIN) in SCREENSHARE_DOOR.
 *
 * The door: the QR code carries a key that nobody can guess, new at each
 * start. The four digits beside it are for an address typed by hand; after
 * five wrong ones zystream takes no PIN, and this file gives it a new one at
 * once, which the screen then shows. zystream makes a guesser wait before it
 * takes the new one, and after the third time takes none (its header says
 * why): then there is no PIN to show, and screenshare_pin() is "".
 *
 * No SDL and no system calls of its own: every process and file action goes
 * through screenshare_ops, which src/shareview_screen.c fills with the real ones and
 * tools/screenshare-check.c with fakes. */

#include <stdbool.h>

#define SCREENSHARE_STATE "/tmp/zyperos-share.state"
#define SCREENSHARE_DOOR  "/tmp/zyperos-share.door"

/* The ports tried in their order: not File Transfer's or Player 2's 80, so
 * the three can run at once. While none of the two needs it, 80 leads here
 * (src/sharefront.h). Low, as a person may have to type one: zystream runs as
 * root, as p2d does on 80, and browsers refuse none of them. */
#define SCREENSHARE_PORTS { 81, 82, 83 }

#define SCREENSHARE_KEY_LEN 16
#define SCREENSHARE_PIN_LEN 4

typedef enum {
	SCREENSHARE_JOINED,       /* a viewer came; the count is how many watch now */
	SCREENSHARE_LEFT,         /* one left */
	SCREENSHARE_STOPPED,      /* the share ended by itself: zystream is gone, or the network changed */
	SCREENSHARE_NO_PICTURE,   /* it ended because the capture had no picture to give */
	SCREENSHARE_SMALLER,      /* the picture went to half size, as whole ones were late */
	SCREENSHARE_NEW_CODE,     /* five wrong PINs: the screen shows a new one */
	SCREENSHARE_PIN_OFF,      /* that happened three times: no PIN for this share, the QR code alone */
	SCREENSHARE_TV_ON,        /* the TV shows the handheld (sharetv.h) */
	SCREENSHARE_TV_STOPPED,   /* a share to a TV ended by itself; the count is its tv_why */
	SCREENSHARE_TV_SLOW,      /* the TV fell too far behind to play on (told as it begins, not while it lasts) */
} screenshare_news;

typedef enum {
	SCREENSHARE_OK,
	SCREENSHARE_NO_NET,       /* the handheld has no address a viewer could reach */
	SCREENSHARE_NO_START,     /* the capture did not start, or zystream on no port */
} screenshare_fail;

typedef struct {
	/* A program of its own, with the descriptor `keep` of this one's open in
	 * it and no other; its pid, or -1 */
	long (*spawn)(char *const argv[], int keep);
	/* The capture started, for a sender that is about to read it
	 * (src/sysrec.h's sysrec_capture): one that runs already is used. Nobody
	 * else starts it for a share, and with no reader it ends by itself, ten
	 * seconds after its start and three after its last one left. So it is
	 * asked for as a share starts and again as somebody comes to watch. False
	 * where it cannot be started. */
	bool (*capture)(void);
	/* A pipe that no other program gets: fd[0] to read, fd[1] to write.
	 * False for none. And one of its ends closed. */
	bool (*pipe)(int fd[2]);
	void (*close)(int fd);
	void (*signal)(long pid, int sig);
	/* That pid is a zystream or a zycast that runs */
	bool (*alive)(long pid);
	void (*sleep)(unsigned ms);
	/* The handheld's address on the network viewers are on */
	bool (*net_addr)(char *addr, unsigned n);
	bool (*random)(unsigned char *out, unsigned n);
	/* A small file whole into out (ended with a NUL); and written whole, for the launcher alone */
	bool (*read)(const char *path, char *out, unsigned n);
	bool (*write)(const char *path, const char *text);
	void (*remove)(const char *path);
	void (*notice)(screenshare_news what, int count);
	/* src/sharetie.h's, on SHARETIE_PATH: a word to who reads `fd`; the share
	 * that waits there taken as the launcher's, or SHARETIE_NONE or
	 * SHARETIE_WAITS; and whether the sender still has the other end */
	bool (*say)(int fd, char what);
	int  (*hold)(void);
	bool (*held)(int fd);
} screenshare_ops;

/* What does not change in a run: where zystream and the pages are, the
 * capture's socket, the handheld's name for the page, its language and the
 * look's file (or NULL) */
typedef struct {
	const char *bin, *root, *capture, *name, *lang, *theme;
} screenshare_places;

/* The ops and the places; what this process knew of a share is forgotten, as
 * in a launcher that just started */
void screenshare_use(const screenshare_ops *ops, const screenshare_places *places);

/* Starts a share; `heavy` for a game that fills the handheld: the smaller
 * picture, 20 a second, from the start */
screenshare_fail screenshare_start(bool heavy);
/* Only from the connection list, after a separate Show All Screens. */
screenshare_fail screenshare_start_choice(bool heavy, bool show_sensitive);
void screenshare_stop(void);
/* The same with no wait for zystream to be gone: for a moment that may not
 * wait (the frame in which a lid shuts, a port that starts). zystream is told
 * to end, and one that still lives a second later is ended for good, by a
 * later look or by screenshare_settle. */
void screenshare_stop_now(void);
/* A share that a look or screenshare_stop_now ended is only told to end, so
 * that no frame waits for it. Before the launcher leaves, with a share on or not: one that still
 * lives is waited for and ended for good. */
void screenshare_settle(void);

/* The share given out of this launcher's hands as it leaves for a port: the
 * last thing done with it. False with none on, or where its sender does not
 * listen: then it is to be ended. */
bool screenshare_hand(void);
/* Somebody else holds the share (the in-game menu over a port): this one says
 * how it goes and can stop it, and never ends one it did not start */
void screenshare_beside(void);

/* Looks at the share, at most four times a second however often it is
 * called: ends one that is not this launcher's, tells the news, gives a new PIN, and ends a
 * share whose zystream is gone or whose address changed, or that has no
 * picture to show */
void screenshare_tick(unsigned now_ms);

bool screenshare_on(void);
int  screenshare_viewers(void);
/* Display only. The running sender owns the choice. */
bool screenshare_show_sensitive(void);
/* For the code's screen, "" while off: the page's address as a QR code holds
 * it (with the key), as a person types it (without), and the PIN */
const char *screenshare_code(void);
const char *screenshare_address(void);
/* Where zystream is, "" and 0 while off; and by what the handheld is reached
 * there: `name` ("zyperos.local", NULL for none), and whether port 80 leads to
 * the page (src/sharefront.h). The address a person types is then
 * "zyperos.local", or "zyperos.local:81". The QR code keeps the number and
 * the port: some phones open no .local name, and what it says stays true when
 * the name or port 80 goes to somebody else. */
const char *screenshare_host(void);
int screenshare_port(void);
void screenshare_known_as(const char *name, bool front);
/* The picture is the smaller one now, by a heavy game's wish or by zystream's own */
bool screenshare_smaller(void);
const char *screenshare_pin(void);       /* "" also once the PIN is off for this share */

/* One at a time (DESIGN.md 11.61): a share that would start while a recording
 * runs. The first press only says so; the same press again within
 * SCREENSHARE_AGAIN_MS ends the recording and goes on. As the recorder's half,
 * a hold while the screen is shared (sharesign_first, src/sharesign.h).
 *
 * All zeros to begin with. `runs`: a recording does. One that was told to end
 * runs on until its file is whole: SCREENSHARE_GO for it, for as long. */
#define SCREENSHARE_AGAIN_MS 8000u
typedef struct {
	bool     said, ending;
	unsigned at;
} screenshare_first;
typedef enum {
	SCREENSHARE_GO,           /* nothing is in the way: the share may start */
	SCREENSHARE_SAY,          /* say that a recording runs, and start nothing */
	SCREENSHARE_END_IT,       /* end the recording, then go on */
} screenshare_step;
screenshare_step screenshare_first_press(screenshare_first *f, bool runs, unsigned now_ms);
/* At every look: a recording that has ended is forgotten, so the next one is
 * asked about as the first was */
void screenshare_first_look(screenshare_first *f, bool runs);

/* A game that fills the handheld started or ended while the share runs */
void screenshare_heavy(bool heavy);

#endif
