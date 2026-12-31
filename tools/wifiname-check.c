/* SPDX-License-Identifier: GPL-3.0-only */
/* check-wifi-name: a network's name, byte for byte, from the air to the list
 * and back to the supplicant (src/wifi.c). A name is up to 32 bytes of any
 * kind; wpa_supplicant prints them escaped and takes them quoted or as hex.
 *
 * The stand-in for wpa_cli is this program again, and the supplicant behind it
 * reads and prints a name as wpa_supplicant 2.11 does, which every image has:
 * printf_encode and wpa_config_parse_string (src/utils/common.c), and
 * wpa_config_write_string for its file (wpa_supplicant/config.c). A join
 * comes about only when the bytes it was given are an access point's in the
 * air, and its password is too. */
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "../src/i18n.h"
#include "../src/wifi.h"
#include "../src/wifinow.h"

static int fails;

static void ck(bool ok, const char *what, const char *of)
{
	if (ok) return;
	printf("  FAIL  %s%s%s\n", what, of ? ": " : "", of ? of : "");
	fails++;
}

/* ---- the air ----------------------------------------------------------- */

#define NAME(s) s, sizeof s - 1
#define TURTLE  "\xf0\x9f\x90\xa2"
#define HOUSE   "\xf0\x9f\x8f\xa0"

typedef struct {
	const char *bssid;
	int         freq, level;
	const char *psk;             /* NULL: open */
	const char *name;
	size_t      len;
} ap;

/* Names that a list can hold, the strongest first */
static const ap AIR[] = {
	{ "02:00:00:00:00:01", 2412, -40, "password-01", NAME("Burrow") },
	{ "02:00:00:00:00:02", 2437, -41, "password-02", NAME("Caf\xc3\xa9 Meadow") },
	{ "02:00:00:00:00:03", 5180, -42, "password-03", NAME(TURTLE " Burrow " HOUSE) },
	{ "02:00:00:00:00:04", 2412, -43, "password-04", NAME("The \"Den\" C:\\run") },
	/* 32 bytes each, the last one alone not the same */
	{ "02:00:00:00:00:05", 2412, -44, "password-05", NAME(TURTLE TURTLE TURTLE TURTLE TURTLE TURTLE TURTLE TURTLE) },
	{ "02:00:00:00:00:06", 2412, -45, "password-06", NAME(TURTLE TURTLE TURTLE TURTLE TURTLE TURTLE TURTLE "\xf0\x9f\x90\xa3") },
	/* No UTF-8 */
	{ "02:00:00:00:00:07", 2412, -46, "password-07", NAME("\xff\xfe raw \x80") },
	/* Every other escape of the supplicant's, and a byte the list's own marks use */
	{ "02:00:00:00:00:08", 2412, -47, "password-08", NAME("a\tb\nc\rd\x1b[31m\x02\x7f") },
	/* One name, and one that is how the supplicant writes it */
	{ "02:00:00:00:00:09", 2412, -48, "password-09", NAME(TURTLE) },
	{ "02:00:00:00:00:0a", 2412, -49, "password-10", NAME("\\xf0\\x9f\\x90\\xa2") },
	{ "02:00:00:00:00:0b", 2412, -50, "password-11", NAME("\"Hare\"") },
	{ "02:00:00:00:00:0c", 2412, -51, NULL,          NAME(HOUSE " open") },
	{ "02:00:00:00:00:0d", 2412, -52, "password-13", NAME("NULL") },
};
#define NAIR ((int)(sizeof AIR / sizeof AIR[0]))

/* And what is no row of the list: a hidden network, as no name and as its
 * length in zeros, and a name with a zero in it, which is not the first one */
static const ap UNLISTED[] = {
	{ "02:00:00:00:01:01", 2412, -30, "password-21", NAME("") },
	{ "02:00:00:00:01:02", 2412, -31, "password-22", NAME("\0\0\0\0\0\0\0\0") },
	{ "02:00:00:00:01:03", 2412, -32, "password-23", NAME("Burrow\0X") },
};
#define NUNLISTED ((int)(sizeof UNLISTED / sizeof UNLISTED[0]))

