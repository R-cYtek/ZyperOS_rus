/* SPDX-License-Identifier: GPL-3.0-only */
/* WiFi over the stock wpa_supplicant. See wifi.h for the position: none of
 * this is ZyperOS's own networking, it is a client of firmware that already
 * works.
 *
 * Everything runs through fork/execv rather than popen, and that is not
 * fastidiousness. An SSID is 32 arbitrary octets chosen by whoever owns the
 * access point, it arrives here from the air, and this process is root. A
 * network named `"; rm -rf / #` handed to a shell is a remote command
 * execution from anyone standing near the device. execv passes arguments as
 * a vector and never parses them, which removes the whole class rather than
 * escaping around it -- and it fixes the ordinary bugs too, since SSIDs with
 * spaces and quotes in them are common and legal.
 *
 * The passphrase still reaches wpa_cli as an argument, so it is briefly
 * visible in /proc/<pid>/cmdline. Closing that means speaking the control
 * protocol over its unix socket directly instead of shelling out at all.
 * Worth doing if this device ever runs anything untrusted; today the only
 * processes on it are the launcher, the emulator and plastron's own services,
 * and anything that could read that cmdline is already root.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "spawn.h"
#include "spawnread.h"
#include "wifi.h"
#include "wifinow.h"

/* ---- a scan's results, read (pure: every build, and the check) ------------ */

int wifi_band(int mhz)
{
	if (mhz >= 2412 && mhz <= 2484) return WIFI_24;
	if (mhz >= 4900 && mhz < 5925) return WIFI_5;
	if (mhz >= 5925 && mhz <= 7125) return WIFI_6;
	return 0;
}

/* GET_CAPABILITY freq omits disabled channels. Mode A can include 6 GHz.
 * NO_IR and DFS constrain initiating radiation, not hearing an existing AP. */
bool wifi_freq_list(const char *caps, int band, char *out, size_t cap)
{
	size_t used = 0;
	if (!caps || !out || !cap || (band != WIFI_24 && band != WIFI_5)) return false;
	out[0] = 0;
	for (const char *p = caps; *p; ) {
		int mhz, end = 0;
		const char *next = strchr(p, '\n');
		if (*p == ' ' && sscanf(p, " %*u = %4d MHz%n", &mhz, &end) == 1 &&
		    end && wifi_band(mhz) == band) {
			int n = snprintf(out + used, cap - used, "%s%d", used ? " " : "", mhz);
			if (n < 0 || (size_t)n >= cap - used) return false;
			used += (size_t)n;
		}
		if (!next) break;
		p = next + 1;
	}
	return used != 0;
}

int wifi_list_bands(const char *freqs)
{
	int bands = 0;

	for (const char *p = freqs; p && *p; p += strcspn(p, " \n"), p += strspn(p, " \n"))
		bands |= wifi_band(atoi(p));
	return bands;
}

