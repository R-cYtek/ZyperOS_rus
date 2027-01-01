/* SPDX-License-Identifier: GPL-3.0-only */
/* zystore: the app store's engine on the handheld (docs/apps.md, "On the
 * handheld"). A program beside the launcher, as System Update's is
 * (update/update.h), and for the same two reasons: a download takes minutes
 * and goes on while the player is somewhere else, and the launcher links no
 * crypto library, so everything that needs a signature or a checksum is done
 * here. It is in the system image, /usr/lib/zyperos/zystore beside zyrun and
 * zyapp, where no card can change it.
 *
 * What it trusts: the public keys in the image (/etc/zyperos/catalog-keys)
 * and nothing else. The list is signed (src/appcat.h); a pack, an icon and a
 * picture are checked by size and SHA-256 against the list; the manifest
 * inside a pack is compared with the list's record before anything of it is
 * in place. Everything on the card is read as a stranger's: the kept list is
 * verified again each time, and whether an app may start (gate) is answered
 * from that list and the pack itself, never from state-<level>.txt.
 *
 * An image can bring its level's list (STORE_IMAGE_LISTS). A system with a new
 * API level finds no list of it on the card, and with no network it would
 * know no stop. The image's list holds while the card keeps none, one that
 * does not verify, or one with a lower seq. Its signature is checked each
 * time too, and it is never copied to the card: the launcher shows what can
 * be installed from the card's own list, after the first refresh.
 *
 * The commands
 * ------------
 *   zystore refresh          fetch this API level's list, verify it, keep it
 *   zystore state            write Apps/.store/state-<level>.txt from the kept list
 *                            and the apps on the card
 *   zystore gate ID          may this app start? 0 for yes; ZYSTORE_STOPPED
 *                            for a build the list stops, its reason on
 *                            standard output. The build is the pack's own
 *                            manifest's, never the copy's beside it; where
 *                            a stop line names the app and the pack's build
 *                            cannot be read, the answer is ZYSTORE_STOPPED
 *                            too, with STORE_UNREAD for the reason. No
 *                            status file, no lock.
 *   zystore install ID --allow "WORDS" [--build N] [--folder NAME]
 *                            get an app that is not on the card. WORDS is
 *                            what the player said yes to, of rumble, lights,
 *                            internet, card and folder, with spaces between
 *                            them. card is the whole card (docs/apps.md,
 *                            "The whole card"), and is held as any other
 *                            word: an app that asks for it is not installed
 *                            or updated without it (ZYSTORE_ASKS).
 *                            --build and --folder say which record that yes
 *                            was for: the build the question was made from,
 *                            and its card folder's name where it has one.
 *                            The launcher also passes the digest of that
 *                            build in ZYPEROS_STORE_PIN. Other bytes under
 *                            the same build cannot use the old answer.
 *                            Where the list's record is another by now (a
 *                            newer build, a folder of another name), the yes
 *                            does not stand: ZYSTORE_ASKS, nothing fetched,
 *                            and `more` is everything this record asks the
 *                            player for. Whoever asks the player holds this
 *                            too; here it is held where no card and no
 *                            launcher's memory can change it
 *   zystore update ID --allow "WORDS" [--build N] [--folder NAME]
 *                            the same over an installed app: its data, its
 *                            allowed words and its card folder stay
 *   zystore remove ID        Apps/<id> goes, with its data; its card folder
 *                            stays
 *   zystore art ID [ID ...]  the icons and pictures of up to nine apps into
 *                            Apps/.store/art/<id>/ (icon.png, 1.png to
 *                            5.png): every app's icon first, then their
 *                            pictures, the first app's first, four files at
 *                            once on connections that are kept. Each file
 *                            has its name as soon as it was checked, and
 *                            `files` steps then
 *   zystore auto             what runs by itself: refresh once a day at
 *                            most, then every update that asks for nothing
 *                            new, one at a time, never a running app's
 *   zystore status           print the status file
 *
 * The launcher says in ZYPEROS_STORE_HAS what an app may need and this
 * handheld has, by its profile (src/appneeds.h: "stick video").
 * Any other word grants nothing, and with none said it has nothing. Where
 * ZYPEROS_APPS_FIRST is set, only the exact listed id=digest pairs
 * are eligible. These constraints also apply to state and auto.
 *
 * Options, before or after the command: --card DIR (/mnt/SDCARD), --cacert
 * FILE (<card>/ZyperOS/cacert.pem). Neither the keys nor the catalog's
 * address is an option, a file or a variable: see ZYSTORE_CHECK below.
 *
 * SIGTERM stops a running copy and keeps what it downloaded, so the next
 * run goes on from there. SIGUSR1 is Cancel: it stops, and the download it
 * was at goes.
 *
 * The exit status
 * ---------------
 *   0   ZYSTORE_OK         done
 *   1   ZYSTORE_NOTHING    nothing to do: the list is the one kept, the app
 *                          is on the card already (install) or is not, or
 *                          has nothing newer (update), no update was due
 *                          (auto), every picture was there (art)
 *   2   ZYSTORE_FAILED     failed, refused or cancelled; the state says which
 *   3   ZYSTORE_BUSY       another copy is running (the status file is
 *                          that copy's, with its pid)
 *   4   ZYSTORE_NO_STORE   this system has no store: no key in the image
 *   5   ZYSTORE_STOPPED    the list stops this build
 *   6   ZYSTORE_ASKS       it asks for more than the words allow, or the
 *                          record is not the one the yes was for (--build,
 *                          --folder)
 *   7   ZYSTORE_SPACE      not enough room on the card
 *   8   ZYSTORE_LATER      no network, or told to stop part-way: nothing is
 *                          lost, and the next run goes on
 *   64  ZYSTORE_USAGE      no command of zystore's, or an id that is no id:
 *                          nothing done, no status written
 *
 * The status file
 * ---------------
 * <card>/Apps/.store/status, written whole each time (a temporary file
 * renamed over it), by every command but gate and status. One "key value"
 * line each, in this order, a line only when it has something to say:
 *
 *   state <word>         below
 *   cmd <word>           refresh, state, install, update, remove, art, auto
 *   id <app id>          the app this is about (art: the first one named)
 *   build <number>       its build in the list (install, update)
 *   version <text>       its version in the list (install, update)
 *   seq <number>         the kept list's seq (refresh, auto)
 *   apps <number>        how many apps the kept list has (refresh, auto)
 *   done <bytes>         progress through total, for the ring
 *   total <bytes>
 *   files <done> <all>   art: pictures checked or fetched, of all
 *   need <bytes>         state space: the free room it needs, the floor in
 *   more <words>         state asks: what the words did not cover, of
 *                        rumble lights internet card folder, in that order; for
 *                        a record that is not the one named by --build or
 *                        --folder, everything it asks the player for (no
 *                        line when that is nothing)
 *   updated <number>     auto: the apps it updated
 *   waiting <number>     auto: the updates that wait, each asking for more
 *   message <words>      one sentence for the log and a screen's note; in
 *                        state stopped it is the catalog's reason, whole
 *   pid <pid>            the program, while it runs
 *   time <unix time>     when this was written
 *
 * The states, and the exit status each ends with. While it works:
 *
 *   refreshing           the list is being fetched and checked
 *   downloading          a pack is coming (done, total)
 *   verifying            its size and SHA-256, and its manifest
 *   installing           into place
 *   removing
 *   fetching             art (files)
 *
 * And how it ended:
 *
 *   done           0     what cmd says is done
 *   nothing        1     nothing to do; message says what was found
 *   failed         2     a file or the catalog's server could not be had;
 *                        message says which
 *   refused        2     a list or a file that is not what its signature
 *                        or the list says. Nothing of it is kept; an older
 *                        list or build stays as it was. Also install,
 *                        update and remove of an Apps/<id> that is a link
 *                        or no folder of the card's: nothing is touched
 *   none-yet       2     refresh: the catalog's server answered, and it has
 *                        no list for this API level (404). The store's
 *                        page says there is nothing yet, and not that the
 *                        store could not be reached; a kept list stays
 *   needs-system   2     a list or an app that needs a newer ZyperOS
 *   nolist         2     the card keeps no list this system trusts:
 *                        refresh first
 *   unknown        2     the kept list has no such app
 *   running        2     update, remove: the app is running, and nothing
 *                        of it was touched
 *   cancelled      2     SIGUSR1 came; the download it was at is gone
 *   nostore        4     this system has no store
 *   stopped        5     install, update: the list stops the build the
 *                        store has; message is why
 *   asks           6     more says what
 *   space          7     need says how much
 *   offline        8     no network. refresh: the last good list stays;
 *                        install, update: what came stays for the next run
 *   paused         8     SIGTERM came part-way; what came stays
 *
 * state-<level>.txt
 * ---------
 * <card>/Apps/.store/state-<level>.txt, written whole by state, and again by every
 * command that changes the list or an app (refresh, install, update, remove,
 * auto, and gate when it refuses). One line for each installed app that has
 * something to say, in the ids' order, the first that applies:
 *
 *   <id> stopped <reason>      the list stops the build on the card (the
 *                              pack's own build, as gate reads it; with
 *                              STORE_UNREAD for the reason where the list
 *                              has a stop line for the app and its pack's
 *                              build cannot be read)
 *   <id> update <new version>  the list has a newer build this system starts
 *   <id> left                  the list no longer has it
 *
 * An app with a from-card file (Apps/<id>/from-card: a pack pushed over the
 * cable in Developer Mode) is the developer's own: it is never said to have
 * an update or to have left, and auto and update pass it by. A stop line
 * covers it as any other. With no list this system trusts the file is empty:
 * nothing is said of an app that nothing is known of.
 *
 * The file is for the shelf's line under an app and nothing more. It is on
 * the card, so it may say anything; what stops a stopped app is gate.
 *
 * Also in Apps/.store: apps-<level>.txt, the kept list (src/appcat.h);
 * refreshed-<level>, the time of the last look that reached the catalog; lock; log
 * and log.1; art/<id>/.
 *
 * The check's build
 * -----------------
 * make check-zystore builds this program a second time with -DZYSTORE_CHECK,
 * and only that build reads these from the environment, so that a computer
 * with no handheld runs every command against a list it signed itself:
 *
 *   ZYSTORE_CHECK_KEYS     the keys' folder
 *   ZYSTORE_CHECK_IMAGE    the folder of the image's own list
 *   ZYSTORE_CHECK_SOURCE   where the list is (http:// and file:// too)
 *   ZYSTORE_CHECK_MIRROR   stands in for "https://<host>/" in every pack's
 *                          and picture's address
 *   ZYSTORE_CHECK_ZYAPP    stands in for zyapp (extract)
 *   ZYSTORE_CHECK_FREE     the card's free bytes
 *   ZYSTORE_CHECK_RUNNING  stands in for /tmp/zyperos_app_running
 *
 * The build in an image has none of them: not as an option, not in the
 * environment, not in a file. A switch a card could set would let the card
 * name its own keys. */
