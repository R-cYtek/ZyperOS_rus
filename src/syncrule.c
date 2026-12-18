/* SPDX-License-Identifier: GPL-3.0-only */
/* When Sync's engine runs, and what is said about it (src/syncrule.h) */
#include <stdio.h>
#include <string.h>

#include "i18n.h"
#include "syncrule.h"

sync_run syncrule_run(const sync_facts *f)
{
	if (!f->engine) return SR_NO_ENGINE;
	if (!f->on) return SR_OFF;
	if (f->in_game) return SR_GAME;
	if (!f->network) return f->radio ? SR_NO_NETWORK : SR_NEEDS_WIFI;
	if (!f->charging && f->battery >= 0 && f->battery < SYNCRULE_MIN_BATTERY) return SR_WAIT_BATTERY;
	if (f->hot) return SR_WAIT_HEAT;
	return SR_RUN;
}

bool syncrule_runs(sync_run r)
{
	return r == SR_RUN;
}

const char *syncrule_run_name(sync_run r)
{
	switch (r) {
	case SR_OFF:          return "off";
	case SR_NO_ENGINE:    return "no engine";
	case SR_NEEDS_WIFI:   return "needs Wi-Fi";
	case SR_NO_NETWORK:   return "no network";
	case SR_WAIT_BATTERY: return "waiting, battery";
	case SR_WAIT_HEAT:    return "waiting, heat";
	case SR_GAME:         return "a game";
	case SR_RUN:          return "running";
	}
	return "?";
}

/* ---- the events' model ------------------------------------------------- */

void syncstat_init(syncstat *s, long long last_done)
{
	memset(s, 0, sizeof *s);
	s->last_done = last_done;
}

static int peer_at(syncstat *s, const char *id, bool add)
{
	int i;

	for (i = 0; i < s->np; i++)
		if (!strcmp(s->peer[i].id, id)) return i;
	if (!add || s->np >= SYNCSTAT_PEERS) return -1;
	snprintf(s->peer[s->np].id, sizeof s->peer[s->np].id, "%s", id);
	s->peer[s->np].connected = false;
	return s->np++;
}

static int folder_at(syncstat *s, const char *folder, bool add)
{
	int i;

	for (i = 0; i < s->nf; i++)
		if (!strcmp(s->f[i].folder, folder)) return i;
	if (!add || s->nf >= SYNCSTAT_FOLDERS) return -1;
	memset(&s->f[s->nf], 0, sizeof s->f[s->nf]);
	snprintf(s->f[s->nf].folder, sizeof s->f[s->nf].folder, "%s", folder);
	return s->nf++;
}

static bool all_done(const syncstat *s)
{
	int i, k;

	for (i = 0; i < s->nf; i++) {
		if (s->f[i].need > 0) return false;
		for (k = 0; k < s->np; k++)
			if (s->f[i].remote_need[k] > 0) return false;
	}
	return true;
}

bool syncstat_moving(const syncstat *s)
{
	int i, k;
	bool any = false;

	for (k = 0; k < s->np; k++) any |= s->peer[k].connected;
	if (!any) return false;
	for (i = 0; i < s->nf; i++) {
		if (s->f[i].need > 0 && s->f[i].syncing) return true;
		for (k = 0; k < s->np; k++)
			if (s->peer[k].connected && s->f[i].remote_need[k] > 0) return true;
	}
	return false;
}

int syncstat_pct(const syncstat *s)
{
	long long need = 0, global = 0;
	int i, k;

	if (!syncstat_moving(s)) return -1;
	for (i = 0; i < s->nf; i++) {
		if (s->f[i].need > 0) { need += s->f[i].need; global += s->f[i].global; }
		for (k = 0; k < s->np; k++)
			if (s->peer[k].connected && s->f[i].remote_need[k] > 0) {
				need += s->f[i].remote_need[k];
				global += s->f[i].remote_global[k];
			}
	}
	if (global <= 0 || need >= global) return 0;
	return (int)((global - need) * 100 / global);
}