bool wifi_bssid_ok(const char *s)
{
	int i;

	if (!s || strlen(s) != 17) return false;
	for (i = 0; i < 17; i++) {
		char c = s[i];

		if (i % 3 == 2) {
			if (c != ':') return false;
		} else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

/* The two digits of a \xNN, -1 for anything else */
static int hex_byte(const char *s)
{
	static const char HEX[] = "0123456789abcdef";
	const char *hi = strchr(HEX, s[0]), *lo = strchr(HEX, s[1]);

	return hi && lo ? (int)(hi - HEX) * 16 + (int)(lo - HEX) : -1;
}

/* What wpa_supplicant escapes with a letter (printf_encode, its
 * src/utils/common.c), and the letters */
static const char SAID_IS[] = "\\\"\033\n\r\t", SAID_AS[] = "\\\"enrt";

/* A network's name out of the `len` characters the supplicant prints for it,
 * the same in scan_results, list_networks and status: a byte that is not
 * printable ASCII is \xNN there, so an emoji's four are sixteen characters.
 * Read here, where the text comes in, and nowhere else. False, and `out`
 * empty, for no name and for one `out` cannot hold whole: a zero in it, more
 * than 32 bytes, an escape the supplicant does not write. Part of a name
 * would be another network's. */
static bool ssid_read(const char *said, size_t len, char out[WIFI_SSID_MAX])
{
	size_t i = 0, n = 0;

	while (i < len) {
		int c = (unsigned char)said[i++];

		if (c == '\\') {
			const char *as = i < len ? strchr(SAID_AS, said[i]) : NULL;

			c = as ? (unsigned char)SAID_IS[as - SAID_AS]
			       : i + 2 < len && said[i] == 'x' ? hex_byte(said + i + 1) : -1;
			i += as ? 1 : 3;
		}
		if (c <= 0 || n == WIFI_SSID_MAX - 1) {
			out[0] = '\0';
			return false;
		}
		out[n++] = (char)c;
	}
	out[n] = '\0';
	return n > 0;
}

const char *wifi_ssid_said(const char *ssid, char out[WIFI_SSID_SAID])
{
	size_t at = 0;

	for (; *ssid && at + 4 < WIFI_SSID_SAID; ssid++) {
		const unsigned char c = (unsigned char)*ssid;
		const char *is = strchr(SAID_IS, c);

		if (is) at += (size_t)snprintf(out + at, WIFI_SSID_SAID - at, "\\%c", SAID_AS[is - SAID_IS]);
		else if (c >= 32 && c <= 126) out[at++] = (char)c;
		else at += (size_t)snprintf(out + at, WIFI_SSID_SAID - at, "\\x%02x", c);
	}
	out[at] = '\0';
	return out;
}

/* Split out so the blocking and non-blocking entry points share one parser
 * rather than drifting apart, and the Link Cable's take reads the same
 * lines. Destroys `buf`. */
int wifi_scan_parse(char *buf, char known[][WIFI_SSID_MAX], int nknown,
                    const char *prefix, wifi_net *out, int max)
{
	size_t plen = prefix ? strlen(prefix) : 0;
	char *line, *save;
	int n = 0, i;

	for (line = strtok_r(buf, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *f[5], *p = line;
		int col = 0;
		wifi_net e;

		if (!strncmp(line, "bssid", 5)) continue; /* header */
		/* bssid \t freq \t signal \t flags \t ssid */
		while (col < 5) {
			f[col++] = p;
			p = strchr(p, '\t');
			if (!p) break;
			*p++ = '\0';
		}
		if (col < 5) continue;                    /* hidden: no ssid column */
		memset(&e, 0, sizeof e);
		if (!ssid_read(f[4], strlen(f[4]), e.ssid)) continue;
		if (prefix && strncmp(e.ssid, prefix, plen)) continue;

		if (wifi_bssid_ok(f[0])) snprintf(e.bssid, sizeof e.bssid, "%s", f[0]);
		e.signal = atoi(f[2]);
		if (strlen(f[1]) == 4 && strspn(f[1], "0123456789") == 4)
			e.mhz = atoi(f[1]);
		e.bands = wifi_band(e.mhz);
		e.secured = strstr(f[3], "WPA") || strstr(f[3], "WEP") || strstr(f[3], "RSN");
		for (i = 0; i < nknown; i++)
			if (!strcmp(known[i], e.ssid)) { e.known = true; break; }

		if (prefix) {
			/* One row per radio. A Link Cable host is one handheld's
			 * hotspot, one radio; two radios under its name are two
			 * handhelds whose addresses end alike, and each is a host of
			 * its own. The same radio twice (a scan that heard it on
			 * two passes) is one row. */
			for (i = 0; i < n; i++)
				if (e.bssid[0] ? !strcmp(out[i].bssid, e.bssid)
				               : !out[i].bssid[0] && !strcmp(out[i].ssid, e.ssid)) break;
		} else {
			/* One row per SSID. An access point with two radios answers
			 * twice and a mesh answers once per node; showing the same
			 * name three times would be a list of hardware, not a list
			 * of networks. STATUS tells which radio actually won. */
			for (i = 0; i < n; i++)
				if (!strcmp(out[i].ssid, e.ssid)) break;
		}
		if (i < n) {
			/* An open namesake must never change a protected join into
			 * an open one, in either scan order. Keep the record whole. */
			if (!prefix && e.secured != out[i].secured) {
				if (e.secured) out[i] = e;
			} else {
				int bands = e.bands | out[i].bands;
				if (e.signal > out[i].signal) out[i] = e;
				out[i].bands = bands;
			}
			continue;
		}
		if (n < max) out[n++] = e;
	}

	/* Strongest first. n is at most WIFI_MAX_NETS, so an insertion sort is
	 * the right amount of machinery. */
	for (i = 1; i < n; i++) {
		wifi_net t = out[i];
		int j = i - 1;
		while (j >= 0 && out[j].signal < t.signal) { out[j + 1] = out[j]; j--; }
		out[j + 1] = t;
	}
	return n;
}

/* One `key=value` line's value out of wpa_cli's status, "" with none */
static void status_value(const char *text, const char *key, char *out, size_t cap)
{
	size_t klen = strlen(key);
	const char *p = text;

	out[0] = '\0';
	while (p && *p) {
		if (!strncmp(p, key, klen) && p[klen] == '=') {
			const char *v = p + klen + 1, *e = strchr(v, '\n');
			size_t n = e ? (size_t)(e - v) : strlen(v);

			if (n >= cap) n = cap - 1;
			memcpy(out, v, n);
			out[n] = '\0';
			return;
		}
		p = strchr(p, '\n');
		if (p) p++;
	}
}

bool wifi_rejoin_parse(const char *status, char *scan, char *nets, wifi_limit_fn limit)
{
	char state[64], addr[64], known[WIFI_MAX_NETS][WIFI_SSID_MAX], id[WIFI_MAX_NETS][16], *line, *save;
	wifi_net heard[WIFI_MAX_NETS];
	int nknown = 0, n, i, k;

	if (!status) return false;
	status_value(status, "wpa_state", state, sizeof state);
	status_value(status, "ip_address", addr, sizeof addr);
	/* Joined with no address yet, and the joining steps themselves: the
	 * way back is under way (wifi_status calls these Connecting, but for
	 * SCANNING and DISCONNECTED, which it calls Idle) */
	if (!strcmp(state, "COMPLETED")) return !addr[0];
	if (!strcmp(state, "ASSOCIATING") || !strcmp(state, "ASSOCIATED") || !strcmp(state, "AUTHENTICATING") ||
	    !strcmp(state, "4WAY_HANDSHAKE") || !strcmp(state, "GROUP_HANDSHAKE"))
		return true;
	if (strcmp(state, "SCANNING") && strcmp(state, "DISCONNECTED")) return false;
	/* Scanning after a drop: back only to a network it holds, turned on,
	 * that its scan still hears */
	for (line = nets ? strtok_r(nets, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
		const char *ssid = strchr(line, '\t');

		if (!ssid || !strncmp(line, "network id", 10)) continue;
		if (strstr(line, "[DISABLED]") || strstr(line, "[TEMP-DISABLED]")) continue;
		ssid++;
		if (nknown >= WIFI_MAX_NETS || !ssid_read(ssid, strcspn(ssid, "\t"), known[nknown])) continue;
		snprintf(id[nknown++], sizeof id[0], "%.*s", (int)strcspn(line, "\t"), line);
	}
	if (!nknown || !scan) return false;
	n = wifi_scan_parse(scan, known, nknown, NULL, heard, WIFI_MAX_NETS);
	/* One kept to a band is still in the scan on the other, and the
	 * supplicant never joins it there: no way back */
	for (i = 0; i < n; i++)
		for (k = 0; heard[i].known && k < nknown; k++) {
			int only = strcmp(known[k], heard[i].ssid) ? -1 : limit ? limit(id[k]) : 0;

			if (!only || (only > 0 && (!heard[i].bands || (only & heard[i].bands)))) return true;
		}
	return false;
}

wifi_state wifi_status_read(const char *text, char *ssid, int ssid_cap, char *ip, int ip_cap)
{
	char state[64], addr[64], said[WIFI_SSID_SAID], name[WIFI_SSID_MAX];

	if (ssid && ssid_cap) {
		status_value(text, "ssid", said, sizeof said);
		ssid_read(said, strlen(said), name);
		snprintf(ssid, (size_t)ssid_cap, "%s", name);
	}
	if (ip && ip_cap) status_value(text, "ip_address", ip, (size_t)ip_cap);
	status_value(text, "wpa_state", state, sizeof state);
	if (!state[0]) return WIFI_OFF;

	/* COMPLETED is associated, which is not the same as usable.
	 *
	 * wpa_supplicant rejoins a saved network on its own at startup, so the
	 * state reaches COMPLETED before the DHCP client has a lease - and
	 * reporting that as CONNECTED put the SSID in the menu and lit up every
	 * row that needs the network. Over The Hare then opened and said "Wi-Fi
	 * went away", which is the one thing that had not happened. An
	 * association with no address is still connecting. */
	if (!strcmp(state, "COMPLETED")) {
		status_value(text, "ip_address", addr, sizeof addr);
		return addr[0] ? WIFI_CONNECTED : WIFI_CONNECTING;
	}
	if (!strcmp(state, "SCANNING") || !strcmp(state, "DISCONNECTED") ||
	    !strcmp(state, "INACTIVE"))   return WIFI_IDLE;
	return WIFI_CONNECTING;
}

#ifdef __linux__

#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>

#ifndef WPA_CLI
#define WPA_CLI  "/usr/sbin/wpa_cli"
#endif
#ifndef WPA_SOCK
#define WPA_SOCK "/var/run/wpa_supplicant"   /* wpa_supplicant's own default */
#endif
#define WLAN     "wlan0"

/* wpa_cli with the socket and interface always supplied, because forgetting
 * either makes it talk to a default path that does not exist here and fail in
 * a way that looks like "no wifi" rather than "wrong arguments". */
static int wpa(char *out, size_t cap, const char *a, const char *b,
               const char *c, const char *d)
{
	char *argv[10];
	int n = 0;

	argv[n++] = (char *)WPA_CLI;
	argv[n++] = (char *)"-p";
	argv[n++] = (char *)WPA_SOCK;
	argv[n++] = (char *)"-i";
	argv[n++] = (char *)WLAN;
	if (a) argv[n++] = (char *)a;
	if (b) argv[n++] = (char *)b;
	if (c) argv[n++] = (char *)c;
	if (d) argv[n++] = (char *)d;
	argv[n] = NULL;
	return spawn_capture(argv, out, cap, 0);
}

static bool wpa_ok(const char *a, const char *b, const char *c, const char *d)
{
	char out[128];
	return wpa(out, sizeof out, a, b, c, d) == 0 && strncmp(out, "OK", 2) == 0;
}

bool wifi_dual_band(void)
{
	char caps[8192], freqs[1024];
	return wpa(caps, sizeof caps, "get_capability", "freq", NULL, NULL) == 0 &&
	       wifi_freq_list(caps, WIFI_24, freqs, sizeof freqs) &&
	       wifi_freq_list(caps, WIFI_5, freqs, sizeof freqs);
}

#define SAID_MAX (16 * 1024)   /* 80 kernel lines and the firmware's, with room */
bool wifi_up(void)
{
	char out[128], *said;
	int i;

	/* A hotspot's end or a press on the switch still at work: its start is
	 * this one, and its stop would undo it */
	wifi_turn_wait();
	if (wpa(out, sizeof out, "ping", NULL, NULL, NULL) == 0 &&
	    strstr(out, "PONG")) return true;

	/* What the script says goes to the log if Wi-Fi does not come up: why,
	 * as far as the system can tell (the Brick's names its chip driver's
	 * kernel lines and its firmware files' sums), all a player with no
	 * network has to send. A longer answer is cut at SAID_MAX */
	said = malloc(SAID_MAX);
	{
		char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
		                 (char *)"start", NULL };
		spawn_capture(argv, said, said ? SAID_MAX : 0, 0);
	}
	/* The stock start_service retries `ifconfig wlan0 up` five times with
	 * usleep 500000 between, so the socket is not there the instant this
	 * returns. Wait for the socket rather than for a guessed duration. */
	for (i = 0; i < 20; i++) {
		sleep(1);
		if (wpa(out, sizeof out, "ping", NULL, NULL, NULL) == 0 &&
		    strstr(out, "PONG")) { free(said); return true; }
	}
	/* Every caller says so on its own page */
	wifi_turn_told();
	fprintf(stderr, "wifi: Wi-Fi On did not come up\n");
	if (said && said[0]) fprintf(stderr, "%s%s", said, said[strlen(said) - 1] == '\n' ? "" : "\n");
	free(said);
	return false;
}

void wifi_down(void)
{
	char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
	                 (char *)"stop", NULL };

	wifi_turn_wait();
	spawn_capture(argv, NULL, 0, 0);
}

long wifi_down_begin(void)
{
	char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
	                 (char *)"stop", NULL };
	return spawn_child(argv);
}

/* Saved networks, so the list can say which ones are already known. */
static int nets_read(char *text, char list[][WIFI_SSID_MAX], int max)
{
	char *line, *save;
	int n = 0;

	for (line = strtok_r(text, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		const char *tab = strchr(line, '\t');

		if (!tab) continue;                       /* the header has no tabs */
		if (!strncmp(line, "network id", 10)) continue;
		tab++;
		if (n < max && ssid_read(tab, strcspn(tab, "\t"), list[n])) n++;
	}
	return n;
}

static int known_ssids(char list[][WIFI_SSID_MAX], int max)
{
	char out[4096];

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return 0;
	return nets_read(out, list, max);
}

/* The networks the supplicant already holds, with no scan and no radio time.
 * Instant, so a screen has something to show while a scan runs. Signal is 0 and
 * meaningless until the scan lands - a saved network is not necessarily in
 * range, and this deliberately does not pretend to know. */
int wifi_known(wifi_net *out, int max)
{
	char list[WIFI_MAX_NETS][WIFI_SSID_MAX];
	int n, i, k = 0;

	n = known_ssids(list, WIFI_MAX_NETS);
	for (i = 0; i < n && k < max; i++) {
		memset(&out[k], 0, sizeof out[k]);
		/* Bounded read, not just a bounded write. known_ssids terminates
		 * every row, but the compiler cannot see that and assumes the copy
		 * could run the whole 24 x 33 array. */
		snprintf(out[k].ssid, sizeof out[k].ssid, "%.*s",
		         (int)(WIFI_SSID_MAX - 1), list[i]);
		out[k].known = true;
		out[k].secured = true;    /* a saved network needed a key, or did not */
		k++;
	}
	return k;
}

/* The supplicant's control socket for wlan0. It is there while wpa_supplicant
 * runs and goes with it: wifi_down stops the service, and the socket is
 * removed. Asking for it is one stat, where asking wpa_cli is a fork out of
 * a 119 MB process that then fails - which, with the radio off on the Brick
 * (plat_has_wifi is always true there), the shelf's status corner did every
 * two seconds. */
static bool wpa_running(void)
{
	return access(WPA_SOCK "/" WLAN, F_OK) == 0;
}

/* One question put to the supplicant, not waited for */
static bool ask_wpa(spawn_read *r, const char *a, const char *b, const char *c)
{
	char *argv[] = { (char *)WPA_CLI, (char *)"-p", (char *)WPA_SOCK, (char *)"-i", (char *)WLAN,
	                 (char *)a, (char *)b, (char *)c, NULL };

	return spawn_read_begin(r, argv, 10);
}

/* The bands each saved network is kept to, asked one at a time as they are
 * needed: wifi_rejoin_parse and the list both read them through limit_known,
 * which notes the first one that was not asked yet */
typedef struct {
	char id[WIFI_MAX_NETS][16], want[16];
	int  only[WIFI_MAX_NETS], n;
} band_limits;

static band_limits *g_limits;    /* the ones limit_known reads */

/* -1: not known yet */
static int limit_known(const char *id)
{
	int i;

	for (i = 0; i < g_limits->n; i++)
		if (!strcmp(g_limits->id[i], id)) return g_limits->only[i];
	if (g_limits->n < WIFI_MAX_NETS && !g_limits->want[0])
		snprintf(g_limits->want, sizeof g_limits->want, "%.15s", id);
	return -1;
}

/* What get_network's freq_list said of `want`; "" when it did not answer: any */
static void limit_heard(band_limits *l, const char *said)
{
	if (l->n < WIFI_MAX_NETS) {
		snprintf(l->id[l->n], sizeof l->id[0], "%s", l->want);
		l->only[l->n++] = wifi_list_bands(said);
	}
	l->want[0] = '\0';
}

/* The id of an SSID in list_networks' answer */
static bool id_in(const char *nets, const char *ssid, char *id, size_t cap)
{
	char name[WIFI_SSID_MAX];
	const char *line, *tab;

	for (line = nets; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
		tab = strpbrk(line, "\t\n");
		if (!tab || *tab != '\t' || !strncmp(line, "network id", 10)) continue;
		if (!ssid_read(tab + 1, strcspn(tab + 1, "\t\n"), name) || strcmp(name, ssid)) continue;
		snprintf(id, cap, "%.*s", (int)(tab - line), line);
		return true;
	}
	return false;
}

/* A scan that does not block the caller: nothing of it is waited for, so a
 * screen can poll it from the frame it is already drawing.
 *
 * Subscribe before SCAN. Counting rows cannot distinguish a completed
 * dual-band scan from a cached list followed by late 5 GHz results.
 * Use a Linux autobound datagram socket so there is no client pathname
 * to leave behind. One scan belongs to the foreground screen.
 *
 * The supplicant's own word ends it: results fill in over several seconds and
 * the weak entries arrive last. Then its results, the saved networks for the
 * rows' words and the bands each of those heard is kept to are asked for, each
 * a program started and read when it has ended (spawnread.h). */
static char g_scan[8192], g_nets[4096];   /* scan_results; list_networks at its end */
static int scan_fd = -1;
static enum {
	SCAN_NONE, SCAN_ATTACHING, SCAN_REQUESTED, SCAN_RUNS,
	SCAN_HEARD, SCAN_RESULTS, SCAN_NETS, SCAN_LIMITS
} g_scanning;
static struct timespec scan_end;
static spawn_read g_scan_ask;
static bool g_scan_asking;     /* it runs, or its end was not looked at */
static bool g_scan_over;       /* it has ended, with g_scan_rc */
static int  g_scan_rc;
static band_limits g_scan_limits;

/* A control request and the scan it starts are separate operations.
 * Match wpa_supplicant 2.11's wpa_ctrl_request and the event-capable
 * nl80211 driver's scan watchdog. Neither timeout means results are ready. */
static void scan_deadline(void)
{
	clock_gettime(CLOCK_MONOTONIC, &scan_end);
	scan_end.tv_sec += g_scanning == SCAN_RUNS ? 30 : 10;
}

static void detach(int *fd)
{
	if (*fd < 0) return;
	if (send(*fd, "DETACH", 6, MSG_DONTWAIT) != 6 && errno != ECONNREFUSED && errno != ENOTCONN)
		perror("wifi: detach from events");
	close(*fd);
	*fd = -1;
}

/* A socket that asked for the supplicant's events, -1 without one */
static int attach(void)
{
	const struct sockaddr_un local = { .sun_family = AF_UNIX };
	const struct sockaddr_un remote = { .sun_family = AF_UNIX, .sun_path = WPA_SOCK "/" WLAN };
	int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);

	if (fd < 0 ||
	    bind(fd, (const struct sockaddr *)&local, offsetof(struct sockaddr_un, sun_path)) < 0 ||
	    connect(fd, (const struct sockaddr *)&remote, sizeof remote) < 0 ||
	    send(fd, "ATTACH", 6, 0) != 6) {
		perror("wifi: subscribe to events");
		if (fd >= 0) close(fd);
		return -1;
	}
	return fd;
}

static bool scan_ask(int step, const char *a, const char *b, const char *c)
{
	g_scan_over = false;
	g_scan_asking = ask_wpa(&g_scan_ask, a, b, c);
	g_scanning = step;
	return g_scan_asking;
}

static void back_tend(void);

/* Each loop's too: one left by a page that closed is ended and reaped */
void wifi_scan_tend(void)
{
	back_tend();
	if (g_scan_asking && !g_scan_over)
		g_scan_over = spawn_read_ended(&g_scan_ask, &g_scan_rc);
}

bool wifi_scanning(void) { return g_scanning != SCAN_NONE; }

void wifi_scan_cancel(void)
{
	detach(&scan_fd);
	if (g_scan_asking && !g_scan_over) spawn_read_stop(&g_scan_ask);
	g_scanning = SCAN_NONE;
}

bool wifi_scan_start(void)
{
	wifi_scan_cancel();
	g_scan[0] = g_nets[0] = '\0';
	memset(&g_scan_limits, 0, sizeof g_scan_limits);
	if (!wpa_running() || (scan_fd = attach()) < 0) return false;
	g_scanning = SCAN_ATTACHING;
	scan_deadline();
	return true;
}

static int scan_remaining(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	long ms = (scan_end.tv_sec - now.tv_sec) * 1000 + (scan_end.tv_nsec - now.tv_nsec) / 1000000;
	return ms > 0 ? (int)ms : 0;
}

/* The supplicant's events: 0 none that ends the scan yet, 1 its results are
 * there, -1 it failed */
static int scan_events(void)
{
	/* A result can already be queued when a modal closes. Drain the socket
	 * before declaring a timeout. */
	for (;;) {
		char msg[512];
		ssize_t n = recv(scan_fd, msg, sizeof msg - 1, 0);
		if (n < 0 && errno == EAGAIN) {
			if (scan_remaining()) return 0;
			break;
		}
		if (n <= 0) break;
		msg[n] = '\0';
		if (msg[0] == '<') {
			const char *event = strchr(msg, '>');
			if (!event) continue;
			event++;
			/* The supplicant's own scan, refused by the driver and
			 * tried again: ours is answered by the next one */
			if (strstr(event, "CTRL-EVENT-SCAN-FAILED") == event && strstr(event, "retry=1"))
				continue;
			if (strstr(event, "CTRL-EVENT-TERMINATING") == event ||
			    strstr(event, "CTRL-EVENT-INTERFACE-DISABLED") == event ||
			    strstr(event, "CTRL-EVENT-SCAN-FAILED") == event) break;
			if (g_scanning != SCAN_RUNS || strstr(event, "CTRL-EVENT-SCAN-RESULTS") != event)
				continue;
			detach(&scan_fd);
			return 1;
		}
		if (g_scanning == SCAN_ATTACHING && !strcmp(msg, "OK\n")) {
			if (send(scan_fd, "SCAN", 4, 0) != 4) break;
			g_scanning = SCAN_REQUESTED;
			scan_deadline();
		} else if (g_scanning == SCAN_REQUESTED &&
		           (!strcmp(msg, "OK\n") || !strcmp(msg, "FAIL-BUSY\n"))) {
			/* An in-progress scan publishes the same completion event. */
			g_scanning = SCAN_RUNS;
			scan_deadline();
		} else break;
	}
	fprintf(stderr, "wifi: scan %s\n", scan_remaining() ? "failed" : "timed out");
	wifi_scan_cancel();
	return -1;
}

/* The scan's networks as the list has them, by what was asked so far */
static int scan_list(wifi_net *out, int max)
{
	char known[WIFI_MAX_NETS][WIFI_SSID_MAX], nets[sizeof g_nets], scan[sizeof g_scan], id[16];
	int n, i;

	memcpy(nets, g_nets, sizeof nets);
	memcpy(scan, g_scan, sizeof scan);
	n = nets_read(nets, known, WIFI_MAX_NETS);
	n = wifi_scan_parse(scan, known, n, NULL, out, max);
	g_limits = &g_scan_limits;
	for (i = 0; i < n; i++) {
		int only = out[i].known && id_in(g_nets, out[i].ssid, id, sizeof id) ? limit_known(id) : 0;

		out[i].only = only > 0 ? only : 0;
	}
	return n;
}

/* 0 while running, 1 when results are ready to take, -1 when it failed or
 * none is running. Safe to call every frame: it waits for nothing. */
int wifi_scan_poll(void)
{
	wifi_net heard[WIFI_MAX_NETS];
	int ended;

	wifi_scan_tend();
	switch (g_scanning) {
	case SCAN_NONE:
		return -1;
	case SCAN_ATTACHING:
	case SCAN_REQUESTED:
	case SCAN_RUNS:
		if ((ended = scan_events()) <= 0) return ended;
		g_scanning = SCAN_HEARD;
		return 0;
	case SCAN_HEARD:
		/* One still on its way from a list that was closed ends first */
		if (g_scan_asking && !g_scan_over) return 0;
		if (scan_ask(SCAN_RESULTS, "scan_results", NULL, NULL)) return 0;
		break;
	case SCAN_RESULTS:
		if (!g_scan_over) return 0;
		g_scan_asking = false;
		if (g_scan_rc != 0 || strncmp(g_scan_ask.out, "bssid", 5)) break;
		snprintf(g_scan, sizeof g_scan, "%s", g_scan_ask.out);
		if (scan_ask(SCAN_NETS, "list_networks", NULL, NULL)) return 0;
		g_scanning = SCAN_NONE;
		return 1;
	case SCAN_NETS:
	case SCAN_LIMITS:
		if (!g_scan_over) return 0;
		g_scan_asking = false;
		if (g_scanning == SCAN_LIMITS)
			limit_heard(&g_scan_limits, g_scan_rc == 0 ? g_scan_ask.out : "");
		else if (g_scan_rc == 0)
			snprintf(g_nets, sizeof g_nets, "%.*s", (int)sizeof g_nets - 1, g_scan_ask.out);
		scan_list(heard, WIFI_MAX_NETS);
		if (g_scan_limits.want[0] &&
		    scan_ask(SCAN_LIMITS, "get_network", g_scan_limits.want, "freq_list")) return 0;
		g_scanning = SCAN_NONE;
		return 1;
	}
	g_scanning = SCAN_NONE;
	g_scan[0] = '\0';
	fprintf(stderr, "wifi: cannot read scan results\n");
	return -1;
}

/* The id wpa_supplicant already has for this SSID, or -1. */
static int saved_id(const char *ssid, char *out_id, size_t cap)
{
	char out[4096];

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return -1;
	return id_in(out, ssid, out_id, cap) ? 0 : -1;
}

int wifi_scan_take(wifi_net *out, int max)
{
	if (!g_scan[0]) return 0;           /* radio up, nothing heard */
	return scan_list(out, max);
}

int wifi_scan_take_named(const char *prefix, wifi_net *out, int max)
{
	if (!g_scan[0]) return 0;
	return wifi_scan_parse(g_scan, NULL, 0, prefix ? prefix : "", out, max);
}

/* The blocking form, kept for the --wifi diagnostic where standing still is
 * exactly what is wanted. Built on the same three calls so there is one scan
 * implementation rather than two that can disagree. */
int wifi_scan(wifi_net *out, int max)
{
	if (!wifi_scan_start()) return -1;
	int state;

	while ((state = wifi_scan_poll()) == 0) usleep(50 * 1000);
	if (state < 0) return -1;
	return wifi_scan_take(out, max);
}

/* The address. ZyperOS starts no DHCP client of its own: the system's
 * wpa_cli in action mode owns wlan0's (plastron's /usr/lib/zyperos/wifi-dhcp,
 * which /etc/init.d/wpa_supplicant starts with the supplicant). It asks for a
 * lease on each join, the supplicant's own CONNECTED, and lets it go on each
 * drop, so a join here, a rejoin by the supplicant itself or the Link
 * Cable's join all get an address with nothing asked from this file. It used
 * to be asked from here and from launch.sh as each saw a join, and at a
 * Smart Pro's start (2026-11-30) both saw the same one in the same
 * millisecond: two clients on wlan0, each with a lease. */

/* wpa_cli's status in `out`, with the network and the address in it */
static wifi_state status_ask(char *out, size_t cap, char name[WIFI_SSID_MAX], char addr[64])
{
	wifi_state st = WIFI_OFF;
	const unsigned asked = wifi_now_ms();

	out[0] = name[0] = addr[0] = '\0';
	if (wpa_running() && wpa(out, cap, "status", NULL, NULL, NULL) == 0)
		st = wifi_status_read(out, name, WIFI_SSID_MAX, addr, 64);
	wifi_heard(asked, st, name, addr);
	return st;
}

wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap)
{
	char out[2048], name[WIFI_SSID_MAX], addr[64];
	const wifi_state st = status_ask(out, sizeof out, name, addr);

	if (ssid && ssid_cap) snprintf(ssid, (size_t)ssid_cap, "%s", name);
	if (ip && ip_cap) snprintf(ip, (size_t)ip_cap, "%s", addr);
	return st;
}

