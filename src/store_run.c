/* SPDX-License-Identifier: GPL-3.0-only */
/* zystore started and followed, and the store's files read off the frame
 * (src/store_run.h) */
#include "store_run.h"

#include "app.h"            /* net_internet, t_boot0 */
#include "appicon.h"
#include "apps_screen.h"    /* apps_store_has */
#include "appfirst.h"
#include "apphandoff.h"
#include "store_screen.h"
#include "db.h"
#include "platform.h"
#include "zyapp.h"

#include <SDL.h>
#include <SDL_image.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define ZYSTORE_PROGRAM "/usr/lib/zyperos/zystore"
/* In Apps/.store (store/store.h) */
#define STORE_DIR       ".store"
#define STORE_STATUS    "status"
#define STORE_STATE     ZYAPP_STORE_STATE
#define STORE_LOCK      "lock"

static bool g_shot;

void stq_shot_mode(void) { g_shot = true; }
bool stq_shot(void)      { return g_shot; }

static const char *program(void)
{
	const char *p = getenv("ZYPEROS_ZYSTORE");

	return p && *p ? p : ZYSTORE_PROGRAM;
}

bool stq_there(void)
{
	return access(program(), X_OK) == 0;
}

/* Whether what snprintf made is whole in its `cap` bytes: a path that was
 * cut is another path, and nothing here opens one */
static bool whole(int n, size_t cap)
{
	return n >= 0 && (size_t)n < cap;
}

static bool store_path(char *out, size_t n, const char *name)
{
	return whole(snprintf(out, n, "%s/%s/%s/%s", P_CARD, APPS_DIR, STORE_DIR, name), n);
}

bool store_art_dir(const char *id, char *out, size_t n)
{
	return whole(snprintf(out, n, "%s/%s/%s/art/%s", P_CARD, APPS_DIR, STORE_DIR, id), n);
}

/* ---- the status file -------------------------------------------------------------- */

static stm_status g_st;
static unsigned g_st_at;

const stm_status *stq_status(bool now)
{
	unsigned t = plat_now_ms();
	char path[APPS_PATH * 2], text[STM_MESSAGE + 1024];
	ssize_t n = 0;
	int fd;

	if (!now && g_st_at && t - g_st_at < 250) return &g_st;
	g_st_at = t ? t : 1;
	/* The card's, so a stranger's: itself and never a link, a few lines */
	fd = store_path(path, sizeof path, STORE_STATUS) ? open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC) : -1;
	if (fd >= 0) {
		n = read(fd, text, sizeof text - 1);
		close(fd);
	}
	stm_status_parse(text, n > 0 ? (size_t)n : 0, &g_st);
	return &g_st;
}

/* ---- the jobs ----------------------------------------------------------------------- */

#define STQ_MAX 24

typedef struct {
	stm_cmd cmd;
	char id[ZYPACK_ID_MAX + 1];
	stm_consent c;             /* install and update: what was said yes to, and of which record */
	char more[STQ_ART_APPS - 1][ZYPACK_ID_MAX + 1];   /* art: the apps after `id` */
	int nmore;
} stq_job;

static stq_job g_jobs[STQ_MAX];
static int g_njobs;
static stq_job g_run;
static long g_pid;                /* the copy started here; 0 for none */
static bool g_told;               /* ...and it was told to stop for an install */
static bool g_other;              /* another's copy holds the lock */
static unsigned g_other_at;

static struct { bool set; stm_cmd cmd; char id[ZYPACK_ID_MAX + 1]; stm_status st; } g_end;
/* How the last look for a list (refresh, auto) ended: the status as that
 * copy left it, read when it ended and before the next copy is started.
 * The status file is one file for every copy, and the next writes over it. */
static struct { bool set; stm_status st; } g_look;
/* An install or update that ended with no network, kept to go on */
static struct {
	bool set, loaded;
	bool checking;             /* its consent is being held to the kept list, on the thread */
	stq_job job;
	stm_resume r;
} g_wait;

static unsigned g_gen_list = 1, g_gen_apps = 1, g_gen_art = 1;
/* A consent the thread held to the kept list (below) */
static bool cons_take(stw_req *out);
/* The look for pictures that runs or ran last, the one that ended last (no
 * id where it was cut short), and how many of its files had come */
static stq_job g_art, g_art_was;
static unsigned g_gen_looks = 1;
static int g_art_files;
static bool g_art_back;           /* told to stop for an install: it goes on after */
static stm_again g_again;

unsigned stq_gen_list(void) { return g_gen_list; }
unsigned stq_gen_apps(void) { return g_gen_apps; }
unsigned stq_gen_art(void)  { return g_gen_art; }
unsigned stq_gen_looks(void) { return g_gen_looks; }

static bool art_has(const stq_job *j, const char *id)
{
	if (!strcmp(j->id, id)) return true;
	for (int i = 0; i < j->nmore; i++)
		if (!strcmp(j->more[i], id)) return true;
	return false;
}

bool stq_art_for(const char *id)
{
	return art_has(&g_art, id) || art_has(&g_art_was, id);
}

