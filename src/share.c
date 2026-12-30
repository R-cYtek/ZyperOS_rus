/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Games' engine, both ends. See share.h for the protocol. */
#include "share.h"
#include "card2.h"
#include "card2io.h"
#include "hare.h"
#include "httpd.h"
#include "shareopen.h"
#include "xfer.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#define REL_MAX       512
#define LIST_MAX      (1024 * 1024)  /* an offer's list, or its sums, at most */
#define OPEN_MS       10000u         /* an offer named whose list never came */
#define QUERY_MAX     512            /* src/httpd.c keeps a request's query in this many
                                      * bytes, and cuts a longer one without a word */
#define NETS_MAX      8              /* the networks WHO is asked on at once */
#define WORD          "ZSHARE1"
#define RECEIVED      "received"     /* xfer.h's place for what has no root there */

typedef struct {
	char root[8];                /* "roms" or "bios"; a plain item's root, or "card" */
	char rel[REL_MAX];           /* under it, as the sender's card has it */
	unsigned long long size;
	long long mod;
	int row;
	char abs[REL_MAX + 256];     /* the sender's file; the receiver's place for it */
	char dest[REL_MAX + 64];     /* the receiver's page path for it */
	bool plain;                  /* the sender's: a plain item's file (mine_open) */
	bool take, in;
	unsigned long crc_here, crc_there;
	bool has_here, has_there;
	bool asked;                  /* its sum is wanted: the receiver's, to compare; the
	                              * sender's, by the answer in hand */
	bool keep;                   /* it stays out: a plain item's file where another copy
	                              * is, or whose place is none to write to; a game's
	                              * cover or video where there is one */
} sfile;

typedef struct {
	char file[REL_MAX];          /* a game's launch path, under its folder; a
	                              * plain item's path under its root */
	char tag[16];
	char root[8];                /* a plain item's root */
	bool item, folder;           /* a plain item; one that is a folder */
	bool full;                   /* a plain item past the card's room */
	bool bios;                   /* a BIOS file's row */
	bool no;                     /* a file of it has no place here: refused whole */
	bool part;                   /* a game some of whose files are here and the rest not:
	                              * the rest goes when the ones here are the same */
	bool other;                  /* ...and they were not, by their sums */
} srow_key;

/* A row's kind, as the receiver says it to the sender */
static const char *const KIND_WORD[] = { "new", "checking", "same", "other", "no-room", "bios", "refused" };

static unsigned now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

static int share_port(void)
{
	const char *p = getenv("ZYPEROS_SHARE_PORT");

	return p && *p ? atoi(p) : SHARE_PORT;
}

/* How long an offer waits for a sender that went, and an end for somebody
 * to close it. tools/share-check.py's cases of both set it shorter; never
 * set on a handheld. */
static unsigned gone_ms(void)
{
	const char *p = getenv("ZYPEROS_SHARE_GONE_MS");

	return p && *p ? (unsigned)atoi(p) : SHARE_GONE_MS;
}

/* How long a send waits for the other one. tools/share-check.py's case of a
 * receiver that takes nothing sets it shorter; never set on a handheld. */
static unsigned pause_ms(void)
{
	const char *p = getenv("ZYPEROS_SHARE_PAUSE_MS");

	return p && *p ? (unsigned)atoi(p) : HARE_PAUSE_MS;
}

static void say(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "share: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

/* A name or a path from the other handheld: no control character, no tab */
static bool clean(const char *s)
{
	for (; *s; s++)
		if ((unsigned char)*s < 0x20 || *s == 0x7f) return false;
	return true;
}

/* A path under a root: not empty, not absolute, no "." or ".." part, no
 * backslash. xfer_resolve checks it again where it lands. */
static bool rel_ok(const char *rel)
{
	const char *p = rel;

	if (!*rel || *rel == '/' || strchr(rel, '\\') || !clean(rel) || strlen(rel) >= REL_MAX) return false;
	while (*p) {
		const char *e = strchr(p, '/');
		size_t n = e ? (size_t)(e - p) : strlen(p);

		if (n == 0 || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return false;
		p += n;
		if (*p == '/') p++;
	}
	return true;
}

/* A name of a plain item, or on the way to one of its files: no dot file or
 * dot folder, and a name a card can keep (xfer_name_ok) */
static bool plain_name_ok(const char *seg, size_t n)
{
	char name[XFER_NAME_MAX + 1];

	if (!n || n > XFER_NAME_MAX || seg[0] == '.') return false;
	memcpy(name, seg, n);
	name[n] = '\0';
	return xfer_name_ok(name);
}

/* A plain item's path under its root, or a file's: rel_ok, every name of it
 * a plain one */
static bool plain_rel_ok(const char *rel)
{
	if (!rel_ok(rel)) return false;
	while (*rel) {
		size_t n = strcspn(rel, "/");

		if (!plain_name_ok(rel, n)) return false;
		rel += n;
		if (*rel == '/') rel++;
	}
	return true;
}

/* The roots a plain item goes by: File Transfer's names for them (xfer.h),
 * never "states"; "card" is anywhere else on the card, which lands in
 * Received */
static bool item_root_ok(const char *root)
{
	static const char *const ok[] = { "roms", "music", "books", "videos", "bgm", "bios", "saves", "card2", "card" };

	for (size_t i = 0; i < sizeof ok / sizeof ok[0]; i++)
		if (!strcmp(root, ok[i])) return true;
	return false;
}

/* What Share never sends from a card's top, and never takes a list that
 * names, a file or a folder, by its first name: a dot name; ZyperOS, and with
 * a dot and more what an update keeps beside it (ZyperOS.next, .prev, .swap),
 * or a dash and more what the system writes there under its own name (the
 * logs Report a Bug saves); TortOS, the apps', the emulators' and the
 * launcher's data. A second card's too: one that was a system card has them,
 * and no folder of games goes by one of these names (systems.cfg). In any
 * case: a vfat card opens "zyperos" as ZyperOS.
 *
 * THE SAME RULE as src/cardown.h's cardown_sent, which the apps' side of a
 * send asks, name for name; that header is not in this tree yet. Once it is,
 * this asks cardown_sent itself and the names here go. */
static bool top_refused(const char *rel)
{
	static const char *const no[] = { "TortOS", "Apps", "Developer", "Emulators", "Save States" };
	static const char stem[] = "ZyperOS";
	const size_t n = strcspn(rel, "/"), s = sizeof stem - 1;

	if (!n || rel[0] == '.') return true;
	if (n >= s && !strncasecmp(rel, stem, s) && (n == s || rel[s] == '.' || rel[s] == '-')) return true;
	for (size_t i = 0; i < sizeof no / sizeof no[0]; i++)
		if (strlen(no[i]) == n && !strncasecmp(rel, no[i], n)) return true;
	return false;
}

/* A plain item's root and its path under it, as both ends check them: PATH
 * a plain path, empty only for a root's own folder sent whole, and never
 * one of a card's own folders */
static bool item_ok(const char *root, const char *path)
{
	bool loose = !strcmp(root, "card") || !strcmp(root, "card2");

	if (!item_root_ok(root)) return false;
	if (!*path) return !loose;
	return plain_rel_ok(path) && !(loose && top_refused(path));
}

/* Where a plain file lands on the other card, as a page path: in its root at
 * its own path; with no root there for it ("card", or the second card when
 * the other one has none in), in Received from the item's own name down.
 * `item` is the item's path under the root and `rel` the file's, which is
 * `item` or below it. */
static bool item_dest(const char *root, const char *item, const char *rel, bool card2_in, char *out, size_t n)
{
	const char *name = strrchr(item, '/');

	if (strcmp(root, "card") != 0 && (strcmp(root, "card2") != 0 || card2_in))
		return snprintf(out, n, "%s/%s", root, rel) < (int)n;
	name = name ? name + 1 : item;
	return snprintf(out, n, RECEIVED "/%s", rel + (name - item)) < (int)n;
}

/* `s`, or its first `len` bytes, into `out`: cut at a whole character when
 * it does not fit */
static void put_cut(char *out, size_t n, const char *s, size_t len)
{
	if (len >= n) {
		len = n - 1;
		while (len && ((unsigned char)s[len] & 0xC0) == 0x80) len--;
	}
	memcpy(out, s, len);
	out[len] = '\0';
}

/* The folder a plain item lands in, as a page path, for its row */
static void item_place(const char *root, const char *item, bool card2_in, char *out, size_t n)
{
	char dest[REL_MAX + 64];

	out[0] = '\0';
	if (!*item) {
		put_cut(out, n, root, strlen(root));
		return;
	}
	if (!item_dest(root, item, item, card2_in, dest, sizeof dest)) return;
	put_cut(out, n, dest, (size_t)(strrchr(dest, '/') - dest));
}

/* A path as a link from one handheld to the other spells it: letters,
 * digits, -_.~ and the slashes as they are, and so is every byte of a
 * character past ASCII; the rest as escapes. A browser would escape those
 * bytes too, three for one. The server reads them as they are, and a
 * request's query has QUERY_MAX bytes: a name in Japanese written as
 * escapes ran out of them at some forty characters, path and all. */
static void url_enc(const char *s, char *out, size_t n)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t o = 0;

	for (; *s && o + 4 < n; s++) {
		unsigned char c = (unsigned char)*s;

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		    c == '-' || c == '_' || c == '.' || c == '~' || c == '/' || c >= 0x80) out[o++] = (char)c;
		else { out[o++] = '%'; out[o++] = hex[c >> 4]; out[o++] = hex[c & 15]; }
	}
	out[o] = '\0';
}

/* A NAME IN A LIST IS PLAIN BYTES, never an escape: nothing here decodes
 * one. A page path this file keeps (a file's `dest`) is those bytes, and it
 * is what the launcher is asked about (place_ok), what share_allowed
 * compares with the path the sender's PUT names (decoded by the server, so
 * the same bytes), and what is written. xfer_resolve decodes what it is
 * given, once, so the path is spelled as a link spells it first: the one
 * decode gives back these very bytes. A file named "a%20b" lands as
 * "a%20b", and one sent as "%2ehidden" is that name to every check and on
 * the card, never ".hidden". */
static bool page_resolve(const char *page, char *abs, size_t n)
{
	char enc[3 * (REL_MAX + 64) + 8];

	if (strlen(page) >= REL_MAX + 64) return false;
	url_enc(page, enc, sizeof enc);
	return xfer_resolve(enc, abs, n);
}

/* Whether the sender's request for a file fits the server: its query, as
 * send_file writes it (the path as a link, the file's size and time, the
 * byte it goes on from), in what the server keeps of one. A file whose
 * names are too long for that could be offered and never sent, the send
 * asking for it again and again. */
static bool link_fits(const char *page, unsigned long long size, long long mod)
{
	char enc[3 * (REL_MAX + 64) + 8];

	if (strlen(page) >= REL_MAX + 64) return false;
	url_enc(page, enc, sizeof enc);
	return snprintf(NULL, 0, "p=%s&size=%llu&mod=%lld&from=%llu", enc, size, mod, size) < QUERY_MAX;
}

/* A sum of sizes a peer named: it stops at the most there is, never wraps
 * round to a small one that fits */
static unsigned long long add_sat(unsigned long long a, unsigned long long b)
{
	return a > ULLONG_MAX - b ? ULLONG_MAX : a + b;
}

/* Fields of a tab-separated line, in place: how many */
static int fields(char *line, char **out, int max)
{
	int n = 0;

	while (n < max) {
		char *t = strchr(line, '\t');

		out[n++] = line;
		if (!t) break;
		*t = '\0';
		line = t + 1;
	}
	return n;
}

/* A whole number the other handheld wrote, from `s` to `end`: digits alone,
 * and `max` at most. Anything else is no number of its, never a nearby one. */
static bool num_in(const char *s, const char *end, unsigned long long max, unsigned long long *out)
{
	unsigned long long v = 0;

	if (s >= end) return false;
	for (; s < end; s++) {
		unsigned long long d = (unsigned long long)(*s - '0');

		if (*s < '0' || *s > '9' || d > max || v > (max - d) / 10) return false;
		v = v * 10 + d;
	}
	*out = v;
	return true;
}

/* A file's size and its time in a list, the time with a minus before 1970 */
static bool stamp_in(const char *size, const char *mod, sfile *f)
{
	bool before = *mod == '-';
	unsigned long long t;

	if (!num_in(size, size + strlen(size), ULLONG_MAX, &f->size)) return false;
	mod += before;
	if (!num_in(mod, mod + strlen(mod), LLONG_MAX, &t)) return false;
	f->mod = before ? -(long long)t : (long long)t;
	return true;
}

/* An index the other handheld wrote, of a list of `count`: -1 for none of it */
static int index_in(const char *s, const char *end, int count)
{
	unsigned long long v;

	return count > 0 && num_in(s, end, (unsigned long long)count - 1, &v) ? (int)v : -1;
}

/* The sum of what is open at `fd`, which it closes; 0 for -1 */
static unsigned long file_crc(int fd, const volatile bool *cancel)
{
	unsigned char buf[1 << 16];     /* each end can sum at once, on its own thread */
	unsigned long crc = crc32(0L, Z_NULL, 0);
	ssize_t got;
	/* tools/share-check.py's big game, whose sum takes long; never set on
	 * a handheld */
	const char *slow = getenv("ZYPEROS_SHARE_SUM_MS");
	int chunk_ms = slow ? atoi(slow) : 0;

	if (fd < 0) return 0;
	while ((got = read(fd, buf, sizeof buf)) > 0 && !*cancel) {
		if (chunk_ms > 0) usleep((useconds_t)chunk_ms * 1000);
		crc = crc32(crc, buf, (uInt)got);
	}
	close(fd);
	return crc;
}

/* ---- datagrams ----------------------------------------------------------- */

static int udp_open(int port)
{
	struct sockaddr_in a;
	int one = 1, s = socket(AF_INET, SOCK_DGRAM, 0);

	if (s < 0) return -1;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		return -1;
	}
	return s;
}

int share_broadcasts(char out[][16], int max)
{
	struct ifaddrs *all = NULL;
	int n = 0;

	if (getifaddrs(&all) != 0) return 0;
	for (struct ifaddrs *a = all; a && n < max; a = a->ifa_next) {
		char to[16];
		int i;

		if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || !(a->ifa_flags & IFF_UP) ||
		    (a->ifa_flags & IFF_LOOPBACK) || !(a->ifa_flags & IFF_BROADCAST) || !a->ifa_broadaddr ||
		    !inet_ntop(AF_INET, &((struct sockaddr_in *)a->ifa_broadaddr)->sin_addr, to, sizeof to))
			continue;
		/* Two addresses of one network: asked once */
		for (i = 0; i < n; i++) if (!strcmp(out[i], to)) break;
		if (i == n) snprintf(out[n++], 16, "%s", to);
	}
	freeifaddrs(all);
	return n;
}