/* printf_encode */
static const char *encode(const char *s, size_t len)
{
	static const char IS[] = "\"\\\033\n\r\t", LETTER[] = "\"\\enrt";
	static char out[2][32 * 4 + 1];
	static int turn;
	char *o = out[turn = !turn], *at = o;

	for (size_t i = 0; i < len; i++) {
		const unsigned char c = (unsigned char)s[i];
		const char *is = c ? strchr(IS, c) : NULL;

		if (is) at += sprintf(at, "\\%c", LETTER[is - IS]);
		else if (c >= 32 && c <= 126) *at++ = (char)c;
		else at += sprintf(at, "\\x%02x", c);
	}
	*at = '\0';
	return o;
}

static size_t scan_text(char *out, size_t cap)
{
	size_t at = (size_t)snprintf(out, cap, "bssid / frequency / signal level / flags / ssid\n");

	for (int i = 0; i < NUNLISTED + NAIR; i++) {
		const ap *p = i < NUNLISTED ? &UNLISTED[i] : &AIR[i - NUNLISTED];

		at += (size_t)snprintf(out + at, cap - at, "%s\t%d\t%d\t%s[ESS]\t%s\n", p->bssid, p->freq, p->level,
		                       p->psk ? "[WPA2-PSK-CCMP]" : "", encode(p->name, p->len));
	}
	return at;
}

/* ---- the lines read, on every build ------------------------------------- */

/* The row of an access point, by its radio; one with no name in it for none */
static const wifi_net *row_of(const wifi_net *net, int n, const ap *p)
{
	static const wifi_net none;

	for (int i = 0; i < n; i++)
		if (!strcmp(net[i].bssid, p->bssid)) return &net[i];
	return &none;
}

static void the_list(const wifi_net *net, int n, const char *what)
{
	ck(n == NAIR, "a row for each name and no other", what);
	for (int i = 0; i < NAIR; i++) {
		const wifi_net *w = row_of(net, n, &AIR[i]);

		ck(!strcmp(w->ssid, AIR[i].name) && w->signal == AIR[i].level && w->secured == (AIR[i].psk != NULL),
		   what, encode(AIR[i].name, AIR[i].len));
	}
}

