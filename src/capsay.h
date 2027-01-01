/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CAPSAY_H
#define ZYPEROS_CAPSAY_H

/* What a program that draws says to the capture of the whole system
 * (src/capshare.h, the CAP_SCREEN role): a secret is coming, hide; it is
 * gone, clear. With no recording and no stream there is no capture and no
 * socket, and nothing here is asked for anything: capsay_on is false.
 *
 * The capture is hidden until this says clear, and again when the connection
 * ends, so a program that stops or crashes hides it.
 *
 * The launcher says it by frames (src/private.h). A program that never draws
 * a secret opens this once and says clear. Plain C, no SDL. */

#include <stdbool.h>

/* The most one answer is waited for, ms: the capture answers between two
 * pictures, so a tenth of a second is three of them at 30 a second */
#define CAPSAY_WAIT_MS 100

/* Connects as the program `name`, hidden. False with no capture there, at
 * once and with nothing in the log, so it can be asked again and again. One
 * that has not taken it within CAPSAY_WAIT_MS is joined all the same, and
 * capsay_met is false until it has: it may still look, by the word of a
 * program that was there before. */
bool capsay_open(const char *name);
bool capsay_met(void);
/* It has, and answered all that was said to it, by the last look */
bool capsay_answered(void);
/* The last one asked for was there: joined, or it took no one in (its door is
 * full, it hung up). False for no socket, and for the socket of one that is
 * gone. */
bool capsay_there(void);
/* Another door than CAP_SOCK, for a host's checks; kept, not copied */
void capsay_at(const char *sock);
/* The same on a socket already connected, which is this module's from now on
 * (the checks' own capture) */
bool capsay_take(int fd, const char *name);
void capsay_close(void);
bool capsay_on(void);
/* Reads what the capture sent and never waits: capsay_on is false after it
 * when the capture has ended. For a program that has nothing to say. */
void capsay_look(void);

/* CAPSAY_HIDDEN: nothing drawn from now on is read. CAPSAY_WAITS: no answer
 * in `ms`, so do not draw the secret; ask again at the next frame.
 * CAPSAY_GONE: the capture ended, and there is nothing to hide from. */
typedef enum { CAPSAY_HIDDEN, CAPSAY_WAITS, CAPSAY_GONE } capsay_said;
capsay_said capsay_hide(int ms);
/* A marked launcher frame: a confirmed live reader alone may see it. */
capsay_said capsay_sensitive(int ms);
/* The same for a page that who watches live may see and nobody may keep
 * (CAP_LIVE): CAPSAY_HIDDEN, a recording does not get what is drawn from now
 * on. And capsay_clear's, for one that comes after a secret: the last picture
 * with that has left the panel. */
capsay_said capsay_live(int ms);
bool capsay_live_only(void);
bool capsay_sensitive_only(void);
/* The last picture with a secret has left the panel. False when it could not
 * be said: the capture stays hidden, and it is said again. */
bool capsay_clear(void);
/* Another program drew here and has ended, and this one's picture is back: a
 * clear said before is said again, since the capture hides when a screen goes
 * that had not said clear. Nothing for one that had not. */
void capsay_again(void);

#endif