/* Joined to the network `id`, with an address, and on `band` if one was asked
 * for: all of one answer */
static bool joined_as(const char *id, int band)
{
	char out[2048], name[WIFI_SSID_MAX], addr[64], val[32];

	if (status_ask(out, sizeof out, name, addr) != WIFI_CONNECTED) return false;
	status_value(out, "id", val, sizeof val);
	if (strcmp(val, id)) return false;
	status_value(out, "freq", val, sizeof val);
	return !band || wifi_band(atoi(val)) == band;
}

/* The questions, each asked once the one before it was answered: these three,
 * and the band of each saved network heard, for one kept to the other band is
 * no way back */
static struct {
	spawn_read ask;
	int        step;         /* 0 none, 1 status, 2 scan_results, 3 list_networks, 4 a freq_list */
	bool       over, left;   /* the one that ran has ended, with rc; nobody waits for it */
	int        rc;
	unsigned   asked;
	char       status[2048], scan[8192], nets[4096];
	band_limits limits;
} g_back;

static bool back_ask(int step, const char *a, const char *b, const char *c)
{
	char *argv[] = { (char *)wifi_cli(), (char *)"-p", (char *)wifi_sock(), (char *)"-i", (char *)WLAN,
	                 (char *)a, (char *)b, (char *)c, NULL };

	g_back.over = false;
	g_back.step = spawn_read_begin(&g_back.ask, argv, 10) ? step : 0;
	return g_back.step != 0;
}

