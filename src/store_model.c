/* SPDX-License-Identifier: GPL-3.0-only */
/* What the store's screens show, without a screen (src/store_model.h) */
#include "store_model.h"

#include "zyapp.h"     /* ZYAPP_RUMBLE and the rest */
#include "appfirst.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- the status file ----------------------------------------------------------- */

static const struct { const char *word; stm_state s; } STATES[] = {
	{ "refreshing", STM_ST_REFRESHING }, { "downloading", STM_ST_DOWNLOADING },
	{ "verifying", STM_ST_VERIFYING },   { "installing", STM_ST_INSTALLING },
	{ "removing", STM_ST_REMOVING },     { "fetching", STM_ST_FETCHING },
	{ "done", STM_ST_DONE },             { "nothing", STM_ST_NOTHING },
	{ "failed", STM_ST_FAILED },         { "refused", STM_ST_REFUSED },
	{ "needs-system", STM_ST_NEEDS_SYSTEM }, { "nolist", STM_ST_NOLIST },
	{ "unknown", STM_ST_UNKNOWN },       { "running", STM_ST_RUNNING },
	{ "cancelled", STM_ST_CANCELLED },   { "nostore", STM_ST_NOSTORE },
	{ "stopped", STM_ST_STOPPED },       { "asks", STM_ST_ASKS },
	{ "space", STM_ST_SPACE },           { "offline", STM_ST_OFFLINE },
	{ "paused", STM_ST_PAUSED },         { "none-yet", STM_ST_NONE_YET },
};

static const char *const CMDS[] = { "", "refresh", "state", "install", "update", "remove", "art", "auto" };

const char *stm_cmd_word(stm_cmd c)
{
	return c > STM_CMD_NONE && c <= STM_CMD_AUTO ? CMDS[c] : "";
}

bool stm_working(stm_state s)
{
	return s >= STM_ST_REFRESHING && s <= STM_ST_FETCHING;
}

/* A whole number that is all digits, 18 at most; 0 for anything else */
static unsigned long long number(const char *v)
{
	unsigned long long n = 0;
	int digits = 0;

	for (; *v >= '0' && *v <= '9'; v++) {
		if (++digits > 18) return 0;
		n = n * 10 + (unsigned long long)(*v - '0');
	}
	return *v || !digits ? 0 : n;
}

/* --allow's words, and the status file's `more`: the five the store knows,
 * with spaces between them; any other word gives nothing */
static unsigned words_bits(const char *v)
{
	static const struct { const char *word; unsigned bit; } W[] = {
		{ "rumble", ZYAPP_RUMBLE }, { "lights", ZYAPP_LIGHTS }, { "internet", ZYAPP_INTERNET },
		{ "card", ZYAPP_CARD }, { "folder", ZYAPP_FOLDER },
	};
	unsigned bits = 0;

	while (*v) {
		size_t n = strcspn(v, " ");

		for (size_t i = 0; i < sizeof W / sizeof W[0]; i++)
			if (strlen(W[i].word) == n && !strncmp(v, W[i].word, n)) bits |= W[i].bit;
		v += n;
		while (*v == ' ') v++;
	}
	return bits;
}