static void reading(void)
{
	static const char *const BAD[] = { "\\", "\\q", "\\x4", "\\xzz", "a\\x00b", "Burrow\\",
	                                   "123456789012345678901234567890123" };
	char text[4096], known[2][WIFI_SSID_MAX] = { TURTLE " Burrow " HOUSE, TURTLE };
	wifi_net net[WIFI_MAX_NETS];
	int i, n;

	scan_text(text, sizeof text);
	n = wifi_scan_parse(text, known, 2, NULL, net, WIFI_MAX_NETS);
	the_list(net, n, "the list");
	for (i = 0; i < NAIR; i++)
		ck(row_of(net, n, &AIR[i])->known == (i == 2 || i == 8), "saved, and that one alone",
		   encode(AIR[i].name, AIR[i].len));
	scan_text(text, sizeof text);
	n = wifi_scan_parse(text, NULL, 0, TURTLE " ", net, WIFI_MAX_NETS);
	ck(n == 1 && !strcmp(net[0].ssid, AIR[2].name), "the ones under a prefix", NULL);
	/* What the supplicant never prints is no name, not a wrong one */
	for (i = 0; i < (int)(sizeof BAD / sizeof BAD[0]); i++) {
		snprintf(text, sizeof text, "02:00:00:00:00:01\t2412\t-40\t[ESS]\t%s\n", BAD[i]);
		ck(wifi_scan_parse(text, NULL, 0, NULL, net, WIFI_MAX_NETS) == 0, "no name", BAD[i]);
	}

	for (i = 0; i < NAIR; i++) {
		const char *said = encode(AIR[i].name, AIR[i].len);
		char name[WIFI_SSID_MAX], ip[64], nets[256], out[WIFI_SSID_SAID];

		snprintf(text, sizeof text, "bssid=%s\nfreq=2412\nssid=%s\nid=0\nwpa_state=COMPLETED\nip_address=192.0.2.7\n",
		         AIR[i].bssid, said);
		ck(wifi_status_read(text, name, sizeof name, ip, sizeof ip) == WIFI_CONNECTED &&
		   !strcmp(name, AIR[i].name) && !strcmp(ip, "192.0.2.7"), "the network it is on", said);
		ck(!strcmp(wifi_ssid_said(AIR[i].name, out), said), "in a log, as the supplicant writes it", said);
		/* A drop: only a saved network that is in the air is a way back */
		scan_text(text, sizeof text);
		snprintf(nets, sizeof nets, "network id / ssid / bssid / flags\n0\t%s\tany\t\n", said);
		ck(wifi_rejoin_parse("wpa_state=SCANNING\n", text, nets, NULL), "a way back after a drop", said);
	}
	{
		char nets[] = "network id / ssid / bssid / flags\n0\t\\xf0\\x9f\\x90\\xa4\tany\t\n1\tBurrow\\x00\tany\t\n";

		scan_text(text, sizeof text);
		ck(!wifi_rejoin_parse("wpa_state=SCANNING\n", text, nets, NULL), "networks that are away are none", NULL);
	}
}

#ifdef __linux__   /* src/wifi.c's own, the handhelds' */
/* ---- the supplicant ------------------------------------------------------ */

typedef struct {
	int    id;
	bool   off;
	size_t len;
	char   ssid[32], psk[80], mgmt[16], freqs[64], bssid[24];
} saved;

typedef struct { int next, n; saved net[WIFI_MAX_NETS]; } supplicant;

static supplicant g;

static void run_load(void)
{
	FILE *f = fopen("run", "r");

	memset(&g, 0, sizeof g);
	if (f && fread(&g, sizeof g, 1, f) != 1) memset(&g, 0, sizeof g);
	if (f) fclose(f);
}

static void run_save(void)
{
	FILE *f = fopen("run", "w");

	if (!f || fwrite(&g, sizeof g, 1, f) != 1 || fclose(f)) { perror("run"); exit(1); }
}

/* wpa_config_parse_string: up to the last quote as it is, else hex */
static bool parse_string(const char *v, char *out, size_t cap, size_t *len)
{
	size_t l = strlen(v);

	if (*v == '"') {
		const char *end = strrchr(v + 1, '"');

		if (!end || end[1] || (size_t)(end - v - 1) > cap) return false;
		*len = (size_t)(end - v - 1);
		memcpy(out, v + 1, *len);
		return true;
	}
	if (l & 1 || l / 2 > cap || strspn(v, "0123456789abcdefABCDEF") != l) return false;
	for (size_t i = 0; i < l / 2; i++) {
		unsigned b;

		sscanf(v + 2 * i, "%2x", &b);
		out[i] = (char)b;
	}
	*len = l / 2;
	return true;
}

static bool set(saved *s, const char *var, const char *v)
{
	size_t len = 0;

	if (!strcmp(var, "ssid")) {
		/* wpa_config_parse_str: the word NULL alone unsets it */
		if (!strcmp(v, "NULL")) return s->len = 0, true;
		return parse_string(v, s->ssid, sizeof s->ssid, &s->len);
	}
	if (!strcmp(var, "psk")) {
		memset(s->psk, 0, sizeof s->psk);
		return *v == '"' && parse_string(v, s->psk, 63, &len) && len >= 8;
	}
	if (!strcmp(var, "key_mgmt")) return snprintf(s->mgmt, sizeof s->mgmt, "%s", v) > 0;
	if (!strcmp(var, "freq_list")) return snprintf(s->freqs, sizeof s->freqs, "%s", v) > 0;
	if (!strcmp(var, "bssid")) return snprintf(s->bssid, sizeof s->bssid, "%s", v) > 0;
	return !strcmp(var, "disabled") && (s->off = *v == '1', true);
}

