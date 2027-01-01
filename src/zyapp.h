/* SPDX-License-Identifier: GPL-3.0-only */
/* An installed app, started (tools/zyapp.c): the parts that need no
 * handheld and no Linux, so that a computer checks them
 * (tools/zyapp-check.c). Where an app's files are on the card, what the
 * player allowed it, and from those and its manifest the exact command line
 * for its box (tools/zyrun.c), or why it does not start.
 *
 * An app is a folder of the card's, Apps/<id> (docs/apps.md, "On the card"):
 *
 *   app.zyper   the pack, one squashfs file, mounted read only
 *   allowed     what the player said yes to, one word a line: rumble,
 *               lights, internet, card, folder. Written by the store as its
 *               question is answered. No file is nothing beyond the app's
 *               own folder.
 *   folders     the folders of the card the player picked for it in the
 *               system's folder picker, one name a line, four at most
 *   data/       its own folder, made at its first start
 *   cache/      what it can make again, made at its first start
 *   log.txt     its output
 *
 * The id is a word someone else chose, from the launcher's request, and the
 * manifest is a stranger's: neither reaches a path before it is held to its
 * rule (zypack_id_ok, zypack_folder_ok, zypack_path_ok), here again and not
 * only where the manifest was read, so that a struct filled any other way
 * meets the same refusals. No device's name is in any of it. */
#ifndef ZYPEROS_ZYAPP_H
#define ZYPEROS_ZYAPP_H

#include "zypack.h"

#include <stdbool.h>
#include <stddef.h>

/* zyapp's own status when the app did not start: zyrun's ZYRUN_FAILED, so
 * whoever started it reads one number for "it never ran" */
#define ZYAPP_FAILED 125

/* The API level this system gives (docs/apps.md, "API levels"): a pack that
 * needs a later one is not started */
#define ZYAPP_API 2

/* A refresh for one catalog says nothing about another level's list. */
#define ZYAPP_LEVEL_STR_(n) #n
#define ZYAPP_LEVEL_STR(n) ZYAPP_LEVEL_STR_(n)
#define ZYAPP_API_TEXT ZYAPP_LEVEL_STR(ZYAPP_API)

/* A shelf summary belongs to its list. Leave state.txt for API 1. */
#define ZYAPP_STORE_STATE "state-" ZYAPP_API_TEXT ".txt"

/* The box, in the image where no card can change it. Another path only
 * for a check that builds its own zyapp beside its own zyrun. */
#ifndef ZYAPP_ZYRUN
#define ZYAPP_ZYRUN "/usr/lib/zyperos/zyrun"
#endif

/* The names in an app's folder */
#define ZYAPP_PACK     "app.zyper"
#define ZYAPP_ALLOWED  "allowed"
#define ZYAPP_DATA     "data"
#define ZYAPP_CACHE    "cache"
#define ZYAPP_FOLDERS  "folders"
#define ZYAPP_LOG      "log.txt"
#define ZYAPP_MANIFEST "zyper.manifest"

/* What `zyapp extract` copies out of a pack beside its manifest, and the
 * most bytes each may be: the icon (pixel art of 32 colors at most; a
 * 512-pixel one is a few KB) and the store page's two texts */
#define ZYAPP_ICON_MAX (256 * 1024)
#define ZYAPP_TEXT_MAX (16 * 1024)

/* An app's log.txt, held as zyperos.log is (src/logcap.h): past ZYAPP_LOG_MAX
 * it keeps its first ZYAPP_LOG_HEAD bytes, a line counting what went, and
 * its newest ZYAPP_LOG_TAIL. And how much of one run's output goes on into
 * the launcher's log, which then names the app's own. */
#define ZYAPP_LOG_MAX  (256L * 1024)
#define ZYAPP_LOG_HEAD (32L * 1024)
#define ZYAPP_LOG_TAIL (160L * 1024)
#define ZYAPP_LOG_PASS (64L * 1024)

/* ---- What the player allowed ---- */

#define ZYAPP_RUMBLE   1u
#define ZYAPP_LIGHTS   2u
#define ZYAPP_INTERNET 4u
#define ZYAPP_FOLDER   8u
#define ZYAPP_CARD     16u