/* "ZSHARE1<TAB>word<TAB>fields...", to `addr`; NULL: everyone, on every
 * network this handheld is on (share_broadcasts), each by its own broadcast
 * address. A network that will not take it does not keep it from the
 * others: nothing waits on a datagram, and the next WHO asks again. */
static void udp_say(int s, const char *addr, int port, const char *word, const char *fmt, ...)
{
	struct sockaddr_in a;
	char msg[512], rest[512] = "";
	va_list ap;
	int n;

	if (s < 0) return;
	if (fmt) {
		va_start(ap, fmt);
		n = vsnprintf(rest, sizeof rest, fmt, ap);
		va_end(ap);
		if (n < 0 || (size_t)n >= sizeof rest) return;
	}
	n = snprintf(msg, sizeof msg, WORD "\t%s%s%s", word, fmt ? "\t" : "", rest);
	if (n <= 0 || (size_t)n >= sizeof msg) return;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	if (!addr) {
		char to[NETS_MAX][16];
		int nets = share_broadcasts(to, NETS_MAX);

		for (int i = 0; i < nets; i++)
			if (inet_pton(AF_INET, to[i], &a.sin_addr) == 1)
				sendto(s, msg, (size_t)n, 0, (struct sockaddr *)&a, sizeof a);
		return;
	}
	if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) return;
	sendto(s, msg, (size_t)n, 0, (struct sockaddr *)&a, sizeof a);
}

/* One datagram: its word's fields after "ZSHARE1", the sender's address and
 * port; -1 for none waiting, 0 for one that is not ours */
static int udp_read(int s, char *buf, size_t bn, char **f, int max, char *from, int *fport)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	ssize_t n;

	if (s < 0) return -1;
	n = recvfrom(s, buf, bn - 1, 0, (struct sockaddr *)&a, &al);
	if (n <= 0) return -1;
	buf[n] = '\0';
	if (n && buf[n - 1] == '\n') buf[n - 1] = '\0';
	if (!inet_ntop(AF_INET, &a.sin_addr, from, 16)) return 0;
	*fport = ntohs(a.sin_port);
	if (strncmp(buf, WORD "\t", sizeof WORD)) return 0;
	return fields(buf + sizeof WORD, f, max);
}

/* ======================================================================== */
/* ---- the receiving end ---------------------------------------------------- */

static struct {
	share_recv_cfg cfg;
	bool listen;
	char self[SHARE_NAME_MAX];
	int udp;
	share_recv_stage stage;
	unsigned since, seen;                    /* the stage's start; the sender's last request */
	char from[SHARE_NAME_MAX], addr[16], offer[24];
	char token[40];
	sfile *f;
	int nf;
	share_row rows[SHARE_GAMES + 8];
	srow_key keys[SHARE_GAMES + 8];
	int nrows;
	int card;
	char card2[48];                          /* the second card in the slot at Take Them */
	unsigned long long take, free;
	int ntake;                               /* the files that go */
	unsigned long long moved;                /* bytes in, at the last pass */
	unsigned last_move;
	bool stopped;
	bool ending, told;                       /* Cancel Now here while files moved: over, and
	                                          * the server kept until the sender has heard */
	bool peer_said;                          /* `addr` is one said later (share_recv_peer): taken
	                                          * only with the token */
	bool stop_after;                         /* Stop After This here: only the row in hand goes on */
	bool no_list;                            /* the list that came is none: the offer ends once that is said */
	int hand;                                /* that row, -1 for none */
	/* Not Now: its sender's address, and since when it listens again */
	char quiet[16];
	unsigned quiet_since;
	bool quiet_on;
	/* the sums of the files that may be the same, on a thread */
	pthread_t sum_th;
	bool sum_running;
	volatile bool sum_cancel;
	pthread_mutex_t mu;
	char list_path[96];
} R = { .udp = -1, .mu = PTHREAD_MUTEX_INITIALIZER };

void share_recv_init(const share_recv_cfg *cfg)
{
	R.cfg = *cfg;
	/* File Transfer's roots over this card, from now and not from its
	 * server's first start: the sending end finds the place of a path it
	 * is given by them (share_send_paths) */
	if (cfg->roms && cfg->card && cfg->shared) xfer_init(cfg->roms, cfg->card, cfg->shared);
	snprintf(R.list_path, sizeof R.list_path, "/tmp/zyperos-share-list-%d", (int)getpid());
}

bool share_recv_serving(void)
{
	return R.stage >= SR_OPENING;
}

share_recv_stage share_recv_stage_now(void)
{
	return R.stage;
}

static void sums_stop(void)
{
	if (!R.sum_running) return;
	R.sum_cancel = true;
	pthread_join(R.sum_th, NULL);
	R.sum_running = false;
	R.sum_cancel = false;
}

static void recv_forget(void)
{
	sums_stop();
	free(R.f);
	R.f = NULL;
	R.nf = R.nrows = 0;
	R.offer[0] = R.from[0] = R.addr[0] = '\0';
	R.take = R.free = R.moved = 0;
	R.ntake = 0;
	R.stopped = R.ending = R.told = R.stop_after = R.peer_said = R.no_list = false;
	R.hand = -1;
	memset(R.token, 0, sizeof R.token);
}

void share_recv_close(void)
{
	/* Cancel Now while files move: the file on its way ended and its part
	 * deleted now, and the share over. But the server stays for the sender
	 * to be told so by its next request (the answer "over"), and closes
	 * when it has said it heard (/share/end) or is out of reach
	 * (SHARE_HELD_MS): share_recv_tick. A server closed at once looked to
	 * the sender like a network that went, and it waited HARE_PAUSE_MS. */
	if (R.stage == SR_MOVING || R.stage == SR_HELD) {
		hare_drop_paused();
		R.stage = SR_DONE;
		R.stopped = R.ending = true;
		R.since = now_ms();
		return;
	}
	/* Not Now, said: its sender's next offer waits (recv_datagrams) */
	if (R.stage == SR_REFUSED) {
		snprintf(R.quiet, sizeof R.quiet, "%s", R.addr);
		R.quiet_since = now_ms();
		R.quiet_on = true;
	}
	if (R.stage >= SR_OPENING) {
		/* Cancel Now's part, or a broken one nobody will go on with */
		hare_drop_paused();
		hare_stop();
		unlink(R.list_path);
	}
	recv_forget();
	R.stage = R.listen ? SR_LISTENING : SR_OFF;
	R.since = now_ms();
}

void share_recv_listen(bool on, const char *self)
{
	if (self) snprintf(R.self, sizeof R.self, "%s", self);
	R.listen = on;
	if (on && R.udp < 0) R.udp = udp_open(share_port());
	if (!on && R.stage <= SR_LISTENING) {
		if (R.udp >= 0) close(R.udp);
		R.udp = -1;
		R.stage = SR_OFF;
	}
	if (on && R.stage == SR_OFF && R.udp >= 0) R.stage = SR_LISTENING;
}

/* The page path a system's folder has on the card the player picked */
static bool dest_dir(const char *folder, char *out, size_t n)
{
	if (R.cfg.dest) return R.cfg.dest(folder, R.card, out, n);
	return snprintf(out, n, "roms/%s", folder) < (int)n;
}

/* A card's room: 0 the System Card, 1 the Second Card */
static unsigned long long card_free(int card)
{
	char second[REL_MAX + 256];
	unsigned long long b = 0;
	struct statvfs v;

	if (R.cfg.free) return R.cfg.free(card, &b) ? b : 0;
	if (statvfs(card == 1 && page_resolve("card2", second, sizeof second) ? second : R.cfg.roms, &v) != 0) return 0;
	return (unsigned long long)v.f_bavail * v.f_frsize;
}

/* The bytes of a row's files, all of them */
static unsigned long long row_size(int i)
{
	unsigned long long n = 0;

	for (int j = 0; j < R.nf; j++) if (R.f[j].row == i) n = add_sat(n, R.f[j].size);
	return n;
}

static bool exists_as(const char *abs, unsigned long long *size)
{
	struct stat st;

	if (card2io_lstat(abs, &st) != 0 || !S_ISREG(st.st_mode)) return false;
	*size = (unsigned long long)st.st_size;
	return true;
}

static void *sums_run(void *arg)
{
	(void)arg;
	for (int i = 0; i < R.nf && !R.sum_cancel; i++) {
		unsigned long c;

		pthread_mutex_lock(&R.mu);
		if (!R.f[i].asked || R.f[i].has_here) { pthread_mutex_unlock(&R.mu); continue; }
		pthread_mutex_unlock(&R.mu);
		c = file_crc(card2io_open(R.f[i].abs, O_RDONLY, 0), &R.sum_cancel);
		pthread_mutex_lock(&R.mu);
		R.f[i].crc_here = c;
		R.f[i].has_here = !R.sum_cancel;
		pthread_mutex_unlock(&R.mu);
	}
	return NULL;
}

/* Whether a name on the way to a plain file's place, from its root down, is
 * there and is no folder: a file, or a link on a card that has them. Nothing
 * is written through one. */
static bool way_blocked(const sfile *f)
{
	char root[REL_MAX + 256], path[REL_MAX + 256];
	const char *slash = strchr(f->dest, '/');
	struct stat st;
	size_t at;

	if (!slash) return true;
	snprintf(path, sizeof path, "%.*s", (int)(slash - f->dest), f->dest);
	if (!page_resolve(path, root, sizeof root)) return true;
	at = strlen(root);
	snprintf(path, sizeof path, "%s", f->abs);
	if (strncmp(path, root, at) != 0 || path[at] != '/') return true;
	for (char *p = path + at; p; p = strchr(p + 1, '/')) {
		int got;

		*p = '\0';
		got = card2io_lstat(path, &st);
		*p = '/';
		/* Not there: nothing below it is either. Else the card would not
		 * say, and what it will not say is not written to. */
		if (got != 0) return errno != ENOENT;
		if (!S_ISDIR(st.st_mode)) return true;
	}
	return false;
}

/* A plain item's kind from its files: new when any goes, Already here when
 * all are the same, Another copy here otherwise; checking while a sum is
 * missing */
static share_game_kind item_kind(int i)
{
	bool goes = false, other = false, wait = false;

	if (R.keys[i].full) return SG_NO_ROOM;
	for (int j = 0; j < R.nf; j++) {
		const sfile *f = &R.f[j];

		if (f->row != i) continue;
		if (f->asked) {
			if (!f->has_here || !f->has_there) wait = true;
			else if (f->crc_here != f->crc_there) other = true;
		} else if (f->keep) {
			other = true;
		} else {
			goes = true;
		}
	}
	return wait ? SG_CHECKING : goes ? SG_NEW : other ? SG_OTHER : SG_SAME;
}

/* A plain item whose every file has a place here, against the card, a file
 * at a time: one that is not there goes; one there at the same size is
 * summed on both ends; one there at another size, or that is no file, or
 * with a name on its way that is no folder, stays out. Its bytes are the
 * bytes that go. */
static void item_judge(int i)
{
	share_row *r = &R.rows[i];
	char dir[REL_MAX + 256] = "";
	bool blocked = false;

	r->bytes = 0;
	R.keys[i].full = false;
	for (int j = 0; j < R.nf; j++) {
		sfile *f = &R.f[j];
		struct stat st;
		size_t at;

		if (f->row != i) continue;
		/* The way to its folder, looked at once for the files of one */
		at = (size_t)(strrchr(f->abs, '/') - f->abs);
		if (strlen(dir) != at || strncmp(dir, f->abs, at) != 0) {
			snprintf(dir, sizeof dir, "%.*s", (int)at, f->abs);
			blocked = way_blocked(f);
		}
		if (blocked) f->keep = true;
		else if (card2io_lstat(f->abs, &st) != 0) f->keep = errno != ENOENT;
		else if (!S_ISREG(st.st_mode) || (unsigned long long)st.st_size != f->size) f->keep = true;
		else f->asked = true;
		/* A second file for one place: the first is the one that may go */
		for (int k = 0; k < j && !f->keep; k++)
			if (R.f[k].dest[0] && !strcmp(R.f[k].dest, f->dest)) {
				f->keep = true;
				f->asked = false;
			}
		if (!f->keep && !f->asked) r->bytes = add_sat(r->bytes, f->size);
	}
}

/* A cover or a snap of a row's own system: Ports/.media/x.png */
static bool cover_of(const share_row *r, const sfile *f)
{
	const size_t n = strlen(r->folder);

	return !strcmp(f->root, "roms") && !strncmp(f->rel, r->folder, n) && !strncmp(f->rel + n, "/.media/", 8);
}

/* A game whose every file has a place here, against the card. None of its
 * files there: new. All of them there at their sizes: their sums say whether
 * it is the same game. Some of them there at their sizes and the rest not
 * there at all, as a send that stopped or a power cut leaves it: the sums of
 * the ones there, and when they are the same bytes the rest goes, so a game
 * is never kept from coming by its own first half. Any file there at another
 * size, or that is no file: another copy, which stays as it is.
 *
 * Its cover and its video do not say which copy it is: the handheld makes a
 * cover smaller as it comes (src/artshrink.h), and a player picks another. One
 * that is there stays, one that is not goes with the rest. */
