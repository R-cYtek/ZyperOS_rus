/* SPDX-License-Identifier: GPL-3.0-only */
/* An installed app, started: where it is, what it was allowed and its box's
 * command line (src/zyapp.h says why) */
#include "zyapp.h"
#include "cardown.h"

#include <stdio.h>
#include <string.h>

static const struct { const char *word; unsigned bit; } WORDS[] = {
	{ "rumble", ZYAPP_RUMBLE }, { "lights", ZYAPP_LIGHTS },
	{ "internet", ZYAPP_INTERNET }, { "card", ZYAPP_CARD }, { "folder", ZYAPP_FOLDER },
};
#define NWORDS (sizeof WORDS / sizeof WORDS[0])

unsigned zyapp_allowed(const char *text, size_t len)
{
	unsigned allowed = 0;
	size_t at = 0;

	while (text && at < len) {
		size_t from = at, to, k;

		while (at < len && text[at] != '\n') at++;
		to = at;
		if (at < len) at++;
		while (from < to && (text[from] == ' ' || text[from] == '\t')) from++;
		while (to > from && (text[to - 1] == ' ' || text[to - 1] == '\t' || text[to - 1] == '\r')) to--;
		for (k = 0; k < NWORDS; k++)
			if (strlen(WORDS[k].word) == to - from && !memcmp(WORDS[k].word, text + from, to - from))
				allowed |= WORDS[k].bit;
	}
	return allowed;
}

void zyapp_allowed_words(unsigned allowed, char *out, size_t out_len)
{
	size_t k, n = 0;

	if (!out || !out_len) return;
	out[0] = '\0';
	for (k = 0; k < NWORDS; k++) {
		size_t w = strlen(WORDS[k].word);

		if (!(allowed & WORDS[k].bit) || n + (n ? 1 : 0) + w >= out_len) continue;
		if (n) out[n++] = ' ';
		memcpy(out + n, WORDS[k].word, w + 1);
		n += w;
	}
}

const char *zyapp_bad_text(enum zyapp_bad bad)
{
	switch (bad) {
	case ZYAPP_OK: return "nothing wrong";
	case ZYAPP_BAD_ID: return "not an app's id";
	case ZYAPP_BAD_DIR: return "a folder not named from /";
	case ZYAPP_BAD_LONG: return "a path too long";
	case ZYAPP_BAD_OTHER: return "the pack is another app's";
	case ZYAPP_BAD_RUNTIME: return "a runtime this system does not start yet";
	case ZYAPP_BAD_API: return "it needs a later ZyperOS";
	case ZYAPP_BAD_EXEC: return "a program that is not inside the pack";
	case ZYAPP_BAD_FOLDER: return "a card folder an app may not name";
	}
	return "something wrong";
}

/* a/b into out, whole or not at all */
static bool join(char out[ZYAPP_PATH], const char *a, const char *b)
{
	int n = snprintf(out, ZYAPP_PATH, "%s/%s", a, b);

	return n > 0 && n < ZYAPP_PATH;
}

enum zyapp_bad zyapp_where(const char *apps_dir, const char *id, struct zyapp_where *w)
{
	memset(w, 0, sizeof *w);
	if (!zypack_id_ok(id)) return ZYAPP_BAD_ID;
	if (!apps_dir || apps_dir[0] != '/') return ZYAPP_BAD_DIR;
	if (!join(w->dir, apps_dir, id) || !join(w->pack, w->dir, ZYAPP_PACK) ||
	    !join(w->allowed, w->dir, ZYAPP_ALLOWED) || !join(w->data, w->dir, ZYAPP_DATA) ||
	    !join(w->cache, w->dir, ZYAPP_CACHE) || !join(w->folders, w->dir, ZYAPP_FOLDERS)) {
		memset(w, 0, sizeof *w);
		return ZYAPP_BAD_LONG;
	}
	return ZYAPP_OK;
}

/* ---- What the launcher says of the system ---- */