/* wpa_config_write_string: quoted, or hex with a byte that is not printable */
static void conf_save(void)
{
	FILE *f = fopen("conf", "w");

	if (!f) { perror("conf"); exit(1); }
	fputs("ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n", f);
	for (int i = 0; i < g.n; i++) {
		const saved *s = &g.net[i];
		bool hex = false;

		for (size_t k = 0; k < s->len; k++)
			if ((unsigned char)s->ssid[k] < 32 || (unsigned char)s->ssid[k] >= 127) hex = true;
		fputs("\nnetwork={\n\tssid=", f);
		if (hex) for (size_t k = 0; k < s->len; k++) fprintf(f, "%02x", (unsigned char)s->ssid[k]);
		else fprintf(f, "\"%.*s\"", (int)s->len, s->ssid);
		if (s->psk[0]) fprintf(f, "\n\tpsk=\"%s\"", s->psk);
		if (s->mgmt[0]) fprintf(f, "\n\tkey_mgmt=%s", s->mgmt);
		fprintf(f, "%s\n}\n", s->off ? "\n\tdisabled=1" : "");
	}
	fclose(f);
}

/* The handheld turned off and on: what is known is what the file says */
static void restart(void)
{
	FILE *f = fopen("conf", "r");
	char line[256];
	saved *s = NULL;

	memset(&g, 0, sizeof g);
	while (f && fgets(line, sizeof line, f)) {
		char *at = line + strspn(line, "\t"), *v = strchr(at, '=');

		line[strcspn(line, "\n")] = '\0';
		if (!strcmp(at, "network={")) {
			s = &g.net[g.n++];
			s->id = g.next++;
		} else if (*at == '}') {
			s = NULL;
		} else if (s && v) {
			*v++ = '\0';
			ck(set(s, at, v), "the supplicant reads its own file", v);
		}
	}
	if (f) fclose(f);
	run_save();
}

static saved *by_id(const char *id)
{
	for (int i = 0; i < g.n; i++)
		if (g.net[i].id == atoi(id)) return &g.net[i];
	return NULL;
}

static bool hears(const saved *s, const ap *p)
{
	return !s->off && s->len == p->len && !memcmp(s->ssid, p->name, p->len) &&
	       (!s->bssid[0] || !strcmp(s->bssid, p->bssid)) &&
	       (p->psk ? !strcmp(s->psk, p->psk) : !strcmp(s->mgmt, "NONE"));
}

static void status(void)
{
	for (int i = 0; i < NAIR; i++)
		for (int k = 0; k < g.n; k++)
			if (hears(&g.net[k], &AIR[i])) {
				printf("bssid=%s\nfreq=%d\nssid=%s\nid=%d\nmode=station\nwpa_state=COMPLETED\nip_address=192.0.2.7\n",
				       AIR[i].bssid, AIR[i].freq, encode(AIR[i].name, AIR[i].len), g.net[k].id);
				return;
			}
	puts("wpa_state=SCANNING");
}