const char *stq_art_looked(int k)
{
	if (!g_art_was.id[0] || k > g_art_was.nmore) return NULL;
	return k ? g_art_was.more[k - 1] : g_art_was.id;
}

static bool gets_app(stm_cmd c) { return c == STM_CMD_INSTALL || c == STM_CMD_UPDATE; }

static bool same(const stq_job *j, stm_cmd cmd, const char *id)
{
	return j->cmd == cmd && !strcmp(j->id, id ? id : "");
}

/* What waits for the network is kept over a game, which ends the launcher:
 * "install block-drop 3 32 <digest> Books" in the handheld's settings, its command,
 * its id, and the consent it was started with (the words, the build, the
 * card folder where there is one) */
static void wait_save(void)
{
	char v[256] = "";

	if (g_wait.set)
		snprintf(v, sizeof v, "%s %s %u %ld %s %s", stm_cmd_word(g_wait.job.cmd), g_wait.job.id, g_wait.job.c.words,
		         g_wait.job.c.build, g_wait.job.c.digest, g_wait.job.c.folder);
	db_set_str(db_dev(), "store.waits", v);
}

static void wait_load(void)
{
	char v[256], digest[66] = "", cmd[16] = "", id[ZYPACK_ID_MAX + 2] = "", folder[ZYPACK_FOLDER_MAX + 2] = "";
	unsigned words = 0;
	long build = 0;
	int n;

	if (g_wait.loaded) return;
	g_wait.loaded = true;
	db_get_str(db_dev(), "store.waits", v, sizeof v, "");
	n = sscanf(v, "%15s %33s %u %ld %65s %33[^\n]", cmd, id, &words, &build, digest, folder);
	/* A choice saved without its pack digest needs a new question. */
	if (n < 5 || strlen(digest) != 64 || strspn(digest, "0123456789abcdef") != 64) return;
	if (!zypack_id_ok(id) || build < 1 || (folder[0] && !zypack_folder_ok(folder))) return;
	g_wait.job.cmd = !strcmp(cmd, "update") ? STM_CMD_UPDATE : !strcmp(cmd, "install") ? STM_CMD_INSTALL : STM_CMD_NONE;
	if (g_wait.job.cmd == STM_CMD_NONE) return;
	/* an id and a card folder by their rules above: each fits, or the line holds nothing */
	if (!whole(snprintf(g_wait.job.id, sizeof g_wait.job.id, "%s", id), sizeof g_wait.job.id) ||
	    !whole(snprintf(g_wait.job.c.folder, sizeof g_wait.job.c.folder, "%s", folder), sizeof g_wait.job.c.folder)) {
		memset(&g_wait.job, 0, sizeof g_wait.job);
		return;
	}
	g_wait.job.c.words = words & (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER);
	g_wait.job.c.build = build;
	memcpy(g_wait.job.c.digest, digest, sizeof g_wait.job.c.digest);
	g_wait.set = true;
}

static void wait_clear(void)
{
	if (!g_wait.set) return;
	memset(&g_wait.job, 0, sizeof g_wait.job);
	memset(&g_wait.r, 0, sizeof g_wait.r);
	g_wait.set = g_wait.checking = false;
	wait_save();
}

bool stq_queued(const char *id)
{
	if (g_pid && gets_app(g_run.cmd) && !strcmp(g_run.id, id)) return true;
	for (int i = 0; i < g_njobs; i++)
		if (gets_app(g_jobs[i].cmd) && !strcmp(g_jobs[i].id, id)) return true;
	return false;
}

bool stq_waits(const char *id)
{
	wait_load();
	return (g_wait.set && !strcmp(g_wait.job.id, id)) || stq_queued(id);
}

bool stq_waiting(const char *id, stm_cmd *cmd, stm_consent *consent)
{
	wait_load();
	if (!g_wait.set || strcmp(g_wait.job.id, id)) return false;
	*cmd = g_wait.job.cmd;
	*consent = g_wait.job.c;
	return true;
}

void stq_wait_drop(const char *id)
{
	wait_load();
	if (!g_wait.set || strcmp(g_wait.job.id, id)) return;
	fprintf(stderr, "store: %s %s no longer waits: the yes it had was for another record\n",
	        stm_cmd_word(g_wait.job.cmd), id);
	wait_clear();
}

static void put(int at, const stq_job *j)
{
	if (g_njobs >= STQ_MAX) {
		/* Full: the oldest look for pictures gives its place */
		int drop = -1;

		for (int i = g_njobs - 1; i >= 0 && drop < 0; i--)
			if (g_jobs[i].cmd == STM_CMD_ART) drop = i;
		if (drop < 0) return;
		memmove(&g_jobs[drop], &g_jobs[drop + 1], (size_t)(g_njobs - drop - 1) * sizeof g_jobs[0]);
		g_njobs--;
		if (at > drop) at--;
	}
	memmove(&g_jobs[at + 1], &g_jobs[at], (size_t)(g_njobs - at) * sizeof g_jobs[0]);
	g_jobs[at] = *j;
	g_njobs++;
}