static const char *const ENV_NAME[ZYAPP_ENV_KEYS] = {
	[ZYAPP_ENV_FACTS] = "ZY_FACTS", [ZYAPP_ENV_THEME] = "ZY_THEME", [ZYAPP_ENV_TONE] = "ZY_TONE",
	[ZYAPP_ENV_ACCENT] = "ZY_ACCENT", [ZYAPP_ENV_LANG] = "ZY_LANG", [ZYAPP_ENV_SOUNDS] = "ZY_SOUNDS",
	[ZYAPP_ENV_SOUND_LEVEL] = "ZY_SOUND_LEVEL", [ZYAPP_ENV_CLOCK] = "ZY_CLOCK",
	[ZYAPP_ENV_ZONE] = "TZ",
	[ZYAPP_ENV_RUMBLE_LEVEL] = "ZY_RUMBLE_LEVEL", [ZYAPP_ENV_BATTERY_ICON] = "ZY_BATTERY_ICON",
};

const char *zyapp_env_name(int key)
{
	return key >= 0 && key < ZYAPP_ENV_KEYS ? ENV_NAME[key] : "";
}

static bool lower(char c) { return c >= 'a' && c <= 'z'; }
static bool upper(char c) { return c >= 'A' && c <= 'Z'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }

/* 1 to most lower case letters */
static bool word_ok(const char *v, size_t n, size_t most)
{
	size_t i;

	if (n < 1 || n > most) return false;
	for (i = 0; i < n; i++)
		if (!lower(v[i])) return false;
	return true;
}

/* 1 to most letters, digits and dashes */
static bool name_ok(const char *v, size_t n, size_t most)
{
	size_t i;

	if (n < 1 || n > most) return false;
	for (i = 0; i < n; i++)
		if (!lower(v[i]) && !upper(v[i]) && !digit(v[i]) && v[i] != '-') return false;
	return true;
}

/* A zone's name (src/clock.h's clock_zone_name_ok): never a path out of the
 * zone files, nor one of TZ's other forms (":file", "<-03>3") */
static bool zone_ok(const char *v, size_t n)
{
	bool   start = true;
	size_t i;

	if (n < 1 || n > 63) return false;
	for (i = 0; i < n; i++) {
		const bool letter = lower(v[i]) || upper(v[i]);

		if (start ? !letter : !letter && !digit(v[i]) && v[i] != '_' && v[i] != '+' && v[i] != '-' && v[i] != '/')
			return false;
		start = v[i] == '/';
	}
	return !start;
}

/* 0 to 100, digits alone, no 0 before another digit */
static bool percent_ok(const char *v, size_t n)
{
	if (n < 1 || n > 3 || (n > 1 && v[0] == '0')) return false;
	if (!digit(v[0]) || (n > 1 && !digit(v[1])) || (n > 2 && !digit(v[2]))) return false;
	return n < 3 || (v[0] == '1' && v[1] == '0' && v[2] == '0');
}

/* A path under the system image's own folder: plain characters, each part
 * a name, none of them ".." or "." */
static bool system_path_ok(const char *v, size_t n)
{
	const size_t root = strlen(ZYAPP_SYSTEM);
	size_t i, part = root;

	if (n <= root || n >= ZYAPP_ENV_VALUE || memcmp(v, ZYAPP_SYSTEM, root) != 0) return false;
	for (i = root; i <= n; i++) {
		char c = i < n ? v[i] : '/';

		if (c == '/') {
			size_t len = i - part;

			/* The end may have no part after its last slash */
			if (len == 0 && i < n) return false;
			if (len == 1 && v[part] == '.') return false;
			if (len == 2 && v[part] == '.' && v[part + 1] == '.') return false;
			part = i + 1;
		} else if (!lower(c) && !upper(c) && !digit(c) && c != '.' && c != '_' && c != '-') {
			return false;
		}
	}
	return v[n - 1] != '/';
}