static void back_tend(void)
{
	if (g_back.step && !g_back.over) g_back.over = spawn_read_ended(&g_back.ask, &g_back.rc);
	if (g_back.left && (!g_back.step || g_back.over)) {
		g_back.step = 0;
		g_back.left = false;
	}
}

void wifi_rejoining_anew(void)
{
	if (!g_back.step) return;
	if (!g_back.over) spawn_read_stop(&g_back.ask);
	g_back.left = true;
	back_tend();
}

int wifi_rejoining(void)
{
	char name[WIFI_SSID_MAX], addr[64], scan[sizeof g_back.scan], nets[sizeof g_back.nets];
	const char *said;
	wifi_state st;

	back_tend();
	if (g_back.left) return -1;
	if (!g_back.step) {
		if (!wifi_running()) return 0;
		g_back.asked = wifi_now_ms();
		return back_ask(1, "status", NULL, NULL) ? -1 : 0;
	}
	if (!g_back.over) return -1;
	said = g_back.rc == 0 ? g_back.ask.out : "";
	if (g_back.step == 1) {
		if (g_back.rc != 0) { g_back.step = 0; return 0; }
		snprintf(g_back.status, sizeof g_back.status, "%.*s", (int)sizeof g_back.status - 1, said);
		st = wifi_status_read(g_back.status, name, sizeof name, addr, sizeof addr);
		wifi_heard(g_back.asked, st, name, addr);
		return back_ask(2, "scan_results", NULL, NULL) ? -1 : 0;
	}
	if (g_back.step == 2) {
		snprintf(g_back.scan, sizeof g_back.scan, "%.*s", (int)sizeof g_back.scan - 1, said);
		return back_ask(3, "list_networks", NULL, NULL) ? -1 : 0;
	}
	if (g_back.step == 3) {
		snprintf(g_back.nets, sizeof g_back.nets, "%.*s", (int)sizeof g_back.nets - 1, said);
		memset(&g_back.limits, 0, sizeof g_back.limits);
	} else {
		limit_heard(&g_back.limits, said);
	}
	g_back.step = 0;
	memcpy(scan, g_back.scan, sizeof scan);
	memcpy(nets, g_back.nets, sizeof nets);
	g_limits = &g_back.limits;
	if (wifi_rejoin_parse(g_back.status, scan, nets, limit_known)) return 1;
	/* Not by what is known so far: the next network's band, if one is left */
	return g_back.limits.want[0] && back_ask(4, "get_network", g_back.limits.want, "freq_list") ? -1 : 0;
}