void stq_ask(stm_cmd cmd, const char *id, const stm_consent *consent)
{
	stq_job j = { .cmd = cmd };
	int at = g_njobs, i;

	if (cmd == STM_CMD_NONE || cmd == STM_CMD_ART || g_shot || !apps_store_has()) return;
	if (id && !zypack_id_ok(id)) return;
	snprintf(j.id, sizeof j.id, "%s", id ? id : "");
	if (gets_app(cmd) && consent) j.c = *consent;
	if (g_pid && same(&g_run, cmd, j.id) && !gets_app(cmd)) return;
	for (i = 0; i < g_njobs; i++)
		if (same(&g_jobs[i], cmd, j.id)) {
			/* the last yes is the one that stands, whole: never two joined */
			g_jobs[i].c = j.c;
			return;
		}
	if (gets_app(cmd)) {
		/* First, and what only fills the screen or works by itself steps
		 * aside for it: what that copy fetched is kept (store/store.h) */
		at = 0;
		if (g_pid && !g_told && (g_run.cmd == STM_CMD_ART || g_run.cmd == STM_CMD_AUTO)) {
			fprintf(stderr, "store: zystore %s told to stop for %s %s\n", stm_cmd_word(g_run.cmd),
			        stm_cmd_word(cmd), j.id);
			kill((pid_t)g_pid, SIGTERM);
			g_told = true;
			g_art_back = g_run.cmd == STM_CMD_ART;
		}
		/* The player's own press on one that waits for the network: it
		 * does not wait for a back-off */
		if (g_wait.set && !strcmp(g_wait.job.id, j.id)) memset(&g_wait.r, 0, sizeof g_wait.r);
	} else {
		/* Pictures come after everything else */
		for (at = 0; at < g_njobs && g_jobs[at].cmd != STM_CMD_ART; at++) {}
	}
	put(at, &j);
}

void stq_ask_art(const char *const *ids, int n, bool front)
{
	stq_job j = { .cmd = STM_CMD_ART };
	bool runs = g_pid && !g_told && g_run.cmd == STM_CMD_ART;

	stq_drop_art();
	if (g_shot || n <= 0 || !apps_store_has()) return;
	if (runs && front && !art_has(&g_run, ids[0])) {
		fprintf(stderr, "store: zystore art told to stop for art %s\n", ids[0]);
		kill((pid_t)g_pid, SIGTERM);
		g_told = true;
		runs = false;
	}
	for (int i = 0; i < n && j.nmore < STQ_ART_APPS - 1; i++) {
		if (!zypack_id_ok(ids[i]) || (runs && art_has(&g_run, ids[i]))) continue;
		snprintf(j.id[0] ? j.more[j.nmore++] : j.id, sizeof j.id, "%s", ids[i]);
	}
	if (j.id[0]) put(g_njobs, &j);
}

void stq_drop_art(void)
{
	int k = 0;

	for (int i = 0; i < g_njobs; i++)
		if (g_jobs[i].cmd != STM_CMD_ART) g_jobs[k++] = g_jobs[i];
	g_njobs = k;
	g_art_back = false;
}

/* Use the same profile as the store's tabs, on the launcher thread. */
static bool has_stick(void)
{
	const char *const *has;
	int n = store_has_words(&has);

	for (int i = 0; i < n; i++)
		if (!strcmp(has[i], "stick")) return true;
	return false;
}

