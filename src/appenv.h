/* SPDX-License-Identifier: GPL-3.0-only */
/* What the launcher says of the system as it hands an app over: the look
 * that is on, the language, the clock's form and zone, the system's sounds, the
 * motor's level, the battery icon, and which handheld this is. The SDK's
 * library reads each from the app's environment (sdk/README.md, "What an
 * app is given when it starts"), and the app's environment is made by
 * zyapp, in the system image, from one small file the launcher writes here
 * (src/zyapp.h, "What the launcher says of the system", has the file's
 * form and the rule zyapp holds each line to).
 *
 * The launcher has gone by the time the app runs, so everything is said as
 * it is at the hand-over: Auto is already the theme it shows now. A change
 * in the in-game menu over the app (the volume, the brightness) is the
 * system's own and needs no word here; one that an app would have to draw
 * differently for reaches it at its next start.
 *
 * Two of the values are files of the system image's own, which is all an
 * app's box has of the system: the handheld's facts and the folder of the
 * voice UI Sounds has on. Each is named only when it is there, so that an
 * image from before it leaves the library its own default. Plain C, no SDL
 * and no database: the launcher's caller reads the settings and hands them
 * over, and a check writes a file and reads it back (tools/zyapp-check.c). */
#ifndef ZYPEROS_APPENV_H
#define ZYPEROS_APPENV_H

#include <stdbool.h>
#include <stddef.h>

/* Where the launcher leaves the file: launch.sh's run_app gives it to
 * zyapp start (--env) and takes it away once the app has ended, so a start
 * again in between has the same words */
#define APPENV_FILE "/tmp/zyperos_app_env"

/* The system image's own, as an app's box has them */
#define APPENV_FACTS  "/usr/share/zyperos/sdk/facts"
/* A handheld's facts without their `video` lines, which the image has beside
 * each file that has such a line (plastron's zyperos.mk) */
#define APPENV_NO_VIDEO "-novideo"
#define APPENV_SOUNDS "/usr/share/zyperos/card/ZyperOS/res/sounds"

typedef struct {
	const char *device;        /* the handheld the launcher wears, by its profile's id */
	bool        no_video;      /* a board that does not play what that handheld's facts say (dev_plays_video) */
	bool        dark;          /* the theme that is on now */
	const char *tone;          /* that theme's background, as the settings keep it */
	const char *accent;
	const char *lang;          /* "pt-BR" */
	const char *voice;         /* UI Sounds' voice, as the settings keep it; NULL for Off */
	int         sound_level;   /* 0 to 100 */
	bool        clock24;
	const char *zone;          /* MENU > Clock's zone, as the database names it: "America/Sao_Paulo" */
	int         rumble_pct;    /* MENU > Sound > Rumble, 0 to 100 */
	const char *battery_icon;  /* as the settings keep it */
	const char *card2;         /* the second card's serial, in and its games used; NULL for none */
	/* Whether a path is there to read: access(2) on a handheld */
	bool      (*there)(const char *path);
} appenv;

/* The file's text into out. How long it is; 0 where it does not fit. A
 * value that would break its line's rule is left out, line and all, as one
 * not said: the library's default is better than a word zyapp passes over
 * with a line in the log. */
size_t appenv_text(const appenv *e, char *out, size_t n);

#endif