/* The allowed file's most bytes: its five words, a line each, are 35 */
#define ZYAPP_ALLOWED_MAX 256

/* The allowed file's text, `len` bytes with or without a NUL after them,
 * into the bits above. One word a line, LF or CRLF, spaces around it passed
 * over; a word it does not know is read past, as a later level's would be,
 * and gives nothing. */
unsigned zyapp_allowed(const char *text, size_t len);

/* The bits as words with a space between them, in the order rumble, lights,
 * internet, card, folder: ZY_ALLOWED's value. ZYPACK_MORE_MAX bytes hold them
 * all. */
void zyapp_allowed_words(unsigned allowed, char *out, size_t out_len);

/* ---- Where an app is ---- */

/* The longest path zyapp builds */
#define ZYAPP_PATH 512

struct zyapp_where {
	char dir[ZYAPP_PATH];      /* APPS_DIR/<id> */
	char pack[ZYAPP_PATH];     /* .../app.zyper */
	char allowed[ZYAPP_PATH];  /* .../allowed */
	char data[ZYAPP_PATH];     /* .../data */
	char cache[ZYAPP_PATH];    /* .../cache */
	char folders[ZYAPP_PATH];  /* .../folders */
};

enum zyapp_bad {
	ZYAPP_OK = 0,
	ZYAPP_BAD_ID,        /* an id that is no id (zypack_id_ok) */
	ZYAPP_BAD_DIR,       /* a folder not named from / */
	ZYAPP_BAD_LONG,      /* a path past ZYAPP_PATH */
	ZYAPP_BAD_OTHER,     /* the pack is another app's: its id is not the folder's */
	ZYAPP_BAD_RUNTIME,   /* a runtime other than native */
	ZYAPP_BAD_API,       /* it needs a later API level */
	ZYAPP_BAD_EXEC,      /* no program, or one that leaves the pack */
	ZYAPP_BAD_FOLDER,    /* a card folder that is not one an app may name */
};

/* What is wrong, as zyapp says it */
const char *zyapp_bad_text(enum zyapp_bad bad);

/* The paths of app `id` under `apps_dir`. The id first: one that is no id
 * is refused before any path is made from it. */
enum zyapp_bad zyapp_where(const char *apps_dir, const char *id, struct zyapp_where *w);

/* ---- What the launcher says of the system ----
 *
 * The launcher knows what the player set: the theme, the language, the
 * clock's form. As it hands an app over it writes them to one small file
 * (src/appenv.h), and zyapp start turns the file into the app's environment,
 * which is where the SDK's library reads each of them (sdk/README.md, "What
 * an app is given when it starts"). With no file, an app started by hand,
 * the library's own defaults hold.
 *
 * The file is text, a line each, "NAME value", LF at each end. zyapp takes
 * a line only when its name is one of the names below and its value is
 * inside that name's rule; any other line is passed over and counted, so a
 * file nobody meant to write gives an app nothing. No value is ever a
 * command: each is a word, a number, or a path under the system image's
 * own /usr/share/zyperos, which the box has read only, with no ".." on the
 * way. A file over ZYAPP_ENV_MAX bytes is no file.
 *
 *   ZY_FACTS         a path under /usr/share/zyperos/
 *   ZY_THEME         light or dark
 *   ZY_TONE          1 to 16 lower case letters
 *   ZY_ACCENT        the same
 *   ZY_LANG          1 to 23 letters, digits and dashes
 *   ZY_SOUNDS        a path under /usr/share/zyperos/
 *   ZY_SOUND_LEVEL   0 to 100
 *   ZY_CLOCK         12 or 24
 *   TZ               a zone's name in /usr/share/zoneinfo, which the box has:
 *                    1 to 63 letters, digits and _ + - /, in parts that each
 *                    start with a letter. The C library reads TZ as a file's
 *                    name or as a rule of its own; only a name gets through
 *   ZY_RUMBLE_LEVEL  0 to 100
 *   ZY_BATTERY_ICON  1 to 16 lower case letters
 *   card2            not for the app: the serial of the second card that is
 *                    in and whose games the player uses, 1 to 39 letters,
 *                    digits and dashes. Only that card is ever put in an
 *                    app's box (below). */