static void status_line(stm_status *s, const char *key, const char *v)
{
	if (!strcmp(key, "state")) {
		s->state = STM_ST_NONE;
		for (size_t i = 0; i < sizeof STATES / sizeof STATES[0]; i++)
			if (!strcmp(v, STATES[i].word)) s->state = STATES[i].s;
	} else if (!strcmp(key, "cmd")) {
		s->cmd = STM_CMD_NONE;
		for (int i = STM_CMD_REFRESH; i <= STM_CMD_AUTO; i++)
			if (!strcmp(v, CMDS[i])) s->cmd = (stm_cmd)i;
	} else if (!strcmp(key, "id")) {
		/* an id or nothing: it is compared with ids and never made a path */
		if (zypack_id_ok(v)) snprintf(s->id, sizeof s->id, "%s", v);
	} else if (!strcmp(key, "build")) s->build = (long)number(v);
	else if (!strcmp(key, "version")) snprintf(s->version, sizeof s->version, "%s", v);
	else if (!strcmp(key, "seq")) s->seq = (long long)number(v);
	else if (!strcmp(key, "apps")) s->apps = (int)number(v);
	else if (!strcmp(key, "done")) s->done = number(v);
	else if (!strcmp(key, "total")) s->total = number(v);
	else if (!strcmp(key, "need")) s->need = number(v);
	else if (!strcmp(key, "files")) {
		char a[24] = "", b[24] = "";

		if (sscanf(v, "%23s %23s", a, b) == 2) {
			s->files_done = (int)number(a);
			s->files_total = (int)number(b);
		}
	} else if (!strcmp(key, "more")) s->more = words_bits(v);
	else if (!strcmp(key, "updated")) s->updated = (int)number(v);
	else if (!strcmp(key, "waiting")) s->waiting = (int)number(v);
	else if (!strcmp(key, "message")) snprintf(s->message, sizeof s->message, "%s", v);
	else if (!strcmp(key, "pid")) s->pid = (long)number(v);
	else if (!strcmp(key, "time")) s->time = (long long)number(v);
}

void stm_status_parse(const char *text, size_t len, stm_status *out)
{
	const char *p = text, *end = text ? text + len : NULL;

	memset(out, 0, sizeof *out);
	while (p && p < end && *p) {
		const char *nl = memchr(p, '\n', (size_t)(end - p));
		size_t n = nl ? (size_t)(nl - p) : (size_t)(end - p);
		char line[STM_MESSAGE + 32], *sp;

		if (n > 0 && p[n - 1] == '\r') n--;
		if (n > 0 && n < sizeof line) {
			memcpy(line, p, n);
			line[n] = '\0';
			if ((sp = strchr(line, ' '))) {
				*sp = '\0';
				status_line(out, line, sp + 1);
			}
		}
		if (!nl) break;
		p = nl + 1;
	}
	/* What the screens draw of it is text, or it is nothing */
	for (char *c = out->message; *c; c++)
		if ((unsigned char)*c < ' ' || *c == 127) *c = ' ';
}

/* ---- the kept list ------------------------------------------------------------- */

bool stm_list_path(const char *card, int level, char *out, size_t n)
{
	int len = snprintf(out, n, "%s/%s/.store/apps-%d.txt", card, APPS_DIR, level);

	if (len >= 0 && (size_t)len < n) return true;
	if (n) out[0] = '\0';
	return false;
}

void stm_list_free(stm_list *l)
{
	free(l->arena);
	memset(l, 0, sizeof *l);
}

void stm_list_load(const char *card, int level, stm_list *out)
{
	char path[APPS_PATH * 2];
	struct stat sb;
	size_t room, got = 0;
	ssize_t r;
	int fd;

	memset(out, 0, sizeof *out);
	out->res = APPCAT_NONE;
	if (!stm_list_path(card, level, path, sizeof path)) {
		out->res = APPCAT_FILE;
		snprintf(out->why, sizeof out->why, "the kept list has no path that fits on this card");
		return;
	}
	fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		if (errno != ENOENT && errno != ENOTDIR) {
			out->res = APPCAT_FILE;
			snprintf(out->why, sizeof out->why, "apps-%d.txt does not open: %s", level, strerror(errno));
		}
		return;
	}
	if (fstat(fd, &sb) != 0 || !S_ISREG(sb.st_mode) || sb.st_size <= 0 ||
	    (unsigned long long)sb.st_size > APPCAT_FILE_MAX) {
		out->res = APPCAT_FILE;
		snprintf(out->why, sizeof out->why, "apps-%d.txt is no list's file", level);
		close(fd);
		return;
	}
	if (!(out->arena = malloc((size_t)sb.st_size))) {
		out->res = APPCAT_ROOM;
		close(fd);
		return;
	}
	while (got < (size_t)sb.st_size && (r = read(fd, (char *)out->arena + got, (size_t)sb.st_size - got)) > 0)
		got += (size_t)r;
	close(fd);
	if (got != (size_t)sb.st_size) {
		out->res = APPCAT_FILE;
		snprintf(out->why, sizeof out->why, "apps-%d.txt does not read", level);
	} else {
		/* The text stays where it is, and the block grows to what the
		 * reader says this text's tables need (appcat_parse_in) */
		void *whole;

		room = appcat_arena(out->arena, got);
		if (room < got) room = got;
		if ((whole = realloc(out->arena, room))) {
			out->arena = whole;
			out->res = appcat_parse_in(out->arena, got, room, level, &out->cat, out->why, sizeof out->why);
		} else {
			out->res = APPCAT_ROOM;
		}
	}
	out->have = out->res == APPCAT_OK;
	out->mtime = (long long)sb.st_mtime;
	out->size = (long long)sb.st_size;
	if (!out->have) {
		free(out->arena);
		out->arena = NULL;
		memset(&out->cat, 0, sizeof out->cat);
	}
}

