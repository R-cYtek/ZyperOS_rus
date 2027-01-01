/* SPDX-License-Identifier: GPL-3.0-only */
/* See hotkeys.h. The table and its strings, and nothing else. */
#include "hotkeys.h"

#include <stdio.h>
#include <string.h>

#include "inmodel.h"   /* each key's name and word, the logical button's */
#include "textadd.h"

/* The logical button each key is (src/inmodel.h): its name as printed and
 * its word for Diatom are that button's, one copy for the capture screens,
 * MENU's chords and the RUN line */
static const in_button KEY_IN[HK_KEYS] = {
	IN_ACCEPT, IN_BACK, IN_X, IN_Y, IN_L1, IN_R1, IN_L2, IN_R2, IN_START
};
static const char *const ACT_NAME[HK_ACTS] = {
	"save", "load", "faster", "slower", "shader", "display", "reset", "quit", "ffwd", "mic", "rewind"
};
static const char *const FF_WORD[HK_FF_STEPS] = { "1.5", "2", "3", "max" };
static const int FF_QUARTERS[HK_FF_STEPS] = { 6, 8, 12, 0 };
static const char *const SLOW_WORD[HK_SM_STEPS] = { "0.75", "0.5", "0.25" };
static const char *const SECS_WORD[HK_RL_STEPS] = { "10", "30", "60" };
static const int SECS[HK_RL_STEPS] = { 10, 30, 60 };
static const char *const LAST_WORD[HK_LT_STEPS] = { "off", "day", "always" };
static const char *const YES_NO[2] = { "0", "1" };
/* The game's own Screenshot until 1.1.1, now MENU's chord: passed over */
#define SHOT_PAIR "shot"

const hk_act hk_order[HK_ACTS] = {
	HK_SAVE, HK_LOAD, HK_REWIND, HK_FFWD, HK_FASTER, HK_SLOWER,
	HK_SHADER, HK_DISPLAY, HK_RESET, HK_QUIT, HK_MIC
};

void hk_default(hk_table *t)
{
	int i;

	for (i = 0; i < HK_ACTS; i++) t->key[i] = HK_NONE;
	t->key[HK_SAVE] = HK_R1;
	t->key[HK_LOAD] = HK_L1;
	t->key[HK_REWIND] = HK_L2;
	t->key[HK_FFWD] = HK_R2;
	t->key[HK_MIC] = HK_Y;
	t->ff = HK_FF_DEFAULT;
	t->ff_mute = false;
	t->rewind = HK_RW_AUTO;
	t->length = HK_RL_30;
	t->slow = HK_SM_12;
	t->vhs = true;
	t->alone = HK_RW_AUTO;
	t->last = HK_LT_DAY;
	t->saves = HK_RW_AUTO;
}

/* The keys as they were before Rewind, which a "1;" table's pairs differ
 * from */
static void keys_before(hk_table *t)
{
	t->key[HK_REWIND] = HK_NONE;
	t->key[HK_FFWD] = HK_NONE;
	t->key[HK_FASTER] = HK_R2;
	t->key[HK_SLOWER] = HK_L2;
}

bool hk_equal(const hk_table *a, const hk_table *b)
{
	return hk_keys_equal(a, b) && hk_speed_equal(a, b);
}

bool hk_keys_equal(const hk_table *a, const hk_table *b)
{
	return !memcmp(a->key, b->key, sizeof a->key);
}

bool hk_speed_equal(const hk_table *a, const hk_table *b)
{
	return a->ff == b->ff && a->ff_mute == b->ff_mute && a->rewind == b->rewind &&
	       a->length == b->length && a->slow == b->slow && a->vhs == b->vhs && a->alone == b->alone &&
	       a->last == b->last && a->saves == b->saves;
}

const char *hk_key_name(int key)
{
	return key >= 0 && key < HK_KEYS ? in_info_of(KEY_IN[key])->name : NULL;
}

const char *hk_key_map(int key)
{
	return key >= 0 && key < HK_KEYS ? in_info_of(KEY_IN[key])->word : NULL;
}

in_button hk_button(int key)
{
	return key >= 0 && key < HK_KEYS ? KEY_IN[key] : IN_NONE;
}