static bool env_value_ok(int key, const char *v, size_t n)
{
	switch (key) {
	case ZYAPP_ENV_FACTS:
	case ZYAPP_ENV_SOUNDS:
		return system_path_ok(v, n);
	case ZYAPP_ENV_THEME:
		return (n == 5 && !memcmp(v, "light", 5)) || (n == 4 && !memcmp(v, "dark", 4));
	case ZYAPP_ENV_TONE:
	case ZYAPP_ENV_ACCENT:
	case ZYAPP_ENV_BATTERY_ICON:
		return word_ok(v, n, 16);
	case ZYAPP_ENV_LANG:
		return name_ok(v, n, 23);
	case ZYAPP_ENV_SOUND_LEVEL:
	case ZYAPP_ENV_RUMBLE_LEVEL:
		return percent_ok(v, n);
	case ZYAPP_ENV_ZONE:
		return zone_ok(v, n);
	case ZYAPP_ENV_CLOCK:
		return n == 2 && (!memcmp(v, "12", 2) || !memcmp(v, "24", 2));
	}
	return false;
}

/* The next line of text from *at: its start and length without its line
 * end, which must be LF; false at the end, or at a last line with none */
static bool next_line(const char *text, size_t len, size_t *at, const char **line, size_t *n)
{
	size_t from = *at, to = from;

	if (!text || from >= len) return false;
	while (to < len && text[to] != '\n') to++;
	if (to == len) {
		*at = len;
		return false;
	}
	*at = to + 1;
	*line = text + from;
	*n = to - from;
	return true;
}

void zyapp_env_read(const char *text, size_t len, struct zyapp_env *env)
{
	const char *line;
	size_t at = 0, n, k;
	int key;

	memset(env, 0, sizeof *env);
	if (!text || len > ZYAPP_ENV_MAX) return;
	while (at < len) {
		if (!next_line(text, len, &at, &line, &n)) {
			/* A last line with no end is one cut short */
			env->passed++;
			break;
		}
		for (k = 0; k < n && line[k] != ' '; k++) {}
		if (k == 0 || k + 1 >= n) {
			env->passed++;
			continue;
		}
		if (k == 5 && !memcmp(line, "card2", 5)) {
			if (!env->card2[0] && name_ok(line + 6, n - 6, ZYAPP_SERIAL_MAX)) {
				memcpy(env->card2, line + 6, n - 6);
				env->card2[n - 6] = '\0';
			} else {
				env->passed++;
			}
			continue;
		}
		for (key = 0; key < ZYAPP_ENV_KEYS; key++)
			if (strlen(ENV_NAME[key]) == k && !memcmp(ENV_NAME[key], line, k)) break;
		if (key == ZYAPP_ENV_KEYS || env->value[key][0] || !env_value_ok(key, line + k + 1, n - k - 1)) {
			env->passed++;
			continue;
		}
		memcpy(env->value[key], line + k + 1, n - k - 1);
		env->value[key][n - k - 1] = '\0';
	}
}

/* ---- The second card ---- */

void zyapp_card2_read(const char *text, size_t len, struct zyapp_card2 *c)
{
	const char *line;
	size_t at = 0, n;

	memset(c, 0, sizeof *c);
	while (next_line(text, len, &at, &line, &n)) {
		if (n == 13 && !memcmp(line, "state mounted", 13)) {
			c->mounted = true;
		} else if (n > 7 && !memcmp(line, "serial ", 7)) {
			if (name_ok(line + 7, n - 7, ZYAPP_SERIAL_MAX)) {
				memcpy(c->serial, line + 7, n - 7);
				c->serial[n - 7] = '\0';
			}
		} else if (n > 6 && !memcmp(line, "mount ", 6) && n - 6 < sizeof c->mount && line[6] == '/' &&
		           !memchr(line + 6, '\0', n - 6)) {
			memcpy(c->mount, line + 6, n - 6);
			c->mount[n - 6] = '\0';
		}
	}
}

bool zyapp_card2_on(const struct zyapp_card2 *c, const char *serial)
{
	return c && serial && serial[0] && c->mounted && c->mount[0] == '/' && !strcmp(c->serial, serial);
}

/* ---- The folders the player picked ---- */