/* ---- the apps of the store ------------------------------------------------------- */

void stm_set_free(stm_set *s)
{
	free(s->inst);
	free(s->app);
	for (int t = 0; t < STM_TABS; t++) free(s->tab[t]);
	memset(s, 0, sizeof *s);
}

int stm_set_find(const stm_set *s, const char *id)
{
	for (int i = 0; id && i < s->napp; i++)
		if (!strcmp(s->app[i].id, id)) return i;
	return -1;
}

static const app_item *on_card(const stm_set *s, const char *id)
{
	for (int i = 0; i < s->ninst; i++)
		if (!strcmp(s->inst[i].id, id)) return &s->inst[i];
	return NULL;
}

static void app_fill(stm_app *a, const appcat_app *rec, const app_item *inst)
{
	memset(a, 0, sizeof *a);
	a->rec = rec;
	a->inst = inst;
	a->id = rec ? rec->id : inst->id;
	a->kind = STM_GET;
	if (!inst) return;
	a->from_card = inst->from_card;
	a->left = inst->state == APPSTATE_LEFT;
	if (inst->broken) a->kind = STM_BROKEN;
	else if (inst->state == APPSTATE_STOPPED) {
		a->kind = STM_STOPPED;
		/* The list's own build is past the stop: Update gets it */
		a->safe = rec && !rec->stopped && !inst->from_card;
	} else if (inst->state == APPSTATE_UPDATE && rec && !inst->from_card) a->kind = STM_UPDATE;
	else a->kind = STM_OPEN;
}

bool stm_set_build(stm_set *s, const stm_list *list, const app_item *inst, int ninst, int level,
                   const char *const *has, int nhas, const char *first)
{
	static const char *const KIND[] = { "games", "apps", "tools" };
	const appcat *cat = list && list->have ? &list->cat : NULL;
	int max = (cat ? cat->napps : 0) + (ninst > 0 ? ninst : 0), n = 0, t, i;

	memset(s, 0, sizeof *s);
	if (ninst > 0) {
		if (!(s->inst = malloc((size_t)ninst * sizeof *s->inst))) return false;
		memcpy(s->inst, inst, (size_t)ninst * sizeof *s->inst);
		s->ninst = ninst;
	}
	if (max > 0 && !(s->app = calloc((size_t)max, sizeof *s->app))) goto fail;
	for (t = 0; t < STM_TABS; t++)
		if (max > 0 && !(s->tab[t] = calloc((size_t)max, sizeof *s->tab[t]))) goto fail;
	for (i = 0; cat && i < cat->napps; i++) {
		const appcat_app *rec = &cat->apps[i];
		/* Installed entries still get their separate row below. */
		if (!appfirst_offers(first, rec, level, has, nhas)) continue;
		app_fill(&s->app[n], rec, on_card(s, rec->id));
		for (t = 0; t < 3; t++)
			if (!strcmp(rec->kind, KIND[t]))
				s->tab[t][s->ntab[t]++] = n;
		n++;
	}
	s->napp = n;
	/* The card's apps in the shelf's order: each the list's record's row,
	 * or a row of its own where the list has none */
	for (i = 0; i < s->ninst; i++) {
		int at = stm_set_find(s, s->inst[i].id);

		if (at < 0) {
			at = s->napp;
			app_fill(&s->app[s->napp++], NULL, &s->inst[i]);
		}
		s->tab[STM_TAB_INSTALLED][s->ntab[STM_TAB_INSTALLED]++] = at;
	}
	return true;
fail:
	stm_set_free(s);
	return false;
}

