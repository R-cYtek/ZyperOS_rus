/* SPDX-License-Identifier: GPL-3.0-only */
/* See tvfind.h. */
#include "tvfind.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

#include "mdns.h"   /* MDNS_PORT */

#define GROUP        "224.0.0.251"
#define ASK_AGAIN_MS 1000
#define ASKS         2
/* Packets read in one pass of the page's loop: a busy network never holds a frame */
#define LOOK_MS 1000      /* how often the interface's address is read again */
#define READS        16

bool tvfind_in_subnet(const uint8_t addr[4], const uint8_t own[4], const uint8_t mask[4])
{
	bool zeros = true, ones = true, self = true;
	int i;

	for (i = 0; i < 4; i++) {
		const uint8_t host = (uint8_t)~mask[i];

		if ((addr[i] & mask[i]) != (own[i] & mask[i])) return false;
		if (addr[i] & host) zeros = false;
		if ((addr[i] & host) != host) ones = false;
		if (addr[i] != own[i]) self = false;
	}
	return !zeros && !ones && !self;
}

/* A TV is its address: the one its answer came from (tvfind_take). Its id is
 * its own word, and anybody's to repeat. */
static bool same_tv(const cast_tv *a, const cast_tv *b)
{
	return !memcmp(a->addr, b->addr, sizeof a->addr);
}

/* The same TV saying what it said before */
static bool same_word(const cast_tv *a, const cast_tv *b)
{
	return !strcmp(a->name, b->name) && !strcmp(a->model, b->model) && !memcmp(a->addr, b->addr, sizeof a->addr) &&
	       a->port == b->port && a->can == b->can;
}

bool tvfind_take(tvfind_list *l, const uint8_t *p, size_t n, const uint8_t from[4],
                 const uint8_t own[4], const uint8_t mask[4])
{
	cast_tv tv;
	int i;

	if (!tvfind_in_subnet(from, own, mask) || !castfind_read(p, n, &tv)) return false;
	/* A speaker answers too, and has no screen */
	if (!(tv.can & CAST_CAN_VIDEO) || !tvfind_in_subnet(tv.addr, own, mask)) return false;
	/* A TV answers for itself: the address in its answer is the one the
	 * answer came from. Without this, any device on the network could send
	 * a listed TV's id with its own address, the row would move to it, and
	 * the player who picked "Living Room TV" would show the handheld to
	 * that device. What a device says from its own address is a row of its
	 * own; one with a listed TV's name stands beside it, and the two then
	 * show their models (tvfind_twin). This holds a row to the address its
	 * packet says it came from, and no more: a device of the network can
	 * forge that address too, and so make a row for another device there.
	 * It then needs the player to pick that row, and gets one connection
	 * to that device from the handheld. That a row is a TV, nothing here
	 * proves. */
	if (memcmp(from, tv.addr, sizeof tv.addr)) return false;
	for (i = 0; i < l->n; i++) {
		if (!same_tv(&l->tv[i], &tv)) continue;
		if (same_word(&l->tv[i], &tv)) return false;
		l->tv[i] = tv;
		return true;
	}
	if (l->n >= TVFIND_MAX) return false;
	l->tv[l->n++] = tv;
	return true;
}

bool tvfind_twin(const tvfind_list *l, int i)
{
	int k;

	if (i < 0 || i >= l->n) return false;
	for (k = 0; k < l->n; k++)
		if (k != i && !strcmp(l->tv[k].name, l->tv[i].name)) return true;
	return false;
}

/* ---- the socket ---------------------------------------------------------- */

static struct {
	int         fd;
	char        ifname[IF_NAMESIZE];
	uint8_t     own[4], mask[4];
	int         asked;
	unsigned    asked_at, looked_at;
	tvfind_list found;
} g = { .fd = -1 };

