/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_VID_H
#define MP4D_VID_H

#include <stdbool.h>

#include "../subs.h"

/* The picture half of a file that has one: MP4's video.
 *
 * Its own thread with its own demuxer and decoder, so the sound's thread -
 * which is what everyone hears glitch - never waits on a video frame. The
 * sound stays the clock: the player thread says where the listener is after
 * every write (vid_clock), and this thread puts each picture out when that
 * clock reaches it, into the shared frames in /tmp (src/mp4frame.h) the
 * launcher draws from. A picture that comes too late is dropped rather than
 * shown late, and a decoder that keeps falling behind skips the frames
 * nothing else refers to, so the picture keeps time with the sound however
 * heavy the file is.
 *
 * Every call is cheap and never blocks on decoding: the work happens on the
 * thread, which takes the newest request whenever it gets to it. */

/* Map the frames file and start the thread. False when the file cannot be
 * made, and then the daemon plays sound only, as it always has. `wake` is
 * called from the thread when there is a subtitle to take. */
bool vid_init(void (*wake)(void));
void vid_quit(void);

/* The file `path` with its picture at `at` seconds - opened if it is a new
 * file, moved there if it is the same one and more than a frame or two away,
 * and otherwise left alone, so a pause and resume does not seek. */
/* The PLAY number follows each picture. Seeks and resumes keep it. */
void vid_sync(const char *path, double at, unsigned play);

/* The text track to read with the picture: a stream of the file vid_sync
 * names next or has open, -1 for none. Changed with the file open, the
 * picture is read again from where it is, so what is said now comes too. */
void vid_subs(int stream);
/* The next subtitle the picture's thread has read, once: the file and the stream
 * it is of, the seconds it is said at and for (0 where the file does not say), and its
 * words. False when there is none. */
typedef struct { char path[1024]; int stream; double at, dur; char text[SUB_TEXT]; } vid_sub;
bool vid_sub_take(vid_sub *out);

/* No picture: the file has none, or nothing is playing. */
void vid_close(void);

/* Where the listener is, in the file's seconds, and whether that is moving.
 * From the player thread after each write and each command. `speed`: how many
 * of the file's seconds go by in one. */
void vid_clock(double heard, bool playing, double speed);

/* Whether a picture of what vid_sync asked for last has gone out, or there is
 * none to wait for: a file without one, one that nothing here decodes, or
 * nobody looking. */
bool vid_ready(void);
/* Whether anyone is looking. While nobody is - the launcher on another
 * screen, the panel dark - nothing is decoded, and the picture is moved to
 * the sound again when somebody looks. */
void vid_show(bool on);

/* Rewind and fast forward: from `at` seconds the picture goes `rate` of the
 * file's seconds a second, below 0 back, with no sound, until a rate of 0
 * leaves it `at`. Another rate while it winds goes on from where it is. As
 * many pictures as the CPU has time for: it decodes less of the file and
 * never falls behind, down to the pictures that need no other. */
void vid_wind(double rate, double at, double len);
/* The time of the picture that is out: where the film goes on from */
double vid_wind_at(void);

/* Paused, the picture after the one shown (`by` 1) or before it (-1);
 * vid_stepped once it is out, and `at` its time */
void vid_step(int by);
bool vid_stepped(double *at);

#endif