/* After every fact: what moved has finished (the cut is over, the time is
 * kept), or something moves (the next finish is a new time) */
static void settle(syncstat *s, long long now)
{
	bool moving = syncstat_moving(s);

	/* Nothing told since the engine stopped: what was forgotten then is
	 * not a finish */
	if (!s->untold && all_done(s)) {
		if (s->moving_before || s->cut) s->last_done = now;
		s->cut = false;
	}
	/* Something left to move: not up to date until a check finds it so */
	if (!all_done(s)) s->up = false;
	s->moving_before = moving;
}

void syncstat_peer_set(syncstat *s, const char *id, bool connected, long long now)
{
	int k = peer_at(s, id, true), i;

	if (k < 0) return;
	/* Lost while it still needed something of this one's, or while this
	 * one was pulling: cut short */
	if (!connected && s->peer[k].connected) {
		for (i = 0; i < s->nf; i++)
			if (s->f[i].remote_need[k] > 0 || (s->f[i].need > 0 && s->f[i].syncing)) s->cut = true;
		/* a device gone: not every one reached until a check says so */
		s->up = false;
	}
	s->peer[k].connected = connected;
	settle(s, now);
}

void syncstat_remote(syncstat *s, const char *folder, const char *id, long long need, long long global,
                     bool listed, long long now)
{
	int i = folder_at(s, folder, true), k = peer_at(s, id, true);

	if (i < 0 || k < 0) return;
	s->untold = false;
	s->f[i].remote_need[k] = listed && need > 0 ? need : 0;
	s->f[i].remote_global[k] = global > 0 ? global : 0;
	settle(s, now);
}

void syncstat_local(syncstat *s, const char *folder, long long need, long long global, long long now)
{
	int i = folder_at(s, folder, true);

	if (i < 0) return;
	s->untold = false;
	s->f[i].need = need > 0 ? need : 0;
	s->f[i].global = global > 0 ? global : 0;
	settle(s, now);
}

void syncstat_state(syncstat *s, const char *folder, bool syncing, long long now)
{
	int i = folder_at(s, folder, true);

	if (i < 0) return;
	s->f[i].syncing = syncing;
	settle(s, now);
}

void syncstat_halt(syncstat *s, long long now)
{
	int i, k;

	(void)now;
	if (syncstat_moving(s)) s->cut = true;
	for (k = 0; k < s->np; k++) s->peer[k].connected = false;
	/* What moved is not known while the engine is stopped: forgotten, so
	 * nothing of it is said as moving when it goes on before Syncthing
	 * says it again. Not settled: a cut stays a cut until what moved is
	 * done. */
	for (i = 0; i < s->nf; i++) {
		s->f[i].syncing = false;
		for (k = 0; k < SYNCSTAT_PEERS; k++) s->f[i].remote_need[k] = s->f[i].remote_global[k] = 0;
	}
	s->moving_before = false;
	s->untold = true;
	/* Stopped: nothing is reached, and nothing is known up to date (a game
	 * just wrote its save) until a check after it goes on */
	s->up = false;
}

void syncstat_drop_folder(syncstat *s, const char *folder)
{
	int i = folder_at(s, folder, false);

	if (i < 0) return;
	memmove(&s->f[i], &s->f[i + 1], (size_t)(s->nf - i - 1) * sizeof s->f[0]);
	s->nf--;
}

void syncstat_check(syncstat *s, const syncstat_dev *d, int n, bool here_done, long long now)
{
	int i, reached = 0, matched = 0, away = -1;

	for (i = 0; i < n; i++) {
		if (d[i].reached) reached++;
		if (d[i].reached && d[i].matched) matched++;
		/* the one not reached that was seen longest ago */
		if (!d[i].reached && d[i].seen > 0 && (away < 0 || d[i].seen < d[away].seen)) away = i;
	}
	/* What every device it reached has, and nothing here: synced now, a
	 * sync cut short or forgotten as the engine stopped finished by
	 * Syncthing's own word */
	if (reached && matched == reached && here_done) {
		s->last_done = now;
		s->cut = s->untold = false;
	}
	s->up = n > 0 && matched == n && here_done;
	if (s->up) s->up_at = now;
	if (away >= 0) {
		snprintf(s->away, sizeof s->away, "%s", d[away].name ? d[away].name : "");
		s->away_seen = d[away].seen;
	} else {
		s->away[0] = '\0';
		s->away_seen = 0;
	}
}

