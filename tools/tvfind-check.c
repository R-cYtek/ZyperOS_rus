/* SPDX-License-Identifier: GPL-3.0-only */
/* src/tvfind.c with no socket: which TV's answer is listed, from packets
 * built here. */
#include <stdio.h>
#include <string.h>

#include "../src/tvfind.h"

/* The name's responder whole, with a packet given to its socket here: the
 * kernel gives one for the handheld alone to that socket or to the search's */
#include <sys/types.h>
struct msghdr;
static ssize_t given(int fd, struct msghdr *m, int flags);
#define recvmsg given
#include "../src/mdns.c"
#undef recvmsg

static uint8_t g_pkt[2048];
static size_t g_pkt_n;
static int g_pkt_ttl;
static ssize_t given(int fd, struct msghdr *m, int flags)
{
	struct sockaddr_in *from = m->msg_name;
	const size_t n = g_pkt_n;

	(void)fd; (void)flags;
	if (!n) return -1;
	g_pkt_n = 0;
	memcpy(m->msg_iov[0].iov_base, g_pkt, n);
	memset(from, 0, sizeof *from);
	from->sin_family = AF_INET;
	from->sin_port = htons(5353);
	from->sin_addr.s_addr = htonl(0x7f000032);     /* 127.0.0.50 */
	{
		struct cmsghdr *c = CMSG_FIRSTHDR(m);

#ifdef __APPLE__
		c->cmsg_level = IPPROTO_IP; c->cmsg_type = IP_RECVTTL; c->cmsg_len = CMSG_LEN(1);
		*(unsigned char *)CMSG_DATA(c) = (unsigned char)g_pkt_ttl;
#else
		c->cmsg_level = IPPROTO_IP; c->cmsg_type = IP_TTL; c->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(c), &g_pkt_ttl, sizeof(int));
#endif
		m->msg_controllen = c->cmsg_len;
	}
	return (ssize_t)n;
}

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint8_t OWN[4] = { 192, 168, 1, 45 }, MASK[4] = { 255, 255, 255, 0 };

static size_t label(uint8_t *p, size_t at, const char *dotted)
{
	while (*dotted) {
		const size_t n = strcspn(dotted, ".");

		p[at++] = (uint8_t)n;
		memcpy(p + at, dotted, n);
		at += n;
		dotted += n + (dotted[n] ? 1 : 0);
	}
	p[at++] = 0;
	return at;
}

static size_t rec(uint8_t *p, size_t at, const char *name, int type, const uint8_t *d, size_t n)
{
	at = label(p, at, name);
	p[at++] = 0; p[at++] = (uint8_t)type; p[at++] = 0x80; p[at++] = 1;
	p[at++] = 0; p[at++] = 0; p[at++] = 0; p[at++] = 120;
	p[at++] = (uint8_t)(n >> 8); p[at++] = (uint8_t)n;
	memcpy(p + at, d, n);
	return at + n;
}

static size_t piece(uint8_t *d, size_t n, const char *key, const char *value)
{
	char t[128];
	const int len = snprintf(t, sizeof t, "%s=%s", key, value);

	d[n++] = (uint8_t)len;
	memcpy(d + n, t, (size_t)len);
	return n + (size_t)len;
}

/* One TV's whole answer */
static size_t answer(uint8_t *p, const char *name, const char *model, const char *id, const char *can,
                     uint8_t a, uint8_t b, uint8_t c, uint8_t e)
{
	const char *who = "one._googlecast._tcp.local", *host = "one.local";
	const uint8_t addr[4] = { a, b, c, e };
	uint8_t d[512];
	size_t at = 12, n;

	memset(p, 0, 12);
	p[2] = 0x84;
	p[7] = 1; p[11] = 3;
	n = label(d, 0, who);
	at = rec(p, at, "_googlecast._tcp.local", 12, d, n);
	memset(d, 0, 6);
	d[4] = 8009 >> 8; d[5] = 8009 & 255;
	n = label(d, 6, host);
	at = rec(p, at, who, 33, d, n);
	n = piece(d, 0, "id", id);
	n = piece(d, n, "md", model);
	n = piece(d, n, "fn", name);
	n = piece(d, n, "ca", can);
	at = rec(p, at, who, 16, d, n);
	return rec(p, at, host, 1, addr, 4);
}

