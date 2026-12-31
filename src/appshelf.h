/* SPDX-License-Identifier: GPL-3.0-only */
/* The apps on the card, as the Apps shelf lists them (DESIGN.md 11.102,
 * docs/apps.md "On the card"): which folders of <card>/Apps are apps, what
 * each says of itself, how much room it takes, and Remove App's delete. No
 * SDL and no launcher: tools/appshelf-check.c holds it on a scratch card.
 *
 * An app is a folder Apps/<id> that holds app.zyper. The folder's name is a
 * word someone else chose (a download, a cable, a computer's file manager),
 * so it is held to an id's rule (zypack_id_ok) before it is anything: a dot
 * folder (.partial, .runtimes, .store), a capital, a space, a name of 200
 * letters are never apps, and neither is a link, whatever it points at, nor
 * a folder whose app.zyper is not a plain file of its own.
 *
 * Its words are the files `zyapp extract` leaves beside the pack at install
 * or push: zyper.manifest (read with zypack_parse, as the pack's own is) and
 * icon.png. With no manifest yet the app shows by its id, and the launcher
 * asks zyapp for the files (src/apps_screen.c); a manifest that does not
 * read, or that is another app's, is Broken: it shows, it does not start,
 * and it can be removed. */
#ifndef ZYPEROS_APPSHELF_H
#define ZYPEROS_APPSHELF_H

#include "appstate.h"
#include "zypack.h"

#include <stdbool.h>
#include <stddef.h>

#define APPS_DIR        "Apps"
#define APPS_TAG        "APPS"
#define APPS_PACK       "app.zyper"
#define APPS_MANIFEST   "zyper.manifest"
#define APPS_ICON       "icon.png"
/* A pack that came over the cable in Developer Mode (`zyper push`), not
 * from the store: an empty file beside it */
#define APPS_FROM_CARD  "from-card"
/* The store's entry on the shelf, as a game's file: no id starts with a dot */
#define APPS_STORE_FILE ".store"
/* An app's folder while Remove App empties it: out of every list (a dot
 * name is no id), and finished by the next start where the power cut it
 * short (src/appshelf.c apps_remove, store/main.c do_remove, launch.sh) */
#define APPS_GONE       ".gone-"
#define APPS_MAX        512
#define APPS_PATH       1024

typedef struct {
	char id[ZYPACK_ID_MAX + 1];              /* its folder's name */
	/* Its manifest's words; `name` its id until there is one */
	char name[ZYPACK_TEXT(ZYPACK_NAME_CHARS)];
	char what[ZYPACK_TEXT(ZYPACK_WHAT_CHARS)];
	char by[ZYPACK_TEXT(ZYPACK_BY_CHARS)];
	char version[ZYPACK_VERSION_MAX + 1];
	char license[ZYPACK_LICENSE_MAX + 1];
	char folder[ZYPACK_FOLDER_MAX + 1];      /* its card folder, "" for none */
	zypack_ask asks[ZYPACK_ASKS];
	int  nasks;
	bool known;       /* a manifest that reads and is this app's */
	bool broken;      /* a manifest that does not read, or another app's */
	bool has_icon;    /* icon.png beside the pack, a plain file */
	bool from_card;
	/* Its manifest or its icon is not there, or is older than the pack:
	 * zyapp extract is asked for them */
	bool stale;
	long pack_time;   /* the pack's mtime, to ask once for each pack */
	appstate_kind state;
	char state_text[ZYPACK_TEXT(APPSTATE_TEXT_CHARS)];
} app_item;

/* Whether `name` in the folder `apps_dir` is an app: an id, a folder of its
 * own (not a link), a plain app.zyper in it */
bool apps_is_app(const char *apps_dir, const char *name);

/* The apps of `card`/Apps, by name (case not counting, then by id), with
 * the store's word on each (Apps/.store/state-<level>.txt). A malloc'd array (free
 * it), NULL with none; how many. `skipped`, when not NULL: the folders of
 * Apps that are no apps, dot folders not counted. */
int apps_list(const char *card, app_item **out, int *skipped);

/* One app's, read again; false when `id` is no app there now */
bool apps_read(const char *card, const char *id, app_item *out);

/* The room `card`/Apps/<id> takes, in allocated bytes: everything in it,
 * and of that the pack. Links are counted as themselves and never followed.
 * False when it is no app's folder. */
bool apps_size(const char *card, const char *id, unsigned long long *all,
               unsigned long long *pack);

/* Remove App: `card`/Apps/<id> with everything in it, its saves too, and
 * nothing else: never a card folder the app named, never anything a link in
 * it points at. Every step is from the Apps folder's own handle, by the
 * folder's name alone: an id that is no id, an Apps that is a link, a
 * folder that is a link or is on another filesystem refuse everything, and
 * nothing is deleted. True when the folder is gone; `bytes` what it gave
 * back, where not NULL. */
bool apps_remove(const char *card, const char *id, unsigned long long *bytes);

/* An app's icon file, held to what an icon is BEFORE anything decodes it:
 * a picture is a stranger's bytes, and a decoder given them first would
 * make room for whatever size their header claims. So the file is opened
 * as itself (never through a link), must be a plain file of APPS_ICON_BYTES
 * at most (what zyapp extract leaves beside a pack, ZYAPP_ICON_MAX), is
 * read whole, and its own first bytes must be a PNG's signature and its
 * IHDR, with a width and a height from 1 to APPS_ICON_SIDE. Only then are
 * its bytes handed on, to be decoded as a PNG and as nothing else: a
 * picture of another format is no icon, whatever its name.
 *
 * The file's bytes, malloc'd (free them), their count returned, and the
 * size its header says; -1 for none, `why` then one of the words below
 * (APPS_ICON_NONE: there is no such file, which is no fault). */
#define APPS_ICON_BYTES (256 * 1024)
#define APPS_ICON_SIDE  1024
#define APPS_ICON_NONE  "no file"
long apps_icon_read(const char *path, unsigned char **bytes, int *w, int *h, const char **why);

/* The line under an app's name (DESIGN.md 11.102), as which of the shelf's
 * three colors: its `what` or where it is from in text-dim, a state that
 * keeps it from starting in warning, an update in accent-ink */
typedef enum {
	APPLINE_NONE, APPLINE_WHAT, APPLINE_FROM_CARD, APPLINE_LEFT,   /* text-dim */
	APPLINE_BROKEN, APPLINE_STOPPED,                               /* warning */
	APPLINE_UPDATE,                                                /* accent-ink */
} apps_line;
apps_line apps_line_of(const app_item *it);
/* Whether A on the shelf starts it: not a broken one, not a stopped one.
 * This is the shelf's answer to a press, not what keeps a stopped app from
 * running: that is `zystore gate`, which launch.sh's run_app runs before
 * `zyapp start` (src/appstate.h) */
bool apps_starts(const app_item *it);

#endif