static void game_judge(int i)
{
	share_row *r = &R.rows[i];
	unsigned long long lacks = 0, have;
	char launch[REL_MAX + 64], abs[REL_MAX + 256];
	bool other = R.keys[i].other, listed = false, starts = false;
	int files = 0, there = 0, goes = 0, own = 0;
	const char *dot = strrchr(R.keys[i].file, '.');
	const bool program = dot && !strcasecmp(dot, ".sh");

	launch[0] = '\0';
	if (dest_dir(r->folder, launch, sizeof launch) &&
	    strlen(launch) + 1 + strlen(R.keys[i].file) < sizeof launch) {
		strcat(launch, "/");
		strcat(launch, R.keys[i].file);
	}
	for (int j = 0; j < R.nf; j++) {
		sfile *f = &R.f[j];
		struct stat st;

		if (f->row != i) continue;
		files++;
		/* A program's own folder can have a folder of that name too, and
		 * what is in that one is the program's */
		const bool art = program ? cover_of(r, f) : strstr(f->rel, "/.media/") != NULL;
		if (!strcmp(f->dest, launch)) listed = true;
		if (card2io_lstat(f->abs, &st) != 0) {
			/* Not there; else the card would not say, and what it will
			 * not say is not written to */
			if (errno != ENOENT) other = true;
			lacks = add_sat(lacks, f->size);
			goes++;
			if (!art) own++;
		} else if (art) {
			f->keep = true;
		} else if (!S_ISREG(st.st_mode) || (unsigned long long)st.st_size != f->size) {
			other = true;
		} else {
			f->asked = true;
			there++;
			if (!strcmp(f->dest, launch)) starts = true;
		}
	}
	/* A program's row (a port's): its script goes last, so with that on the
	 * card the port is whole, and a file the other one has more is not its
	 * rest but somebody's save, or one more program. A cover it lacks goes. */
	if (program && starts && own) other = true;
	/* Its launch file there, and none of the files it is sent with */
	if (!listed && page_resolve(launch, abs, sizeof abs) && exists_as(abs, &have)) other = true;
	if (other) {
		for (int j = 0; j < R.nf; j++) if (R.f[j].row == i) R.f[j].asked = false;
		r->kind = SG_OTHER;
		return;
	}
	r->kind = there ? SG_CHECKING : goes || !files ? SG_NEW : SG_SAME;
	R.keys[i].part = there && goes;
	if (goes) r->bytes = lacks;
}

/* Whether files of a game's row go, as far as is known: it is new, or the
 * rest of it goes unless a sum says otherwise */
static bool game_goes(int i)
{
	return !R.keys[i].item && (R.rows[i].kind == SG_NEW || (R.rows[i].kind == SG_CHECKING && R.keys[i].part));
}

/* Whether this handheld lets a share write a file at this page path: the
 * launcher's say (share.h's place_ok). With nobody to say, every place File
 * Transfer's rules allow, but a plain item never goes under bios/: files
 * there can be programs a system runs, and a BIOS file a game needs comes
 * as that game's own row. */
static bool place_free(const char *dest, const srow_key *row)
{
	if (R.cfg.place_ok) return R.cfg.place_ok(dest, row->item || row->bios ? NULL : row->file);
	return !(row->item && !strncmp(dest, "bios/", 5));
}

/* Each game against the card the player picked, each plain item against the
 * card its place is on, then the room. A row with a file that has no place
 * here is refused whole first: where a peer's files land is this handheld's
 * to say, never the list's. `again` is the same offer on the same card, a
 * game's sums just in: what they said of each game stands, and so do this
 * card's own sums. */
static void decide(bool again)
{
	bool card2_in = xfer_card2_state() == XFER_CARD2_IN;
	unsigned long long avail[2];
	bool asked_room[2] = { false, false };
	int i, j;

	sums_stop();
	R.free = card_free(R.card);
	R.take = 0;
	R.ntake = 0;
	for (i = 0; i < R.nrows; i++) {
		R.keys[i].no = R.keys[i].part = false;
		if (!again) R.keys[i].other = false;
	}
	for (i = 0; i < R.nf; i++) {
		sfile *f = &R.f[i];
		char dir[REL_MAX + 64], was[REL_MAX + 256];
		const bool summed = again && f->has_here;
		const char *rest;

		snprintf(was, sizeof was, "%s", f->abs);
		/* The sender's sum of a file stays, once it gave it: the file is
		 * its own, whichever card this one is judged against, and it
		 * answers for each file once */
		f->take = f->in = f->asked = f->has_here = f->keep = false;
		f->dest[0] = f->abs[0] = '\0';
		if (R.keys[f->row].item) {
			if (!item_dest(f->root, R.keys[f->row].file, f->rel, card2_in, f->dest, sizeof f->dest))
				f->dest[0] = '\0';
		} else if (!strcmp(f->root, "bios")) {
			snprintf(f->dest, sizeof f->dest, "bios/%s", f->rel);
		} else {
			share_row *r = &R.rows[f->row];

			rest = f->rel + strlen(r->folder) + 1;
			if (!dest_dir(r->folder, dir, sizeof dir) ||
			    snprintf(f->dest, sizeof f->dest, "%s/%s", dir, rest) >= (int)sizeof f->dest)
				f->dest[0] = '\0';
		}
		/* No folder here for its system, a place the launcher refuses, a
		 * path too long to ask the server for, or one File Transfer's
		 * rules refuse: its row is not taken */
		if (!f->dest[0] || !place_free(f->dest, &R.keys[f->row]) || !link_fits(f->dest, f->size, f->mod) ||
		    !page_resolve(f->dest, f->abs, sizeof f->abs)) {
			f->abs[0] = '\0';
			R.keys[f->row].no = true;
		}
		f->has_here = summed && !strcmp(was, f->abs);
	}
	for (i = 0; i < R.nrows; i++) {
		share_row *r = &R.rows[i];
		unsigned long long have;

		r->done = 0;
		r->state = SF_WAIT;
		r->place[0] = '\0';
		if (R.keys[i].item) {
			item_place(R.keys[i].root, R.keys[i].file, card2_in, r->place, sizeof r->place);
		} else if (R.keys[i].bios) {
			put_cut(r->place, sizeof r->place, "bios", 4);
		} else {
			char dir[REL_MAX + 64];

			if (dest_dir(r->folder, dir, sizeof dir)) put_cut(r->place, sizeof r->place, dir, strlen(dir));
		}
		if (!R.keys[i].item) r->bytes = row_size(i);
		/* Refused whole: nothing of it is summed, taken or given room */
		if (R.keys[i].no) {
			r->kind = SG_REFUSED;
			if (R.keys[i].item) r->bytes = 0;
			continue;
		}
		if (R.keys[i].item) {
			item_judge(i);
			continue;
		}
		if (!R.keys[i].bios) {
			game_judge(i);
			continue;
		}
		/* A BIOS file the other card has in any size stays its own */
		r->kind = SG_BIOS;
		for (j = 0; j < R.nf; j++)
			if (R.f[j].row == i && exists_as(R.f[j].abs, &have)) r->state = SF_SKIPPED;
	}
	/* The room: new games and plain items in the order sent while it holds
	 * (a game's on the card the player picked, an item's on the card its
	 * place is on), then each BIOS file for a game that goes */
	avail[R.card == 1] = R.free > (unsigned long long)HARE_RESERVE ? R.free - (unsigned long long)HARE_RESERVE : 0;
	asked_room[R.card == 1] = true;
	for (i = 0; i < R.nrows; i++) {
		share_row *r = &R.rows[i];
		int c = R.card == 1;

		if (r->kind == SG_REFUSED) continue;
		if (R.keys[i].item) c = card2_in && !strcmp(R.keys[i].root, "card2");
		else if (!game_goes(i)) continue;
		if (!asked_room[c]) {
			unsigned long long room = card_free(c);

			avail[c] = room > (unsigned long long)HARE_RESERVE ? room - (unsigned long long)HARE_RESERVE : 0;
			asked_room[c] = true;
		}
		if (R.keys[i].item) {
			/* An item that does not fit goes not at all, and none of its
			 * files is summed for nothing */
			R.keys[i].full = r->bytes > avail[c];
			for (j = 0; j < R.nf; j++) {
				if (R.f[j].row != i) continue;
				if (R.keys[i].full) R.f[j].asked = false;
				else if (!R.f[j].keep && !R.f[j].asked) R.f[j].take = true;
			}
			if (!R.keys[i].full) {
				avail[c] -= r->bytes;
				R.take = add_sat(R.take, r->bytes);
			}
			r->kind = item_kind(i);
			continue;
		}
		if (r->bytes > avail[c]) {
			r->kind = SG_NO_ROOM;
			for (j = 0; j < R.nf; j++) if (R.f[j].row == i) R.f[j].asked = false;
			continue;
		}
		avail[c] -= r->bytes;
		R.take = add_sat(R.take, r->bytes);
		for (j = 0; j < R.nf; j++)
			if (R.f[j].row == i && !R.f[j].asked && !R.f[j].keep) R.f[j].take = true;
	}
	for (i = 0; i < R.nrows; i++) {
		share_row *r = &R.rows[i];
		int c = R.card == 1;
		bool wanted = false;

		if (r->kind != SG_BIOS || r->state == SF_SKIPPED) continue;
		for (j = 0; j < R.nrows; j++)
			if (!R.keys[j].bios && game_goes(j) && !strcmp(R.rows[j].folder, r->folder)) wanted = true;
		if (!wanted || r->bytes > avail[c]) { r->state = SF_SKIPPED; continue; }
		avail[c] -= r->bytes;
		R.take = add_sat(R.take, r->bytes);
		for (j = 0; j < R.nf; j++) if (R.f[j].row == i) R.f[j].take = true;
	}
	for (i = 0; i < R.nf; i++) if (R.f[i].take) R.ntake++;
	R.sum_cancel = false;
	R.sum_running = pthread_create(&R.sum_th, NULL, sums_run, NULL) == 0;
}

/* The sums in: a game whose every file that is here has both is the same or
 * another copy; the same with files that are not here, those go. True when a
 * game the rest of which was to go is another copy after all. */
static bool sums_look(void)
{
	bool stays = false;

	pthread_mutex_lock(&R.mu);
	for (int i = 0; i < R.nrows; i++) {
		share_row *r = &R.rows[i];
		bool known = true, same = true;

		if (r->kind != SG_CHECKING) continue;
		/* A plain item is settled a file at a time */
		if (R.keys[i].item) {
			r->kind = item_kind(i);
			continue;
		}
		for (int j = 0; j < R.nf; j++) {
			if (R.f[j].row != i || !R.f[j].asked) continue;
			if (!R.f[j].has_here || !R.f[j].has_there) { known = false; break; }
			if (R.f[j].crc_here != R.f[j].crc_there) same = false;
		}
		if (!known) continue;
		if (same) {
			r->kind = R.keys[i].part ? SG_NEW : SG_SAME;
		} else {
			r->kind = SG_OTHER;
			if (R.keys[i].part) R.keys[i].other = stays = true;
		}
	}
	pthread_mutex_unlock(&R.mu);
	return stays;
}

/* A game found to be another copy gives back the room and the BIOS file it was
 * given: the offer is judged again without it, once for each at most, and the
 * sums that are in settle the others at once */
static void sums_settle(void)
{
	while (sums_look()) decide(true);
}

/* The offer's list (share.h): "ZSHARE1<TAB>name", then a "game" line and
 * its "file" lines, "bios" lines, and for plain files and folders an "item"
 * line and its "file" lines */
static bool parse_list(const char *path)
{
	FILE *fp = fopen(path, "r");
	static char line[4 * REL_MAX];
	char *fl[8];
	int n, cur = -1, cur_files = 0;
	bool ok = true, first = true;

	if (!fp) return false;
	free(R.f);
	R.f = calloc(SHARE_FILES, sizeof *R.f);
	R.nf = R.nrows = 0;
	if (!R.f) { fclose(fp); return false; }
	while (ok && fgets(line, sizeof line, fp)) {
		size_t len = strlen(line);

		if (len && line[len - 1] == '\n') line[--len] = '\0';
		n = fields(line, fl, 8);
		if (first) {
			first = false;
			ok = n >= 1 && !strcmp(fl[0], WORD);
			continue;
		}
		if (!strcmp(fl[0], "game") && n == 5) {
			share_row *r;

			if (R.nrows >= SHARE_GAMES || !clean(fl[1]) || !rel_ok(fl[2]) || strchr(fl[2], '/') ||
			    strlen(fl[2]) >= sizeof r->folder || !clean(fl[3]) || !rel_ok(fl[4])) { ok = false; break; }
			cur = R.nrows++;
			r = &R.rows[cur];
			memset(r, 0, sizeof *r);
			memset(&R.keys[cur], 0, sizeof R.keys[cur]);
			put_cut(r->title, sizeof r->title, fl[1], strlen(fl[1]));
			snprintf(r->folder, sizeof r->folder, "%s", fl[2]);
			snprintf(R.keys[cur].tag, sizeof R.keys[cur].tag, "%s", fl[3]);
			snprintf(R.keys[cur].file, sizeof R.keys[cur].file, "%s", fl[4]);
			r->kind = SG_NEW;
		} else if (!strcmp(fl[0], "item") && n == 4) {
			bool folder = !strcmp(fl[3], "folder");
			char at[REL_MAX + 256];
			const char *name;
			share_row *r;

			/* A root's name or "card", a plain path under it, a file or
			 * a folder: anything else is no sender's list */
			if (R.nrows >= SHARE_GAMES || (!folder && strcmp(fl[3], "file")) || !item_ok(fl[1], fl[2]) ||
			    (!*fl[2] && !folder)) { ok = false; break; }
			cur = R.nrows++;
			cur_files = 0;
			r = &R.rows[cur];
			memset(r, 0, sizeof *r);
			memset(&R.keys[cur], 0, sizeof R.keys[cur]);
			snprintf(R.keys[cur].root, sizeof R.keys[cur].root, "%s", fl[1]);
			snprintf(R.keys[cur].file, sizeof R.keys[cur].file, "%s", fl[2]);
			R.keys[cur].item = true;
			R.keys[cur].folder = folder;
			/* Its name; a root's own folder sent whole: the root's here */
			name = strrchr(fl[2], '/') ? strrchr(fl[2], '/') + 1 : fl[2];
			if (!*name && page_resolve(fl[1], at, sizeof at)) name = strrchr(at, '/') ? strrchr(at, '/') + 1 : at;
			put_cut(r->title, sizeof r->title, name, strlen(name));
			r->kind = SG_NEW;
		} else if (!strcmp(fl[0], "file") && n == 5 && cur >= 0 && R.keys[cur].item) {
			const char *item = R.keys[cur].file;
			size_t in = strlen(item);
			sfile *f;

			/* Of the item above: in its root, the item itself (a file,
			 * and then its one file) or below it (a folder) */
			if (R.nf >= SHARE_FILES || strcmp(fl[1], R.keys[cur].root) || !plain_rel_ok(fl[2]) ||
			    strncmp(fl[2], item, in) != 0 ||
			    (R.keys[cur].folder ? in && fl[2][in] != '/' : fl[2][in] != '\0' || cur_files)) { ok = false; break; }
			cur_files++;
			f = &R.f[R.nf++];
			snprintf(f->root, sizeof f->root, "%s", fl[1]);
			snprintf(f->rel, sizeof f->rel, "%s", fl[2]);
			if (!stamp_in(fl[3], fl[4], f)) { ok = false; break; }
			f->row = cur;
		} else if (!strcmp(fl[0], "file") && n == 5 && cur >= 0) {
			sfile *f;

			if (R.nf >= SHARE_FILES || strcmp(fl[1], "roms") || !rel_ok(fl[2]) ||
			    strncmp(fl[2], R.rows[cur].folder, strlen(R.rows[cur].folder)) ||
			    fl[2][strlen(R.rows[cur].folder)] != '/') { ok = false; break; }
			f = &R.f[R.nf++];
			snprintf(f->root, sizeof f->root, "roms");
			snprintf(f->rel, sizeof f->rel, "%s", fl[2]);
			if (!stamp_in(fl[3], fl[4], f)) { ok = false; break; }
			f->row = cur;
			R.rows[cur].bytes = add_sat(R.rows[cur].bytes, f->size);
		} else if (!strcmp(fl[0], "bios") && n == 5) {
			share_row *r;
			sfile *f;

			if (R.nrows >= SHARE_GAMES + 8 || R.nf >= SHARE_FILES || !rel_ok(fl[1]) || !rel_ok(fl[4]) ||
			    strchr(fl[4], '/') || strlen(fl[4]) >= sizeof r->folder) { ok = false; break; }
			r = &R.rows[R.nrows];
			memset(r, 0, sizeof *r);
			memset(&R.keys[R.nrows], 0, sizeof R.keys[R.nrows]);
			R.keys[R.nrows].bios = true;
			put_cut(r->title, sizeof r->title, fl[1], strlen(fl[1]));
			snprintf(r->folder, sizeof r->folder, "%s", fl[4]);
			r->kind = SG_BIOS;
			f = &R.f[R.nf++];
			snprintf(f->root, sizeof f->root, "bios");
			snprintf(f->rel, sizeof f->rel, "%s", fl[1]);
			if (!stamp_in(fl[2], fl[3], f)) { ok = false; break; }
			f->row = R.nrows++;
			r->bytes = f->size;
			cur = -1;
		} else {
			ok = false;
		}
	}
	fclose(fp);
	return ok && R.nrows > 0;
}