int hk_key_of(in_button b)
{
	int k;

	for (k = 0; k < HK_KEYS; k++)
		if (KEY_IN[k] == b) return k;
	return HK_NONE;
}

const char *hk_act_name(hk_act a)
{
	return (unsigned)a < HK_ACTS ? ACT_NAME[a] : "";
}

const char *hk_ff_word(int ff)
{
	return FF_WORD[ff >= 0 && ff < HK_FF_STEPS ? ff : HK_FF_DEFAULT];
}

int hk_ff_quarters(int ff)
{
	return FF_QUARTERS[ff >= 0 && ff < HK_FF_STEPS ? ff : HK_FF_DEFAULT];
}

const char *hk_slow_word(int slow)
{
	return SLOW_WORD[slow >= 0 && slow < HK_SM_STEPS ? slow : HK_SM_12];
}

int hk_slow_quarters(int slow)
{
	return 3 - (slow >= 0 && slow < HK_SM_STEPS ? slow : HK_SM_12);
}

int hk_seconds(int length)
{
	return SECS[length >= 0 && length < HK_RL_STEPS ? length : HK_RL_30];
}

bool hk_rewinds(const hk_table *t, bool system_on)
{
	return t->rewind == HK_RW_AUTO ? system_on : t->rewind == HK_RW_ON;
}

bool hk_saves(const hk_table *t, bool system_on)
{
	return t->saves == HK_RW_AUTO ? system_on : t->saves == HK_RW_ON;
}

void hk_run_speed(const hk_table *t, bool system_on, bool free_l2, bool free_r2, char *out, size_t n)
{
	size_t at = 0;

	if (!n) return;
	out[0] = '\0';
	text_addf(out, n, &at, "ffspeed=%s\tslow=%s", hk_ff_word(t->ff), hk_slow_word(t->slow));
	if (t->ff_mute) text_addf(out, n, &at, "\tffmute=1");
	if (hk_rewinds(t, system_on)) text_addf(out, n, &at, "\trewind=%d", hk_seconds(t->length));
	if (t->vhs) text_addf(out, n, &at, "\tvhs=1");
	if (hk_saves(t, system_on)) {
		text_addf(out, n, &at, "\trewsave=1");
		if (t->last != HK_LT_OFF) text_addf(out, n, &at, "\tlasttime=%s", LAST_WORD[t->last]);
	}
	if (t->alone != HK_RW_OFF && (free_l2 || free_r2))
		text_addf(out, n, &at, "\talone=%s%s", free_l2 ? "l2" : "", free_r2 ? "r2" : "");
}

int hk_act_on(const hk_table *t, int key, int not)
{
	int i;

	if (key < 0) return -1;
	for (i = 0; i < HK_ACTS; i++)
		if (i != not && t->key[i] == key) return i;
	return -1;
}

void hk_set(hk_table *t, hk_act a, int key)
{
	if ((unsigned)a < HK_ACTS) t->key[a] = (signed char)(key >= 0 && key < HK_KEYS ? key : HK_NONE);
}

void hk_swap(hk_table *t, hk_act a, int key)
{
	int other = hk_act_on(t, key, (int)a);

	if ((unsigned)a >= HK_ACTS) return;
	if (other >= 0) t->key[other] = t->key[a];
	hk_set(t, a, key);
}

static int index_of(const char *const *names, int count, const char *s, size_t n)
{
	int i;

	for (i = 0; i < count; i++)
		if (strlen(names[i]) == n && !strncmp(names[i], s, n)) return i;
	return -1;
}

/* The key whose word (hk_key_map) is the n bytes at s, or -1 */
static int key_by_word(const char *s, size_t n)
{
	int k;

	for (k = 0; k < HK_KEYS; k++)
		if (strlen(hk_key_map(k)) == n && !strncmp(hk_key_map(k), s, n)) return k;
	return -1;
}

/* One pair of the store that is no action's, after what is there */
static void pair_add(char *out, size_t n, size_t *at, const char *name, const char *value)
{
	text_addf(out, n, at, "%s%s:%s", out[*at - 1] == ';' ? "" : ",", name, value);
}