static void start(const stq_job *j)
{
	char prog[APPS_PATH], words[ZYPACK_MORE_MAX] = "", build[24], said[STQ_ART_APPS * (ZYPACK_ID_MAX + 1) + 160] = "";
	char *argv[STQ_ART_APPS + 12];
	char pin[sizeof "ZYPEROS_STORE_PIN=" + 64];
	char restriction[sizeof "ZYPEROS_APPS_FIRST=" + APP_PAIRS_CAP];
	const char *first = apps_first_list();
	const char *env[] = { has_stick() ? "ZYPEROS_STORE_STICK=1" : "ZYPEROS_STORE_STICK=0", pin,
	                      first ? restriction : "ZYPEROS_APPS_FIRST", NULL };
	int n = 0;

	if (!apps_store_has()) return;
	if (first && !whole(snprintf(restriction, sizeof restriction, "ZYPEROS_APPS_FIRST=%s", first), sizeof restriction))
		return;
	snprintf(prog, sizeof prog, "%s", program());
	argv[n++] = prog;
	argv[n++] = (char *)stm_cmd_word(j->cmd);
	if (j->id[0]) argv[n++] = (char *)j->id;
	for (int i = 0; i < j->nmore; i++) {
		argv[n++] = (char *)j->more[i];
		snprintf(said + strlen(said), sizeof said - strlen(said), " %s", j->more[i]);
	}
	if (gets_app(j->cmd)) {
		/* The consent whole: the words, and the record they were said to */
		zyapp_allowed_words(j->c.words, words, sizeof words);
		argv[n++] = "--allow";
		argv[n++] = words;
		if (j->c.build > 0) {
			snprintf(build, sizeof build, "%ld", j->c.build);
			argv[n++] = "--build";
			argv[n++] = build;
		}
		if (j->c.folder[0]) {
			argv[n++] = "--folder";
			argv[n++] = (char *)j->c.folder;
		}
		snprintf(said, sizeof said, " --allow %s --build %ld%s%s", words[0] ? words : "\"\"", j->c.build,
		         j->c.folder[0] ? " --folder " : "", j->c.folder);
	}
	argv[n++] = "--card";
	argv[n++] = (char *)P_CARD;
	argv[n] = NULL;
	fprintf(stderr, "store: zystore %s%s%s%s\n", argv[1], j->id[0] ? " " : "", j->id, said);
	g_run = *j;
	g_told = g_art_back = false;
	if (j->cmd == STM_CMD_ART) {
		g_art = *j;
		g_art_files = 0;
	}
	if (j->cmd == STM_CMD_REFRESH || j->cmd == STM_CMD_AUTO) stm_again_start(&g_again, net_lease());
	snprintf(pin, sizeof pin, "ZYPEROS_STORE_PIN=%s", gets_app(j->cmd) ? j->c.digest : "");
	g_pid = plat_spawn_detached_pid(argv, env, NULL);
	if (g_pid <= 0) {
		fprintf(stderr, "store: could not start %s\n", prog);
		g_pid = 0;
		if (gets_app(j->cmd)) {
			memset(&g_end, 0, sizeof g_end);
			g_end.set = true;
			g_end.cmd = j->cmd;
			snprintf(g_end.id, sizeof g_end.id, "%s", j->id);
			g_end.st.state = STM_ST_FAILED;
			g_end.st.cmd = j->cmd;
			snprintf(g_end.st.id, sizeof g_end.st.id, "%s", j->id);
		}
	}
	g_st_at = 0;
}

/* Another's copy: one a launcher before this one started, still at work.
 * zystore holds its lock while it runs; asked at most once a second. */
static bool other_runs(void)
{
	unsigned t = plat_now_ms();
	char path[APPS_PATH * 2];
	int fd;

	if (g_other_at && t - g_other_at < 1000) return g_other;
	g_other_at = t ? t : 1;
	g_other = false;
	if (!store_path(path, sizeof path, STORE_LOCK)) return false;
	fd = open(path, O_RDWR | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) return false;
	g_other = flock(fd, LOCK_EX | LOCK_NB) != 0;
	close(fd);
	return g_other;
}

/* A copy this launcher did not start (one before it did, and a game came
 * between): followed by zystore's lock, and its end told as an end of
 * anything, since what it was at is not known here */
static void other_follow(void)
{
	bool was = g_other;

	if (g_pid) return;
	if (!other_runs() && was) {
		const stm_status *st;

		fprintf(stderr, "store: a zystore started before this launcher has ended\n");
		/* What it was at is its last word's to say: a look for a list
		 * that ended is told as one, before anything is started here */
		st = stq_status(true);
		g_look.set = st->cmd == STM_CMD_REFRESH || st->cmd == STM_CMD_AUTO;
		if (g_look.set) {
			g_look.st = *st;
			/* which network it had is not known: the one there is now counts as new */
			stm_again_start(&g_again, 0);
			stm_again_end(&g_again, st->state == STM_ST_OFFLINE);
		}
		g_gen_list++;
		g_gen_apps++;
	}
}

bool stq_alive(void)
{
	if (g_shot) return stm_working(stq_status(false)->state);
	if (!apps_store_has()) return false;
	if (g_pid) return true;
	/* The status says a copy is at work, and none was started here: asked
	 * of its lock, at most once a second */
	if (stm_working(stq_status(false)->state)) other_follow();
	else g_other = false;
	return g_other;
}

static stm_auto g_auto;
static bool g_auto_loaded;

/* Read only at startup and when a refresh or automatic job ends.
 * The stamp schedules work. Only zystore can verify a catalog. */
static void auto_refresh_time(void)
{
	char path[APPS_PATH * 2], buf[32];
	struct stat st;
	int fd;

	g_auto.refreshed = 0;
	if (!store_path(path, sizeof path, "refreshed-" ZYAPP_API_TEXT)) return;
	fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
	if (fd < 0) return;
	if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < (off_t)sizeof buf &&
	    read(fd, buf, (size_t)st.st_size) == st.st_size) {
		buf[st.st_size] = 0;
		g_auto.refreshed = strtoll(buf, NULL, 10);
	}
	close(fd);
}

static void auto_save(long long started)
{
	char v[32];

	snprintf(v, sizeof v, "%lld", started);
	db_set_str(db_dev(), "store.auto_at." ZYAPP_API_TEXT, v);
}