#define ZYAPP_ENV_MAX   4096
#define ZYAPP_ENV_VALUE 256
#define ZYAPP_SYSTEM    "/usr/share/zyperos/"

enum {
	ZYAPP_ENV_FACTS, ZYAPP_ENV_THEME, ZYAPP_ENV_TONE, ZYAPP_ENV_ACCENT, ZYAPP_ENV_LANG, ZYAPP_ENV_SOUNDS,
	ZYAPP_ENV_SOUND_LEVEL, ZYAPP_ENV_CLOCK, ZYAPP_ENV_ZONE, ZYAPP_ENV_RUMBLE_LEVEL, ZYAPP_ENV_BATTERY_ICON, ZYAPP_ENV_KEYS
};

#define ZYAPP_SERIAL_MAX 39

struct zyapp_env {
	char value[ZYAPP_ENV_KEYS][ZYAPP_ENV_VALUE];  /* "" for one not said */
	char card2[ZYAPP_SERIAL_MAX + 1];             /* "" for none */
	int  passed;                                  /* lines passed over */
};

/* A name's variable: "ZY_FACTS" for ZYAPP_ENV_FACTS */
const char *zyapp_env_name(int key);

/* The file's text, `len` bytes with or without a NUL after them, into env.
 * A name given twice keeps its first value. */
void zyapp_env_read(const char *text, size_t len, struct zyapp_env *env);

/* ---- The second card ----
 *
 * cardslot's state file (plastron's package/cardslot/src/cardslot.h, the
 * launcher's src/card2.h): what zyapp's keeper of the cards' stage reads
 * at each change of it (tools/zyapp.c, src/zyrun.h "A card in the box"). The card is on the stage exactly while the file says "mounted",
 * with the serial the launcher named and a mount named from /. */
struct zyapp_card2 {
	bool mounted;
	char serial[ZYAPP_SERIAL_MAX + 1];
	char mount[128];
};

void zyapp_card2_read(const char *text, size_t len, struct zyapp_card2 *c);
bool zyapp_card2_on(const struct zyapp_card2 *c, const char *serial);

/* ---- The folders the player picked ----
 *
 * An app whose files are somewhere else on the card asks for the system's
 * folder picker (the SDK's zy_pick_folder), and what the player chooses
 * there is written to the folders file by the launcher. A folder is a name
 * at the card's top. It is the player's choice and still a line of a file
 * on the card, so each is held to a rule again here, every time it is
 * used: one name, text by a manifest's rule (src/zypack.h, "The bytes"),
 * ZYAPP_PICK_MAX bytes at most, with no slash of either kind, so never a
 * folder inside another; the player's own by the table the box's card is
 * layered by (src/cardown.h), so never one the box would hide or keep read
 * only for an app with the whole card (not Roms, whose ports the system
 * runs, not a ZyperOS that System Update staged, not Emulators, not a dot
 * folder); and none of the card's other own names (zypack_card_own). zyapp
 * start then takes only one that is a folder of the card's own, never a
 * link. */
#define ZYAPP_PICKS    4
#define ZYAPP_PICK_MAX 64

struct zyapp_picks {
	char name[ZYAPP_PICKS][ZYAPP_PICK_MAX + 1];
	int n;
};

bool zyapp_pick_ok(const char *name);

/* The folders file's text into p: each line a name, LF or CRLF. One that
 * breaks the rule, or names a folder already named (in any case of its
 * letters), is passed over; past ZYAPP_PICKS the rest are. */
void zyapp_picks_read(const char *text, size_t len, struct zyapp_picks *p);

/* The file's text with `name` chosen: the names it had and `name` last, the
 * newest. A name it had already moves to the end; with ZYAPP_PICKS there
 * the oldest goes. False, out empty, for a name that breaks the rule or an
 * out too small (ZYAPP_PICKS lines of ZYAPP_PICK_MAX and a line end hold
 * any). For the launcher's picker. */
bool zyapp_picks_add(const struct zyapp_picks *had, const char *name, char *out, size_t out_len);

/* ---- The command line for the box ---- */