/* ---- the button ----------------------------------------------------------------- */

static stm_act act_of(const stm_app *a)
{
	switch (a->kind) {
	case STM_GET:     return STM_ACT_GET;
	case STM_UPDATE:  return STM_ACT_UPDATE;
	case STM_OPEN:    return STM_ACT_OPEN;
	case STM_STOPPED: return a->safe ? STM_ACT_UPDATE : STM_ACT_NONE;
	default:          return STM_ACT_NONE;
	}
}

void stm_stage_of(const stm_app *a, const stm_status *st, bool alive, bool waits, stm_stage *out)
{
	bool about = st && a && st->id[0] && !strcmp(st->id, a->id) &&
	             (st->cmd == STM_CMD_INSTALL || st->cmd == STM_CMD_UPDATE);

	memset(out, 0, sizeof *out);
	out->act = a ? act_of(a) : STM_ACT_NONE;
	if (a && !a->rec) return;
	if (!about) {
		/* Held to go on, and the status is another command's by now (the
		 * list was looked at meanwhile): it still waits */
		if (waits && out->act != STM_ACT_OPEN) out->act = STM_ACT_PAUSED;
		return;
	}
	out->done = st->done;
	out->total = st->total;
	if (st->total > 0) {
		out->frac = st->done >= st->total ? 1.0f : (float)((double)st->done / (double)st->total);
		out->percent = (int)(out->frac * 100.0f);
	}
	switch (st->state) {
	case STM_ST_DOWNLOADING:
		/* A copy that is gone left this word behind: what came is kept,
		 * and it goes on when asked again */
		out->act = alive ? STM_ACT_BUSY : waits ? STM_ACT_PAUSED : out->act;
		break;
	case STM_ST_VERIFYING:
		if (alive) { out->act = STM_ACT_CHECK; out->frac = 1.0f; out->percent = 100; }
		break;
	case STM_ST_INSTALLING:
		if (alive) { out->act = STM_ACT_INSTALL; out->frac = 1.0f; out->percent = 100; }
		break;
	case STM_ST_OFFLINE:
	case STM_ST_PAUSED:
		if (waits) out->act = STM_ACT_PAUSED;
		break;
	case STM_ST_DONE:
		out->installed_now = true;
		break;
	case STM_ST_ASKS:
		out->asks = true;
		out->more = st->more;
		break;
	case STM_ST_SPACE:
		out->said = STM_SAID_SPACE;
		out->need = st->need;
		break;
	case STM_ST_REFUSED:
		out->said = STM_SAID_REFUSED;
		break;
	case STM_ST_NEEDS_SYSTEM:
		out->said = STM_SAID_NEEDS_SYSTEM;
		break;
	case STM_ST_STOPPED:
		out->said = STM_SAID_STOPPED;
		break;
	case STM_ST_FAILED:
	case STM_ST_NOLIST:
	case STM_ST_NONE_YET:
	case STM_ST_UNKNOWN:
	case STM_ST_RUNNING:
		out->said = STM_SAID_FAILED;
		break;
	default:
		break;
	}
	/* While it works or waits, the last try's end is history */
	if (out->act >= STM_ACT_BUSY) out->said = STM_SAID_NONE;
}