/* The interface's address and its subnet's mask, as mdns_start reads them */
static bool address_of(const char *ifname, uint8_t own[4], uint8_t mask[4])
{
	struct ifaddrs *all, *a;
	bool ok = false;

	if (getifaddrs(&all) != 0) return false;
	for (a = all; a && !ok; a = a->ifa_next) {
		if (!a->ifa_addr || !a->ifa_netmask || a->ifa_addr->sa_family != AF_INET || strcmp(a->ifa_name, ifname) ||
		    !(a->ifa_flags & IFF_UP))
			continue;
		memcpy(own, &((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr, 4);
		memcpy(mask, &((struct sockaddr_in *)(void *)a->ifa_netmask)->sin_addr, 4);
		ok = true;
	}
	freeifaddrs(all);
	return ok;
}

static void ask(unsigned now)
{
	uint8_t q[64];
	const size_t n = castfind_ask(q, sizeof q);
	struct sockaddr_in to;

	memset(&to, 0, sizeof to);
	to.sin_family = AF_INET;
	to.sin_port = htons(MDNS_PORT);
	inet_pton(AF_INET, GROUP, &to.sin_addr);
	if (sendto(g.fd, q, n, 0, (const struct sockaddr *)&to, sizeof to) < 0)
		fprintf(stderr, "tvfind: the question on %s: %s\n", g.ifname, strerror(errno));
	g.asked++;
	g.asked_at = now;
}

/* An answer is sent with TTL 255 (RFC 6762, 11) and every router takes one
 * off: with less it came from beyond one, whatever address it says it is from.
 * A sender's address can be forged by a device of the network itself, and this
 * does not stop that. */
static void take(const uint8_t *p, size_t n, const uint8_t src[4], int ttl)
{
	if (ttl == 255 && tvfind_take(&g.found, p, n, src, g.own, g.mask))
		fprintf(stderr, "tvfind: %d found\n", g.found.n);
}

bool tvfind_start(const char *ifname, unsigned now_ms)
{
	struct sockaddr_in any;
	struct in_addr ia;
	unsigned char ttl = 255, loop = 0;
	int one = 1;

	tvfind_stop();
	memset(&g.found, 0, sizeof g.found);
	if (!address_of(ifname, g.own, g.mask)) return false;
	snprintf(g.ifname, sizeof g.ifname, "%s", ifname);
	memcpy(&ia, g.own, 4);
	if ((g.fd = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return false;
	fcntl(g.fd, F_SETFD, FD_CLOEXEC);
	fcntl(g.fd, F_SETFL, fcntl(g.fd, F_GETFL) | O_NONBLOCK);
	/* On the group's own port, beside zyperos.local (mdns.c) when that runs: a
	 * TV answers to the handheld alone or to the whole group, as it finds
	 * right (RFC 6762, 5.4). The group's come here; one to the handheld alone
	 * comes here or to the name's socket, which hands it on. */
	setsockopt(g.fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
	setsockopt(g.fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
#ifdef SO_BINDTODEVICE
	/* Only this interface's packets, and only out of it */
	if (setsockopt(g.fd, SOL_SOCKET, SO_BINDTODEVICE, ifname, (socklen_t)strlen(ifname) + 1) < 0)
		fprintf(stderr, "tvfind: SO_BINDTODEVICE %s: %s\n", ifname, strerror(errno));
#endif
	memset(&any, 0, sizeof any);
	any.sin_family = AF_INET;
	any.sin_port = htons(MDNS_PORT);
	any.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(g.fd, (struct sockaddr *)&any, sizeof any) < 0) {
		fprintf(stderr, "tvfind: port %d: %s\n", MDNS_PORT, strerror(errno));
		tvfind_stop();
		return false;
	}
	{
		struct ip_mreq m;

		memset(&m, 0, sizeof m);
		inet_pton(AF_INET, GROUP, &m.imr_multiaddr);
		m.imr_interface = ia;
		if (setsockopt(g.fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) < 0)
			fprintf(stderr, "tvfind: the group on %s: %s\n", ifname, strerror(errno));
	}
	setsockopt(g.fd, IPPROTO_IP, IP_MULTICAST_IF, &ia, sizeof ia);
	setsockopt(g.fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
	setsockopt(g.fd, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof loop);
	/* Each answer's TTL: one that crossed a router has less than 255 (tvfind_poll) */
	setsockopt(g.fd, IPPROTO_IP, IP_RECVTTL, &one, sizeof one);
	mdns_answers_to(take);
	g.asked = 0;
	ask(now_ms);
	return true;
}

void tvfind_poll(unsigned now_ms)
{
	static uint8_t in[4096];
	int i;

	if (g.fd < 0) return;
	/* The list is one network's. With another address or mask on the
	 * interface the handheld is on another network, or on the same one
	 * anew: what was found is forgotten and asked for again, so no TV of
	 * the last network is offered in this one, where its number is
	 * somebody else's. (Two networks that give the handheld the very same
	 * address cannot be told apart here.) */
	if (now_ms - g.looked_at >= LOOK_MS) {
		uint8_t own[4], mask[4];

		g.looked_at = now_ms;
		if (!address_of(g.ifname, own, mask)) {
			memset(&g.found, 0, sizeof g.found);
			return;
		}
		if (memcmp(own, g.own, 4) || memcmp(mask, g.mask, 4)) {
			char ifname[IF_NAMESIZE];

			snprintf(ifname, sizeof ifname, "%s", g.ifname);
			fprintf(stderr, "tvfind: another address on %s: the search starts anew\n", ifname);
			tvfind_start(ifname, now_ms);
			return;
		}
	}
	for (i = 0; i < READS; i++) {
		struct sockaddr_in from;
		union { struct cmsghdr h; char b[256]; } ctl;
		struct iovec io = { in, sizeof in };
		struct msghdr msg;
		struct cmsghdr *c;
		uint8_t src[4];
		ssize_t got;
		int ttl = -1;

		memset(&msg, 0, sizeof msg);
		msg.msg_name = &from;
		msg.msg_namelen = sizeof from;
		msg.msg_iov = &io;
		msg.msg_iovlen = 1;
		msg.msg_control = ctl.b;
		msg.msg_controllen = sizeof ctl.b;
		got = recvmsg(g.fd, &msg, 0);
		if (got <= 0) break;
		for (c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
			if (c->cmsg_level != IPPROTO_IP) continue;
			/* Linux says IP_TTL with an int, macOS IP_RECVTTL with a byte (as mdns.c reads it) */
			if (c->cmsg_type == IP_TTL) { int v; memcpy(&v, CMSG_DATA(c), sizeof v); ttl = v; }
#ifdef IP_RECVTTL
			if (c->cmsg_type == IP_RECVTTL) ttl = *(unsigned char *)CMSG_DATA(c);
#endif
		}
		memcpy(src, &from.sin_addr, 4);
		take(in, (size_t)got, src, ttl);
	}
	if (g.asked < ASKS && now_ms - g.asked_at >= ASK_AGAIN_MS) ask(now_ms);
}

void tvfind_stop(void)
{
	mdns_answers_to(NULL);
	if (g.fd >= 0) close(g.fd);
	g.fd = -1;
}

const tvfind_list *tvfind_found(void) { return &g.found; }

bool tvfind_near(const cast_tv *tv)
{
	uint8_t own[4], mask[4];

	return g.ifname[0] && address_of(g.ifname, own, mask) && tvfind_in_subnet(tv->addr, own, mask);
}