/* The copy started here has ended: how, from the status it left */
static void ended(void)
{
	const stm_status *st = stq_status(true);
	stq_job j = g_run;
	/* Its own last word, or it went without one (killed): then what it
	 * was at stands as cut short */
	bool own = st->cmd == j.cmd && !strcmp(st->id, j.id) && !stm_working(st->state);

	g_pid = 0;
	fprintf(stderr, "store: zystore %s%s%s ended: %s%s%s\n", stm_cmd_word(j.cmd), j.id[0] ? " " : "", j.id,
	        own ? "" : "no last word (", own ? (st->message[0] ? st->message : "done") : "cut short",
	        own ? "" : ")");
	switch (j.cmd) {
	case STM_CMD_REFRESH:
	case STM_CMD_AUTO:
		/* Its own last word, kept for whoever shows how the look ended;
		 * cut short, it ended at nothing */
		g_look.set = true;
		g_look.st = *st;
		if (!own) {
			memset(&g_look.st, 0, sizeof g_look.st);
			g_look.st.cmd = j.cmd;
		}
		stm_again_end(&g_again, g_look.st.state == STM_ST_OFFLINE);
		auto_refresh_time();
		/* No look of the day either, for the launcher's next start */
		if (j.cmd == STM_CMD_AUTO) auto_save(stm_auto_ended(&g_auto, g_look.st.state == STM_ST_OFFLINE));
		g_gen_list++;
		g_gen_apps++;
		break;
	case STM_CMD_STATE:
		g_gen_apps++;
		break;
	case STM_CMD_ART:
		g_art_was = j;
		if (!own || st->state == STM_ST_PAUSED || st->state == STM_ST_OFFLINE) {
			g_art_was.id[0] = '\0';
			if (g_art_back) put(g_njobs, &j);
		}
		g_art_back = false;
		g_gen_art++;
		g_gen_looks++;
		break;
	case STM_CMD_INSTALL:
	case STM_CMD_UPDATE:
		g_gen_apps++;
		g_end.set = true;
		g_end.cmd = j.cmd;
		snprintf(g_end.id, sizeof g_end.id, "%s", j.id);
		g_end.st = *st;
		if (!own) {
			memset(&g_end.st, 0, sizeof g_end.st);
			g_end.st.state = STM_ST_PAUSED;
			g_end.st.cmd = j.cmd;
			snprintf(g_end.st.id, sizeof g_end.st.id, "%s", j.id);
		}
		/* No network, or cut short: it goes on by itself */
		if (g_end.st.state == STM_ST_OFFLINE || g_end.st.state == STM_ST_PAUSED) {
			if (!g_wait.set || strcmp(g_wait.job.id, j.id)) memset(&g_wait.r, 0, sizeof g_wait.r);
			g_wait.set = true;
			g_wait.job = j;
			wait_save();
		} else if (g_wait.set && !strcmp(g_wait.job.id, j.id)) {
			wait_clear();
		}
		break;
	default:
		break;
	}
}

bool stq_take_end(stm_cmd *cmd, char *id, size_t idn, stm_status *st)
{
	if (!g_end.set) return false;
	g_end.set = false;
	*cmd = g_end.cmd;
	snprintf(id, idn, "%s", g_end.id);
	*st = g_end.st;
	return true;
}

bool stq_take_look(stm_status *st)
{
	if (!g_look.set) return false;
	g_look.set = false;
	*st = g_look.st;
	return true;
}

void stq_tick(void)
{
	if (g_shot || !apps_store_has()) return;
	/* What waited for the network in the last run: read from the device's
	 * settings when work that can wait may run, not in the first pass of
	 * a start. Whoever asks about one app reads it at once (stq_waits). */
	if (g_wait.loaded || late_work_may()) wait_load();
	if (g_pid) {
		/* Detached: init reaps it, and then no process has its pid */
		if (kill((pid_t)g_pid, 0) != 0 && errno == ESRCH) {
			ended();
		} else {
			/* A picture that came is shown now, not at the look's end */
			if (g_run.cmd == STM_CMD_ART) {
				const stm_status *st = stq_status(false);

				if (st->cmd == STM_CMD_ART && st->files_done != g_art_files) {
					g_art_files = st->files_done;
					g_gen_art++;
				}
			}
			return;
		}
	}
	/* What waits for the network goes on by itself, but never on the word
	 * of this launcher's memory alone: its consent is held to the kept
	 * list first, read from the card on the thread. A record of another
	 * build or another card folder drops it, and the player is asked
	 * again when they next press (zystore holds the same, --build). */
	if (g_wait.set && !stq_queued(g_wait.job.id)) {
		stw_req q;

		if (g_wait.checking) {
			if (cons_take(&q)) {
				g_wait.checking = false;
				if (strcmp(q.id, g_wait.job.id)) {
					/* an answer about one that waited before this one */
				} else if (q.holds) {
					fprintf(stderr, "store: %s %s was cut short: going on\n", stm_cmd_word(g_wait.job.cmd),
					        g_wait.job.id);
					put(0, &g_wait.job);
				} else {
					stq_wait_drop(g_wait.job.id);
					g_gen_apps++;
				}
			}
		} else {
			bool metered = false, net = net_internet(&metered);

			if (stm_resume_due(&g_wait.r, net, metered, plat_now_ms())) {
				memset(&q, 0, sizeof q);
				q.kind = STW_CONSENT;
				q.stick = has_stick();
				q.first = apps_first_list();
				snprintf(q.id, sizeof q.id, "%s", g_wait.job.id);
				q.consent = g_wait.job.c;
				g_wait.checking = true;
				stw_ask(&q);
			}
		}
	}
	if (!g_njobs) return;
	if (other_runs()) return;
	{
		stq_job j = g_jobs[0];

		memmove(&g_jobs[0], &g_jobs[1], (size_t)(g_njobs - 1) * sizeof g_jobs[0]);
		g_njobs--;
		start(&j);
	}
}