/* The name of the network `id`, as hex: the supplicant's one form for bytes of
 * any kind, where a quoted name ends at a quote and takes no escape. Its file
 * is as it always was, for it writes a printable name quoted by itself. */
static bool set_ssid(const char *id, const char *ssid)
{
	char hex[2 * WIFI_SSID_MAX];
	const size_t len = strlen(ssid);
	size_t i;

	if (!len || len >= WIFI_SSID_MAX) return false;
	for (i = 0; i < len; i++) snprintf(hex + 2 * i, 3, "%02x", (unsigned char)ssid[i]);
	return wpa_ok("set_network", id, "ssid", hex);
}

static bool join(const char *ssid, const char *psk, const wifi_net *net, int band)
{
	char out[256], id[16], qpsk[80];
	char freqs[1024] = "0", prior[1024] = "0", caps[8192];
	bool reused = false, changed = false;
	int i;

	if (!ssid || !*ssid) return false;
	if (!wifi_up()) return false;
	if (band && (wpa(caps, sizeof caps, "get_capability", "freq", NULL, NULL) != 0 ||
	             !wifi_freq_list(caps, band, freqs, sizeof freqs))) return false;

	/* An already-saved network is joined by its id. Creating a second entry
	 * for it and handing that entry no passphrase produced a key_mgmt=NONE
	 * config - an OPEN network - pointed at a WPA2 access point, which cannot
	 * associate. That is what "connect to a saved network" did until
	 * 2026-08-29, and it failed every time. */
	if (psk && *psk) {
		/* A new passphrase for a known SSID replaces the old entry rather
		 * than sitting beside it, or the stale one competes to associate. */
		if (saved_id(ssid, id, sizeof id) == 0 &&
		    !wpa_ok("remove_network", id, NULL, NULL)) return false;
	} else if (saved_id(ssid, id, sizeof id) == 0) {
		reused = true;
	} else if (net && net->known) {
		/* The supplicant or dongle changed since the scan. Never turn
		 * an unavailable saved credential into a new open network. */
		return false;
	}

	if (!reused && wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0)
		return false;
	if (!reused)
	{	/* the id is the last line, and there may be a status line above it */
		char *nl = strrchr(out, '\n');
		char *v = out;
		while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
		if (nl) v = nl + 1;
		snprintf(id, sizeof id, "%.15s", v);
	}
	if (!id[0] || id[0] < '0' || id[0] > '9') return false;

	/* wpa_supplicant wants the passphrase quoted INSIDE the argument: the
	 * quotes are part of the config syntax, not shell quoting, and execv would
	 * never have stripped them anyway. */
	if (!reused) {
		if (!set_ssid(id, ssid)) goto fail;

		if (psk && *psk) {
			snprintf(qpsk, sizeof qpsk, "\"%s\"", psk);
			if (!wpa_ok("set_network", id, "psk", qpsk)) goto fail;
		} else {
			/* Genuinely open, and only because the scan said so. */
			if (!wpa_ok("set_network", id, "key_mgmt", "NONE")) goto fail;
		}
	}

	if (net && reused && net->secured && net->bands) {
		if (wpa(out, sizeof out, "get_network", id, "key_mgmt", NULL) != 0 ||
		    !strncmp(out, "FAIL", 4) || !strncmp(out, "NONE", 4)) goto fail;
	}
	if (net && reused) {
		if (wpa(prior, sizeof prior, "get_network", id, "freq_list", NULL) != 0)
			goto fail;
		prior[strcspn(prior, "\n")] = 0;
		if (!strcmp(prior, "FAIL") || !prior[0]) strcpy(prior, "0");
		if (strspn(prior, "0123456789 ") != strlen(prior)) goto fail;
	}
	if (net && strcmp(prior, freqs)) {
		if (!wpa_ok("set_network", id, "freq_list", freqs)) goto fail;
		changed = true;
	}
	if (!wpa_ok("enable_network", id, NULL, NULL)) goto fail;
	if (!wpa_ok("select_network", id, NULL, NULL)) goto fail;
	if (changed && reused && !wpa_ok("reassociate", NULL, NULL, NULL)) goto fail;

	/* Association is not instant and a wrong passphrase looks exactly like a
	 * slow one until the supplicant gives up, so this waits rather than
	 * reporting a success the moment the command was accepted. CONNECTED is
	 * with the address the join's DHCP client got (see wifi_status). */
	for (i = 0; i < (int)(WIFI_JOIN_WAIT_MS / 1000); i++) {
		sleep(1);
		if (joined_as(id, band)) break;
	}
	if (i == (int)(WIFI_JOIN_WAIT_MS / 1000)) goto fail;

	/* Only now is the credential worth keeping. Saving before association
	 * would fill the config with passwords that never worked.
	 * A card that cannot be written keeps the join: the player is online
	 * until the next start, and the log says why not after it. */
	if (!wpa_ok("save_config", NULL, NULL, NULL))
		fprintf(stderr, "wifi: joined, but the network could not be saved\n");
	return true;

fail:
	/* select_network disables every OTHER network, so a failed attempt used
	 * to leave the whole saved list switched off - one bad try and the device
	 * never rejoined anything again, silently, with wpa_state sitting at
	 * INACTIVE and the saved entry marked [DISABLED]. Put them back. */
	if (changed && reused && !wpa_ok("set_network", id, "freq_list", prior))
		fprintf(stderr, "wifi: restoring the earlier frequency list failed\n");
	if (!reused && !wpa_ok("remove_network", id, NULL, NULL))
		fprintf(stderr, "wifi: removing the failed join failed\n");
	if (!wpa_ok("enable_network", "all", NULL, NULL))
		fprintf(stderr, "wifi: restoring saved networks failed\n");
	return false;
}