void hk_store(const hk_table *t, char *out, size_t n)
{
	hk_table def;
	size_t at = 0;
	int i;

	if (!n) return;
	out[0] = '\0';
	hk_default(&def);
	if (hk_equal(&def, t)) return;
	if (!text_addf(out, n, &at, "2;")) return;
	for (i = 0; i < HK_ACTS; i++) {
		if (t->key[i] == def.key[i]) continue;
		text_addf(out, n, &at, "%s%s:%s", out[at - 1] == ';' ? "" : ",",
		          ACT_NAME[i], t->key[i] >= 0 ? hk_key_map(t->key[i]) : "none");
	}
	if (t->ff != def.ff) pair_add(out, n, &at, "ffspeed", hk_ff_word(t->ff));
	if (t->ff_mute) pair_add(out, n, &at, "ffmute", "1");
	if (t->rewind != def.rewind) pair_add(out, n, &at, "rwon", YES_NO[t->rewind == HK_RW_ON]);
	if (t->length != def.length) pair_add(out, n, &at, "rwsecs", SECS_WORD[t->length]);
	if (t->slow != def.slow) pair_add(out, n, &at, "slow", hk_slow_word(t->slow));
	if (t->vhs != def.vhs) pair_add(out, n, &at, "vhs", YES_NO[t->vhs]);
	if (t->alone != def.alone) pair_add(out, n, &at, "alone", YES_NO[t->alone == HK_RW_ON]);
	if (t->last != def.last) pair_add(out, n, &at, "lasttime", LAST_WORD[t->last]);
	if (t->saves != def.saves) pair_add(out, n, &at, "rwsaves", YES_NO[t->saves == HK_RW_ON]);
}

/* The speed's four as ZyperOS has them today, nobody's own */
static bool speed_keys_own(const hk_table *t, const hk_table *def)
{
	return t->key[HK_FASTER] == def->key[HK_FASTER] && t->key[HK_SLOWER] == def->key[HK_SLOWER] &&
	       t->key[HK_FFWD] == def->key[HK_FFWD] && t->key[HK_REWIND] == def->key[HK_REWIND];
}

void hk_store_before(const hk_table *t, char *out, size_t n)
{
	hk_table was, k = *t;
	size_t at = 0;
	int i;

	if (!n) return;
	out[0] = '\0';
	hk_default(&was);
	if (speed_keys_own(t, &was)) keys_before(&k);
	keys_before(&was);
	if (!text_addf(out, n, &at, "1;")) return;
	for (i = 0; i < HK_ACTS; i++)
		if (i != HK_REWIND && k.key[i] != was.key[i])
			pair_add(out, n, &at, ACT_NAME[i], k.key[i] >= 0 ? hk_key_map(k.key[i]) : "none");
	if (k.ff != was.ff) pair_add(out, n, &at, "ffspeed", hk_ff_word(k.ff));
}

/* A pair of the store that is no action's, "ffspeed:max": 1 read into t, 0
 * no such pair, -1 one of these with a value it does not have. The value's
 * place in its words is what is kept. */
static int pair_read(hk_table *t, const char *name, size_t nl, const char *value, size_t vl)
{
	static const char *const NAME[] = { "ffspeed", "ffmute", "rwon", "rwsecs", "slow", "vhs", "alone",
	                                    "lasttime", "rwsaves" };
	static const struct { const char *const *words; int count; } VALUE[] = {
		{ FF_WORD, HK_FF_STEPS }, { YES_NO, 2 }, { YES_NO, 2 }, { SECS_WORD, HK_RL_STEPS },
		{ SLOW_WORD, HK_SM_STEPS }, { YES_NO, 2 }, { YES_NO, 2 }, { LAST_WORD, HK_LT_STEPS }, { YES_NO, 2 }
	};
	const int which = index_of(NAME, (int)(sizeof NAME / sizeof NAME[0]), name, nl);
	int v;

	if (which < 0) return 0;
	v = index_of(VALUE[which].words, VALUE[which].count, value, vl);
	if (v < 0) return -1;
	switch (which) {
	case 0: t->ff = (signed char)v; break;
	case 1: t->ff_mute = v; break;
	case 2: t->rewind = v ? HK_RW_ON : HK_RW_OFF; break;
	case 3: t->length = (signed char)v; break;
	case 4: t->slow = (signed char)v; break;
	case 5: t->vhs = v; break;
	case 6: t->alone = v ? HK_RW_ON : HK_RW_OFF; break;
	case 7: t->last = (signed char)v; break;
	case 8: t->saves = v ? HK_RW_ON : HK_RW_OFF; break;
	}
	return 1;
}

