/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCRULE_H
#define ZYPEROS_SYNCRULE_H

/* When Sync's engine may run, and what MENU > Connections > Sync and the top
 * bar say about it (DESIGN.md 11.83; my picks: Game End and
 * Start, And After a Cut, Needs Wi-Fi).
 *
 * Syncthing runs only on the home: never during a game. As a game starts
 * the launcher stops its process (SIGSTOP), so it takes no CPU at all while
 * the game runs and costs no frame, and continues it (SIGCONT) as the game
 * ends, then asks it to scan that game's files at once: a save leaves as the
 * game ends. It also waits, stopped, while the handheld is off the charger
 * under 5% (SYNCRULE_MIN_BATTERY) and while Getting hot shows (src/heat.h),
 * and while there is no network.
 *
 * What it says: the row's value is the state, never "On" (Off, Up to date,
 * Synced 2 min ago, Syncing 40%, Not finished, Server: not seen,
 * Needs Wi-Fi); the top bar's mark is two arrows round a circle while files
 * move, with File Transfer's ring swept as far as they have, and in the
 * warning color, with no ring, after a sync was cut short (Wi-Fi lost
 * mid-file, the other one gone) until it finishes, so nobody picks up the
 * other handheld thinking the save is there.
 *
 * No SDL and no system calls: tools/sync-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	SR_OFF,          /* Sync off: nothing runs, the row says Off */
	SR_NO_ENGINE,    /* this image has no Syncthing: no row at all */
	SR_NEEDS_WIFI,   /* no radio and no other network: the row stays and says why */
	SR_NO_NETWORK,   /* a radio, not joined to any network yet */
	SR_WAIT_BATTERY, /* off the charger under SYNCRULE_MIN_BATTERY */
	SR_WAIT_HEAT,    /* Getting hot shows */
	SR_GAME,         /* a game runs: stopped, no CPU */
	SR_RUN           /* on the home with a network: it runs */
} sync_run;

/* Under it, off the charger, it waits. Its own line, not the Screensaver's
 * 20% (src/saver.h): a sync moves a save or two, seconds of the Wi-Fi, and
 * at 17% a Pixel 2 said Battery low and kept its saves to itself; 5% is my
 * pick (2026-12-17), so only a battery about to run out holds it */
#define SYNCRULE_MIN_BATTERY 5

typedef struct {
	bool on;          /* MENU > Sync is On */
	bool engine;      /* the image has Syncthing (plat_system_has("syncthing")) */
	bool radio;       /* a Wi-Fi radio is here (plat_has_wifi) */
	bool network;     /* joined to a network: Wi-Fi, or a phone's USB tethering */
	bool in_game;     /* between a game's start and its end */
	int battery;      /* percent, -1 for not known */
	bool charging;
	bool hot;         /* Getting hot shows (g_heat.hot) */
} sync_facts;

/* What the engine may do with these facts. In this order: no engine, off,
 * a game, no network, the battery, the heat; else it runs. A phone's USB
 * tethering is a network too, so `network` with no radio runs. */
sync_run syncrule_run(const sync_facts *f);

/* Whether the process should be running (SIGCONT) rather than stopped */
bool syncrule_runs(sync_run r);
/* A run state as a log line says it ("running", "no network") */
const char *syncrule_run_name(sync_run r);

/* ---- what is moving, as the launcher reads it from Syncthing's events --- */

#define SYNCSTAT_PEERS   8
#define SYNCSTAT_FOLDERS 64

typedef struct {
	char id[64];            /* a device's ID as Syncthing writes it */
	bool connected;
} syncstat_peer;

typedef struct {
	/* Each (folder, device): what that device still needs from this one,
	 * in bytes, and the folder's whole size; and what this one needs */
	struct {
		char folder[64];
		long long remote_need[SYNCSTAT_PEERS];
		long long remote_global[SYNCSTAT_PEERS];
		long long need, global;
		bool syncing;          /* this one pulling (StateChanged syncing) */
	} f[SYNCSTAT_FOLDERS];
	int nf;
	syncstat_peer peer[SYNCSTAT_PEERS];
	int np;
	bool cut;                  /* a sync cut short, not finished since */
	bool untold;               /* stopped since Syncthing last told what moves: not finished by that */
	long long last_done;       /* unix time everything last finished, 0 never */
	bool moving_before;
	/* The last check (syncstat_check): every paired device reached and
	 * matched, nothing left here; since when it was last found so (renewed
	 * at every check that finds it, whether anything moved or not) */
	bool up;
	long long up_at;
	/* and of the paired devices it did not reach, the one seen longest
	 * ago: its name and when this one last saw it ("" none) */
	char away[64];
	long long away_seen;
} syncstat;