bool wifi_connect(const char *ssid, const char *psk) { return join(ssid, psk, NULL, WIFI_AUTO); }

bool wifi_join_network(const wifi_net *net, const char *psk, int band)
{
	if (!net || (net->secured && !net->known && (!psk || !*psk))) return false;
	if (band && net->bands && !(net->bands & band)) return false;
	return join(net->ssid, psk, net, band);
}

bool wifi_forget(const char *ssid)
{
	char out[4096], name[WIFI_SSID_MAX];
	char *line, *save;
	bool hit = false;

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return false;
	for (line = strtok_r(out, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *tab = strchr(line, '\t');
		char id[16];
		if (!tab || !strncmp(line, "network id", 10)) continue;
		*tab++ = '\0';
		snprintf(id, sizeof id, "%.15s", line);
		if (!ssid_read(tab, strcspn(tab, "\t"), name) || strcmp(name, ssid)) continue;
		if (wpa_ok("remove_network", id, NULL, NULL)) hit = true;
	}
	if (hit) {
		char tmp[128];
		wpa(tmp, sizeof tmp, "save_config", NULL, NULL, NULL);
	}
	return hit;
}

bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	char out[256], id[16];
	char *nl, *v;

	if (!ssid || !*ssid || saved_id(ssid, id, sizeof id) == 0) return false;
	if (wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0) return false;
	/* the id is the last line, as wifi_connect reads it */
	v = out;
	nl = strrchr(out, '\n');
	while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
	if (nl) v = nl + 1;
	snprintf(id, sizeof id, "%.15s", v);
	if (!id[0] || id[0] < '0' || id[0] > '9') return false;
	/* As the other handheld's file has it: a passphrase in its quotes or
	 * 64 hex digits, and its key management; enabled, never selected, so
	 * the network joined now stays joined */
	if (!set_ssid(id, ssid) ||
	    (psk && *psk && !wpa_ok("set_network", id, "psk", psk)) ||
	    (key_mgmt && *key_mgmt && !wpa_ok("set_network", id, "key_mgmt", key_mgmt)) ||
	    !wpa_ok("enable_network", id, NULL, NULL)) {
		wpa_ok("remove_network", id, NULL, NULL);
		return false;
	}
	wpa(out, sizeof out, "save_config", NULL, NULL, NULL);
	return true;
}