/* ---- by itself ------------------------------------------------------------------------ */

static long long g_state_for;     /* the list state-<level>.txt was last asked for */

void stq_stand_back(void)
{
	if (g_shot || !g_pid || g_told || (g_run.cmd != STM_CMD_ART && g_run.cmd != STM_CMD_AUTO)) return;
	fprintf(stderr, "store: zystore %s told to stop: a game starts\n", stm_cmd_word(g_run.cmd));
	kill((pid_t)g_pid, SIGTERM);
	g_told = true;
}

void stq_shelf_built(void)
{
	char list[APPS_PATH * 2], state[APPS_PATH * 2];
	struct stat ls, ss;

	if (g_shot || !apps_store_has()) return;
	if (!stm_list_path(P_CARD, ZYAPP_API, list, sizeof list) || !store_path(state, sizeof state, STORE_STATE)) return;
	if (lstat(list, &ls) != 0 || !S_ISREG(ls.st_mode)) return;
	if (lstat(state, &ss) == 0 && ss.st_mtime >= ls.st_mtime) return;
	/* Once for each list: a system with no zystore, or one that writes
	 * no state, is not asked again at every read of the shelf */
	if (g_state_for == (long long)ls.st_mtime) return;
	g_state_for = (long long)ls.st_mtime;
	if (stq_there()) stq_ask(STM_CMD_STATE, NULL, 0);
}

void stq_store_left(bool updates)
{
	if (updates) g_auto.due = true;
}

bool stq_look_again(void)
{
	return !g_shot && !g_pid && g_again.missed && stm_again_due(&g_again, net_internet(NULL), net_lease());
}

void stq_auto_tick(void)
{
	/* Whether the card was asked for a copy from before this launcher */
	static bool looked;
	bool metered = false, net;
	char v[32];

	/* The clock first: a start pays nothing here, not even the question
	 * of what the system has */
	if (g_shot || plat_now_ms() - t_boot0 < 30000 || !apps_store_has()) return;
	stq_tick();
	/* A copy this launcher did not start can only be one from before it
	 * (a launcher starts every zystore but launch.sh's question at an
	 * app's start, and no launcher runs then). So the status on the card
	 * is read for it once, and after that only that copy's lock is asked,
	 * while it is followed: this clock reads nothing from the card every
	 * two seconds for a store that is at rest. */
	if (g_other) {
		other_follow();
	} else if (!looked) {
		looked = true;
		if (stm_working(stq_status(false)->state)) other_follow();
	}
	if (g_pid || g_njobs || g_other) return;
	if (!g_auto_loaded) {
		g_auto_loaded = true;
		db_get_str(db_dev(), "store.auto_at." ZYAPP_API_TEXT, v, sizeof v, "0");
		g_auto.started = g_auto.reached = atoll(v);
		auto_refresh_time();
	}
	/* By itself is work that can wait: not in the seconds after the first
	 * frame, not around a game */
	if (!late_work_may()) return;
	net = net_internet(&metered);
	if (!stm_auto_due(&g_auto, net, metered, (long long)time(NULL))) {
		if (metered || !stq_look_again()) return;
		g_auto.started = (long long)time(NULL);
	}
	auto_save(g_auto.started);
	if (stq_there()) stq_ask(STM_CMD_AUTO, NULL, 0);
}

/* ---- the card's files, off the frame --------------------------------------------------- */

typedef struct work {
	stw_req q;
	struct work *next;
} work;

static SDL_Thread *g_thr;
static SDL_mutex *g_mu;
static SDL_cond *g_cv;
static work *g_in, *g_in_tail, *g_out, *g_out_tail;
/* What stq_tick asked (STW_CONSENT) and takes itself: apart from what the
 * screens take, since a download goes on with no screen of the store up */
static work *g_cons;

/* A picture's file, held to a picture's rule before anything decodes it,
 * as an icon's is (apps_icon_read, src/appshelf.h): itself and never a
 * link, a plain file of the list's most for a picture, a PNG by its own
 * first bytes, of a size a picture of an app has (docs/apps.md: 640 x 480
 * or 1024 x 768). */
#define SHOT_SIDE 1280