/* A paired device not reached that long, while the engine ran that long, is
 * named on the row ("Server: not seen"). Sync asks for nothing on a
 * timer: it follows Syncthing's events with a request that Syncthing answers
 * as an event comes (src/syncd.c, EV_WAIT_S only its wait when none comes),
 * and checks the devices at each, so what it knows is Syncthing's own. The
 * waits are Syncthing's (2.2.0): a device that is on is reached within its
 * longest wait to dial one, a found address kept 5 min before it is looked
 * up again (lib/discover/manager.go, the global discovery's cache) and its
 * dial loop asleep a minute at most (lib/connections/service.go,
 * stdConnectionLoopSleep). Not reached after 6 min of running, it is not
 * there. */
#define SYNCSTAT_AWAY_S (6 * 60)

/* A paired device as a check found it: one the folders are shared with that
 * this one has met (a handheld a computer introduced and this one never
 * met syncs through that computer, and is not asked of) */
typedef struct {
	const char *name;
	bool reached;        /* connected, and Syncthing said what it still needs */
	bool matched;        /* reached, and it needs nothing of this one's */
	long long seen;      /* when this one last saw it connected (Syncthing's lastSeen), 0 never */
} syncstat_dev;

/* A check (Sync's thread, after Syncthing's events, and at Sync Now): the
 * paired devices and whether this one is done (`here_done`: it needs
 * nothing, scans nothing, no folder in error). Every device reached and
 * matched: up to date, at `now`. Every device it reached matched: synced
 * now too (last_done). Of the ones not reached, the one seen longest ago is
 * kept for the row. With no paired device, never up to date. */
void syncstat_check(syncstat *s, const syncstat_dev *d, int n, bool here_done, long long now);

void syncstat_init(syncstat *s, long long last_done);
/* A device met or lost (DeviceConnected, DeviceDisconnected) */
void syncstat_peer_set(syncstat *s, const char *id, bool connected, long long now);
/* FolderCompletion: `id`'s need of `folder`, of its global bytes. `listed`:
 * its list of the folder is in (Syncthing's remoteState "valid"). A device
 * that has not given its list, or does not share the folder, needs every
 * file by Syncthing's count (0%), yet nothing moves to it: no need of its
 * is counted then, so the row never says Syncing 0% for it. */
void syncstat_remote(syncstat *s, const char *folder, const char *id, long long need, long long global,
                     bool listed, long long now);
/* FolderSummary: this handheld's own need of `folder` */
void syncstat_local(syncstat *s, const char *folder, long long need, long long global, long long now);
/* StateChanged: the folder pulling or not */
void syncstat_state(syncstat *s, const char *folder, bool syncing, long long now);
/* The engine stopped (a game, the network gone, the battery, the heat):
 * whatever was moving is cut short, and every device is gone until the
 * engine meets it again; what each device and folder needed is forgotten
 * (it is told again as the engine goes on), so no percentage of before is
 * said for a sync that is not running */
void syncstat_halt(syncstat *s, long long now);
/* A folder taken out of the config (its group turned off) */
void syncstat_drop_folder(syncstat *s, const char *folder);

/* Files moving now between this handheld and a device it is connected to */
bool syncstat_moving(const syncstat *s);
/* How far, 0 to 100, across everything moving; -1 when nothing moves */
int  syncstat_pct(const syncstat *s);

/* The top bar's mark: none, the arrows with the ring at `pct`, or the
 * arrows in warning with no ring */
typedef enum { SYNCMARK_NONE, SYNCMARK_RING, SYNCMARK_WARN } sync_mark;
sync_mark syncstat_mark(const syncstat *s, sync_run r, int *pct);

/* MENU's row value for `r` and these files, into `out`: the words come from
 * src/i18n (Off, Needs Wi-Fi, Syncing 40%, Not finished, Up to date, Server:
 * not seen, Synced 2 min ago, Not synced yet, Battery low, Cooling
 * down). `ran_s`: how long the engine has run since it last went on (0
 * while it is stopped): a device away is named only once the engine had
 * SYNCSTAT_AWAY_S to reach it, never as it wakes. */
void syncstat_value(const syncstat *s, sync_run r, long long now, long long ran_s, char *out, size_t n);

/* When this one last saw a device that is not connected, for the Devices
 * page: Seen just now, Seen 9 min ago, Seen 3 h ago, Seen 2 d ago */
void syncstat_seen(long long seen, long long now, char *out, size_t n);

#endif
