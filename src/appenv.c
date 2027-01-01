/* SPDX-License-Identifier: GPL-3.0-only */
/* What the launcher says of the system as it hands an app over
 * (src/appenv.h) */
#include "appenv.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* One more line, where it fits; false once one did not */
__attribute__((format(printf, 4, 5)))
static bool line(char *out, size_t n, size_t *at, const char *fmt, ...)
{
	va_list ap;
	int k;

	if (*at >= n) return false;
	va_start(ap, fmt);
	k = vsnprintf(out + *at, n - *at, fmt, ap);
	va_end(ap);
	if (k < 0 || (size_t)k >= n - *at) {
		*at = n;
		return false;
	}
	*at += (size_t)k;
	return true;
}

/* A word of the settings: letters, digits and dashes, short. Anything else
 * is not said. */
static bool word(const char *s)
{
	size_t i, k = s ? strlen(s) : 0;

	if (k < 1 || k > 39) return false;
	for (i = 0; i < k; i++) {
		char c = s[i];

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
	}
	return true;
}

/* A time zone's name, as zyapp holds it to its rule once more */
static bool zone(const char *s)
{
	static const char OF[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-/";
	const size_t k = s ? strlen(s) : 0;

	return k >= 1 && k <= 63 && strspn(s, OF) == k && s[0] != '/';
}

/* A word zyapp takes for a tone, an accent or a battery icon: 1 to 16 lower
 * case letters */
static bool small_word(const char *s)
{
	size_t i, k = s ? strlen(s) : 0;

	if (k < 1 || k > 16) return false;
	for (i = 0; i < k; i++)
		if (s[i] < 'a' || s[i] > 'z') return false;
	return true;
}

size_t appenv_text(const appenv *e, char *out, size_t n)
{
	char path[256];
	size_t at = 0;

	if (!out || !n) return 0;
	out[0] = '\0';
	/* The facts of the handheld it wears; the image's own where it
	 * carries none by that name; none where it has neither. A board that
	 * plays none of their videos has them without: an image whose facts
	 * name no video has no such file, and says the same with the other */
	if (e->no_video && e->there && word(e->device) &&
	    snprintf(path, sizeof path, APPENV_FACTS "/%s" APPENV_NO_VIDEO ".txt", e->device) < (int)sizeof path && e->there(path))
		line(out, n, &at, "ZY_FACTS %s\n", path);
	else if (e->there && word(e->device) &&
	    snprintf(path, sizeof path, APPENV_FACTS "/%s.txt", e->device) < (int)sizeof path && e->there(path))
		line(out, n, &at, "ZY_FACTS %s\n", path);
	else if (e->there && e->there(APPENV_FACTS "/default.txt"))
		line(out, n, &at, "ZY_FACTS " APPENV_FACTS "/default.txt\n");
	line(out, n, &at, "ZY_THEME %s\n", e->dark ? "dark" : "light");
	if (small_word(e->tone)) line(out, n, &at, "ZY_TONE %s\n", e->tone);
	if (small_word(e->accent)) line(out, n, &at, "ZY_ACCENT %s\n", e->accent);
	if (word(e->lang) && strlen(e->lang) <= 23) line(out, n, &at, "ZY_LANG %s\n", e->lang);
	/* UI Sounds Off says neither line: an app's zy_sound is then silent */
	if (e->there && small_word(e->voice) && e->sound_level > 0 &&
	    snprintf(path, sizeof path, APPENV_SOUNDS "/%s", e->voice) < (int)sizeof path && e->there(path)) {
		line(out, n, &at, "ZY_SOUNDS %s\n", path);
		line(out, n, &at, "ZY_SOUND_LEVEL %d\n", e->sound_level > 100 ? 100 : e->sound_level);
	}
	line(out, n, &at, "ZY_CLOCK %s\n", e->clock24 ? "24" : "12");
	/* An app's clock is the C library's, and with no zone that is UTC */
	if (zone(e->zone)) line(out, n, &at, "TZ %s\n", e->zone);
	line(out, n, &at, "ZY_RUMBLE_LEVEL %d\n", e->rumble_pct < 0 ? 0 : e->rumble_pct > 100 ? 100 : e->rumble_pct);
	if (small_word(e->battery_icon)) line(out, n, &at, "ZY_BATTERY_ICON %s\n", e->battery_icon);
	if (word(e->card2)) line(out, n, &at, "card2 %s\n", e->card2);
	if (at >= n) {
		out[0] = '\0';
		return 0;
	}
	return at;
}