static SDL_Surface *shot_read(const char *path)
{
	static const unsigned char SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	unsigned char *buf = NULL;
	SDL_Surface *raw = NULL, *pic = NULL;
	const char *why = NULL;
	unsigned long pw = 0, ph = 0;
	struct stat sb;
	long got = 0;
	ssize_t r;
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0) return NULL;
	if (fstat(fd, &sb) != 0 || !S_ISREG(sb.st_mode)) why = "no plain file";
	else if (sb.st_size > APPCAT_PICTURE_MAX) why = "over a picture's size";
	else if (sb.st_size < 24) why = "no PNG";
	else if (!(buf = malloc((size_t)sb.st_size))) why = "no memory";
	while (buf && got < (long)sb.st_size && (r = read(fd, buf + got, (size_t)sb.st_size - (size_t)got)) > 0) got += r;
	close(fd);
	if (buf && got != (long)sb.st_size) why = "it does not read";
	else if (buf && (memcmp(buf, SIG, sizeof SIG) || memcmp(buf + 8, "\0\0\0\r" "IHDR", 8))) why = "no PNG";
	else if (buf) {
		pw = (unsigned long)buf[16] << 24 | (unsigned long)buf[17] << 16 | (unsigned long)buf[18] << 8 | buf[19];
		ph = (unsigned long)buf[20] << 24 | (unsigned long)buf[21] << 16 | (unsigned long)buf[22] << 8 | buf[23];
		if (!pw || !ph || pw > SHOT_SIDE || ph > SHOT_SIDE) why = "a size no picture of an app has";
	}
	if (!why) {
		SDL_RWops *rw = SDL_RWFromConstMem(buf, (int)got);

		raw = rw ? IMG_LoadPNG_RW(rw) : NULL;
		if (rw) SDL_RWclose(rw);
		if (raw) {
			pic = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
			SDL_FreeSurface(raw);
		}
		if (!pic) why = "no PNG";
		else if ((unsigned long)pic->w != pw || (unsigned long)pic->h != ph) {
			SDL_FreeSurface(pic);
			pic = NULL;
			why = "not the size its header says";
		}
	}
	free(buf);
	if (why) fprintf(stderr, "store: picture %s refused: %s\n", path, why);
	return pic;
}

/* `pic` made `w` x `h`: the middle of it that has that shape, smoothed, its
 * corners `radius` round */
static SDL_Surface *shot_fit(SDL_Surface *pic, int w, int h, int radius)
{
	SDL_Surface *out = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	SDL_Rect src = { 0, 0, pic->w, pic->h };

	if (!out) return NULL;
	if ((long)pic->w * h > (long)pic->h * w) {
		src.w = (int)((long)pic->h * w / h);
		src.x = (pic->w - src.w) / 2;
	} else {
		src.h = (int)((long)pic->w * h / w);
		src.y = (pic->h - src.h) / 2;
	}
	SDL_SetSurfaceBlendMode(pic, SDL_BLENDMODE_NONE);
	if (SDL_SoftStretchLinear(pic, &src, out, NULL) != 0) {
		SDL_FreeSurface(out);
		return NULL;
	}
	for (int y = 0; y < h; y++) {
		Uint32 *row = (Uint32 *)((Uint8 *)out->pixels + y * out->pitch);

		for (int x = 0; x < w; x++) {
			float px, py, d, k = 1;

			row[x] |= 0xff000000u;   /* a picture is whole: nothing shows through it */
			if (radius <= 0 || ((x >= radius && x < w - radius) || (y >= radius && y < h - radius))) continue;
			px = (x < radius ? radius - x : x - (w - 1 - radius)) - 0.5f;
			py = (y < radius ? radius - y : y - (h - 1 - radius)) - 0.5f;
			d = sqrtf(px * px + py * py) - (float)radius;
			k = d <= -0.5f ? 1 : d >= 0.5f ? 0 : 0.5f - d;
			row[x] = (row[x] & 0x00ffffffu) | ((Uint32)lroundf(255 * k) << 24);
		}
	}
	return out;
}

/* A text of an installed app's (about.txt, news.txt): what zyapp extract
 * left beside its pack, ZYAPP_TEXT_MAX at most, itself and never a link */
static char *text_read(const char *id, const char *name)
{
	char path[APPS_PATH * 2], *buf;
	struct stat sb;
	ssize_t n;
	int fd;

	if (!whole(snprintf(path, sizeof path, "%s/%s/%s/%s", P_CARD, APPS_DIR, id, name), sizeof path)) return NULL;
	fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return NULL;
	if (fstat(fd, &sb) != 0 || !S_ISREG(sb.st_mode) || sb.st_size <= 0 || sb.st_size > ZYAPP_TEXT_MAX ||
	    !(buf = malloc((size_t)sb.st_size + 1))) {
		close(fd);
		return NULL;
	}
	n = read(fd, buf, (size_t)sb.st_size);
	close(fd);
	if (n <= 0) {
		free(buf);
		return NULL;
	}
	buf[n] = '\0';
	return buf;
}