static bool in(uint8_t a, uint8_t b, uint8_t c, uint8_t d, const uint8_t own[4], const uint8_t mask[4])
{
	return tvfind_in_subnet((const uint8_t[4]){ a, b, c, d }, own, mask);
}

static void nobody_sends(void *ctx, const uint8_t *b, size_t len, bool unicast) { (void)ctx; (void)b; (void)len; (void)unicast; }

int main(void)
{
	static const uint8_t NARROW_OWN[4] = { 10, 0, 0, 130 }, NARROW[4] = { 255, 255, 255, 192 };
	static const uint8_t ALONE[4] = { 255, 255, 255, 255 };
	const uint8_t tv1[4] = { 192, 168, 1, 50 }, tv2[4] = { 192, 168, 1, 51 }, far[4] = { 192, 168, 2, 50 };
	tvfind_list l = { .n = 0 };
	uint8_t p[2048];
	size_t n;
	int i;

	/* the subnet, and the addresses of it that are no host's */
	CHECK(in(192, 168, 1, 50, OWN, MASK) && !in(192, 168, 2, 50, OWN, MASK) && !in(8, 8, 8, 8, OWN, MASK));
	CHECK(!in(192, 168, 1, 45, OWN, MASK) && !in(192, 168, 1, 0, OWN, MASK) && !in(192, 168, 1, 255, OWN, MASK));
	CHECK(in(10, 0, 0, 129, NARROW_OWN, NARROW) && in(10, 0, 0, 190, NARROW_OWN, NARROW));
	CHECK(!in(10, 0, 0, 191, NARROW_OWN, NARROW) && !in(10, 0, 0, 128, NARROW_OWN, NARROW) && !in(10, 0, 0, 50, NARROW_OWN, NARROW));
	CHECK(!in(192, 168, 1, 50, OWN, ALONE) && !in(192, 168, 1, 45, OWN, ALONE));

	/* one TV, listed once however often it answers */
	n = answer(p, "Living Room TV", "Bravia 4K", "aa", "5", 192, 168, 1, 50);
	CHECK(tvfind_take(&l, p, n, tv1, OWN, MASK) && l.n == 1);
	CHECK(!strcmp(l.tv[0].name, "Living Room TV") && !strcmp(l.tv[0].model, "Bravia 4K") && l.tv[0].port == 8009 && l.tv[0].addr[3] == 50);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK) && l.n == 1 && !tvfind_twin(&l, 0));

	/* from another subnet, or naming an address that is not a neighbor's */
	n = answer(p, "Far TV", "M", "bb", "5", 192, 168, 1, 60);
	CHECK(!tvfind_take(&l, p, n, far, OWN, MASK));
	n = answer(p, "Far TV", "M", "bb", "5", 192, 168, 2, 60);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = answer(p, "Far TV", "M", "bb", "5", 93, 184, 216, 34);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = answer(p, "Myself", "M", "bb", "5", 192, 168, 1, 45);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = answer(p, "Everybody", "M", "bb", "5", 192, 168, 1, 255);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	/* ...nor a known TV's row moved to one */
	n = answer(p, "Living Room TV", "Bravia 4K", "aa", "5", 93, 184, 216, 34);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK) && l.tv[0].addr[0] == 192);

	/* a speaker, a question, and half an answer */
	n = answer(p, "Kitchen", "Speaker", "cc", "4", 192, 168, 1, 61);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = castfind_ask(p, sizeof p);
	CHECK(!tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = answer(p, "Bedroom TV", "M", "dd", "5", 192, 168, 1, 51);
	CHECK(!tvfind_take(&l, p, n / 2, tv2, OWN, MASK) && l.n == 1);

	/* a second one with the first's name; then it has another, in its own row */
	n = answer(p, "Living Room TV", "Streamer 4K", "dd", "5", 192, 168, 1, 51);
	CHECK(tvfind_take(&l, p, n, tv2, OWN, MASK) && l.n == 2 && tvfind_twin(&l, 0) && tvfind_twin(&l, 1));
	n = answer(p, "Bedroom TV", "Streamer 4K", "dd", "5", 192, 168, 1, 51);
	CHECK(tvfind_take(&l, p, n, tv2, OWN, MASK) && l.n == 2 && !strcmp(l.tv[1].name, "Bedroom TV") && !tvfind_twin(&l, 0) && !tvfind_twin(&l, 1));
	/* a listed TV's id and name from another device: with the TV's address it
	 * is not that device's to say, and with its own it is a row of its own
	 * beside the TV's, which stays where it was */
	n = answer(p, "Living Room TV", "Bravia 4K", "aa", "5", 192, 168, 1, 50);
	CHECK(!tvfind_take(&l, p, n, tv2, OWN, MASK));
	n = answer(p, "Living Room TV", "Bravia 4K", "aa", "5", 192, 168, 1, 77);
	CHECK(!tvfind_take(&l, p, n, tv2, OWN, MASK) && l.n == 2 && l.tv[0].addr[3] == 50);
	{
		const uint8_t other[4] = { 192, 168, 1, 77 };

		CHECK(tvfind_take(&l, p, n, other, OWN, MASK) && l.n == 3 && l.tv[0].addr[3] == 50 && l.tv[2].addr[3] == 77);
		CHECK(tvfind_twin(&l, 0) && tvfind_twin(&l, 2) && !tvfind_twin(&l, 1));
	}
	CHECK(!tvfind_twin(&l, -1) && !tvfind_twin(&l, 3));

	/* no more than the list holds */
	for (i = 0; i < 2 * TVFIND_MAX; i++) {
		char id[8];

		snprintf(id, sizeof id, "x%d", i);
		const uint8_t at[4] = { 192, 168, 1, (uint8_t)(100 + i) };

		n = answer(p, "TV", "M", id, "5", 192, 168, 1, (uint8_t)(100 + i));
		tvfind_take(&l, p, n, at, OWN, MASK);
	}
	CHECK(l.n == TVFIND_MAX && !strcmp(l.tv[0].id, "aa"));

	/* two with no id are told apart by their addresses */
	l.n = 0;
	n = answer(p, "TV", "M", "", "5", 192, 168, 1, 50);
	CHECK(tvfind_take(&l, p, n, tv1, OWN, MASK));
	n = answer(p, "TV", "M", "", "5", 192, 168, 1, 51);
	CHECK(tvfind_take(&l, p, n, tv2, OWN, MASK) && l.n == 2 && !tvfind_take(&l, p, n, tv2, OWN, MASK));

	/* A TV's answer that the kernel gave to the name's socket, while Share
	 * Screen, File Transfer or SSH has the name on the same Wi-Fi: listed too,
	 * and only while the search runs. One that crossed a router is not. */
#ifdef __APPLE__
#define LO "lo0"
#else
#define LO "lo"
#endif
	if (!tvfind_start(LO, 1)) {
		printf("  skipped: no search on %s here\n", LO);
	} else {
		/* What mdns_start leaves, with no socket */
		g.on = true;
		snprintf(g.ifname, sizeof g.ifname, LO);
		snprintf(g.addr, sizeof g.addr, "127.0.0.1");
		snprintf(g.e.me.host, sizeof g.e.me.host, "zyperos");
		memcpy(g.e.me.addr, (const uint8_t[4]){ 127, 0, 0, 1 }, 4);
		g.e.send = nobody_sends;
		g_pkt_n = answer(g_pkt, "Living Room TV", "Bravia 4K", "aa", "5", 127, 0, 0, 50);
		g_pkt_ttl = 254; mdns_poll(1);
		CHECK(tvfind_found()->n == 0);
		n = answer(g_pkt, "Living Room TV", "Bravia 4K", "aa", "5", 127, 0, 0, 50);
		g_pkt_n = n; g_pkt_ttl = 255; mdns_poll(2);
		CHECK(tvfind_found()->n == 1 && !strcmp(tvfind_found()->tv[0].name, "Living Room TV"));
		tvfind_stop();
		g_pkt_n = answer(g_pkt, "Bedroom TV", "M", "dd", "5", 127, 0, 0, 50); mdns_poll(3);
		CHECK(tvfind_found()->n == 1);
		/* The name, by the address it is on */
		CHECK(mdns_name_at("127.0.0.1") && !strcmp(mdns_name_at("127.0.0.1"), "zyperos.local") && !mdns_name_at("192.168.1.45"));
		g.on = false;
		CHECK(!mdns_name_at("127.0.0.1"));
	}

	if (fails) { printf("tvfind-check: %d failed\n", fails); return 1; }
	printf("tvfind-check: ok\n");
	return 0;
}