stm_row stm_row_of(const stm_app *a, const stm_stage *g, bool on_installed)
{
	if (g->act >= STM_ACT_BUSY) return STM_ROW_PERCENT;
	if (a->kind == STM_STOPPED) return STM_ROW_STOPPED;
	if (a->kind == STM_UPDATE) return STM_ROW_UPDATE;
	return a->inst && !on_installed ? STM_ROW_TICK : STM_ROW_NONE;
}

/* ---- what it asks for ------------------------------------------------------------- */

static unsigned what_bit(const char *what)
{
	return !strcmp(what, "rumble") ? ZYAPP_RUMBLE : !strcmp(what, "lights") ? ZYAPP_LIGHTS
	     : !strcmp(what, "internet") ? ZYAPP_INTERNET : !strcmp(what, "card") ? ZYAPP_CARD : 0;
}

int stm_asks(const stm_app *a, stm_ask out[STM_ASKS])
{
	const app_item *it = a->inst;
	bool from_list = a->rec && !a->from_card;
	/* What waits adds something only over a version whose words are known */
	bool over = from_list && it && it->known && (a->kind == STM_UPDATE || a->kind == STM_STOPPED);
	unsigned had = 0;
	int n = 0, i;

	for (i = 0; it && i < it->nasks; i++) had |= what_bit(it->asks[i].what);
	if (from_list) {
		for (i = 0; i < a->rec->nasks && n < STM_ASKS - 1; i++) {
			unsigned bit = what_bit(a->rec->asks[i].what);

			if (!bit) continue;
			out[n++] = (stm_ask){ bit, a->rec->asks[i].reason, NULL, over && !(had & bit) };
		}
		/* A card folder of another name is a new one */
		if (a->rec->folder[0])
			out[n++] = (stm_ask){ ZYAPP_FOLDER, "", a->rec->folder, over && strcmp(it->folder, a->rec->folder) != 0 };
	} else if (it) {
		for (i = 0; i < it->nasks && n < STM_ASKS - 1; i++) {
			unsigned bit = what_bit(it->asks[i].what);

			if (bit) out[n++] = (stm_ask){ bit, it->asks[i].reason, NULL, false };
		}
		if (it->folder[0]) out[n++] = (stm_ask){ ZYAPP_FOLDER, "", it->folder, false };
	}
	return n;
}

unsigned stm_ask_bits(const stm_ask *asks, int n)
{
	unsigned bits = 0;

	for (int i = 0; i < n; i++) bits |= asks[i].bit;
	return bits;
}

int stm_asks_only(const stm_ask *asks, int n, unsigned only, stm_ask out[STM_ASKS])
{
	int k = 0;

	for (int i = 0; i < n && k < STM_ASKS; i++)
		if (!only || (asks[i].bit & only)) out[k++] = asks[i];
	return k;
}

/* ---- a yes ----------------------------------------------------------------------------- */

void stm_consent_none(const appcat_app *rec, stm_consent *c)
{
	memset(c, 0, sizeof *c);
	if (!rec) return;
	c->build = rec->build;
	snprintf(c->digest, sizeof c->digest, "%s", rec->sha256);
	snprintf(c->folder, sizeof c->folder, "%s", rec->folder);
}

bool stm_consent_holds(const stm_consent *c, const appcat_app *rec)
{
	return c && rec && c->build > 0 && rec->build == c->build && !strcmp(rec->folder, c->folder) &&
	       !strcmp(c->digest, rec->sha256);
}