bool zyapp_pick_ok(const char *name)
{
	size_t n = name ? strlen(name) : 0;

	if (n < 1 || n > ZYAPP_PICK_MAX || zypack_chars(name, n) < 1) return false;
	if (strchr(name, '/') || strchr(name, '\\')) return false;
	/* The card keeps no name with a space or a dot at its end, and holds
	 * one to be the name without it: "Roms." would be Roms */
	if (name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.') return false;
	/* The player's own by the one table the box's card is layered by
	 * (src/cardown.h): a pick is bound for the app to write, so it is
	 * never a folder the box would hide or keep read only. And none of the
	 * card's other own names (the system's shelves, a name Windows keeps). */
	return cardown_top(name) == CARDOWN_PLAYER && !cardown_ports(name) && !zypack_card_own(name);
}

void zyapp_picks_read(const char *text, size_t len, struct zyapp_picks *p)
{
	char name[ZYAPP_PICK_MAX + 1];
	const char *line;
	size_t at = 0, n;
	int i;

	memset(p, 0, sizeof *p);
	while (p->n < ZYAPP_PICKS && next_line(text, len, &at, &line, &n)) {
		if (n && line[n - 1] == '\r') n--;
		if (n < 1 || n > ZYAPP_PICK_MAX || memchr(line, '\0', n)) continue;
		memcpy(name, line, n);
		name[n] = '\0';
		if (!zyapp_pick_ok(name)) continue;
		for (i = 0; i < p->n && !cardown_same(p->name[i], name); i++) {}
		if (i < p->n) continue;
		memcpy(p->name[p->n++], name, n + 1);
	}
}

bool zyapp_picks_add(const struct zyapp_picks *had, const char *name, char *out, size_t out_len)
{
	const char *keep[ZYAPP_PICKS + 1];
	size_t used = 0;
	int n = 0, i;

	if (out && out_len) out[0] = '\0';
	if (!out || !zyapp_pick_ok(name)) return false;
	for (i = 0; had && i < had->n && i < ZYAPP_PICKS; i++)
		if (!cardown_same(had->name[i], name)) keep[n++] = had->name[i];
	keep[n++] = name;
	for (i = n > ZYAPP_PICKS ? n - ZYAPP_PICKS : 0; i < n; i++) {
		size_t w = strlen(keep[i]);

		if (used + w + 2 > out_len) {
			out[0] = '\0';
			return false;
		}
		memcpy(out + used, keep[i], w);
		used += w;
		out[used++] = '\n';
		out[used] = '\0';
	}
	return true;
}

/* ---- The command line for the box ---- */

enum zyapp_bad zyapp_plan(const zypack_manifest *m, const char *id, unsigned allowed,
                          const struct zyapp_where *w, const char *card_dir, const char *mount,
                          const struct zyapp_more *more, struct zyapp_plan *p)
{
	const char *named[1 + ZYAPP_PICKS];
	unsigned has = 0;
	int n, i, k, nnamed = 0;

	memset(p, 0, sizeof *p);
	if (!zypack_id_ok(id) || !zypack_id_ok(m->id)) return ZYAPP_BAD_ID;
	if (strcmp(m->id, id) != 0) return ZYAPP_BAD_OTHER;
	if (strcmp(m->runtime, "native") != 0) return ZYAPP_BAD_RUNTIME;
	if (m->api < 1 || m->api > ZYAPP_API) return ZYAPP_BAD_API;
	if (!zypack_path_ok(m->exec)) return ZYAPP_BAD_EXEC;
	if (m->folder[0] && !zypack_folder_ok(m->folder)) return ZYAPP_BAD_FOLDER;
	if (!card_dir || card_dir[0] != '/' || !mount || mount[0] != '/' || w->data[0] != '/' || w->cache[0] != '/')
		return ZYAPP_BAD_DIR;
	if (more && ((more->stage && more->stage[0] != '/') || (more->rumble && more->rumble[0] != '/') ||
	             (more->lights && more->lights[0] != '/') ||
	             (more->keys && more->keys[0] != '/') || (more->ca && more->ca[0] != '/') ||
	             (more->eq[0] && (more->eq[0][0] != '/' || !more->eq[1] || more->eq[1][0] != '/' ||
	                              !more->eq[2] || more->eq[2][0] != '/'))))
		return ZYAPP_BAD_DIR;
	n = snprintf(p->program, sizeof p->program, "/app/%s", m->exec);
	if (n <= 0 || n >= (int)sizeof p->program) return ZYAPP_BAD_EXEC;

	/* What it asks for and has: the two lists met */
	if (zypack_asks(m, "rumble")) has |= allowed & ZYAPP_RUMBLE;
	if (zypack_asks(m, "lights")) has |= allowed & ZYAPP_LIGHTS;
	if (zypack_asks(m, "internet")) has |= allowed & ZYAPP_INTERNET;
	if (zypack_asks(m, "card")) has |= allowed & ZYAPP_CARD;
	if (m->folder[0]) has |= allowed & ZYAPP_FOLDER;
	zyapp_allowed_words(has, p->allowed, sizeof p->allowed);
	p->net = (has & ZYAPP_INTERNET) != 0;
	p->card = (has & ZYAPP_CARD) != 0;
	/* The pipe to portkeys is every app's ("the pause is taken"); the motor
	 * is its own word, for an app that asked for it and was allowed it */
	p->rumble = more && more->rumble;
	p->motor = p->rumble && (has & ZYAPP_RUMBLE) != 0;
	p->lights = (has & ZYAPP_LIGHTS) != 0 && more && more->lights;

	p->argv[p->argc++] = ZYAPP_ZYRUN;
	if (p->net) p->argv[p->argc++] = "--net";
	if (p->net && more && more->ca) {
		p->argv[p->argc++] = "--ca";
		p->argv[p->argc++] = more->ca;
	}
	p->argv[p->argc++] = "--cache";
	p->argv[p->argc++] = w->cache;
	if (p->card && more && more->stage) {
		p->argv[p->argc++] = "--cards";
		p->argv[p->argc++] = more->stage;
		/* A send is asked on the stage's pipes: only with them */
		if (more->send) p->argv[p->argc++] = "--send";
	}
	if (more && more->eq[0]) {
		p->argv[p->argc++] = "--eq";
		for (i = 0; i < 3; i++) p->argv[p->argc++] = more->eq[i];
	}
	if (p->rumble) {
		p->argv[p->argc++] = "--rumble";
		p->argv[p->argc++] = more->rumble;
		if (p->motor) p->argv[p->argc++] = "--motor";
	}
	if (p->lights) {
		p->argv[p->argc++] = "--lights";
		p->argv[p->argc++] = more->lights;
	}
	if (more && more->keys) {
		p->argv[p->argc++] = "--keys";
		p->argv[p->argc++] = more->keys;
	}
	if (more && more->fb) p->argv[p->argc++] = "--fb";
	if (has & ZYAPP_FOLDER) {
		if (!join(p->folder, card_dir, m->folder)) {
			memset(p, 0, sizeof *p);
			return ZYAPP_BAD_LONG;
		}
		p->argv[p->argc++] = "--folder";
		p->argv[p->argc++] = p->folder;
		p->argv[p->argc++] = m->folder;
		named[nnamed++] = m->folder;
	}
	for (i = 0; more && more->picks && i < more->picks->n && i < ZYAPP_PICKS; i++) {
		const char *name = more->picks->name[i];

		/* Held to its rule here again, and to one folder a name */
		if (!zyapp_pick_ok(name)) continue;
		for (k = 0; k < nnamed && !cardown_same(named[k], name); k++) {}
		if (k < nnamed) continue;
		if (!join(p->pick[i], card_dir, name)) {
			memset(p, 0, sizeof *p);
			return ZYAPP_BAD_LONG;
		}
		p->argv[p->argc++] = "--folder";
		p->argv[p->argc++] = p->pick[i];
		p->argv[p->argc++] = name;
		named[nnamed++] = name;
		if (p->picked[0]) strcat(p->picked, "/");
		strcat(p->picked, name);
	}
	p->argv[p->argc++] = "--app";
	p->argv[p->argc++] = mount;
	p->argv[p->argc++] = "--data";
	p->argv[p->argc++] = w->data;
	p->argv[p->argc++] = "--";
	p->argv[p->argc++] = p->program;
	p->argv[p->argc] = NULL;
	return ZYAPP_OK;
}