/* ---- a network for a while (the Link Cable) -------------------------------- */

static char g_temp_id[16];
static bool g_temp_was_off;
static unsigned g_temp_asked;    /* the join's last question */
static bool     g_temp_heard;    /* ...and it was answered */

bool wifi_join_temp(const char *ssid, const char *bssid, const char *psk)
{
	char out[256], qpsk[80];
	char *nl, *v;

	if (!ssid || !*ssid || g_temp_id[0]) return false;
	if (bssid && *bssid && !wifi_bssid_ok(bssid)) return false;
	wifi_turn_wait();          /* off is not what a hotspot's end leaves half way */
	g_temp_was_off = !wpa_running();
	if (!wifi_up()) return false;
	if (wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0) return false;
	/* the id is the last line, and there may be a status line above it */
	nl = strrchr(out, '\n');
	while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
	v = nl ? nl + 1 : out;
	if (*v < '0' || *v > '9') return false;
	snprintf(g_temp_id, sizeof g_temp_id, "%.15s", v);
	if (!set_ssid(g_temp_id, ssid)) goto fail;
	if (psk && *psk) {
		snprintf(qpsk, sizeof qpsk, "\"%s\"", psk);
		if (!wpa_ok("set_network", g_temp_id, "psk", qpsk)) goto fail;
	} else if (!wpa_ok("set_network", g_temp_id, "key_mgmt", "NONE")) {
		goto fail;
	}
	/* That radio alone: a network block with a `bssid` associates only
	 * with it (wpa_supplicant.conf's own field), so two hosts under one
	 * name are each reachable */
	if (bssid && *bssid && !wpa_ok("set_network", g_temp_id, "bssid", bssid)) goto fail;
	/* select_network disables every other network in the running
	 * supplicant (not in its file, which is never saved here):
	 * wifi_join_temp_end enables them again */
	if (!wpa_ok("select_network", g_temp_id, NULL, NULL)) goto fail;
	g_temp_asked = wifi_now_ms();
	g_temp_heard = false;
	return true;

fail:
	wpa(out, sizeof out, "remove_network", g_temp_id, NULL, NULL);
	wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
	g_temp_id[0] = '\0';
	return false;
}