/* The sender's sums: "index<TAB>crc" lines, the crc its eight digits. A line
 * that is not that is no file's sum, and the file is asked for again. */
static void parse_sums(const char *path)
{
	FILE *fp = fopen(path, "r");
	char line[64], *fl[2];

	if (!fp) return;
	pthread_mutex_lock(&R.mu);
	while (fgets(line, sizeof line, fp)) {
		int i;

		line[strcspn(line, "\n")] = '\0';
		if (fields(line, fl, 2) != 2) continue;
		i = index_in(fl[0], fl[0] + strlen(fl[0]), R.nf);
		if (i < 0 || !R.f[i].asked || strlen(fl[1]) != 8 || strspn(fl[1], "0123456789abcdef") != 8) continue;
		R.f[i].crc_there = strtoul(fl[1], NULL, 16);
		R.f[i].has_there = true;
	}
	pthread_mutex_unlock(&R.mu);
	fclose(fp);
}

static void reply_text(httpd_req *r, const char *body, size_t n)
{
	httpd_reply(r, 200, "text/plain; charset=utf-8", body, n, "Cache-Control: no-store\r\n");
}

/* GET /share/answer: what the sender does next */
static void route_answer(httpd_req *r)
{
	size_t cap = 256 + (size_t)R.nf * (REL_MAX + 96) + (size_t)R.nrows * (SHARE_PLACE_MAX + 64), n = 0;
	char *b = malloc(cap);
	bool want = false;
	int i;

	if (!b) { httpd_reply_status(r, 500, "no memory"); return; }
#define PUT(...) do { int w_ = snprintf(b + n, cap - n, __VA_ARGS__); if (w_ > 0 && (size_t)w_ < cap - n) n += (size_t)w_; } while (0)
	switch (R.stage) {
	case SR_ASKING:
		pthread_mutex_lock(&R.mu);
		for (i = 0; i < R.nf; i++) if (R.f[i].asked && !R.f[i].has_there) want = true;
		PUT("%s\n", want ? "checking" : "ask");
		for (i = 0; i < R.nf; i++) if (R.f[i].asked && !R.f[i].has_there) PUT("want\t%d\n", i);
		pthread_mutex_unlock(&R.mu);
		break;
	case SR_MOVING: case SR_HELD: case SR_DONE:
		PUT("%s\ntoken\t%s\n", R.stopped ? "over" : "take", R.token);
		/* Each row as it was judged here, for the sender's own rows */
		for (i = 0; i < R.nrows; i++)
			PUT("row\t%d\t%s\t%llu\t%s\n", i, KIND_WORD[R.rows[i].kind], R.rows[i].bytes, R.rows[i].place);
		for (i = 0; i < R.nf; i++) if (R.f[i].take) PUT("put\t%d\t%s\n", i, R.f[i].dest);
		break;
	case SR_REFUSED:
		PUT("no\n");
		break;
	default:
		PUT("wait\n");
	}
#undef PUT
	reply_text(r, b, n);
	free(b);
}

const char *share_recv_addr(void)
{
	return R.addr;
}

void share_recv_peer(const char *addr)
{
	if (R.stage < SR_OPENING || !addr || !*addr || !clean(addr) || strlen(addr) >= sizeof R.addr ||
	    !strcmp(addr, R.addr))
		return;
	snprintf(R.addr, sizeof R.addr, "%s", addr);
	R.peer_said = true;
}

/* Whether a request for the share's own routes is its sender's. The address
 * that named the offer is taken at its word: it has nothing else to show
 * before its offer is taken. An address said later (share_recv_peer) proves
 * nothing by itself, so a request from it is the sender's only when it
 * carries the share's token, which the sender has from Take Them on. */
static bool share_peer(const httpd_req *r)
{
	const char *t = httpd_header(r, "X-Share-Token");
	unsigned char diff = 0;

	if (strcmp(httpd_peer(r), R.addr) != 0) return false;
	if (!R.peer_said) return true;
	if (!t || strlen(R.token) != 32 || strlen(t) != 32) return false;
	for (int i = 0; i < 32; i++) diff |= (unsigned char)(t[i] ^ R.token[i]);
	return diff == 0;
}

/* /share/...: from the handheld that named the offer alone */
static void share_route(httpd_req *r, bool done)
{
	const char *m = httpd_method(r), *path = httpd_path(r);
	char how[16];

	if (!share_peer(r)) {
		if (!done) httpd_want_body(r, HTTPD_BODY_NONE, NULL);
		httpd_reply_status(r, 403, "not this share's");
		return;
	}
	R.seen = now_ms();
	if ((!strcmp(path, "/share/offer") || !strcmp(path, "/share/sums")) && !strcmp(m, "POST")) {
		bool offer = !strcmp(path, "/share/offer");

		/* Asked as its body begins and again as it is in: another one can
		 * have ended meanwhile, and the player answered it */
		if (R.stage != (offer ? SR_OPENING : SR_ASKING) ||
		    httpd_content_len(r) <= 0 || httpd_content_len(r) > LIST_MAX) {
			if (!done) httpd_want_body(r, HTTPD_BODY_NONE, NULL);
			httpd_reply_status(r, 409, "not now");
			return;
		}
		if (!done) {
			unlink(R.list_path);
			httpd_want_body(r, HTTPD_BODY_FILE, R.list_path);
			return;
		}
		if (offer) {
			if (!parse_list(R.list_path)) {
				httpd_reply_status(r, 400, "not a list of games");
				unlink(R.list_path);
				say("the offer from %s was no list of games", R.addr);
				R.no_list = true;
				return;
			}
			decide(false);
			R.stage = SR_ASKING;
			R.since = now_ms();
			say("%s offers %d rows, %d files", R.from, R.nrows, R.nf);
		} else {
			parse_sums(R.list_path);
		}
		unlink(R.list_path);
		reply_text(r, "ok\n", 3);
		return;
	}
	if (!done) httpd_want_body(r, HTTPD_BODY_NONE, NULL);
	if (!strcmp(path, "/share/answer") && !strcmp(m, "GET")) {
		route_answer(r);
		return;
	}
	if (!strcmp(path, "/share/end") && !strcmp(m, "POST")) {
		httpd_query(r, "how", how, sizeof how);
		/* It heard that this end stopped the share */
		if (R.ending) R.told = true;
		if (R.stage == SR_MOVING || R.stage == SR_HELD) {
			R.stopped = strcmp(how, "done") != 0;
			if (!strcmp(how, "cancel")) hare_drop_paused();
			R.stage = SR_DONE;
			R.since = now_ms();
		} else if (R.stage == SR_ASKING || R.stage == SR_OPENING) {
			/* The sender took it back before the player answered */
			R.stage = SR_DONE;
			R.stopped = true;
			R.since = now_ms();
		}
		reply_text(r, "ok\n", 3);
		return;
	}
	httpd_reply_status(r, 404, "no such thing here");
}

/* Make the folders on the way to a file it took, from its root down, with
 * no link followed (the second card can be ext4). When the sender first
 * asks for that file (share_allowed), not at Take Them: a row that never
 * starts - Stop After This, Cancel Now, a sender that went - leaves no
 * empty folder of its own behind. */
static bool folders_for(const sfile *f)
{
	char root[REL_MAX + 256], path[REL_MAX + 256];
	const char *slash = strchr(f->dest, '/');
	size_t at;

	if (!slash) return false;
	snprintf(path, sizeof path, "%.*s", (int)(slash - f->dest), f->dest);
	if (!page_resolve(path, root, sizeof root)) return false;
	/* Received is made by the first file that lands in it (xfer.h) */
	if (!strcmp(path, RECEIVED) && card2io_mkdir(root, 0777) != 0 && errno != EEXIST) return false;
	at = strlen(root);
	snprintf(path, sizeof path, "%s", f->abs);
	for (char *p = path + at + 1; (p = strchr(p, '/')); p++) {
		*p = '\0';
		if (card2io_mkdir(path, 0777) != 0 && errno != EEXIST) return false;
		*p = '/';
	}
	return true;
}

/* The second card in the slot now, by the state cardslot keeps */
static void card2_id(char *out, size_t n)
{
	card2_state st;

	card2_read(card2_state_path(), &st);
	if (st.state != CARD2_MOUNTED) out[0] = '\0';
	else if (st.serial[0]) snprintf(out, n, "%s", st.serial);
	else snprintf(out, n, "seq %lu", st.seq);
}

/* Whether a file it took may still be written at its place. At Take Them
 * nothing was there; since then another card can be in the slot with the same
 * path on it, or a file can have come there some other way, and the server
 * places an upload over whatever has its name. Asked when a file's bytes
 * begin and again when they are all in. With the second card out this has no
 * answer: the server says that (410), and the sender waits for the card. */
static bool place_still(const sfile *f)
{
	struct stat st;

	if (card2io_rel(f->abs)) {
		char now[sizeof R.card2];

		card2_id(now, sizeof now);
		if (!now[0]) return true;
		if (strcmp(now, R.card2) != 0) {
			say("%s: another second card is in", f->dest);
			return false;
		}
	}
	if (card2io_lstat(f->abs, &st) == 0) {
		say("%s: something is there now", f->dest);
		return false;
	}
	return true;
}

static bool share_allowed(const char *page_path, long long size, bool put)
{
	if (R.stage < SR_MOVING || R.stage > SR_DONE) return false;
	for (int i = 0; i < R.nf; i++)
		if (R.f[i].take && (long long)R.f[i].size == size && !strcmp(R.f[i].dest, page_path))
		{
			/* In already: said so to a sender that lost the answer to
			 * its last bytes, and never taken again */
			if (R.f[i].in) return !put;
			if (R.stage == SR_DONE) return false;
			/* Stop After This here: no new row */
			if (R.stop_after && R.f[i].row != R.hand) return false;
			if (!place_still(&R.f[i])) return false;
			if (!folders_for(&R.f[i])) {
				say("no folder for %s", R.f[i].dest);
				return false;
			}
			return true;
		}
	return false;
}

/* Whether this end stopped it, said with each file it refuses then */
static bool share_over(void)
{
	return R.stage == SR_DONE && R.stopped;
}

/* Over, stopped from this end: the sender's next request is answered so
 * ("over"), and nothing more of the share is accepted */
static void recv_stopped(void)
{
	R.stage = SR_DONE;
	R.stopped = true;
	R.since = now_ms();
}

void share_recv_stop_after(void)
{
	if ((R.stage != SR_MOVING && R.stage != SR_HELD) || R.stop_after) return;
	R.stop_after = true;
	R.hand = -1;
	/* The row in hand: one with a file in or on its way, and one to come */
	for (int i = 0; i < R.nrows && R.hand < 0; i++) {
		bool begun = false, left = false;

		for (int j = 0; j < R.nf; j++) {
			if (R.f[j].row != i || !R.f[j].take) continue;
			if (R.f[j].in || hare_kept_bytes(R.f[j].abs) > 0) begun = true;
			if (!R.f[j].in) left = true;
		}
		if (begun && left) R.hand = i;
	}
	if (R.hand < 0) recv_stopped();
}

static void share_placed(const char *abs)
{
	for (int i = 0; i < R.nf; i++) {
		sfile *f = &R.f[i];
		bool all = true;
		int row = f->row;

		if (!f->take || f->in || strcmp(f->abs, abs) != 0) continue;
		f->in = true;
		for (int j = 0; j < R.nf; j++) if (R.f[j].row == row && R.f[j].take && !R.f[j].in) all = false;
		if (all) {
			R.rows[row].state = SF_IN;
			R.rows[row].done = R.rows[row].bytes;
			/* Stop After This here, and this was the row in hand */
			if (R.stop_after && row == R.hand) recv_stopped();
			if (R.keys[row].item) {
				/* Its root by the first name of where it landed, and its
				 * own page path there by this file's: the file's, less
				 * what is below the item. Whole, where its row's are cut. */
				const char *item = R.keys[row].file;
				char root[16], at[REL_MAX + 64];
				const char *name = "";
				size_t own = strlen(f->dest) - (strlen(f->rel) - strlen(item));

				snprintf(root, sizeof root, "%.*s", (int)strcspn(f->dest, "/"), f->dest);
				snprintf(at, sizeof at, "%.*s", (int)own, f->dest);
				if (!*item) {
					at[own - 1] = '\0';         /* a root's own folder: "music/" */
				} else {
					char *cut = strrchr(at, '/');

					*cut = '\0';
					name = cut + 1;
				}
				if (R.cfg.item_landed) R.cfg.item_landed(root, at, name);
			} else if (R.rows[row].kind == SG_NEW && R.cfg.landed) {
				char dir[REL_MAX + 64];

				if (dest_dir(R.rows[row].folder, dir, sizeof dir))
					R.cfg.landed(R.rows[row].folder, dir, R.keys[row].file);
			}
		}
		return;
	}
}