#ifndef ZYPEROS_STORE_H
#define ZYPEROS_STORE_H

/* No first pack (ZYPEROS_APPS_FIRST, store/main.c) is larger: launch.sh's
 * APPS_FIRST_MOST */
#include "appfirst.h"
#include "appneeds.h"
#define STORE_FIRST_MAX APPFIRST_MAX

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "appcat.h"
#include "zyapp.h"
#include "zypack.h"

enum {
	ZYSTORE_OK = 0,
	ZYSTORE_NOTHING = 1,
	ZYSTORE_FAILED = 2,
	ZYSTORE_BUSY = 3,
	ZYSTORE_NO_STORE = 4,
	ZYSTORE_STOPPED = 5,
	ZYSTORE_ASKS = 6,
	ZYSTORE_SPACE = 7,
	ZYSTORE_LATER = 8,
	ZYSTORE_USAGE = 64,
};

/* Where the catalog publishes its lists (docs/apps.md, "The list"): the
 * file is apps-<level>.txt there */
#define STORE_SOURCE   "https://github.com/tarikbc/ZyperOS-Apps/releases/latest/download/"
/* The list the image brought, apps-<level>.txt in this folder: res/apps/lists
 * of the ZyperOS it was built from */
#define STORE_IMAGE_LISTS "/usr/share/zyperos/catalog"
/* The box's starter, which copies a pack's manifest and icon out (extract) */
#define STORE_ZYAPP    "/usr/lib/zyperos/zyapp"
/* The app launch.sh is running, its id on one line (run_app writes it
 * before the app starts and removes it after) */
