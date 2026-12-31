/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's rules that need no file and no library (store/store.h): what
 * the player's words cover, whether a pack's manifest is the list's record,
 * what an update adds, an installed app's line in state.txt, and the two
 * names the engine makes from a word someone else chose. Here and not in
 * main.c so that a computer checks each one by itself (tools/zystore-check.c). */
#include <stdio.h>
#include <string.h>

#include "store.h"

unsigned store_words(const char *words)
{
	unsigned bits = 0;
	const char *s = words;

	while (s && *s) {
		const char *e;
		bool letters = true;

		while (*s == ' ') s++;
		for (e = s; *e && *e != ' '; e++)
			if (*e < 'a' || *e > 'z') letters = false;
		/* One word is one line of an allowed file, read by its reader;
		 * what is not letters alone is no word of any level */
		if (e > s && letters) bits |= zyapp_allowed(s, (size_t)(e - s));
		s = e;
	}
	return bits;
}

unsigned store_record_asks(const appcat_app *rec)
{
	unsigned bits = 0;
	int i;

	if (!rec) return 0;
	for (i = 0; i < rec->nasks && i < ZYPACK_ASKS; i++)
		bits |= zyapp_allowed(rec->asks[i].what, strlen(rec->asks[i].what));
	if (rec->folder && rec->folder[0]) bits |= ZYAPP_FOLDER;
	return bits;
}

unsigned store_manifest_asks(const zypack_manifest *m)
{
	unsigned bits = 0;
	int i;

	if (!m) return 0;
	for (i = 0; i < m->nasks && i < ZYPACK_ASKS; i++)
		bits |= zyapp_allowed(m->asks[i].what, strlen(m->asks[i].what));
	if (m->folder[0]) bits |= ZYAPP_FOLDER;
	return bits;
}

static bool no(char *why, size_t n, const char *what, const char *list, const char *pack)
{
	if (why && n) snprintf(why, n, "the pack's %s is not the list's: \"%s\" in the list, \"%s\" in the pack", what, list, pack);
	return false;
}

bool store_match(const appcat_app *rec, const zypack_manifest *m, char *why, size_t why_len)
{
	char a[24], b[24];
	int i, j;

	if (why && why_len) why[0] = '\0';
	if (!rec || !m) return no(why, why_len, "manifest", "", "");
	if (strcmp(rec->id, m->id)) return no(why, why_len, "id", rec->id, m->id);
	if (rec->build != m->build) {
		snprintf(a, sizeof a, "%ld", rec->build);
		snprintf(b, sizeof b, "%ld", m->build);
		return no(why, why_len, "build", a, b);
	}
	if (rec->api != m->api) {
		snprintf(a, sizeof a, "%d", rec->api);
		snprintf(b, sizeof b, "%d", m->api);
		return no(why, why_len, "API level", a, b);
	}
	if (strcmp(rec->runtime, m->runtime)) return no(why, why_len, "runtime", rec->runtime, m->runtime);
	if (strcmp(rec->folder, m->folder)) return no(why, why_len, "card folder", rec->folder, m->folder);
	/* Neither parser permits duplicate needs. Compare sets, not their order. */
	if (rec->nneeds != m->nneeds) {
		snprintf(a, sizeof a, "%d", rec->nneeds);
		snprintf(b, sizeof b, "%d", m->nneeds);
		return no(why, why_len, "number of device requirements", a, b);
	}
	for (i = 0; i < rec->nneeds; i++) {
		for (j = 0; j < m->nneeds; j++)
			if (!strcmp(rec->needs[i], m->needs[j])) break;
		if (j == m->nneeds) return no(why, why_len, "device requirement", rec->needs[i], "missing");
	}
	/* What it asks for: the same things, each for the same reason, in any
	 * order. Neither has one twice (src/zypack.h, src/appcat.h), so the
	 * same count and every one of the list's found is the same set. */
	if (rec->nasks != m->nasks) {
		snprintf(a, sizeof a, "%d things", rec->nasks);
		snprintf(b, sizeof b, "%d things", m->nasks);
		return no(why, why_len, "asks", a, b);
	}
	for (i = 0; i < rec->nasks; i++) {
		for (j = 0; j < m->nasks; j++)
			if (!strcmp(rec->asks[i].what, m->asks[j].what)) break;
		if (j >= m->nasks) return no(why, why_len, "asks", rec->asks[i].what, "nothing of the kind");
		if (strcmp(rec->asks[i].reason, m->asks[j].reason))
			return no(why, why_len, "reason for what it asks", rec->asks[i].reason, m->asks[j].reason);
	}
	return true;
}