bool share_recv_take(void)
{
	bool checking = false;

	if (R.stage != SR_ASKING) return false;
	sums_settle();
	for (int i = 0; i < R.nrows; i++) if (R.rows[i].kind == SG_CHECKING) checking = true;
	if (checking || !R.ntake) return false;
	/* Asked again for what is about to be taken: the launcher's systems or
	 * a card can have changed while the question was up. An offer that is
	 * no longer what its player saw is judged again and shown as it is
	 * now, and nothing is taken by this answer. */
	for (int i = 0; i < R.nf; i++) {
		char abs[REL_MAX + 256];

		if (!R.f[i].take) continue;
		if (!place_free(R.f[i].dest, &R.keys[R.f[i].row]) || !page_resolve(R.f[i].dest, abs, sizeof abs) ||
		    strcmp(abs, R.f[i].abs) != 0) {
			say("%s is no place to take it to any more", R.f[i].dest);
			decide(false);
			return false;
		}
	}
	for (int i = 0; i < R.nrows; i++)
		if (R.rows[i].kind == SG_SAME || R.rows[i].kind == SG_OTHER || R.rows[i].kind == SG_REFUSED)
			R.rows[i].state = SF_SKIPPED;
	/* The second card it was all judged on (place_still) */
	card2_id(R.card2, sizeof R.card2);
	R.stage = SR_MOVING;
	R.since = R.last_move = now_ms();
	R.moved = 0;
	say("took %llu bytes from %s", R.take, R.from);
	return true;
}

void share_recv_no(void)
{
	if (R.stage != SR_ASKING) return;
	R.stage = SR_REFUSED;
	R.since = now_ms();
}

void share_recv_card(int card)
{
	if (R.stage != SR_ASKING || card == R.card) return;
	R.card = card;
	decide(false);
}

int share_recv_card_now(void)
{
	return R.card;
}

int share_recv_rows(char *from, size_t fn, share_row *rows, int max,
                    unsigned long long *take, unsigned long long *freeb)
{
	int n = 0;

	if (from) snprintf(from, fn, "%s", R.from);
	if (R.stage == SR_ASKING) sums_settle();
	for (int i = 0; i < R.nrows && n < max; i++) {
		share_row *r = &R.rows[i];

		/* A BIOS file the other card has already is never shown */
		if (r->kind == SG_BIOS && r->state == SF_SKIPPED && R.stage == SR_ASKING) continue;
		if (r->kind == SG_BIOS && r->state == SF_SKIPPED) continue;
		rows[n] = *r;
		if (R.stage >= SR_MOVING && r->state != SF_IN && r->state != SF_SKIPPED) {
			unsigned long long d = 0;
			bool moving = false, goes = false;

			for (int j = 0; j < R.nf; j++) {
				if (R.f[j].row != i || !R.f[j].take) continue;
				goes = true;
				if (R.f[j].in) d += R.f[j].size;
				else {
					long long h = hare_kept_bytes(R.f[j].abs);

					d += (unsigned long long)(h > 0 ? h : 0);
					if (h > 0) moving = true;
				}
			}
			rows[n].done = d;
			rows[n].state = !goes || !(r->kind == SG_NEW || r->kind == SG_BIOS) ? SF_SKIPPED
			               : R.stage == SR_DONE ? SF_LEFT : moving ? SF_MOVING : SF_WAIT;
		}
		n++;
	}
	if (take) *take = R.take;
	if (freeb) *freeb = R.free;
	return n;
}

static void recv_datagrams(unsigned now)
{
	char buf[512], from[16], *f[8];
	int n, port;

	while ((n = udp_read(R.udp, buf, sizeof buf, f, 8, from, &port)) >= 0) {
		if (n == 0) continue;
		if (!strcmp(f[0], "WHO") && R.stage == SR_LISTENING) {
			udp_say(R.udp, from, port, "HERE", "%s", R.self);
		} else if (!strcmp(f[0], "OFFER") && n >= 3) {
			hare_share hs;

			if (R.stage == SR_OPENING && !strcmp(R.offer, f[1]) && !strcmp(R.addr, from)) {
				udp_say(R.udp, from, port, "OPEN", "%s\t%d", R.offer, hare_port());
				continue;
			}
			if (R.stage != SR_LISTENING || !clean(f[1]) || !clean(f[2]) || strlen(f[1]) >= sizeof R.offer) {
				udp_say(R.udp, from, port, "BUSY", "%s", f[1]);
				continue;
			}
			/* The player said Not Now to this one: it does not ask again
			 * at once. As long as an offer waits for a sender that went
			 * (SHARE_GONE_MS), from when its refused one closed. */
			if (R.quiet_on && !strcmp(from, R.quiet)) {
				if (now_ms() - R.quiet_since < gone_ms()) {
					udp_say(R.udp, from, port, "BUSY", "%s", f[1]);
					continue;
				}
				R.quiet_on = false;
			}
			recv_forget();
			snprintf(R.offer, sizeof R.offer, "%s", f[1]);
			put_cut(R.from, sizeof R.from, f[2], strlen(f[2]));
			snprintf(R.addr, sizeof R.addr, "%s", from);
			{
				/* The token, as hare makes a session's */
				static const char hex[] = "0123456789abcdef";
				unsigned char b[16];
				int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
				bool got = fd >= 0 && read(fd, b, sizeof b) == (ssize_t)sizeof b;

				if (fd >= 0) close(fd);
				if (!got) continue;
				for (int i = 0; i < 16; i++) {
					R.token[i * 2] = hex[b[i] >> 4];
					R.token[i * 2 + 1] = hex[b[i] & 15];
				}
				R.token[32] = '\0';
			}
			memset(&hs, 0, sizeof hs);
			hs.token = R.token;
			hs.route = share_route;
			hs.allowed = share_allowed;
			hs.placed = share_placed;
			hs.over = share_over;
			hare_set_share(&hs);
			if (!hare_start(R.cfg.roms, R.cfg.card, R.cfg.shared, R.cfg.web)) {
				say("the share's server did not start");
				hare_set_share(NULL);
				recv_forget();
				continue;
			}
			R.stage = SR_OPENING;
			R.since = R.seen = now;
			R.card = 0;
			udp_say(R.udp, from, port, "OPEN", "%s\t%d", R.offer, hare_port());
			say("offer %s from %s at %s, its server on port %d", R.offer, R.from, R.addr, hare_port());
		}
	}
}

void share_recv_tick(unsigned now)
{
	if (R.udp >= 0) recv_datagrams(now);
	switch (R.stage) {
	case SR_OPENING:
		/* A list that is none ends its offer, once the sender has the
		 * answer that says so: its connection is closed as it is written */
		if ((R.no_list && !httpd_conn_count()) || now - R.since > OPEN_MS) share_recv_close();
		break;
	case SR_ASKING:
		if (now - R.seen > gone_ms()) share_recv_close();
		break;
	case SR_DONE:
		/* Cancel Now here: closed once the sender has heard, or has been
		 * out of reach as long as a file's bytes may stay away */
		if (R.ending) {
			if (R.told || now - R.since > SHARE_HELD_MS) share_recv_close();
			break;
		}
		/* Over, and nobody closed it: it stayed to be read as long as an
		 * offer waits for its sender, and this handheld listens again */
		if (now - R.since > gone_ms()) share_recv_close();
		break;
	case SR_REFUSED:
		/* Said to the sender (its next ask), or it went */
		if (now - R.since > 3000u && now - R.seen < now - R.since) share_recv_close();
		else if (now - R.since > gone_ms()) share_recv_close();
		break;
	case SR_MOVING: case SR_HELD: {
		unsigned long long moved = 0;
		bool all = true;

		for (int i = 0; i < R.nf; i++) {
			if (!R.f[i].take) continue;
			if (R.f[i].in) moved += R.f[i].size;
			else {
				long long h = hare_kept_bytes(R.f[i].abs);

				all = false;
				moved += (unsigned long long)(h > 0 ? h : 0);
			}
		}
		if (moved != R.moved) {
			R.moved = moved;
			R.last_move = now;
			R.stage = SR_MOVING;
		} else if (now - R.last_move > SHARE_HELD_MS && now - R.seen > SHARE_HELD_MS) {
			R.stage = SR_HELD;
		}
		if (all) {
			R.stage = SR_DONE;
			R.since = now;
		} else if (R.stage == SR_HELD && now - R.last_move > HARE_PAUSE_MS) {
			R.stage = SR_DONE;
			R.stopped = true;
			R.since = now;
		}
		break;
	}
	default:
		break;
	}
}

/* ======================================================================== */
/* ---- the sending end -------------------------------------------------------- */

static struct {
	pthread_mutex_t mu;
	int udp;
	bool looking;
	char self[SHARE_NAME_MAX], also[16];
	unsigned last_who;
	unsigned rest_at;               /* a page over Send To since then (share_look_rest); 0 none */
	share_near near[SHARE_NEAR];
	int nnear;
	/* the send */
	bool busy;
	pthread_t th;
	share_send_view v;
	volatile int stop;              /* 1: after this game, 2: now */
	bool over;                      /* the other one stopped the share itself */
	char token[40];                 /* the share's, from the other one's answer on:
	                                 * said with every request after it */
	sfile *f;
	int nf;
	share_card2 card2;              /* the second card its plain items are on */
	char addr[16], offer[24], cookie[64];
	int port;
	char *list;                     /* the offer's list */
	size_t nlist;
	unsigned long long sent_at_mark;
	unsigned mark;
	/* the sums the other one asks for, on a thread of their own: the
	 * send's goes on asking for the answer, which keeps the offer there,
	 * and hears a stop */
	pthread_t sum_th;
	bool sum_running;
	bool sum_over;                  /* it went through the files, under `mu` */
	volatile bool sum_cancel;
} S = { .mu = PTHREAD_MUTEX_INITIALIZER, .udp = -1 };

void share_look(bool on, const char *self, const char *also)
{
	pthread_mutex_lock(&S.mu);
	if (self) snprintf(S.self, sizeof S.self, "%s", self);
	snprintf(S.also, sizeof S.also, "%s", also ? also : "");
	S.looking = on;
	if (on && S.udp < 0) S.udp = udp_open(0);
	if (!on) {
		if (S.udp >= 0) close(S.udp);
		S.udp = -1;
		S.nnear = 0;
	}
	S.last_who = 0;
	pthread_mutex_unlock(&S.mu);
}

void share_look_rest(bool on)
{
	unsigned now = now_ms();

	pthread_mutex_lock(&S.mu);
	if (on) {
		S.rest_at = now ? now : 1;
	} else if (S.rest_at) {
		for (int i = 0; i < S.nnear; i++) S.near[i].seen += now - S.rest_at;
		S.rest_at = 0;
		S.last_who = 0;
	}
	pthread_mutex_unlock(&S.mu);
}

/* Desk mode with ZYPEROS_DESK_SHARE (desk_net in src/share_screen.c): the
 * loopback is the whole network. Asked by broadcast too, the check's other
 * handheld answers once for each address of the computer, a row of Send To
 * each, and their number changes with the computer's networks. */
static bool loopback_only(void)
{
#ifdef ZYPEROS_DESK
	const char *e = getenv("ZYPEROS_DESK_SHARE");

	return e && *e;
#else
	return false;
#endif
}

int share_near_list(share_near *out, int max)
{
	char buf[512], from[16], *f[8];
	unsigned now = now_ms();
	int n, port, k = 0;

	pthread_mutex_lock(&S.mu);
	if (S.looking && S.udp >= 0) {
		if (!S.last_who || now - S.last_who >= 1000u) {
			const char *who = getenv("ZYPEROS_SHARE_WHO");

			S.last_who = now;
			if (!loopback_only()) udp_say(S.udp, NULL, share_port(), "WHO", "%s", S.self);
			if (S.also[0]) udp_say(S.udp, S.also, share_port(), "WHO", "%s", S.self);
			if (who && *who) udp_say(S.udp, who, share_port(), "WHO", "%s", S.self);
		}
		while ((n = udp_read(S.udp, buf, sizeof buf, f, 8, from, &port)) >= 0) {
			int i;

			if (n < 2 || strcmp(f[0], "HERE") || !clean(f[1])) continue;
			for (i = 0; i < S.nnear; i++) if (!strcmp(S.near[i].addr, from)) break;
			if (i == S.nnear) {
				if (S.nnear >= SHARE_NEAR) continue;
				S.nnear++;
			}
			put_cut(S.near[i].name, sizeof S.near[i].name, f[1], strlen(f[1]));
			snprintf(S.near[i].addr, sizeof S.near[i].addr, "%s", from);
			S.near[i].seen = now;
		}
		/* The ones not heard lately are gone; the rest stay in the order
		 * first heard, so a row never moves under the cursor */
		for (int i = 0; i < S.nnear; i++)
			if (now - S.near[i].seen < SHARE_SEEN_MS) S.near[k++] = S.near[i];
		S.nnear = k;
	}
	for (n = 0; n < S.nnear && n < max; n++) out[n] = S.near[n];
	pthread_mutex_unlock(&S.mu);
	return n;
}

/* ---- a small blocking HTTP client, on the send's thread -------------------- */

static int connect_to(const char *addr, int port)
{
	struct sockaddr_in a;
	struct pollfd p;
	struct timeval tv = { 15, 0 };
	int s = socket(AF_INET, SOCK_STREAM, 0), err = 0;
	socklen_t el = sizeof err;

	if (s < 0) return -1;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) { close(s); return -1; }
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	if (connect(s, (struct sockaddr *)&a, sizeof a) != 0 && errno != EINPROGRESS) { close(s); return -1; }
	p.fd = s;
	p.events = POLLOUT;
	if (poll(&p, 1, 5000) != 1 || getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &el) != 0 || err) {
		close(s);
		return -1;
	}
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) & ~O_NONBLOCK);
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#ifdef SO_NOSIGPIPE
	{ int one = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one); }
#endif
	return s;
}

static bool send_all(int s, const void *b, size_t n)
{
	const char *p = b;

	while (n) {
#ifdef MSG_NOSIGNAL
		ssize_t w = send(s, p, n, MSG_NOSIGNAL);
#else
		ssize_t w = send(s, p, n, 0);
#endif
		if (w <= 0) return false;
		p += w;
		n -= (size_t)w;
	}
	return true;
}

