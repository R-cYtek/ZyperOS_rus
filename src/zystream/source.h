/* SPDX-License-Identifier: GPL-3.0-only */
/* src/zystream/source.h: where zystream's pictures and sound come from.
 *
 *   the capture   what the handheld shows and plays, all of it (src/capshare.h):
 *                 the one program that captures gives its readers a shared
 *                 memory, and zystream is a reader named "stream". Over its
 *                 socket on the handheld; from a file that holds the same
 *                 memory on a computer, where tools/zycap-feed.c writes it.
 *   the test      a picture that changes as a game's does, made here, for a
 *                 run with no capture.
 *
 * NO PICTURE WITHOUT THE SIGN. The capture says of each picture whether the
 * share's sign was on the handheld's screen with it (capshare.h). One that was
 * not is never given: the last one that was stands until there is one again,
 * a card where there was none yet, and the sound is silence at once. Whoever uses this has
 * nothing to ask and nothing to do for it.
 *
 * One clock for both: the sound's. A picture is shown at `at`, counted in
 * sound frames (48000 a second), and the sound is read by the same count, so
 * the two never drift apart whatever the network does (rtp.h's times are made
 * from it). A source is open only while somebody watches: with no reader the
 * capture reads nothing, and that is what nobody watching costs. */
#ifndef ZYSTREAM_SOURCE_H
#define ZYSTREAM_SOURCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SRC_RATE 48000

enum { SRC_I420 = 1, SRC_NV12 = 2 };

typedef struct {
	int            w, h;        /* even; they can change from one picture to the next */
	int            fmt;         /* SRC_I420: three planes; SRC_NV12: two */
	const uint8_t *plane[3];
	int            stride[3];
	int64_t        at;          /* when it is shown, in sound frames */
} src_picture;

typedef enum { SRC_TEST, SRC_CAPTURE, SRC_FILE } src_kind;

/* Opens the source: `where` is the capture's socket, which is waited for up
 * to three seconds, as the capture may be starting, or the file, unused for
 * the test; `fps` the most pictures a second wanted, `half` the size. */
bool src_open(src_kind kind, const char *where, int fps, bool half);
bool src_open_choice(src_kind kind, const char *where, int fps, bool half, bool show_sensitive);
void src_close(void);
bool src_is_open(void);

/* A descriptor to wait on with poll() for news, or -1 for a source with none
 * (the test, the file): then look again within src_wait_ms() */
int  src_fd(void);
int  src_wait_ms(void);

/* The newest picture not given yet; false for none. It stays valid until the
 * next call. Pictures a slow reader did not take are skipped, never queued. */
bool src_next(src_picture *p);

/* The last picture given, once more, as shown now: the capture gives no
 * picture twice, so a screen that stands still gives none, and a viewer who
 * comes then still needs one. False before the first. */
bool src_again(src_picture *p);

/* Up to `most` frames of sound, 16-bit stereo, from where the last call
 * ended; *at is the first one's place in the count. Sound that was lost is
 * skipped: the count jumps, and the gap is silence at the viewer's. */
int  src_sound(int16_t *out, int most, int64_t *at);

/* The count now, for a sender's report: what time it is on the sound's clock */
int64_t src_now(void);

/* Another size or rate while it runs (a game loses frames): the pictures
 * change when the source has done it */
void src_want(int fps, bool half);

/* The port that runs keeps the sign off its display (src/sharetie.h, TIE_BLIND),
 * or shows its picture where the capture cannot read it: a page that says so
 * stands, in silence, until this is over and a picture comes with the sign up. */
void src_unseen(bool on);

/* The capture ended (the screen went off): zystream ends the share */
bool src_ended(void);

/* The capture is open for `ms` and has not made one picture since it began:
 * it finds no display it can read. A screen that stands still, or hides, is
 * not this: its first picture is there with the welcome (capshare.h). */
bool src_nothing(int ms);

/* How long that is given: a display that goes from one program to the next
 * has no picture for a moment */
#define SRC_NOTHING_MS 5000

#endif