/* zyrun, --net, --ca FILE, --cache DIR, --cards STAGE, --send, --eq and its
 * three files, --rumble DIR, --motor, --lights DIR, --keys FILE, --fb,
 * --folder SRC NAME for the manifest's folder and each pick, --app DIR,
 * --data DIR, --, the program: 42 words at the most, and NULL after them
 * (check-zyapp has them all at once) */
#define ZYAPP_ARGV 48

/* What the start was given beyond the app: all of it may be missing */
struct zyapp_more {
	const struct zyapp_picks *picks;  /* the picked folders that are folders; NULL for none */
	const char *stage;                /* the cards' stage; NULL for none */
	const char *eq[3];                /* the equalizer's three files; eq[0] NULL for none */
	const char *rumble;               /* the folder with the motor's pipe; NULL for none */
	const char *lights;               /* the folder with the LEDs' pipe; NULL for none */
	const char *keys;                 /* a script for the buttons; NULL for none */
	/* The system's certificates file, handed to the box only for an app
	 * that has the internet; NULL for none */
	const char *ca;
	/* The frame buffer's node in the box, read: the handheld's own word,
	 * where its SDL asks it for the screen's size (src/zyrun.h, "The
	 * device nodes"). No permission of the app's: every app there draws */
	bool fb;
	/* The system takes a send to another handheld from an app here (a
	 * folder for the keeper's words with portkeys was given, --send): the
	 * box is told, for an app that has the card and its keeper's stage */
	bool send;
};

struct zyapp_plan {
	/* zyrun's argv, NULL at its end. Its words are this struct's own, the
	 * manifest's, `w`'s and `mount`: all of them outlive the exec. */
	const char *argv[ZYAPP_ARGV];
	int argc;
	bool net;                          /* internet asked for and allowed */
	bool card;                         /* the whole card asked for and allowed */
	bool rumble;                       /* the app's pipe to portkeys given: every app has it */
	bool motor;                        /* the motor asked for and allowed: its wishes are taken from the pipe */
	bool lights;                       /* the LEDs asked for and allowed, and their pipe given */
	char folder[ZYAPP_PATH];           /* the card folder outside the box, to make
	                                    * where it is missing; "" for none */
	char pick[ZYAPP_PICKS][ZYAPP_PATH];  /* each picked folder outside the box */
	char program[ZYPACK_EXEC_MAX + 6]; /* /app/<exec> */
	char allowed[ZYPACK_MORE_MAX];     /* ZY_ALLOWED: what it asks for and has */
	/* ZY_PICKED: the picked folders the box has, in the folders file's
	 * order, the newest last, a "/" between their names, which no name
	 * has in it; "" for none */
	char picked[ZYAPP_PICKS * (ZYAPP_PICK_MAX + 1)];
};

/* The plan for the app `id`, whose pack is mounted at `mount` and whose
 * manifest is `m`, with what the player allowed. In order: the pack is this
 * app's (m->id is `id`); its runtime is native; its level is one this system
 * gives; its program and its card folder are inside their rules. Then
 *
 *   --net                        only with internet asked for and allowed
 *   --cache CACHE                always: its cache
 *   --cards STAGE                only with card asked for and allowed, and
 *                                the stage its keeper holds given: the
 *                                card reaches a box by a stage alone
 *                                (src/zyrun.h, "A card in the box")
 *   --eq SHARE CONF HOOK         only with the three given
 *   --rumble DIR                 only with rumble asked for and allowed, and
 *                                the folder with the motor's pipe given
 *                                (src/zyrun.h, "The motor"): an app without
 *                                the permission has no way to the motor
 *   --keys FILE                  only with a script given
 *   --folder CARD/<Folder> <Folder>
 *                                only with a folder named and "folder" allowed
 *   --folder CARD/<Pick> <Pick>  each pick given, but one whose name another
 *                                folder of the box already has
 *   --app MOUNT --data DATA -- /app/<exec>
 *
 * A permission allowed and not asked for gives nothing: the manifest says
 * what an app can have, the player which of it. A pick needs neither: the
 * player chose that folder for this app, in the system's own picker. `more`
 * may be NULL. */
enum zyapp_bad zyapp_plan(const zypack_manifest *m, const char *id, unsigned allowed,
                          const struct zyapp_where *w, const char *card_dir, const char *mount,
                          const struct zyapp_more *more, struct zyapp_plan *p);

#endif