void share_send_addr(const char *addr)
{
	if (!addr || !*addr || strlen(addr) >= sizeof S.addr) return;
	pthread_mutex_lock(&S.mu);
	snprintf(S.addr, sizeof S.addr, "%s", addr);
	pthread_mutex_unlock(&S.mu);
}

/* The other one's address as it is now, for the send's thread */
static void send_to(char addr[16])
{
	pthread_mutex_lock(&S.mu);
	snprintf(addr, 16, "%s", S.addr);
	pthread_mutex_unlock(&S.mu);
}

/* Whether the other one's answer is here, or its end of the connection closed */
static bool answered(int s)
{
	struct pollfd p = { .fd = s, .events = POLLIN };

	return poll(&p, 1, 0) > 0;
}

/* The other one stopped the share itself */
static void heard_over(void)
{
	if (!S.over) say("the other one stopped the share");
	S.over = true;
}

/* One request: its status, -1 when the other one was not reached or the
 * connection broke. A body from memory, or `len` bytes of `fd` from `off`
 * (each chunk counted into S.v.done for the screen); the reply's body into
 * `out`, as much of it as fits, and the session's cookie into S.cookie when
 * it sets one. A reply that broke off before its headers' end, or for `out`
 * before the length it said, is a connection that broke. HTTP_NO_READ is
 * this end's: `fd` gave no byte where there should be some, errno why, 0 for
 * a file that is shorter than it was. */
#define HTTP_NO_READ (-2)
static int http(const char *method, const char *path, const void *body, size_t blen,
                int fd, long long off, long long len, char *out, size_t outn)
{
	static char buf[1 << 16];
	char head[XFER_PATH_MAX + 512], *reply = buf, *big = NULL;   /* a path as a link, and the rest */
	char addr[16];
	int s, status = -1, hn, why = 0;
	size_t got = 0, cap = sizeof buf;
	ssize_t r;

	if (out && outn) out[0] = '\0';
	/* Where the other one is now (share_send_addr) */
	send_to(addr);
	if ((s = connect_to(addr, S.port)) < 0) return -1;
	/* The share's token with every request once it has it: what proves
	 * this sender at an address the other one did not hear the offer from */
	hn = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n%s%s%s%s%s%sContent-Length: %lld\r\n\r\n",
	              method, path, addr, S.cookie[0] ? "Cookie: hare=" : "", S.cookie, S.cookie[0] ? "\r\n" : "",
	              S.token[0] ? "X-Share-Token: " : "", S.token, S.token[0] ? "\r\n" : "",
	              fd >= 0 ? len : (long long)blen);
	if (hn < 0 || hn >= (int)sizeof head || !send_all(s, head, (size_t)hn)) goto out;
	if (fd < 0 && blen && !send_all(s, body, blen)) goto out;
	if (fd >= 0) {
		long long at = off, end = off + len;
		/* tools/share-check.py's slow network, to stop or cut a send on its
		 * way; never set on a handheld */
		const char *slow = getenv("ZYPEROS_SHARE_CHUNK_MS");
		int chunk_ms = slow ? atoi(slow) : 0;

		if (off > 0) say("%s goes on from byte %lld", path, off);
		while (at < end) {
			if (chunk_ms > 0) usleep((useconds_t)chunk_ms * 1000);
			ssize_t n = pread(fd, buf, (size_t)(end - at < (long long)sizeof buf ? end - at : (long long)sizeof buf), at);

			if (n <= 0) {
				why = n < 0 ? errno : 0;
				status = HTTP_NO_READ;
				goto out;
			}
			if (S.stop == 2) goto out;
			/* An answer before the last byte is a refusal: Cancel Now
			 * there, a card that is full. The other one still takes what
			 * comes and drops it, minutes of a disc, so no more goes. */
			if (answered(s)) break;
			if (!send_all(s, buf, (size_t)n)) goto out;
			at += n;
			pthread_mutex_lock(&S.mu);
			S.v.done += (unsigned long long)n;
			if (S.v.cur >= 0) S.v.rows[S.v.cur].done += (unsigned long long)n;
			pthread_mutex_unlock(&S.mu);
		}
	}
	/* The reply, whole: a status line, headers, a body to the end. An
	 * answer to an offer of many files is longer than a file's chunk: room
	 * for all the caller takes, and the headers. */
	if (out && outn + 2048 > cap) {
		cap = outn + 2048;
		if (!(reply = big = malloc(cap))) goto out;
	}
	while (got + 1 < cap && (r = recv(s, reply + got, cap - 1 - got, 0)) > 0) got += (size_t)r;
	reply[got] = '\0';
	{
		static const char LEN[] = "\r\nContent-Length: ", COOKIE[] = "\r\nSet-Cookie: hare=";
		char *e = strstr(reply, "\r\n\r\n"), *c;
		unsigned long long whole;

		if (!e || sscanf(reply, "HTTP/1.%*d %3d", &status) != 1 || status < 100) { status = -1; goto out; }
		*e = '\0';              /* the headers, by themselves */
		e += 4;
		if (strstr(reply, "\r\n" HARE_SHARE_OVER)) heard_over();
		if (out && outn) {
			c = strstr(reply, LEN);
			if (c) c += sizeof LEN - 1;
			if (!c || !num_in(c, c + strcspn(c, "\r"), ULLONG_MAX, &whole) ||
			    (got + 1 < cap && got - (size_t)(e - reply) < whole)) { status = -1; goto out; }
			snprintf(out, outn, "%s", e);
		}
		if ((c = strstr(reply, COOKIE))) {
			c += sizeof COOKIE - 1;
			snprintf(S.cookie, sizeof S.cookie, "%.*s", (int)strcspn(c, ";\r\n"), c);
		}
	}
out:
	free(big);
	close(s);
	if (status == HTTP_NO_READ) errno = why;
	return status;
}

static void stage(share_send_stage st)
{
	pthread_mutex_lock(&S.mu);
	S.v.stage = st;
	pthread_mutex_unlock(&S.mu);
}

/* The files a "checking" answer wants the sums of (`asked`): its lines "want
 * <TAB>index", whole ones, a file marked once however often it is named, and
 * an index of none of the offer's files left out */
static void sums_asked(const char *ans)
{
	const char *p, *e;

	pthread_mutex_lock(&S.mu);
	for (int i = 0; i < S.nf; i++) S.f[i].asked = false;
	for (p = ans; (e = strchr(p, '\n')); p = e + 1) {
		int i = strncmp(p, "want\t", 5) ? -1 : index_in(p + 5, e, S.nf);

		if (i >= 0) S.f[i].asked = true;
	}
	pthread_mutex_unlock(&S.mu);
}

/* Whether the card some paths were judged on is the one in now */
static bool card2_still(const share_card2 *card)
{
	char now[sizeof card->id];

	if (!card->on) return true;
	card2_id(now, sizeof now);
	return !strcmp(now, card->id);
}

/* A file of this card's opened to be summed or sent. A plain one is judged
 * again on what was opened, since time passed: still a plain file, no link
 * in its place, open by its mode (share_open_to), and of the card it was
 * judged on. -1 with errno. */
static int mine_open(const sfile *f)
{
	int fd = card2io_open(f->abs, f->plain ? O_RDONLY | O_NOFOLLOW | O_NONBLOCK : O_RDONLY, 0);
	struct stat st;

	if (fd < 0 || !f->plain) return fd;
	if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && share_open_to(&st) &&
	    (!card2io_rel(f->abs) || card2_still(&S.card2))) return fd;
	close(fd);
	errno = EACCES;
	return -1;
}

static void *send_sums_run(void *arg)
{
	(void)arg;
	for (int i = 0; i < S.nf && !S.sum_cancel; i++) {
		unsigned long c;
		bool wanted;

		pthread_mutex_lock(&S.mu);
		wanted = S.f[i].asked && !S.f[i].has_here;
		pthread_mutex_unlock(&S.mu);
		if (!wanted) continue;
		c = file_crc(mine_open(&S.f[i]), &S.sum_cancel);
		pthread_mutex_lock(&S.mu);
		S.f[i].crc_here = c;
		S.f[i].has_here = !S.sum_cancel;
		pthread_mutex_unlock(&S.mu);
	}
	pthread_mutex_lock(&S.mu);
	S.sum_over = true;
	pthread_mutex_unlock(&S.mu);
	return NULL;
}

/* The thread joined: `cancel` ends it at the 64 KB it is at */
static void send_sums_stop(bool cancel)
{
	if (!S.sum_running) return;
	S.sum_cancel = cancel;
	pthread_join(S.sum_th, NULL);
	S.sum_running = false;
	S.sum_cancel = false;
}

/* The sums asked for that are made, a line each: "index<TAB>crc". The lines
 * are of the files offered, each at most once, and the room is for exactly
 * that many, whatever the answer said. The ones still missing are the
 * thread's, started when it is not at work: the next answer asks for them
 * again. */
#define SUM_LINE 24                     /* four digits, a tab, eight of the sum, the end */
static bool sums_give(void)
{
	size_t cap = (size_t)S.nf * SUM_LINE + 1, k = 0;
	char *sums = malloc(cap);
	bool ok = true, missing = false, over;

	if (!sums) return false;
	pthread_mutex_lock(&S.mu);
	for (int i = 0; i < S.nf && ok; i++) {
		int w;

		if (!S.f[i].asked) continue;
		/* Summed once, and said each time it is asked for: the other one
		 * asks again when it judges the offer again (its Card row), or
		 * when this answer never reached it */
		if (!S.f[i].has_here) { missing = true; continue; }
		w = snprintf(sums + k, cap - k, "%d\t%08lx\n", i, S.f[i].crc_here);
		ok = w >= 0 && (size_t)w < cap - k;
		if (ok) k += (size_t)w;
	}
	over = S.sum_over;
	pthread_mutex_unlock(&S.mu);
	if (ok && missing && (!S.sum_running || over)) {
		send_sums_stop(false);
		S.sum_over = false;
		S.sum_running = pthread_create(&S.sum_th, NULL, send_sums_run, NULL) == 0;
		ok = S.sum_running;
	}
	if (ok && k) http("POST", "/share/sums", sums, k, -1, 0, 0, NULL, 0);
	free(sums);
	return ok;
}

static void failed(share_fail why)
{
	pthread_mutex_lock(&S.mu);
	S.v.stage = SS_FAILED;
	S.v.why = why;
	pthread_mutex_unlock(&S.mu);
}

/* The other one's answer to an offer, asked until it is one */
static int ask_answer(char *out, size_t n)
{
	unsigned start = now_ms(), last_ok = start;

	for (;;) {
		int st;

		if (S.stop == 2) return -1;
		st = http("GET", "/share/answer", NULL, 0, -1, 0, 0, out, n);
		if (st == 200) {
			last_ok = now_ms();
			if (strncmp(out, "wait", 4) && strncmp(out, "ask", 3) && strncmp(out, "checking", 8)) return 200;
			if (!strncmp(out, "ask", 3)) stage(SS_ASKING);
			if (!strncmp(out, "checking", 8)) {
				sums_asked(out);
				if (!sums_give()) return -1;
			}
		} else if (now_ms() - last_ok > gone_ms()) {
			return -1;
		}
		usleep(500 * 1000);
	}
}

static void rows_done(int moving_file, unsigned long long moving_bytes);

/* What the other one keeps of a file: -1 for no answer, 1 when it is in,
 * KEPT_NONE for an answer that is no part of this file, and KEPT_REFUSED,
 * the status in `have`, when it will not have it. Its second card out (410)
 * is no answer yet: the part is on that card, to go on with when it is back. */
#define KEPT_NONE    (-2)
#define KEPT_REFUSED (-3)
static int kept(const sfile *f, const char *q, long long *have)
{
	char out[256], path[2048];
	int st;

	snprintf(path, sizeof path, "/api/upload?%s", q);
	st = http("GET", path, NULL, 0, -1, 0, 0, out, sizeof out);
	if (st < 0 || st == 410) return -1;
	if (st != 200) {
		*have = st;
		return KEPT_REFUSED;
	}
	{
		const char *h = strstr(out, "\"have\":");
		unsigned long long n;

		if (!h || !num_in(h + 7, h + 7 + strcspn(h + 7, ",}"), f->size, &n)) return KEPT_NONE;
		*have = (long long)n;
		return strstr(out, "\"done\":true") ? 1 : 0;
	}
}

/* Whether the other one stopped the share itself (its Cancel Now, its Stop
 * After This Game): the refusal of a file said so, or its answer is "over".
 * Asked when a file's request got no answer or was refused with no word of it,
 * so a share it ended is not taken for a network that went. Never asked after
 * a refusal that said it: the server can be gone by then, and the send would
 * end as failed. */
static bool other_over(void)
{
	char out[64];

	if (!S.over && http("GET", "/share/answer", NULL, 0, -1, 0, 0, out, sizeof out) == 200 && !strncmp(out, "over", 4)) heard_over();
	return S.over;
}

/* One file to the other one, from what it keeps; on a break, asked again
 * every SHARE_ASK_EVERY_MS until it holds more than it did or HARE_PAUSE_MS go
 * by: an answer alone is no byte in. A file this card gives no more of, and
 * one the other one refuses, end here with the reason said. */
static bool send_file(int i)
{
	sfile *f = &S.f[i];
	char enc[REL_MAX * 3 + 64], q[REL_MAX * 3 + 160], path[REL_MAX * 3 + 200];
	unsigned lost = 0;
	long long held = -1;
	int fd = mine_open(f);

	if (fd < 0) {
		say("%s could not be read here: %s", f->dest, strerror(errno));
		return false;
	}
	url_enc(f->dest, enc, sizeof enc);
	snprintf(q, sizeof q, "p=%s&size=%llu&mod=%lld", enc, f->size, f->mod);
	for (;;) {
		long long have = 0;
		int k, st;

		if (S.stop == 2) break;
		k = kept(f, q, &have);
		if (k == 1) { close(fd); return true; }
		if (k == KEPT_NONE) {
			say("%s: the other one holds no part of it that can be", f->dest);
			break;
		}
		if (k == KEPT_REFUSED) {
			if (!other_over()) say("%s refused: %lld", f->dest, have);
			break;
		}
		if (k == 0) {
			/* The other one's count is the one that counts: what it keeps,
			 * then this request's bytes as they go */
			rows_done(i, (unsigned long long)have);
			if (S.v.stage == SS_HELD) stage(SS_MOVING);
			if (have > held) lost = 0;
			held = have;
			snprintf(path, sizeof path, "/api/file?%s&from=%lld", q, have);
			st = http("PUT", path, NULL, 0, fd, have, (long long)f->size - have, NULL, 0);
			if (st == 200) { close(fd); return true; }
			if (st == HTTP_NO_READ) {
				say("%s could not be read here: %s", f->dest, errno ? strerror(errno) : "it is shorter than it was");
				break;
			}
			if (st > 0 && st != 409) {
				if (!other_over()) say("%s refused: %d", f->dest, st);
				break;
			}
		}
		if (S.stop == 2 || other_over()) break;
		if (!lost) lost = now_ms();
		if (now_ms() - lost > pause_ms()) break;
		stage(SS_HELD);
		usleep(SHARE_ASK_EVERY_MS * 1000);
	}
	if (S.stop == 2) {
		snprintf(path, sizeof path, "/api/upload?%s", q);
		http("DELETE", path, NULL, 0, -1, 0, 0, NULL, 0);
	}
	close(fd);
	return false;
}