/* One command, its words with a space between as wpa_cli sends them */
static int cli(int argc, char *argv[])
{
	char line[1024], text[4096], *a[3] = { line, NULL, NULL };
	size_t at = 0;
	bool ok = true;
	saved *s;

	for (int i = 1; i < argc; i++) at += (size_t)snprintf(line + at, sizeof line - at, "%s%s", i > 1 ? " " : "", argv[i]);
	for (int i = 1; i < 3 && a[i - 1] && (a[i] = strchr(a[i - 1], ' ')); i++) *a[i]++ = '\0';
	run_load();
	s = a[0] ? by_id(a[0]) : NULL;
	if (!strcmp(argv[0], "ping")) return puts("PONG") < 0;
	if (!strcmp(argv[0], "status")) return status(), 0;
	if (!strcmp(argv[0], "scan_results")) return scan_text(text, sizeof text), fputs(text, stdout) < 0;
	if (!strcmp(argv[0], "list_networks")) {
		puts("network id / ssid / bssid / flags");
		for (int i = 0; i < g.n; i++)
			printf("%d\t%s\t%s\t%s\n", g.net[i].id, encode(g.net[i].ssid, g.net[i].len),
			       g.net[i].bssid[0] ? g.net[i].bssid : "any", g.net[i].off ? "[DISABLED]" : "");
		return 0;
	}
	if (!strcmp(argv[0], "get_network")) {
		const char *v = !s || !a[1] ? "" : !strcmp(a[1], "freq_list") ? s->freqs : s->mgmt[0] ? s->mgmt : "WPA-PSK";

		return puts(*v ? v : "FAIL") < 0;
	}
	if (!strcmp(argv[0], "add_network")) {
		if (g.n == WIFI_MAX_NETS) return puts("FAIL") < 0;
		s = &g.net[g.n++];
		memset(s, 0, sizeof *s);
		s->id = g.next++;
		s->off = true;
		run_save();
		return printf("%d\n", s->id) < 0;
	}
	if (!strcmp(argv[0], "set_network")) {
		ok = s && a[1] && a[2] && set(s, a[1], a[2]);
	} else if (!strcmp(argv[0], "remove_network")) {
		ok = s != NULL;
		if (ok) {
			memmove(s, s + 1, (size_t)(&g.net[g.n] - s - 1) * sizeof *s);
			g.n--;
		}
	} else if (!strcmp(argv[0], "enable_network") || !strcmp(argv[0], "select_network")) {
		const bool all = !strcmp(line, "all");

		ok = all || s;
		for (int i = 0; ok && i < g.n; i++) {
			if (all || &g.net[i] == s) g.net[i].off = false;
			else if (*argv[0] == 's') g.net[i].off = true;
		}
	} else if (!strcmp(argv[0], "save_config")) {
		conf_save();
	} else {
		ok = !strcmp(argv[0], "reassociate");
	}
	run_save();
	return puts(ok ? "OK" : "FAIL") < 0;
}

/* ---- a join and what comes of it ----------------------------------------- */

/* src/wifi.c's own waits, in no time (-Dsleep=held_sleep) */
unsigned held_sleep(unsigned s);
unsigned held_sleep(unsigned s) { (void)s; return 0; }

static int g_events = -1;    /* the control socket's end */

static int scan(wifi_net *out)
{
	const struct timespec nap = { 0, 1000000 };
	int state;

	if (!wifi_scan_start()) return -1;
	while ((state = wifi_scan_poll()) == 0) {
		struct sockaddr_un from;
		socklen_t fl = sizeof from;
		char msg[64];
		ssize_t n = recvfrom(g_events, msg, sizeof msg - 1, MSG_DONTWAIT, (struct sockaddr *)&from, &fl);

		if (n > 0) {
			msg[n] = '\0';
			if (strcmp(msg, "DETACH")) sendto(g_events, "OK\n", 3, 0, (struct sockaddr *)&from, fl);
			if (!strcmp(msg, "SCAN")) sendto(g_events, "<3>CTRL-EVENT-SCAN-RESULTS ", 27, 0, (struct sockaddr *)&from, fl);
		}
		nanosleep(&nap, NULL);
	}
	return state < 0 ? -1 : wifi_scan_take(out, WIFI_MAX_NETS);
}

/* How many of the supplicant's networks have this name, by its bytes */
static int holds(const ap *p)
{
	int n = 0;

	run_load();
	for (int i = 0; i < g.n; i++) n += g.net[i].len == p->len && !memcmp(g.net[i].ssid, p->name, p->len);
	return n;
}