#define STORE_RUNNING  "/tmp/zyperos_app_running"

/* A download never leaves the card under this much free room (docs/apps.md,
 * "On the handheld": 200 MB, as Downloads asks before a run starts) */
#define STORE_FLOOR    (200ULL * 1000 * 1000)
/* auto looks for a new list this often at most */
#define STORE_DAY      (24L * 60 * 60)
/* The most apps one `zystore art` takes: the one under the cursor and the
 * four either side of it (src/store_screen.c) */
#define STORE_ART_APPS 9

/* gate's reason, and state-<level>.txt's, for an app the list has a stop line for
 * whose pack does not say which build it is: no manifest in it that reads,
 * another app's, or a file that is no pack. It does not start. */
#define STORE_UNREAD   "The store stopped a version of this app, and this copy does not say which version it is."

/* The names in Apps/.store and Apps/.partial */
#define STORE_STATUS   "status"
#define STORE_STATE    ZYAPP_STORE_STATE
#define STORE_STAMP    "refreshed-" ZYAPP_API_TEXT
#define STORE_FROM_CARD "from-card"

/* ---- the rules (store/rules.c): no file opened, no library needed --------- */

/* --allow's words, with spaces between them, as zyapp's bits (ZYAPP_RUMBLE
 * and the rest). A word this level does not know is read past, as the
 * allowed file's are. */