/* The bytes of each row that are in: the files done, and the one moving as
 * far as it has gone */
static void rows_done(int moving_file, unsigned long long moving_bytes)
{
	pthread_mutex_lock(&S.mu);
	S.v.done = 0;
	for (int r = 0; r < S.v.nrows; r++) S.v.rows[r].done = 0;
	for (int i = 0; i < S.nf; i++) {
		unsigned long long d = S.f[i].in ? S.f[i].size : i == moving_file ? moving_bytes : 0;

		if (!S.f[i].take) continue;
		S.v.rows[S.f[i].row].done += d;
		S.v.done += d;
	}
	pthread_mutex_unlock(&S.mu);
}

/* The other one's "take", a line at a time: the token, each file that goes
 * and where ("put"), and each row as the other one judged it ("row": its
 * kind, the bytes of it that go and where it lands). False for one that no
 * ZyperOS gives: a file or a row that is none of the offer, more bytes than
 * the row has, a place it could not be asked for, no token, a line with no
 * end. Nothing is sent on half of what was said. */
static bool take_read(const char *ans, char token[40])
{
	const char *p, *e;

	token[0] = '\0';
	for (p = ans; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) return false;
		if (!strncmp(p, "token\t", 6)) {
			if (e - p - 6 != 32 || strspn(p + 6, "0123456789abcdef") != 32) return false;
			put_cut(token, 40, p + 6, 32);
		} else if (!strncmp(p, "put\t", 4)) {
			const char *d = memchr(p + 4, '\t', (size_t)(e - p - 4));
			int i = d ? index_in(p + 4, d, S.nf) : -1;
			sfile *f;

			if (i < 0 || e - d < 2 || (size_t)(e - d) > sizeof S.f[i].dest) return false;
			f = &S.f[i];
			put_cut(f->dest, sizeof f->dest, d + 1, (size_t)(e - d - 1));
			if (!clean(f->dest) || !link_fits(f->dest, f->size, f->mod)) return false;
			f->take = true;
		} else if (!strncmp(p, "row\t", 4)) {
			const char *k = memchr(p + 4, '\t', (size_t)(e - p - 4));
			const char *b = k ? memchr(k + 1, '\t', (size_t)(e - k - 1)) : NULL;
			const char *at = b ? memchr(b + 1, '\t', (size_t)(e - b - 1)) : NULL;
			int row = at ? index_in(p + 4, k, S.v.nrows) : -1;
			unsigned long long bytes;
			share_row *r;
			bool ok;

			if (row < 0) return false;
			r = &S.v.rows[row];
			if (!num_in(b + 1, at, r->bytes, &bytes)) return false;
			pthread_mutex_lock(&S.mu);
			for (size_t w = 0; w < sizeof KIND_WORD / sizeof KIND_WORD[0]; w++)
				if (strlen(KIND_WORD[w]) == (size_t)(b - k - 1) && !strncmp(k + 1, KIND_WORD[w], (size_t)(b - k - 1)))
					r->kind = (share_game_kind)w;
			r->bytes = bytes;
			put_cut(r->place, sizeof r->place, at + 1, (size_t)(e - at - 1));
			ok = clean(r->place);
			pthread_mutex_unlock(&S.mu);
			if (!ok) return false;
		}
	}
	return token[0] != '\0';
}

static void *send_run(void *arg)
{
	char *ans = NULL, path[64];
	size_t an = 256 + (size_t)S.nf * (REL_MAX + 96) + (size_t)S.v.nrows * (SHARE_PLACE_MAX + 64);
	char buf[512], from[16], *fl[8];
	int n, port, tries;
	int udp = udp_open(0);
	bool open = false, answered;

	(void)arg;
	/* 1. The offer named, until the other one opens for it */
	for (tries = 0; tries < 10 && !open && S.stop != 2 && udp >= 0; tries++) {
		unsigned t0 = now_ms();
		unsigned long long bytes = 0;
		char to[16];

		for (int i = 0; i < S.nf; i++) bytes += S.f[i].size;
		send_to(to);
		udp_say(udp, to, share_port(), "OFFER", "%s\t%s\t%d\t%llu", S.offer, S.self, S.v.nrows, bytes);
		while (!open && now_ms() - t0 < 1000u) {
			usleep(50 * 1000);
			while ((n = udp_read(udp, buf, sizeof buf, fl, 8, from, &port)) >= 0) {
				if (n < 2 || strcmp(from, to) || strcmp(fl[1], S.offer)) continue;
				if (!strcmp(fl[0], "OPEN") && n >= 3) {
					unsigned long long at;

					open = num_in(fl[2], fl[2] + strlen(fl[2]), 65535, &at) && at;
					if (open) S.port = (int)at;
				}
				if (!strcmp(fl[0], "BUSY")) tries = 10;
			}
		}
	}
	if (udp >= 0) close(udp);
	if (!open) { stage(S.stop ? SS_STOPPED : SS_FAILED); goto out; }
	/* 2. Its list */
	n = http("POST", "/share/offer", S.list, S.nlist, -1, 0, 0, NULL, 0);
	if (n != 200) {
		if (n == 400) say("the other one does not know a list like this: its version is another");
		failed(n == 400 ? SFL_REFUSED : SFL_NO_ANSWER);
		goto out;
	}
	stage(SS_ASKING);
	/* 3. The answer */
	answered = (ans = malloc(an)) && ask_answer(ans, an) == 200;
	send_sums_stop(true);
	if (!answered) {
		if (S.stop) http("POST", "/share/end?how=cancel", NULL, 0, -1, 0, 0, NULL, 0);
		stage(S.stop ? SS_STOPPED : SS_FAILED);
		goto out;
	}
	if (!strncmp(ans, "no", 2)) { stage(SS_REFUSED); goto out; }
	/* Taken and then stopped there (its Cancel Now) before this end heard
	 * of either: stopped by the other one, nothing sent, and it is told
	 * that this end heard */
	if (!strncmp(ans, "over", 4)) {
		pthread_mutex_lock(&S.mu);
		for (int r = 0; r < S.v.nrows; r++) S.v.rows[r].state = SF_LEFT;
		S.v.stage = SS_STOPPED;
		pthread_mutex_unlock(&S.mu);
		http("POST", "/share/end?how=stop", NULL, 0, -1, 0, 0, NULL, 0);
		goto out;
	}
	{
		char token[40];

		if (strncmp(ans, "take", 4) || !take_read(ans, token)) {
			say("the other one's answer is none");
			failed(SFL_REFUSED);
			goto out;
		}
		snprintf(S.token, sizeof S.token, "%s", token);
		/* The rows that go, and the ones that stay there */
		pthread_mutex_lock(&S.mu);
		S.v.total = 0;
		/* One the other handheld does not take stayed here: left, and the
		 * send is done all the same once the rest is in */
		for (int r = 0; r < S.v.nrows; r++) S.v.rows[r].state = S.v.rows[r].kind == SG_REFUSED ? SF_LEFT : SF_SKIPPED;
		for (int i = 0; i < S.nf; i++)
			if (S.f[i].take) { S.v.rows[S.f[i].row].state = SF_WAIT; S.v.total += S.f[i].size; }
		pthread_mutex_unlock(&S.mu);
		if (http("POST", "/api/auth", token, strlen(token), -1, 0, 0, NULL, 0) != 200) { stage(SS_FAILED); goto out; }
	}
	stage(SS_MOVING);
	/* 4. The files, a row at a time */
	for (int r = 0; r < S.v.nrows && S.stop != 2; r++) {
		bool row_ok = true, any = false;

		for (int i = 0; i < S.nf && row_ok; i++) {
			if (S.f[i].row != r || !S.f[i].take) continue;
			any = true;
			pthread_mutex_lock(&S.mu);
			S.v.cur = r;
			S.v.rows[r].state = SF_MOVING;
			pthread_mutex_unlock(&S.mu);
			rows_done(-1, 0);
			if (!send_file(i)) { row_ok = false; break; }
			S.f[i].in = true;
			rows_done(-1, 0);
		}
		if (!any) continue;
		pthread_mutex_lock(&S.mu);
		S.v.rows[r].state = row_ok ? SF_IN : SF_LEFT;
		pthread_mutex_unlock(&S.mu);
		if (!row_ok) break;
		if (S.stop == 1) break;
	}
	/* Before the end is said: what a send that is over has in is whole files
	 * alone. A screen keeps its copy as it first sees the end, and one that
	 * was stopped halfway into a file still counted that file's part. */
	rows_done(-1, 0);
	pthread_mutex_lock(&S.mu);
	S.v.cur = -1;
	{
		bool all = true;

		for (int i = 0; i < S.nf; i++) if (S.f[i].take && !S.f[i].in) all = false;
		for (int r = 0; r < S.v.nrows; r++) if (S.v.rows[r].state == SF_WAIT) S.v.rows[r].state = SF_LEFT;
		S.v.stage = all ? SS_DONE : S.stop || S.over ? SS_STOPPED : SS_FAILED;
	}
	pthread_mutex_unlock(&S.mu);
	snprintf(path, sizeof path, "/share/end?how=%s",
	         S.v.stage == SS_DONE ? "done" : S.stop == 2 ? "cancel" : "stop");
	http("POST", path, NULL, 0, -1, 0, 0, NULL, 0);
out:
	free(ans);
	return NULL;
}

static bool list_put(const char *fmt, ...)
{
	va_list ap;
	int w;

	for (;;) {
		size_t room = S.nlist < LIST_MAX ? LIST_MAX - S.nlist : 0;

		va_start(ap, fmt);
		w = vsnprintf(S.list + S.nlist, room, fmt, ap);
		va_end(ap);
		if (w < 0 || (size_t)w >= room) return false;
		S.nlist += (size_t)w;
		return true;
	}
}

/* A send's start, of games or of plain items: nothing kept of the last one,
 * the offer's name made, its list begun */
static bool send_begin(const char *self, const char *to_name, const char *addr)
{
	static const char hex[] = "0123456789abcdef";
	unsigned char b[8];
	int fd;

	free(S.f);
	free(S.list);
	S.f = calloc(SHARE_FILES, sizeof *S.f);
	S.list = malloc(LIST_MAX);
	S.nf = 0;
	S.nlist = 0;
	if (!S.f || !S.list) return false;
	memset(&S.v, 0, sizeof S.v);
	S.v.cur = -1;
	snprintf(S.v.to, sizeof S.v.to, "%s", to_name ? to_name : addr);
	snprintf(S.self, sizeof S.self, "%s", self ? self : "");
	snprintf(S.addr, sizeof S.addr, "%s", addr);
	S.cookie[0] = '\0';
	S.stop = 0;
	S.over = false;
	S.token[0] = '\0';
	if ((fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC)) < 0) return false;
	if (read(fd, b, sizeof b) != (ssize_t)sizeof b) { close(fd); return false; }
	close(fd);
	for (int i = 0; i < 8; i++) { S.offer[i * 2] = hex[b[i] >> 4]; S.offer[i * 2 + 1] = hex[b[i] & 15]; }
	S.offer[16] = '\0';
	return list_put(WORD "\t%s\n", S.self);
}