bool hk_load(const char *stored, hk_table *out)
{
	hk_table next, from;
	const char *p;
	bool before;

	hk_default(out);
	if (!stored || !*stored) return true;
	before = !strncmp(stored, "1;", 2);
	if (!before && strncmp(stored, "2;", 2)) return false;
	from = *out;
	if (before) keys_before(&from);
	next = from;
	p = stored + 2;
	while (*p) {
		const char *end = strchr(p, ','), *colon;
		size_t len = end ? (size_t)(end - p) : strlen(p);
		int a, k;

		colon = memchr(p, ':', len);
		if (!colon) return false;
		k = pair_read(&next, p, (size_t)(colon - p), colon + 1, (size_t)(p + len - colon - 1));
		if (k < 0) return false;
		if (k > 0) {
			if (!end) break;
			p = end + 1;
			continue;
		}
		if ((size_t)(colon - p) == strlen(SHOT_PAIR) && !strncmp(p, SHOT_PAIR, strlen(SHOT_PAIR))) {
			if (!end) break;
			p = end + 1;
			continue;
		}
		a = index_of(ACT_NAME, HK_ACTS, p, (size_t)(colon - p));
		if (a < 0) return false;
		if ((size_t)(p + len - colon - 1) == 4 && !strncmp(colon + 1, "none", 4)) k = HK_NONE;
		else if ((k = key_by_word(colon + 1, (size_t)(p + len - colon - 1))) < 0)
			return false;
		next.key[a] = (signed char)k;
		if (!end) break;
		p = end + 1;
	}
	/* One action a chord: a key stored for a second action (a default's
	 * key given to another, the default's own pair unchanged) leaves the
	 * action that had it from the start with none */
	{
		int i, j;

		for (i = 0; i < HK_ACTS; i++)
			for (j = 0; j < HK_ACTS; j++)
				if (i != j && next.key[i] >= 0 && next.key[i] == next.key[j] &&
				    next.key[j] == from.key[j] && next.key[i] != from.key[i])
					next.key[j] = HK_NONE;
		for (i = 0; i < HK_ACTS; i++)
			for (j = i + 1; j < HK_ACTS; j++)
				if (next.key[i] >= 0 && next.key[i] == next.key[j]) next.key[j] = HK_NONE;
	}
	/* A table from before that left the speed's three alone: today's */
	if (before && next.key[HK_FASTER] == from.key[HK_FASTER] && next.key[HK_SLOWER] == from.key[HK_SLOWER] &&
	    next.key[HK_FFWD] == from.key[HK_FFWD]) {
		next.key[HK_FASTER] = next.key[HK_SLOWER] = HK_NONE;
		next.key[HK_REWIND] = out->key[HK_REWIND];
		next.key[HK_FFWD] = out->key[HK_FFWD];
	}
	*out = next;
	return true;
}

int hk_stored_shot(const char *stored)
{
	const char *p = stored && !strncmp(stored, "1;", 2) ? stored + 2 : NULL;

	while (p && *p) {
		const char *end = strchr(p, ',');
		const size_t len = end ? (size_t)(end - p) : strlen(p), name = strlen(SHOT_PAIR);

		if (len > name && !strncmp(p, SHOT_PAIR, name) && p[name] == ':')
			return key_by_word(p + name + 1, len - name - 1);
		p = end ? end + 1 : NULL;
	}
	return HK_NONE;
}

void hk_run(const hk_table *t, char *out, size_t n)
{
	size_t at = 0;
	int i;

	if (!n) return;
	out[0] = '\0';
	for (i = 0; i < HK_ACTS; i++)
		if (t->key[i] >= 0)
			text_addf(out, n, &at, "%s%s:%s", at ? "," : "", ACT_NAME[i], hk_key_map(t->key[i]));
	if (!out[0]) snprintf(out, n, "none");
}

void hk_chord(const hk_table *t, hk_act a, char *out, size_t n)
{
	if (!n) return;
	if ((unsigned)a >= HK_ACTS || t->key[a] < 0) out[0] = '\0';
	else snprintf(out, n, "SELECT+%s", hk_key_name(t->key[a]));
}