static void work_do(stw_req *q)
{
	char path[APPS_PATH * 2];

	switch (q->kind) {
	case STW_LIST:
		stm_list_load(P_CARD, ZYAPP_API, &q->list);
		break;
	case STW_ICON: {
		appicon_order o = { APPICON_APP, q->grey, q->square, q->plate, 0 };

		/* A path that does not fit is no icon's: the plain plate */
		if (!whole(q->installed ? snprintf(path, sizeof path, "%s/%s/%s/%s", P_CARD, APPS_DIR, q->id, APPS_ICON)
		                        : snprintf(path, sizeof path, "%s/%s/%s/art/%s/%s", P_CARD, APPS_DIR, STORE_DIR, q->id,
		                                   APPS_ICON), sizeof path))
			path[0] = '\0';
		q->surf = appicon_make(&o, path, &q->plain);
		break;
	}
	case STW_SHOT: {
		SDL_Surface *pic;

		if (!whole(snprintf(path, sizeof path, "%s/%s/%s/art/%s/%d.png", P_CARD, APPS_DIR, STORE_DIR, q->id, q->n),
		           sizeof path))
			break;
		if ((pic = shot_read(path))) {
			q->surf = q->w > 0 && q->h > 0 ? shot_fit(pic, q->w, q->h, q->square ? 0 : q->radius) : NULL;
			SDL_FreeSurface(pic);
		}
		break;
	}
	case STW_CONSENT: {
		/* The kept list as the card has it now, and its record of the app */
		stm_list l;

		static const char *const has[] = { "stick" };
		const appcat_app *rec;

		stm_list_load(P_CARD, ZYAPP_API, &l);
		rec = l.have ? appcat_find(&l.cat, q->id) : NULL;
		q->holds = stm_consent_holds(&q->consent, rec) &&
		           appfirst_offers(q->first, rec, ZYAPP_API, has, q->stick);
		stm_list_free(&l);
		break;
	}
	case STW_TEXTS: {
		struct stat sb;

		q->about = text_read(q->id, "about.txt");
		q->news = text_read(q->id, "news.txt");
		if (whole(snprintf(path, sizeof path, "%s/%s/%s/%s", P_CARD, APPS_DIR, q->id, APPS_PACK), sizeof path) &&
		    lstat(path, &sb) == 0 && S_ISREG(sb.st_mode))
			q->pack_bytes = (unsigned long long)sb.st_size;
		break;
	}
	}
}

static void out_put(work *w)
{
	if (w->q.kind == STW_CONSENT) {
		w->next = g_cons;
		g_cons = w;
		return;
	}
	w->next = NULL;
	if (g_out_tail) g_out_tail->next = w;
	else g_out = w;
	g_out_tail = w;
}

static int work_thread(void *arg)
{
	(void)arg;
	for (;;) {
		work *w;

		SDL_LockMutex(g_mu);
		while (!g_in) SDL_CondWait(g_cv, g_mu);
		w = g_in;
		g_in = w->next;
		if (!g_in) g_in_tail = NULL;
		SDL_UnlockMutex(g_mu);
		work_do(&w->q);
		SDL_LockMutex(g_mu);
		out_put(w);
		SDL_UnlockMutex(g_mu);
	}
	return 0;
}

void stw_ask(const stw_req *q)
{
	if (!g_shot && !apps_store_has()) return;
	work *w = calloc(1, sizeof *w);

	if (!w) return;
	w->q = *q;
	if (!g_shot && !g_mu) {
		g_mu = SDL_CreateMutex();
		g_cv = SDL_CreateCond();
		if (g_mu && g_cv) g_thr = SDL_CreateThread(work_thread, "zyperos-store", NULL);
		if (g_thr) SDL_DetachThread(g_thr);
	}
	if (!g_thr) {
		/* A shot, or no thread to be had: made here */
		work_do(&w->q);
		out_put(w);
		return;
	}
	SDL_LockMutex(g_mu);
	w->next = NULL;
	if (g_in_tail) g_in_tail->next = w;
	else g_in = w;
	g_in_tail = w;
	SDL_CondSignal(g_cv);
	SDL_UnlockMutex(g_mu);
}

bool stw_take(stw_req *out)
{
	work *w;

	if (g_mu) SDL_LockMutex(g_mu);
	if ((w = g_out)) {
		g_out = w->next;
		if (!g_out) g_out_tail = NULL;
	}
	if (g_mu) SDL_UnlockMutex(g_mu);
	if (!w) return false;
	*out = w->q;
	free(w);
	return true;
}

static bool cons_take(stw_req *out)
{
	work *w;

	if (g_mu) SDL_LockMutex(g_mu);
	if ((w = g_cons)) g_cons = w->next;
	if (g_mu) SDL_UnlockMutex(g_mu);
	if (!w) return false;
	*out = w->q;
	free(w);
	return true;
}

void stw_drop_pictures(void)
{
	work *w, *keep = NULL, *tail = NULL, *next;

	if (!g_mu) return;
	SDL_LockMutex(g_mu);
	for (w = g_in; w; w = next) {
		next = w->next;
		if (w->q.kind == STW_ICON || w->q.kind == STW_SHOT) {
			free(w);
			continue;
		}
		w->next = NULL;
		if (tail) tail->next = w;
		else keep = w;
		tail = w;
	}
	g_in = keep;
	g_in_tail = tail;
	SDL_UnlockMutex(g_mu);
}