bool share_send(const char *self, const char *to_name, const char *addr, const share_game *games, int ngames,
                const share_bios *bios, int nbios)
{
	if (S.busy || ngames <= 0 || ngames > SHARE_GAMES || !addr) return false;
	if (!send_begin(self, to_name, addr)) return false;
	for (int g = 0; g < ngames; g++) {
		share_row *r = &S.v.rows[S.v.nrows];

		if (!clean(games[g].title) || !list_put("game\t%s\t%s\t%s\t%s\n", games[g].title, games[g].folder,
		                                        games[g].tag, games[g].file)) return false;
		memset(r, 0, sizeof *r);
		put_cut(r->title, sizeof r->title, games[g].title, strlen(games[g].title));
		snprintf(r->folder, sizeof r->folder, "%s", games[g].folder);
		/* Where it lands, until the other one says (its Card row) */
		snprintf(r->place, sizeof r->place, "roms/");
		put_cut(r->place + 5, sizeof r->place - 5, games[g].folder, strlen(games[g].folder));
		r->kind = SG_NEW;
		for (int i = 0; i < games[g].files->n; i++) {
			const sp_file *sf = &games[g].files->f[i];
			sfile *f;

			if (strcmp(sf->root, "roms") || S.nf >= SHARE_FILES) return false;
			f = &S.f[S.nf++];
			snprintf(f->root, sizeof f->root, "roms");
			snprintf(f->rel, sizeof f->rel, "%s", sf->rel);
			snprintf(f->abs, sizeof f->abs, "%s", sf->abs);
			f->size = sf->size;
			f->mod = sf->mod_ms;
			f->row = S.v.nrows;
			r->bytes += f->size;
			if (!list_put("file\troms\t%s\t%llu\t%lld\n", f->rel, f->size, f->mod)) return false;
		}
		S.v.nrows++;
	}
	for (int k = 0; k < nbios && S.v.nrows < SHARE_GAMES + 8 && S.nf < SHARE_FILES; k++) {
		share_row *r = &S.v.rows[S.v.nrows];
		sfile *f = &S.f[S.nf];
		struct stat st;

		if (card2io_lstat(bios[k].abs, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		memset(r, 0, sizeof *r);
		snprintf(r->title, sizeof r->title, "%s", bios[k].rel);
		snprintf(r->folder, sizeof r->folder, "%s", bios[k].folder);
		snprintf(r->place, sizeof r->place, "bios");
		r->kind = SG_BIOS;
		r->bytes = (unsigned long long)st.st_size;
		snprintf(f->root, sizeof f->root, "bios");
		snprintf(f->rel, sizeof f->rel, "%s", bios[k].rel);
		snprintf(f->abs, sizeof f->abs, "%s", bios[k].abs);
		f->size = (unsigned long long)st.st_size;
		f->mod = (long long)st.st_mtime * 1000;
		f->row = S.v.nrows;
		if (!list_put("bios\t%s\t%llu\t%lld\t%s\n", f->rel, f->size, f->mod, r->folder)) return false;
		S.nf++;
		S.v.nrows++;
	}
	S.v.stage = SS_OFFERING;
	S.busy = pthread_create(&S.th, NULL, send_run, NULL) == 0;
	return S.busy;
}

/* ---- plain files and folders -------------------------------------------- */

bool share_list_has(const char *names, size_t len, const char *name)
{
	for (const char *p = names; p < names + len; p += strlen(p) + 1)
		if (!strcmp(p, name)) return true;
	return false;
}

/* The names a folder lists, each with its zero byte, read once for the paths
 * judged together: many are in one folder, which can hold thousands. One for
 * each step of a path, by its depth. The launcher's thread alone. */
#define LISTED_STEPS 8
static struct {
	char dir[REL_MAX + 256];
	char *names;
	size_t len;
} g_listed[LISTED_STEPS];

static void listed_forget(void)
{
	for (int i = 0; i < LISTED_STEPS; i++) {
		free(g_listed[i].names);
		g_listed[i].names = NULL;
		g_listed[i].dir[0] = '\0';
	}
}

static bool listed_read(int at, const char *dir)
{
	size_t cap = 0, len = 0;
	char *names = NULL;
	struct dirent *e;
	DIR *d;

	free(g_listed[at].names);
	g_listed[at].names = NULL;
	g_listed[at].dir[0] = '\0';
	if (!(d = card2io_opendir(dir))) return false;
	errno = 0;
	while ((e = readdir(d))) {
		size_t n = strlen(e->d_name) + 1;

		if (len + n > cap) {
			char *more = realloc(names, cap = (cap + n) * 2);

			if (!more) break;
			names = more;
		}
		memcpy(names + len, e->d_name, n);
		len += n;
		errno = 0;
	}
	/* A list that is not whole is none to go by */
	if (e || errno) {
		free(names);
		names = NULL;
	}
	closedir(d);
	if (!names) return false;
	snprintf(g_listed[at].dir, sizeof g_listed[at].dir, "%s", dir);
	g_listed[at].names = names;
	g_listed[at].len = len;
	return true;
}

/* Whether the folder `dir`, the `step`-th of a path, lists `name`, byte for
 * byte, so the names the rules were asked of are the ones that are there. The
 * card is never asked with the name: FAT and exFAT open Apps by
 * "Apps." and Developer by "DEVELO~1", and a rule that goes by names would
 * let those through. */
static bool listed(const char *dir, const char *name, int step)
{
	const int at = step % LISTED_STEPS;

	if ((!g_listed[at].names || strcmp(g_listed[at].dir, dir)) && !listed_read(at, dir)) return false;
	return share_list_has(g_listed[at].names, g_listed[at].len, name);
}

/* The place of a path of this card, as an item goes by it (share.h): the
 * root it is in and its path under that, whether it is a folder, and why not
 * when Share sends nothing from there. Its names are checked as they are
 * written before the card is asked anything, then each one on the way from
 * its root down is one its folder lists (listed), and is looked at where it is: a folder, never a link, and at the
 * end a file or a folder; each open by its mode (share_open_to). */
static share_refusal item_at(const char *path, char *abs, size_t an, char *root, size_t rn,
                             const char **rel, bool *folder)
{
	const char *c2, *under = NULL;
	struct stat st;
	size_t len, best = 0;
	int step = 0;

	if (!path || path[0] != '/' || !clean(path) || strchr(path, '\\')) return SHN_PLACE;
	if (snprintf(abs, an, "%s", path) >= (int)an) return SHN_NAME;
	for (len = strlen(abs); len > 1 && abs[len - 1] == '/'; ) abs[--len] = '\0';
	for (const char *p = abs + 1; *p; ) {
		size_t n = strcspn(p, "/");

		if (!n || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return SHN_PLACE;
		p += n;
		if (*p == '/') p++;
	}
	if ((c2 = card2io_rel(abs))) {
		/* The second card: its own tree, from its top */
		snprintf(root, rn, "card2");
		under = c2;
	} else {
		/* One of File Transfer's roots, by the longest that holds it */
		for (int i = 0; i < xfer_root_count(); i++) {
			const xfer_root *rt = xfer_root_at(i);
			size_t n = strlen(rt->path);

			if (rt->card2 || n <= best || strncmp(abs, rt->path, n) != 0 || (abs[n] != '/' && abs[n] != '\0')) continue;
			best = n;
			snprintf(root, rn, "%s", rt->name);
			under = abs[n] ? abs + n + 1 : abs + n;
		}
		/* Else anywhere on the card but its own folders */
		if (!under && R.cfg.card) {
			size_t n = strlen(R.cfg.card);

			if (n && !strncmp(abs, R.cfg.card, n) && abs[n] == '/') {
				snprintf(root, rn, "card");
				under = abs + n + 1;
			}
		}
	}
	if (!under || !item_root_ok(root)) return SHN_PLACE;
	/* A root's own folder goes whole; the card's top and the second card's
	 * are no item */
	if (!*under) {
		if (!item_ok(root, "")) return SHN_PLACE;
	} else {
		if (strlen(under) >= REL_MAX) return SHN_NAME;
		for (const char *p = under; *p; ) {
			size_t n = strcspn(p, "/");

			if (p[0] == '.') return SHN_PLACE;
			if (!plain_name_ok(p, n)) return SHN_NAME;
			p += n;
			if (*p == '/') p++;
		}
		if (!item_ok(root, under)) return SHN_PLACE;
	}
	/* Each name on the way, where it is: no link is gone through */
	for (char *p = abs + (under - abs); ; step++) {
		char *e = strchr(p, '/');
		bool there = true;

		if (e) *e = '\0';
		if (*p) {
			p[-1] = '\0';
			there = listed(abs, p, step);
			p[-1] = '/';
		}
		there = there && card2io_lstat(abs, &st) == 0;
		if (e) *e = '/';
		if (!there) return SHN_PLACE;
		if (!e) break;
		if (!S_ISDIR(st.st_mode) || !share_open_to(&st)) return SHN_PLACE;
		p = e + 1;
	}
	if ((!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) || !share_open_to(&st)) return SHN_PLACE;
	*folder = S_ISDIR(st.st_mode);
	*rel = under;
	return SHN_NONE;
}

/* A file of the item that is row `row`, onto the send's list of files */
static share_refusal file_add(const char *root, const char *item, const char *rel, const char *abs,
                              const struct stat *st, int row)
{
	sfile *f;

	if (S.nf >= SHARE_FILES) return SHN_MANY;
	f = &S.f[S.nf];
	memset(f, 0, sizeof *f);
	if (snprintf(f->rel, sizeof f->rel, "%s", rel) >= (int)sizeof f->rel ||
	    snprintf(f->abs, sizeof f->abs, "%s", abs) >= (int)sizeof f->abs ||
	    !item_dest(root, item, rel, true, f->dest, sizeof f->dest)) return SHN_NAME;
	snprintf(f->root, sizeof f->root, "%s", root);
	f->size = (unsigned long long)st->st_size;
	/* Its time as an upload names its file, to the millisecond (sendplan.c) */
#ifdef __APPLE__
	f->mod = (long long)st->st_mtimespec.tv_sec * 1000 + st->st_mtimespec.tv_nsec / 1000000;
#else
	f->mod = (long long)st->st_mtim.tv_sec * 1000 + st->st_mtim.tv_nsec / 1000000;
#endif
	f->row = row;
	f->plain = true;
	S.nf++;
	return SHN_NONE;
}

/* A folder's files, and its folders' below it: no link followed (each name
 * looked at in the folder that is open, and only a file or a folder taken),
 * no dot file and no dot folder, and nothing its mode closes (share_open_to),
 * left out as a dot name is, with nothing said */
static share_refusal walk(const char *root, const char *item, const char *abs, const char *rel, int row)
{
	DIR *d = card2io_opendir(abs);
	share_refusal why = SHN_NONE;
	struct dirent *e;
	struct stat own;

	if (!d) return SHN_FAILED;
	/* What was opened is what was looked at, or it is left out */
	if (fstat(dirfd(d), &own) != 0 || !share_open_to(&own)) {
		closedir(d);
		return SHN_NONE;
	}
	while (!why && (e = readdir(d))) {
		char cabs[REL_MAX + 256], crel[REL_MAX];
		struct stat st;

		if (e->d_name[0] == '.') continue;
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
			why = SHN_FAILED;
			break;
		}
		if ((!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) || !share_open_to(&st)) continue;
		if (!plain_name_ok(e->d_name, strlen(e->d_name)) ||
		    snprintf(cabs, sizeof cabs, "%s/%s", abs, e->d_name) >= (int)sizeof cabs ||
		    snprintf(crel, sizeof crel, "%s%s%s", rel, *rel ? "/" : "", e->d_name) >= (int)sizeof crel) {
			why = SHN_NAME;
		} else if (S_ISDIR(st.st_mode)) {
			why = walk(root, item, cabs, crel, row);
		} else {
			why = file_add(root, item, crel, cabs, &st, row);
		}
	}
	closedir(d);
	return why;
}

static int by_rel(const void *a, const void *b)
{
	return strcmp(((const sfile *)a)->rel, ((const sfile *)b)->rel);
}

/* One path, as an item of the offer: its row, its files, its lines of the
 * list. A folder with no file in it is left out. */
static share_refusal item_add(const char *path)
{
	char abs[REL_MAX + 256], root[16];
	const char *rel, *name;
	share_row *r = &S.v.rows[S.v.nrows];
	share_refusal why;
	int first = S.nf;
	struct stat st;
	bool folder;

	if ((why = item_at(path, abs, sizeof abs, root, sizeof root, &rel, &folder))) return why;
	if (folder) why = walk(root, rel, abs, rel, S.v.nrows);
	else why = card2io_lstat(abs, &st) != 0 ? SHN_PLACE : file_add(root, rel, rel, abs, &st, S.v.nrows);
	if (why) return why;
	if (S.nf == first) return SHN_NONE;
	/* By their paths, whatever order the card gave them in */
	qsort(S.f + first, (size_t)(S.nf - first), sizeof *S.f, by_rel);
	memset(r, 0, sizeof *r);
	name = strrchr(abs, '/') + 1;
	put_cut(r->title, sizeof r->title, name, strlen(name));
	item_place(root, rel, true, r->place, sizeof r->place);
	r->kind = SG_NEW;
	if (!list_put("item\t%s\t%s\t%s\n", root, rel, folder ? "folder" : "file")) return SHN_MANY;
	for (int i = first; i < S.nf; i++) {
		r->bytes += S.f[i].size;
		if (!list_put("file\t%s\t%s\t%llu\t%lld\n", root, S.f[i].rel, S.f[i].size, S.f[i].mod)) return SHN_MANY;
	}
	S.v.nrows++;
	return SHN_NONE;
}

share_refusal share_paths_judge(const char *const *paths, int n, share_card2 *card)
{
	char abs[REL_MAX + 256], root[16];
	const char *rel;
	bool folder;
	share_refusal w = SHN_NONE;

	card->on = false;
	card->id[0] = '\0';
	if (n <= 0 || !paths) return SHN_EMPTY;
	if (n > SHARE_GAMES) return SHN_MANY;
	/* The card first, then the paths on it: one put in between is another */
	for (int i = 0; i < n; i++) if (paths[i] && card2io_rel(paths[i])) card->on = true;
	if (card->on) card2_id(card->id, sizeof card->id);
	listed_forget();
	for (int i = 0; i < n && !w; i++) w = item_at(paths[i], abs, sizeof abs, root, sizeof root, &rel, &folder);
	listed_forget();
	return w;
}

bool share_send_paths(const char *self, const char *to_name, const char *addr,
                      const char *const *paths, int n, const share_card2 *card, share_refusal *why)
{
	share_refusal w = SHN_NONE;
	share_card2 now;

	if (S.busy) w = SHN_BUSY;
	else if (!addr) w = SHN_EMPTY;
	else w = share_paths_judge(paths, n, &now);
	/* Another card in the slot since: the same path there is no place that
	 * was asked about */
	if (!w && card && card->on && strcmp(card->id, now.id) != 0) w = SHN_PLACE;
	if (!w && !send_begin(self, to_name, addr)) w = SHN_FAILED;
	if (!w) S.card2 = now;
	for (int i = 0; !w && i < n; i++) w = item_add(paths[i]);
	listed_forget();
	if (!w && !S.v.nrows) w = SHN_EMPTY;
	/* Two files for one place there (one path given twice, a folder and a
	 * file in it, two of one name for Received): one would be the other's
	 * "another copy", so neither goes */
	for (int i = 1; !w && i < S.nf; i++)
		for (int j = 0; j < i; j++)
			if (!strcmp(S.f[i].dest, S.f[j].dest)) { w = SHN_TWICE; break; }
	if (!w) {
		S.v.stage = SS_OFFERING;
		S.busy = pthread_create(&S.th, NULL, send_run, NULL) == 0;
		if (!S.busy) w = SHN_FAILED;
	}
	if (w && w != SHN_BUSY) {
		/* Nothing of an offer that was not made is kept */
		free(S.f);
		free(S.list);
		S.f = NULL;
		S.list = NULL;
		S.nf = 0;
		memset(&S.v, 0, sizeof S.v);
		S.v.cur = -1;
	}
	if (why) *why = w;
	return !w;
}

void share_send_now(share_send_view *out)
{
	unsigned now = now_ms();

	pthread_mutex_lock(&S.mu);
	/* The rate over the last two seconds and more, for the time left */
	if (!S.mark || S.v.done < S.sent_at_mark) { S.mark = now; S.sent_at_mark = S.v.done; }
	else if (now - S.mark >= 2000u) {
		S.v.rate = (unsigned)((S.v.done - S.sent_at_mark) * 1000ull / (now - S.mark));
		S.mark = now;
		S.sent_at_mark = S.v.done;
	}
	*out = S.v;
	pthread_mutex_unlock(&S.mu);
}

void share_send_stop(bool now)
{
	S.stop = now ? 2 : 1;
}

void share_send_forget(void)
{
	if (!S.busy) return;
	S.stop = 2;
	pthread_join(S.th, NULL);
	S.busy = false;
	free(S.f);
	free(S.list);
	S.f = NULL;
	S.list = NULL;
	S.nf = 0;
	memset(&S.v, 0, sizeof S.v);
	S.v.cur = -1;
}