unsigned store_words(const char *words);

/* What a record asks for, and what a manifest does, as the same bits: its
 * asks lines, and ZYAPP_FOLDER for a card folder of any name */
unsigned store_record_asks(const appcat_app *rec);
unsigned store_manifest_asks(const zypack_manifest *m);

/* Whether the manifest found inside a downloaded pack is the list's record:
 * the id, the build, the lowest API level, the runtime, device needs, the card folder, and
 * what it asks for with each reason, since the reasons are what the player
 * read before saying yes. False with one sentence in `why` (STORE_WHY bytes
 * hold any). The pack's bytes were checked against the record's SHA-256
 * before this; this is the list and the pack held to the same words. */
#define STORE_WHY 256
bool store_match(const appcat_app *rec, const zypack_manifest *m, char *why, size_t why_len);

/* What an update to `rec` adds for the player to say yes to, as bits: what
 * zypack_asks_more finds over the build on the card (a card folder of
 * another name is a new one), and anything it asks for that the allowed
 * file does not hold. 0 is an update that installs by itself. */
unsigned store_more(const zypack_manifest *on_card, unsigned allowed, const appcat_app *rec);

/* Whether this system starts the record's app at all: its level at or
 * under `level`, native runtime, device needs and release restrictions. */
bool store_starts(const appcat_app *rec, int level);

/* state-<level>.txt's line for one installed app, with its newline, by the rule at
 * the top of this file; "" for an app with nothing to say. `cat` NULL is no
 * list. STORE_LINE bytes hold any line. */
#define STORE_LINE (ZYPACK_ID_MAX + 16 + APPCAT_STOP_CHARS * 4 + 2)
void store_state_line(const appcat *cat, int level, const char *id, long build, bool from_card,
                      char *out, size_t out_len);

/* A download's name in Apps/.partial: <id>-<build><ext>, ext ".zyper" for
 * the pack and ".d" for the folder its manifest is copied out into. False
 * for an id that is no id or a build that is none. */
bool store_partial_name(const char *id, long build, const char *ext, char *out, size_t out_len);
/* Whether `name` is a download of `id`, of any build: for the sweep of an
 * older build's leftovers. "block-drop-32.zyper" is block-drop's and not
 * block's. */
bool store_partial_of(const char *name, const char *id);

/* <card>/<Folder> for a card folder an app may name (zypack_folder_ok, here
 * again: the name is a manifest's). False, and nothing in `out`, for any
 * other name. */
bool store_card_folder(const char *card, const char *folder, char *out, size_t out_len);

/* ---- the status file (store/status.c) ----------------------------------------- */

typedef struct {
	const char *path;
	char state[16];
	char cmd[12];
	char id[ZYPACK_ID_MAX + 1];
	long build;
	char version[ZYPACK_VERSION_MAX + 1];
	long long seq;
	int apps;               /* said with seq */
	uint64_t done, total;
	int files_done, files_total;
	uint64_t need;          /* said in state space */
	char more[ZYPACK_MORE_MAX];
	int updated, waiting;
	bool counted;           /* auto: updated and waiting are said, 0 too */
	char message[APPCAT_STOP_CHARS * 4 + 64];
} store_status;
void store_status_write(const store_status *s);

#endif