unsigned store_more(const zypack_manifest *on_card, unsigned allowed, const appcat_app *rec)
{
	zypack_manifest update;
	char more[ZYPACK_MORE_MAX];
	int i;

	if (!on_card || !rec) return 0;
	/* The record as the manifest its pack will have, for the one function
	 * that says what an update adds */
	memset(&update, 0, sizeof update);
	for (i = 0; i < rec->nasks && i < ZYPACK_ASKS; i++)
		snprintf(update.asks[i].what, sizeof update.asks[i].what, "%s", rec->asks[i].what);
	update.nasks = i;
	snprintf(update.folder, sizeof update.folder, "%s", rec->folder);
	zypack_asks_more(on_card, &update, more, sizeof more);
	return store_words(more) | (store_record_asks(rec) & ~allowed);
}

bool store_starts(const appcat_app *rec, int level)
{
	static const char *const has[] = { "stick" };
	const char *stick = getenv("ZYPEROS_STORE_STICK");

	return appfirst_offers(getenv("ZYPEROS_APPS_FIRST"), rec, level, has, stick && !strcmp(stick, "1"));
}

void store_state_line(const appcat *cat, int level, const char *id, long build, bool from_card,
                      char *out, size_t out_len)
{
	const appcat_app *rec;
	const char *reason;

	if (!out || !out_len) return;
	out[0] = '\0';
	if (!cat || !zypack_id_ok(id)) return;
	if (appcat_stopped(cat, id, build, &reason)) {
		snprintf(out, out_len, "%s stopped %s\n", id, reason);
		return;
	}
	if (from_card) return;
	rec = appcat_update_for(cat, id, build);
	if (rec && store_starts(rec, level)) {
		snprintf(out, out_len, "%s update %s\n", id, rec->version);
		return;
	}
	if (!appcat_find(cat, id) || appcat_left(cat, id)) snprintf(out, out_len, "%s left\n", id);
}

bool store_partial_name(const char *id, long build, const char *ext, char *out, size_t out_len)
{
	int n;

	if (out && out_len) out[0] = '\0';
	if (!out || !zypack_id_ok(id) || build < 1 || build > ZYPACK_BUILD_MAX || !ext) return false;
	n = snprintf(out, out_len, "%s-%ld%s", id, build, ext);
	if (n > 0 && (size_t)n < out_len) return true;
	out[0] = '\0';
	return false;
}

bool store_partial_of(const char *name, const char *id)
{
	size_t n = id ? strlen(id) : 0, digits = 0;
	const char *s;

	if (!name || !n || strncmp(name, id, n) || name[n] != '-') return false;
	for (s = name + n + 1; *s >= '0' && *s <= '9'; s++) digits++;
	return digits > 0 && (!strcmp(s, ".zyper") || !strcmp(s, ".d"));
}

bool store_card_folder(const char *card, const char *folder, char *out, size_t out_len)
{
	int n;

	if (out && out_len) out[0] = '\0';
	if (!out || !card || card[0] != '/' || !zypack_folder_ok(folder)) return false;
	n = snprintf(out, out_len, "%s/%s", card, folder);
	if (n > 0 && (size_t)n < out_len) return true;
	out[0] = '\0';
	return false;
}