bool stm_question_of(const stm_app *a, unsigned more, long build, stm_question *q)
{
	stm_ask all[STM_ASKS];
	const char *card_folder = NULL;
	int n, i;

	memset(q, 0, sizeof *q);
	if (!a || !a->rec || a->from_card) return false;
	if (build && build != a->rec->build) return false;
	n = stm_asks(a, all);
	for (i = 0; i < n; i++)
		if (all[i].bit == ZYAPP_CARD && (!more || (more & ZYAPP_CARD))) q->card = true;
	for (i = 0; i < n; i++) {
		stm_qrow *r;

		if (more && !(all[i].bit & more)) continue;
		q->consent.words |= all[i].bit;
		/* The folder is inside the card: The whole card's row is asked
		 * once for both, and carries the folder's name */
		if (all[i].bit == ZYAPP_FOLDER && q->card) {
			card_folder = all[i].folder;
			continue;
		}
		r = &q->row[q->n++];
		r->bit = all[i].bit;
		snprintf(r->folder, sizeof r->folder, "%s", all[i].folder ? all[i].folder : "");
		snprintf(r->reason, sizeof r->reason, "%s", all[i].reason ? all[i].reason : "");
	}
	for (i = 0; card_folder && i < q->n; i++)
		if (q->row[i].bit == ZYAPP_CARD) snprintf(q->row[i].folder, sizeof q->row[i].folder, "%s", card_folder);
	/* What is granted is what is shown. A status that names a thing with
	 * no row here was not answered from this record. */
	if (more && q->consent.words != more) {
		memset(q, 0, sizeof *q);
		return false;
	}
	snprintf(q->name, sizeof q->name, "%s", a->rec->name);
	snprintf(q->version, sizeof q->version, "%s", a->rec->version);
	snprintf(q->had, sizeof q->had, "%s", a->inst ? a->inst->version : "");
	q->consent.build = a->rec->build;
	snprintf(q->consent.digest, sizeof q->consent.digest, "%s", a->rec->sha256);
	snprintf(q->consent.folder, sizeof q->consent.folder, "%s", a->rec->folder);
	return true;
}

/* ---- a download that stopped --------------------------------------------------------- */

#define RESUME_FIRST_MS (2u * 60 * 1000)
#define RESUME_MOST_MS  (32u * 60 * 1000)

bool stm_resume_due(stm_resume *r, bool net, bool metered, unsigned now_ms)
{
	bool came = net && !r->net_was;

	r->net_was = net;
	if (!net || metered) return false;
	if (came || !r->tried_at) {
		/* The network came, or this is the wait's first look with one:
		 * at once, and the waits after it start over */
		r->tried_at = now_ms ? now_ms : 1;
		r->backoff = RESUME_FIRST_MS;
		return true;
	}
	if (now_ms - r->tried_at < r->backoff) return false;
	r->tried_at = now_ms ? now_ms : 1;
	if (r->backoff < RESUME_MOST_MS) r->backoff *= 2;
	return true;
}

/* ---- updates by themselves ----------------------------------------------------------- */

#define AUTO_APART_S (5 * 60)
#define AUTO_DAY_S   (24L * 60 * 60)

bool stm_auto_due(stm_auto *a, bool net, bool metered, long long now_s)
{
	bool came = net && !a->net_was, due;

	a->net_was = net;
	if (!net || metered) return false;
	/* A clock set back since: no network time yet at the last start */
	if (a->started > now_s) a->started = 0;
	/* A job can start before the worker's day expires and do no fetch.
	 * Keep the response clock through such jobs. An unstamped failure
	 * after expiry still waits a day unless the network or store intervenes. */
	long long daily = a->started;
	if (a->refreshed > 0 && a->refreshed <= now_s &&
	    (a->started <= a->refreshed || a->started - a->refreshed < AUTO_DAY_S))
		daily = a->refreshed;
	due = !a->started || (now_s - a->started >= AUTO_APART_S &&
	      (came || a->due || now_s - daily >= AUTO_DAY_S));
	if (!due) return false;
	a->due = false;
	a->started = now_s;
	return true;
}

long long stm_auto_ended(stm_auto *a, bool offline)
{
	if (!offline) a->reached = a->started;
	return a->reached;
}

void stm_again_start(stm_again *a, unsigned long long lease)
{
	a->missed = a->down = false;
	a->lease = lease;
}

void stm_again_end(stm_again *a, bool offline)
{
	a->missed = offline;
}

bool stm_again_due(stm_again *a, bool net, unsigned long long lease)
{
	if (!a->missed) return false;
	if (!net || !lease) {
		a->down = a->down || !net;
		return false;
	}
	if (!a->down && lease == a->lease) return false;
	a->missed = a->down = false;
	return true;
}