static bool on(const ap *p)
{
	char name[WIFI_SSID_MAX], ip[64];

	return wifi_status(name, sizeof name, ip, sizeof ip) == WIFI_CONNECTED && !strcmp(name, p->name);
}

static void conf_put(const char *text)
{
	FILE *f = fopen("conf", "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) { perror("conf"); exit(1); }
	restart();
}

static void joins(void)
{
	wifi_net net[WIFI_MAX_NETS], none;
	int i, k, n;

	/* Each by its row in the list, as the screen joins it */
	conf_put("update_config=1\n");
	n = scan(net);
	the_list(net, n, "heard");
	for (i = 0; i < n; i++) ck(!net[i].known, "nothing is saved yet", encode(net[i].ssid, strlen(net[i].ssid)));
	/* A wrong password: not joined, and nothing kept of it */
	ck(!wifi_join_network(row_of(net, n, &AIR[2]), "wrong-password", WIFI_AUTO) && !holds(&AIR[2]),
	   "a wrong password joins nothing", NULL);
	for (i = 0; i < NAIR; i++) {
		const char *said = encode(AIR[i].name, AIR[i].len);

		ck(wifi_join_network(row_of(net, n, &AIR[i]), AIR[i].psk, WIFI_AUTO), "joined by its row", said);
		ck(holds(&AIR[i]) == 1, "the supplicant has its bytes, once", said);
		ck(on(&AIR[i]), "and says it is on it", said);
	}

	restart();
	n = wifi_known(net, WIFI_MAX_NETS);
	ck(n == NAIR, "all of them saved after a restart, and no other", NULL);
	for (i = 0; i < NAIR; i++)
		ck(i < n && !strcmp(net[i].ssid, AIR[i].name), "saved under its name", encode(AIR[i].name, AIR[i].len));
	n = scan(net);
	the_list(net, n, "heard after a restart");
	for (i = 0; i < NAIR; i++) {
		const wifi_net *w = row_of(net, n, &AIR[i]);
		const char *said = encode(AIR[i].name, AIR[i].len);

		ck(w->known, "a saved one", said);
		ck(wifi_join_network(w, NULL, WIFI_AUTO) && on(&AIR[i]) && holds(&AIR[i]) == 1,
		   "joined again with no password asked", said);
	}
	/* A new password takes the place of the old one */
	ck(wifi_join_network(row_of(net, n, &AIR[2]), AIR[2].psk, WIFI_AUTO) && holds(&AIR[2]) == 1, "a password typed again", NULL);

	/* Each forgotten alone */
	for (i = 0; i < NAIR; i++) {
		ck(wifi_forget(AIR[i].name), "forgotten", encode(AIR[i].name, AIR[i].len));
		for (k = 0; k < NAIR; k++)
			ck(holds(&AIR[k]) == (k > i), "and that one alone", encode(AIR[k].name, AIR[k].len));
	}

	/* Another handheld's, saved here once (Sync) */
	for (i = 0; i < NAIR; i++) {
		const char *said = encode(AIR[i].name, AIR[i].len);
		char psk[80];

		snprintf(psk, sizeof psk, "\"%s\"", AIR[i].psk ? AIR[i].psk : "");
		ck(wifi_remember(AIR[i].name, AIR[i].psk ? NULL : "NONE", AIR[i].psk ? psk : "") && holds(&AIR[i]) == 1,
		   "another handheld's network saved", said);
		ck(!wifi_remember(AIR[i].name, NULL, psk) && holds(&AIR[i]) == 1, "and never twice", said);
	}

	/* For a while: on the one radio, and nothing of it after */
	conf_put("update_config=1\n");
	for (i = 0; i < NAIR; i++) {
		const char *said = encode(AIR[i].name, AIR[i].len);

		ck(wifi_join_temp(AIR[i].name, AIR[i].bssid, AIR[i].psk) && on(&AIR[i]), "joined for a while", said);
		wifi_join_temp_end();
		ck(!holds(&AIR[i]), "and let go of", said);
	}
	ck(wifi_known(net, WIFI_MAX_NETS) == 0, "nothing of it saved", NULL);
	/* One byte too long for any network */
	memset(&none, 0, sizeof none);
	ck(!wifi_connect("123456789012345678901234567890123", "password-01") && wifi_known(net, WIFI_MAX_NETS) == 0,
	   "a name of 33 bytes is refused", NULL);
}

/* A file from before: a plain name as every version wrote it, and names a
 * player wrote into it by hand, as they are and as hex */
static void older(void)
{
	wifi_net net[WIFI_MAX_NETS];
	int n;

	conf_put("ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n"
	         "\nnetwork={\n\tssid=\"Burrow\"\n\tpsk=\"password-01\"\n\tdisabled=1\n}\n"
	         "\nnetwork={\n\tssid=\"Caf\xc3\xa9 Meadow\"\n\tpsk=\"password-02\"\n}\n"
	         "\nnetwork={\n\tssid=f09f90a220427572726f7720f09f8fa0\n\tpsk=\"password-03\"\n}\n"
	         "\nnetwork={\n\tssid=\"The \"Den\" C:\\run\"\n\tpsk=\"password-04\"\n}\n");
	ck(on(&AIR[1]), "a saved network comes back by itself", NULL);
	n = scan(net);
	the_list(net, n, "heard with an older file");
	for (int i = 0; i < NAIR; i++) {
		const wifi_net *w = row_of(net, n, &AIR[i]);
		const char *said = encode(AIR[i].name, AIR[i].len);

		ck(w->known == (i < 4), "known from an older file, the first four", said);
		if (i < 4) ck(wifi_join_network(w, NULL, WIFI_AUTO) && on(&AIR[i]) && holds(&AIR[i]) == 1, "and joined by it", said);
	}
	ck(wifi_known(net, WIFI_MAX_NETS) == 4, "none was added", NULL);
}
#endif

int main(int argc, char *argv[])
{
#ifdef __linux__
	struct sockaddr_un here = { .sun_family = AF_UNIX, .sun_path = "sock/wlan0" };
	char dir[] = "/tmp/zyperos-wifiname-XXXXXX", *self, text[4200];
	FILE *f;

	/* wpa_cli -p SOCK -i wlan0 COMMAND... */
	if (argc > 6 && !strcmp(argv[1], "--cli")) return cli(argc - 6, argv + 6);
#endif
	(void)argc;
	(void)argv;
	i18n_set(LANG_EN);
	reading();
#ifdef __linux__
	/* A last stop: nothing here waits for as long */
	alarm(300);
	if (!(self = realpath(argv[0], NULL)) || !mkdtemp(dir) || chdir(dir) || mkdir("sock", 0755)) return 1;
	if (!(f = fopen("wpa_cli", "w"))) return 1;
	fprintf(f, "#!/bin/sh\nexec '%s' --cli \"$@\"\n", self);
	fclose(f);
	free(self);
	chmod("wpa_cli", 0755);
	wifi_now_paths("./none", "./lock", "sock", "./wpa_cli");
	g_events = socket(AF_UNIX, SOCK_DGRAM, 0);
	if (g_events < 0 || bind(g_events, (struct sockaddr *)&here, sizeof here)) { perror("sock/wlan0"); return 1; }
	joins();
	older();
	snprintf(text, sizeof text, "rm -rf '%s'", dir);
	if (chdir("/") || system(text) != 0) fails++;
#else
	puts("  skipped: a join, no supplicant's socket here");
#endif
	if (fails) printf("%d FAILED\n", fails);
	else printf("check-wifi-name: all of it\n");
	return fails != 0;
}