sync_mark syncstat_mark(const syncstat *s, sync_run r, int *pct)
{
	if (pct) *pct = -1;
	/* Never in a game: its top bar shows nothing of it */
	if (r == SR_GAME || r == SR_OFF || r == SR_NO_ENGINE) return SYNCMARK_NONE;
	if (r == SR_RUN && syncstat_moving(s)) {
		if (pct) *pct = syncstat_pct(s);
		return SYNCMARK_RING;
	}
	return s->cut ? SYNCMARK_WARN : SYNCMARK_NONE;
}

void syncstat_value(const syncstat *s, sync_run r, long long now, long long ran_s, char *out, size_t n)
{
	long long ago;

	switch (r) {
	case SR_OFF: case SR_NO_ENGINE:
		snprintf(out, n, "%s", T(S_MENU_OFF_TITLE));
		return;
	case SR_NEEDS_WIFI: case SR_NO_NETWORK:
		snprintf(out, n, "%s", T(S_MENU_NEEDS_WIFI));
		return;
	case SR_WAIT_BATTERY:
		snprintf(out, n, "%s", T(S_SYNC_VALUE_BATTERY));
		return;
	case SR_WAIT_HEAT:
		snprintf(out, n, "%s", T(S_SYNC_VALUE_HOT));
		return;
	case SR_GAME: case SR_RUN:
		break;
	}
	if (r == SR_RUN && syncstat_moving(s)) {
		snprintf(out, n, T(S_SYNC_VALUE_SYNCING), syncstat_pct(s));
		return;
	}
	if (s->cut) {
		snprintf(out, n, "%s", T(S_SYNC_VALUE_NOT_FINISHED));
		return;
	}
	/* Every paired device as this one at the last check */
	if (s->up) {
		snprintf(out, n, "%s", T(S_SYNC_UP_TO_DATE));
		return;
	}
	/* One not reached for long, while the engine had that long to reach
	 * it: by its name alone, as MENU's row has room for little more than
	 * the name beside "Synchronisierung"; Devices says when it was seen */
	ago = now - s->away_seen;
	if (r == SR_RUN && s->away[0] && s->away_seen > 0 && ran_s >= SYNCSTAT_AWAY_S && ago >= SYNCSTAT_AWAY_S) {
		snprintf(out, n, T(S_SYNC_VALUE_AWAY), s->away);
		return;
	}
	if (s->last_done <= 0) {
		snprintf(out, n, "%s", T(S_SYNC_VALUE_NEVER));
		return;
	}
	ago = now - s->last_done;
	if (ago < 60)            snprintf(out, n, "%s", T(S_SYNC_VALUE_NOW));
	else if (ago < 3600)     snprintf(out, n, T(S_SYNC_VALUE_MIN), (int)(ago / 60));
	else if (ago < 86400)    snprintf(out, n, T(S_SYNC_VALUE_HOURS), (int)(ago / 3600));
	else                     snprintf(out, n, T(S_SYNC_VALUE_DAYS), (int)(ago / 86400));
}

void syncstat_seen(long long seen, long long now, char *out, size_t n)
{
	long long ago = now - seen;

	if (ago < 60)         snprintf(out, n, "%s", T(S_SYNC_SEEN_NOW));
	else if (ago < 3600)  snprintf(out, n, T(S_SYNC_SEEN_MIN), (int)(ago / 60));
	else if (ago < 86400) snprintf(out, n, T(S_SYNC_SEEN_HOURS), (int)(ago / 3600));
	else                  snprintf(out, n, T(S_SYNC_SEEN_DAYS), (int)(ago / 86400));
}
