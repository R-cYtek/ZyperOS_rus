/* SPDX-License-Identifier: GPL-3.0-only */
/* What the store's list says of the apps on the card, as the store's
 * program leaves it for the shelf: Apps/.store/state-<level>.txt, text, one line an
 * app,
 *
 *   <id> <state> <text>
 *
 * with one space between them. The id is an app's (src/zypack.h); the state
 * is `update` (a newer build waits), `stopped` (the catalog stopped this
 * build: it does not start) or `left` (it left the store: it works, and
 * gets no more updates); the text is the rest of the line and may be empty:
 * the version that waits ("1.1.0"), or the catalog's own reason for a stop
 * ("It sent data it did not say it would."), 160 characters at most.
 *
 * This file is what the shelf SHOWS, and nothing more. What keeps a stopped
 * app from starting is the store's own gate: launch.sh's run_app runs
 * `zystore gate <id>` before `zyapp start`, and zystore answers from the
 * signed list and the pack itself, never from this file (store/store.h;
 * status 5 is a stop, and the app is not started). The shelf's grey icon
 * and its refusal of A come ahead of that, so that nobody waits for a start
 * that will not come. zystore writes this file (`zystore state`, and every
 * command of its that changes the list or an app, gate when it refuses
 * too).
 *
 * The shelf reads it and never writes it, and the file is not the
 * launcher's own: so it is read as a stranger's. A line that is not one (an
 * id that is no id, a state it does not know, a line with no state) is read
 * past and counted, as a later store's new word would be. But a stop is
 * never lost to a small fault of its line:
 *
 *   - once a line's id and the word `stopped` are right, its row is kept,
 *     whatever its text (empty, cut, not text by the manifest's rule, too
 *     long): the text is dropped and the screen has words of its own;
 *   - an id on two lines keeps its first, but `stopped` wins over `update`
 *     and `left` wherever it stands;
 *   - the table has room for every line the file can hold: no row is ever
 *     left out for room.
 *
 * No file is no state: every app shows as it is. A file that is there and
 * cannot be read (a link, no plain file, over its size, an error, no
 * memory) is said apart from that (APPSTATE_UNREAD). The shelf then shows
 * no states at all and says so in the log (src/appshelf.c); the gate still
 * refuses a stopped app at its start, since it never read this file.
 *
 * No SDL and no card's layout: the bytes in, a table out
 * (tools/appshelf-check.c). */
#ifndef ZYPEROS_APPSTATE_H
#define ZYPEROS_APPSTATE_H

#include "zyapp.h"

#include <stdbool.h>
#include <stddef.h>

#define APPSTATE_FILE       ".store/" ZYAPP_STORE_STATE   /* under Apps/ */
#define APPSTATE_FILE_MAX   (64 * 1024)
#define APPSTATE_TEXT_CHARS 160

typedef enum { APPSTATE_NONE, APPSTATE_UPDATE, APPSTATE_STOPPED, APPSTATE_LEFT } appstate_kind;

typedef struct {
	char id[ZYPACK_ID_MAX + 1];
	appstate_kind kind;
	char text[ZYPACK_TEXT(APPSTATE_TEXT_CHARS)];
} appstate_row;

typedef struct {
	appstate_row *row;   /* malloc'd, a row for each line at most (appstate_free) */
	int n;
	int skipped;         /* lines read past */
} appstate;

/* `len` bytes at `text`, with or without a NUL after them, into `out`.
 * False, `out` empty, with no memory for the table: nothing is half read. */
bool appstate_parse(const char *text, size_t len, appstate *out);

/* How the file read */
typedef enum {
	APPSTATE_READ,     /* read: `out` has its rows */
	APPSTATE_MISSING,  /* no such file: no states, `out` empty */
	APPSTATE_UNREAD,   /* there, and not read: `out` empty, and worth a line in the log */
} appstate_got;
appstate_got appstate_read(const char *path, appstate *out);
void appstate_free(appstate *s);
/* An app's row, or NULL for one with no state */
const appstate_row *appstate_of(const appstate *s, const char *id);

#endif
