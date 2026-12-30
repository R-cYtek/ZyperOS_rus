/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Games' receiving end on the host (src/share.h): a handheld on its
 * home, over a scratch card, for tools/share-check.py.
 *
 *     build-native/share-serve CARD WEB NAME [space=FREE_BYTES] [card2=DIR]
 *                              [places] [refuse=PAGE_PATH_START...] [nodest=FOLDER]
 *
 * It listens (ZYPEROS_SHARE_PORT, else SHARE_PORT) and prints a line at each
 * change: "stage NAME", and while an offer is asked "row KIND STATE BYTES
 * TITLE PLACE" for each row and "take BYTES FREE", "addr ADDRESS" for where
 * the offer came from, and "landed FOLDER FILE"
 * as a game is in, "item ROOT PLACE NAME" as a plain item is. "card2=DIR"
 * is a handheld with a second card in at DIR (its state in the file
 * ZYPEROS_CARDSLOT_STATE names, as a check writes it: src/card2.h).
 * "places" and "refuse=" are the launcher's say on where a share may write
 * (place_ok): every place but the page paths that start with one refused,
 * each asked said on stderr as "place game|plain PATH"; with neither, no
 * say at all ("refuse PAGE_PATH_START" on stdin adds one while it runs).
 * "nodest=FOLDER" is a system this handheld has no folder for (dest
 * answers false). A line
 * on stdin is its player or the network (what it shows is said again
 * after each): "take", "no",
 * "card N", "close", "stopafter" (Stop After This, here), "peer ADDR" (the sender is there now), "cut" (every connection ended, as a network that went
 * ends them), "away" and "back" (nothing answered meanwhile, as a handheld
 * out of range), "cutclose N" (every connection ended, Cancel Now here as the
 * Nth request after that is answered, and as the next one is, its server gone
 * for good: by the requests alone, whatever the time between them). No SDL. */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "../src/card2io.h"
#include "../src/hare.h"
#include "../src/httpd.h"
#include "../src/i18n.h"
#include "../src/share.h"

static const char *const STAGE[] = { "off", "listening", "opening", "asking", "moving", "held", "done", "refused" };
static const char *const KIND[] = { "new", "checking", "same", "other", "no-room", "bios", "refused" };
static const char *const STATE[] = { "wait", "moving", "in", "skipped", "left" };
static unsigned long long g_space;
static const char *g_refuse[8], *g_nodest;
static int g_nrefuse;

static bool place_ok(const char *page, const char *game)
{
	fprintf(stderr, "place\t%s\t%s\n", game ? "game" : "plain", page);
	for (int i = 0; i < g_nrefuse; i++)
		if (!strncmp(page, g_refuse[i], strlen(g_refuse[i]))) return false;
	return true;
}

static bool dest(const char *folder, int card, char *out, size_t n)
{
	(void)card;
	if (!strcmp(folder, g_nodest)) return false;
	return snprintf(out, n, "roms/%s", folder) < (int)n;
}

static bool space(int card, unsigned long long *b)
{
	(void)card;
	*b = g_space;
	return true;
}

static void landed(const char *folder, const char *dir, const char *file)
{
	printf("landed\t%s\t%s\t%s\n", folder, dir, file);
	fflush(stdout);
}

static void item_landed(const char *root, const char *dir, const char *name)
{
	printf("item\t%s\t%s\t%s\n", root, dir, name);
	fflush(stdout);
}

static unsigned now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

static void cut_all(void)
{
	for (int fd = 3; fd < 1024; fd++) {
		struct sockaddr_storage a;
		socklen_t n = sizeof a;

		if (fd != httpd_fd() && getpeername(fd, (struct sockaddr *)&a, &n) == 0) shutdown(fd, SHUT_RDWR);
	}
}

/* "cutclose N": the requests still to answer before its next step, and those
 * answered as it began. A request is answered once its connection is closed:
 * the sender has one at a time, and says so in each */
static int g_close_after, g_close_step;
static unsigned long g_close_from;

static unsigned long answered(void)
{
	hare_stats st;

	hare_status(&st);
	return st.requests;
}

static void close_step(void)
{
	if (!g_close_step || httpd_conn_count() || answered() - g_close_from < (unsigned long)g_close_after) return;
	share_recv_close();                     /* Cancel Now, then the server gone */
	g_close_after++;
	g_close_step--;
}