int wifi_join_temp_poll(char *ip, int n)
{
	const unsigned now = wifi_now_ms();
	const wifi_held *w;

	if (!g_temp_id[0]) return -1;
	if (g_temp_heard) {
		if (now - g_temp_asked < 500u) return 0;
		g_temp_asked = now;
		g_temp_heard = false;
	}
	/* To a question asked after the network was chosen: one from before it
	 * is of the network the handheld was on */
	if (!(w = wifi_look_since(g_temp_asked))) return 0;
	g_temp_heard = true;
	/* Joined, with the address its DHCP server gave: the system's client
	 * let the last network's go at the drop select_network made, and asked
	 * this one's at the join (wifi_status) */
	if (w->state != WIFI_CONNECTED || !w->ip[0] || !strncmp(w->ip, "169.254.", 8)) return 0;
	if (ip && n > 0) snprintf(ip, (size_t)n, "%s", w->ip);
	return 1;
}

void wifi_join_temp_end(void)
{
	char out[256];

	if (!g_temp_id[0]) return;
	wpa(out, sizeof out, "remove_network", g_temp_id, NULL, NULL);
	wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
	g_temp_id[0] = '\0';
	/* Not on the other handheld's network any more */
	wifi_heard(wifi_now_ms(), WIFI_CONNECTING, "", "");
	if (g_temp_was_off) {
		wifi_down();
		return;
	}
	/* Back to a saved network, as the supplicant picks one; the system's
	 * DHCP client asks it for a lease as it joins */
	wpa(out, sizeof out, "reassociate", NULL, NULL, NULL);
}

#else  /* host build: no radio, and the shelf still has to run */

bool wifi_dual_band(void) { return false; }
bool wifi_join_network(const wifi_net *net, const char *psk, int band)
{
	(void)net; (void)psk; (void)band; return false;
}

bool wifi_up(void) { return false; }
void wifi_down(void) { }
long wifi_down_begin(void) { return -1; }
int wifi_scan(wifi_net *out, int max) { (void)out; (void)max; return -1; }
int wifi_known(wifi_net *out, int max) { (void)out; (void)max; return 0; }
bool wifi_scanning(void) { return false; }
void wifi_scan_cancel(void) { }
bool wifi_scan_start(void) { return false; }
int wifi_scan_poll(void) { return -1; }
void wifi_scan_tend(void) { }
int wifi_scan_take(wifi_net *out, int max) { (void)out; (void)max; return 0; }
int wifi_scan_take_named(const char *prefix, wifi_net *out, int max)
{
	(void)prefix; (void)out; (void)max; return 0;
}
bool wifi_connect(const char *ssid, const char *psk)
{
	(void)ssid; (void)psk; return false;
}
wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap)
{
	if (ssid && ssid_cap) ssid[0] = '\0';
	if (ip && ip_cap) ip[0] = '\0';
	return WIFI_OFF;
}
int wifi_rejoining(void) { return 0; }
void wifi_rejoining_anew(void) { }
bool wifi_forget(const char *ssid) { (void)ssid; return false; }
bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	(void)ssid; (void)key_mgmt; (void)psk; return false;
}
bool wifi_join_temp(const char *ssid, const char *bssid, const char *psk)
{
	(void)ssid; (void)bssid; (void)psk; return false;
}
int  wifi_join_temp_poll(char *ip, int n) { (void)ip; (void)n; return -1; }
void wifi_join_temp_end(void) { }

#endif