int main(int argc, char **argv)
{
	static char said[32768], now_said[32768];
	char roms[1024], shared[1024];
	struct pollfd in = { .fd = 0, .events = POLLIN };
	share_recv_cfg cfg;
	bool away = false, card2 = false;

	if (argc < 4) {
		fprintf(stderr, "usage: %s CARD WEB NAME [space=BYTES] [card2=DIR]\n", argv[0]);
		return 2;
	}
	i18n_set(LANG_EN);
	snprintf(roms, sizeof roms, "%s/Roms", argv[1]);
	snprintf(shared, sizeof shared, "%s/.userdata/shared", argv[1]);
	memset(&cfg, 0, sizeof cfg);
	cfg.roms = roms;
	cfg.card = argv[1];
	cfg.shared = shared;
	cfg.web = argv[2];
	cfg.landed = landed;
	cfg.item_landed = item_landed;
	for (int i = 4; i < argc; i++) {
		if (!strncmp(argv[i], "space=", 6)) {
			g_space = strtoull(argv[i] + 6, NULL, 10);
			cfg.free = space;
		}
		if (!strcmp(argv[i], "places")) cfg.place_ok = place_ok;
		if (!strncmp(argv[i], "refuse=", 7) && g_nrefuse < 8) {
			g_refuse[g_nrefuse++] = argv[i] + 7;
			cfg.place_ok = place_ok;
		}
		if (!strncmp(argv[i], "nodest=", 7)) {
			g_nodest = argv[i] + 7;
			cfg.dest = dest;
		}
		if (!strncmp(argv[i], "card2=", 6)) {
			setenv("ZYPEROS_CARD2", argv[i] + 6, 1);
			card2io_mount(argv[i] + 6);
			card2 = true;
		}
	}
	share_recv_init(&cfg);
	share_recv_listen(true, argv[3]);
	printf("ready\n");
	fflush(stdout);
	for (;;) {
		share_row rows[64];
		char from[32];
		unsigned long long take = 0, freeb = 0;
		int n, k = 0;

		/* The second card's place, as the launcher says it before its
		 * server starts (hare_stop forgets it) */
		if (card2 && share_recv_stage_now() == SR_LISTENING) hare_set_card2("TF2", NULL);
		if (!away) {
			share_recv_tick(now_ms());
			if (share_recv_serving()) hare_poll();
			close_step();
		}
		/* What it shows, said once a change */
		k += snprintf(now_said + k, sizeof now_said - (size_t)k, "stage\t%s\n", STAGE[share_recv_stage_now()]);
		if (share_recv_stage_now() >= SR_OPENING)
			k += snprintf(now_said + k, sizeof now_said - (size_t)k, "addr\t%s\n", share_recv_addr());
		if (share_recv_stage_now() >= SR_ASKING) {
			n = share_recv_rows(from, sizeof from, rows, 64, &take, &freeb);
			for (int i = 0; i < n && k < (int)sizeof now_said - 400; i++)
				k += snprintf(now_said + k, sizeof now_said - (size_t)k, "row\t%s\t%s\t%llu\t%s\t%s\n",
				              KIND[rows[i].kind], STATE[rows[i].state], rows[i].bytes, rows[i].title,
				              rows[i].place);
			if (k < (int)sizeof now_said - 64)
				k += snprintf(now_said + k, sizeof now_said - (size_t)k, "take\t%llu\t%llu\tfrom\t%s\n", take, freeb, from);
		}
		if (strcmp(now_said, said)) {
			snprintf(said, sizeof said, "%s", now_said);
			fputs(said, stdout);
			printf("--\n");
			fflush(stdout);
		}
		if (poll(&in, 1, 4) > 0) {
			char b[64];
			ssize_t r = read(0, b, sizeof b - 1);

			if (r <= 0) break;
			b[r] = '\0';
			if (!strncmp(b, "take", 4)) printf("took\t%d\n", share_recv_take());
			if (!strncmp(b, "no", 2)) share_recv_no();
			if (!strncmp(b, "card ", 5)) share_recv_card(atoi(b + 5));
			if (!strncmp(b, "close", 5)) share_recv_close();
			if (!strncmp(b, "stopafter", 9)) share_recv_stop_after();
			if (!strncmp(b, "peer ", 5)) {
				b[strcspn(b, "\n")] = '\0';
				share_recv_peer(b + 5);
			}
			/* The launcher's say changed while the question is up */
			if (!strncmp(b, "refuse ", 7) && g_nrefuse < 8) {
				b[strcspn(b, "\n")] = '\0';
				g_refuse[g_nrefuse++] = strdup(b + 7);
			}
			if (strstr(b, "cut")) cut_all();
			if (!strncmp(b, "cutclose ", 9)) {
				g_close_after = atoi(b + 9);
				g_close_step = 2;
				g_close_from = answered();
			}
			if (strstr(b, "away")) away = true;
			if (strstr(b, "back")) away = false;
			/* What it shows now, said again after each line */
			said[0] = '\0';
			fflush(stdout);
		}
	}
	share_recv_close();
	return 0;
}
