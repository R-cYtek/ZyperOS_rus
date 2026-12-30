/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Screen's sender against somebody hostile on the network. zystream
 * itself runs on the loopback (the build with the address and the undefined-
 * behavior sanitizers, so a read past an end is a fault and not luck), and
 * this program is two people:
 *
 *   a stranger, who has no key and no PIN: datagrams of every size and of
 *   every kind's first byte, STUN with lengths that lie, a real DTLS hello
 *   and RTCP before anything else, offers with no code, a site's name as the
 *   Host and a site's Origin, a body and a head far too long, connections
 *   that say half a request, and a flood while somebody watches. The
 *   stranger never gets one datagram back, never an answer to an offer, and
 *   who watches goes on watching.
 *
 *   a guest gone bad, who was let in with the key: the handshake before the
 *   address is proven, a certificate that is not the offer's, a hello
 *   changed bit by bit, RTCP with no seal and with a broken one, sealed RTCP
 *   that is junk inside, data where a viewer sends none, and a whole new
 *   picture asked for without end. The guest gets no picture without the
 *   right handshake, is dropped for data, and cannot make the encoder give
 *   more whole pictures than its limit.
 *
 * The STUN requests and their tags are made here with OpenSSL and zlib, not
 * with the sender's code; the guest's RTCP seal is the sender's own (its
 * bytes are checked against another making in tools/zystream-check.c), with
 * the handshake's keys the other way round.
 *
 *     zystream-hostile BIN ROOT      (build-native/zystream-hard, tools/zystream-test)
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <zlib.h>

#include "../src/zystream/srtp.h"

#define KEY "Hq7mW2xLp9Tz4RbN"
#define PIN "5820"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, what); fails++; } } while (0)

static const char *g_bin, *g_root;
static char g_door[300], g_out[300], g_err[300], g_state[300], g_host[40];
static int g_port;
static pid_t g_pid;
static struct sockaddr_in g_to, g_media;    /* the page's address, and where it hears UDP */
static SSL_CTX *g_cctx;

static int64_t now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* A count that repeats: the same junk at every run */
static uint32_t rnd_state = 0x2545f491u;
static uint32_t rnd(void)
{
	rnd_state ^= rnd_state << 13;
	rnd_state ^= rnd_state >> 17;
	rnd_state ^= rnd_state << 5;
	return rnd_state;
}

static void junk(uint8_t *d, size_t n)
{
	for (size_t i = 0; i < n; i++) d[i] = (uint8_t)rnd();
}

static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void w32(uint8_t *p, uint32_t v) { w16(p, v >> 16); w16(p + 2, v); }

/* ---- what zystream said --------------------------------------------------- */

static char g_text[1 << 20];

static const char *slurp(const char *path)
{
	FILE *f = fopen(path, "r");
	size_t n = 0;

	if (f) { n = fread(g_text, 1, sizeof g_text - 1, f); fclose(f); }
	g_text[n] = 0;
	return g_text;
}

static int said(const char *path, const char *what)
{
	int n = 0;

	for (const char *p = slurp(path); (p = strstr(p, what)); p += strlen(what)) n++;
	return n;
}

static bool said_within(const char *path, const char *what, int times, int ms)
{
	const int64_t until = now_ms() + ms;

	while (said(path, what) < times) {
		if (now_ms() > until) return false;
		usleep(20000);
	}
	return true;
}

/* ---- HTTP, by hand: a stranger says what a browser would not -------------- */

static bool send_all(int fd, const void *d, size_t n)
{
	while (n) {
		const ssize_t k = send(fd, d, n, 0);

		if (k <= 0) return false;
		d = (const char *)d + k;
		n -= (size_t)k;
	}
	return true;
}

static int tcp(void)
{
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	struct timeval tv = { 3, 0 };

	if (fd < 0) return -1;
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	if (connect(fd, (struct sockaddr *)&g_to, sizeof g_to)) { close(fd); return -1; }
	return fd;
}

/* The answer's status (0 for none), and the whole answer in out. `host` NULL
 * is zystream's own address; `more` is header lines, each with its end. */
static int http(const char *method, const char *path, const char *host, const char *more,
                const void *body, size_t bn, char *out, size_t on)
{
	static char head[24000];
	char buf[8192];
	size_t got = 0;
	const int fd = tcp();
	int hn;

	if (out && on) out[0] = 0;
	if (fd < 0) return 0;
	hn = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: %s\r\nContent-Length: %zu\r\n%s\r\n",
	              method, path, host ? host : g_host, bn, more ? more : "");
	if (send_all(fd, head, (size_t)hn) && bn) send_all(fd, body, bn);
	while (got < sizeof buf - 1) {
		const ssize_t n = recv(fd, buf + got, sizeof buf - 1 - got, 0);
		const char *end, *cl;

		if (n <= 0) break;
		got += (size_t)n;
		buf[got] = 0;
		if (!(end = strstr(buf, "\r\n\r\n"))) continue;
		cl = strcasestr(buf, "\r\nContent-Length:");
		if (!cl || cl > end || got >= (size_t)(end + 4 - buf) + (size_t)atol(cl + 17)) break;
	}
	buf[got] = 0;
	close(fd);
	if (out && on) snprintf(out, on, "%s", buf);
	return got >= 12 && !strncmp(buf, "HTTP/1.", 7) ? atoi(buf + 9) : 0;
}

static bool alive(void)
{
	int st;

	return waitpid(g_pid, &st, WNOHANG) == 0 && http("GET", "/", NULL, NULL, NULL, 0, NULL, 0) == 200;
}

/* ---- STUN, made here ------------------------------------------------------ */

static size_t attr(uint8_t *m, size_t at, int type, const void *v, size_t n)
{
	w16(m + at, (uint32_t)type);
	w16(m + at + 2, (uint32_t)n);
	memset(m + at + 4, 0, (n + 3) & ~(size_t)3);
	if (n) memcpy(m + at + 4, v, n);
	return at + 4 + ((n + 3) & ~(size_t)3);
}

static size_t binding(uint8_t *m, const char *ufrag, const char *pwd, bool use)
{
	char user[48];
	uint8_t mac[EVP_MAX_MD_SIZE];
	unsigned mn = 0;
	uint32_t crc;
	size_t at = 20;
	const int ul = snprintf(user, sizeof user, "%s:peer", ufrag);

	w16(m, 1);
	w32(m + 4, 0x2112a442u);
	junk(m + 8, 12);
	at = attr(m, at, 6, user, (size_t)ul);
	if (use) at = attr(m, at, 0x25, NULL, 0);
	w16(m + 2, (uint32_t)(at - 20 + 24));
	HMAC(EVP_sha1(), pwd, (int)strlen(pwd), m, at, mac, &mn);
	at = attr(m, at, 8, mac, 20);
	w16(m + 2, (uint32_t)(at - 20 + 8));
	crc = (uint32_t)crc32(0, m, (uInt)at) ^ 0x5354554eu;
	w32(mac, crc);
	return attr(m, at, 0x8028, mac, 4);
}

/* ---- a guest: a socket, and a browser's handshake ------------------------- */

typedef struct {
	EVP_PKEY *k;
	X509     *x;
	char      fp[100];
} ident;

static bool ident_make(ident *d)
{
	X509_NAME *name = X509_NAME_new();
	uint8_t md[EVP_MAX_MD_SIZE];
	unsigned mn = 0;

	d->k = EVP_EC_gen("P-256");
	d->x = X509_new();
	if (!d->k || !d->x || !name) return false;
	ASN1_INTEGER_set(X509_get_serialNumber(d->x), 1);
	X509_gmtime_adj(X509_getm_notBefore(d->x), -86400);
	X509_gmtime_adj(X509_getm_notAfter(d->x), 86400);
	X509_set_pubkey(d->x, d->k);
	X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const uint8_t *)"guest", -1, -1, 0);
	X509_set_subject_name(d->x, name);
	X509_set_issuer_name(d->x, name);
	X509_NAME_free(name);
	if (!X509_sign(d->x, d->k, EVP_sha256()) || !X509_digest(d->x, EVP_sha256(), md, &mn) || mn != 32) return false;
	for (unsigned i = 0; i < mn; i++) snprintf(d->fp + i * 3, 4, "%02X%s", md[i], i + 1 < mn ? ":" : "");
	return true;
}

typedef struct {
	int   fd;
	char  ufrag[16], pwd[32];
	SSL  *ssl;
	BIO  *rb, *wb;
	srtp  keys;               /* the handshake's, the other way round: seals as a browser */
	bool  keyed;
	long  stun, dtls, rtp, reports, unread, other;
} cl;

static int udp(void)
{
	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in a = { 0 };

	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof a) || fcntl(fd, F_SETFL, O_NONBLOCK)) { perror("udp"); exit(2); }
	return fd;
}

static void cl_open(cl *c)
{
	memset(c, 0, sizeof *c);
	c->fd = udp();
}

static void cl_close(cl *c)
{
	if (c->ssl) SSL_free(c->ssl);
	close(c->fd);
	memset(c, 0, sizeof *c);
	c->fd = -1;
}

static void cl_send(const cl *c, const void *d, size_t n)
{
	sendto(c->fd, d, n, 0, (const struct sockaddr *)&g_media, sizeof g_media);
}

static void cl_flush(cl *c)
{
	uint8_t b[4096];
	int n;

	while (c->ssl && (n = BIO_read(c->wb, b, sizeof b)) > 0) cl_send(c, b, (size_t)n);
}

/* What comes in `ms`, each datagram counted by its kind (RFC 7983); with
 * `first`, no longer than until something came */
static void cl_take(cl *c, int ms, bool first)
{
	const int64_t until = now_ms() + ms;

	for (;;) {
		struct pollfd p = { c->fd, POLLIN, 0 };
		const int64_t left = until - now_ms();
		uint8_t d[4096];
		ssize_t n;
		bool any = false;

		if (poll(&p, 1, left > 0 ? (int)left : 0) > 0) {
			while ((n = recv(c->fd, d, sizeof d, 0)) > 0) {
				any = true;
				if (d[0] < 4) c->stun += n == 64 && d[0] == 1 && d[1] == 1;
				else if (d[0] >= 20 && d[0] < 64) {
					c->dtls++;
					if (c->ssl) BIO_write(c->rb, d, (int)n);
				} else if (d[0] >= 128 && d[0] < 192 && n >= 12) {
					if (d[1] >= 192 && d[1] < 224) {
						if (c->keyed && srtcp_open(&c->keys, d, (size_t)n)) c->reports++;
						else c->unread++;
					} else c->rtp += d[8] == 0x5a && d[9] == 0x76;
				} else c->other++;
			}
		}
		if ((first && any) || now_ms() >= until) return;
	}
}

/* The offer, as the page sends it, with the certificate's print `fp` */
static int cl_join(cl *c, const char *fp, const char *door, const char *host, const char *more)
{
	char offer[800], ans[8192], path[160];
	const char *p;
	const int n = snprintf(offer, sizeof offer,
		"m=video 9 UDP/TLS/RTP/SAVPF 104\r\na=mid:0\r\na=fingerprint:sha-256 %s\r\na=rtpmap:104 H264/90000\r\n"
		"a=fmtp:104 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f\r\n"
		"m=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:1\r\na=rtpmap:111 opus/48000/2\r\n", fp);
	int st;

	snprintf(path, sizeof path, "/offer%s%s", *door ? "?" : "", door);
	st = http("POST", path, host, more, offer, (size_t)n, ans, sizeof ans);
	if (st != 200) return st;
	if (!(p = strstr(ans, "a=ice-ufrag:")) || sscanf(p + 12, "%15[a-z0-9]", c->ufrag) != 1) return -1;
	if (!(p = strstr(ans, "a=ice-pwd:")) || sscanf(p + 10, "%31[a-z0-9]", c->pwd) != 1) return -1;
	return 200;
}

static bool cl_stun(cl *c, bool use)
{
	uint8_t m[200];
	const long before = c->stun;

	cl_send(c, m, binding(m, c->ufrag, c->pwd, use));
	cl_take(c, 500, true);
	for (int i = 0; i < 5 && c->stun == before; i++) cl_take(c, 100, true);
	return c->stun > before;
}

static SSL *ssl_for(const ident *id, BIO **rb, BIO **wb)
{
	SSL *s = SSL_new(g_cctx);

	*rb = BIO_new(BIO_s_mem());
	*wb = BIO_new(BIO_s_mem());
	if (!s || !*rb || !*wb) { fprintf(stderr, "no memory\n"); exit(2); }
	BIO_set_mem_eof_return(*rb, -1);
	BIO_set_mem_eof_return(*wb, -1);
	SSL_set_bio(s, *rb, *wb);
	SSL_use_certificate(s, id->x);
	SSL_use_PrivateKey(s, id->k);
	SSL_set_options(s, SSL_OP_NO_QUERY_MTU);
	DTLS_set_link_mtu(s, 1200);
	SSL_set_connect_state(s);
	return s;
}

/* A browser's first word of the handshake, as bytes */
static size_t hello(const ident *id, uint8_t *out, size_t room)
{
	BIO *rb, *wb;
	SSL *s = ssl_for(id, &rb, &wb);
	int n;

	SSL_do_handshake(s);
	n = BIO_read(wb, out, (int)room);
	SSL_free(s);
	return n > 0 ? (size_t)n : 0;
}

static bool cl_shake(cl *c, const ident *id, int ms)
{
	const int64_t until = now_ms() + ms;
	uint8_t m[SRTP_MATERIAL], turned[SRTP_MATERIAL];

	c->ssl = ssl_for(id, &c->rb, &c->wb);
	for (;;) {
		const int r = SSL_do_handshake(c->ssl);
		long before;

		cl_flush(c);
		if (r == 1) break;
		if (SSL_get_error(c->ssl, r) != SSL_ERROR_WANT_READ || now_ms() > until) return false;
		before = c->dtls;
		cl_take(c, 50, true);
		if (c->dtls == before && DTLSv1_handle_timeout(c->ssl) > 0) cl_flush(c);
	}
	if (SSL_export_keying_material(c->ssl, m, sizeof m, "EXTRACTOR-dtls_srtp", 19, NULL, 0, 0) != 1) return false;
	/* The client's key, the server's, the client's salt, the server's (RFC
	 * 5764 4.2): turned, so that what the sender's code calls "ours" is the
	 * browser's here */
	memcpy(turned, m + 16, 16);
	memcpy(turned + 16, m, 16);
	memcpy(turned + 32, m + 46, 14);
	memcpy(turned + 46, m + 32, 14);
	c->keyed = srtp_keys(&c->keys, turned);
	return c->keyed;
}

/* A browser's word for a whole new picture: its report, then the PLI */
static size_t pli(uint8_t *p)
{
	memset(p, 0, 20);
	p[0] = 0x80; p[1] = 201; w16(p + 2, 1); w32(p + 4, 0x11223344u);
	p[8] = 0x81; p[9] = 206; w16(p + 10, 2); w32(p + 12, 0x11223344u); w32(p + 16, 0x5a760001u);
	return 20;
}

static size_t cl_seal(cl *c, uint8_t *pk, size_t n)
{
	return srtcp_seal(&c->keys, pk, n);
}

/* ---- the stranger --------------------------------------------------------- */

static long heard(int s, int ms)
{
	const int64_t until = now_ms() + ms;
	long n = 0;

	for (;;) {
		struct pollfd p = { s, POLLIN, 0 };
		const int64_t left = until - now_ms();
		uint8_t d[4096];

		if (poll(&p, 1, left > 0 ? (int)left : 0) > 0)
			while (recv(s, d, sizeof d, 0) > 0) n++;
		if (now_ms() >= until) return n;
	}
}

static void to_port(int s, const void *d, size_t n)
{
	sendto(s, d, n, 0, (const struct sockaddr *)&g_media, sizeof g_media);
}

/* Every size, every kind's first byte, and for each kind the fields that
 * count set to lie */
static void stranger_shapes(int s)
{
	static const size_t sizes[] = { 0, 1, 2, 3, 4, 7, 8, 11, 12, 19, 20, 21, 24, 27, 28, 31, 32, 44, 63, 64, 65, 96, 100, 255, 256,
	                                511, 512, 1199, 1200, 1279, 1280, 1281, 1284, 1472, 2047, 2048, 2049, 4000, 9000 };
	static const uint8_t first[] = { 0, 1, 2, 3, 4, 19, 20, 21, 22, 23, 63, 64, 127, 128, 129, 144, 191, 192, 255 };
	static uint8_t d[9216];
	int sent = 0;

	for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		const size_t n = sizes[i];

		for (size_t f = 0; f < sizeof first; f++) {
			for (int shape = 0; shape < 5; shape++) {
				junk(d, n < 64 ? 64 : n);
				d[0] = first[f];
				if (first[f] < 4 && n >= 20 && shape) {
					/* A Binding request whose length is right, too long, too
					 * short, and whose attributes say more than there is */
					w16(d, 1);
					w16(d + 2, shape == 1 ? (uint32_t)(n - 20) : shape == 2 ? 0xffff : shape == 3 ? (uint32_t)(n - 16) : (uint32_t)(n - 20));
					w32(d + 4, 0x2112a442u);
					for (size_t at = 20; shape == 4 && at + 4 <= n; at += 4 + (rnd() % 3) * 4) {
						static const uint16_t types[] = { 6, 8, 0x25, 0x8028, 0x20, 0x24 };

						w16(d + at, types[rnd() % 6]);
						w16(d + at + 2, rnd() & 1 ? 0xffff : rnd() % 40);
					}
				} else if (first[f] >= 20 && first[f] < 64 && n >= 13 && shape) {
					/* A DTLS record: the version, the first numbers, a length that lies */
					d[1] = 0xfe; d[2] = 0xfd;
					memset(d + 3, 0, 8);
					w16(d + 11, shape == 1 ? (uint32_t)(n - 13) : shape == 2 ? 0xffff : shape == 3 ? 0 : (uint32_t)(n + 100));
				} else if (first[f] >= 128 && first[f] < 192 && n >= 8 && shape) {
					/* RTCP: its kinds, a length in words that lies */
					d[1] = (uint8_t)(200 + rnd() % 7);
					w16(d + 2, shape == 1 ? (uint32_t)(n / 4 - 1) : shape == 2 ? 0xffff : shape == 3 ? 0 : (uint32_t)(n / 4 + 9));
				}
				to_port(s, d, n);
				if (++sent % 16 == 0) usleep(300);
			}
		}
	}
	CHECK(heard(s, 400) == 0, "the stranger's datagrams of every shape get nothing back");
	CHECK(alive(), "zystream lives after them");
}

/* What a browser says, in an order no browser has: with no offer taken */
static void stranger_order(int s, const ident *id)
{
	uint8_t d[2100];
	srtp none;
	size_t n;

	n = hello(id, d, sizeof d);
	CHECK(n > 0, "a hello to send");
	for (int i = 0; i < 20; i++) to_port(s, d, n);
	memset(&none, 0, sizeof none);
	for (int i = 0; i < 20; i++) {
		n = pli(d);
		n = srtcp_seal(&none, d, n);
		to_port(s, d, n);
	}
	for (int i = 0; i < 20; i++) to_port(s, d, binding(d, "nobody12", "pppppppppppppppppppppppp", true));
	CHECK(heard(s, 400) == 0, "a hello, RTCP and a signed request with nobody let in get nothing back");
	CHECK(alive(), "zystream lives after them");
}

static void stranger_http(const ident *id)
{
	static char big[1 << 20];
	char head[20100], out[8192];
	int idle[30], open = 0, st, fd;
	cl c;

	cl_open(&c);
	CHECK(cl_join(&c, id->fp, "", NULL, NULL) == 403, "an offer with no code");
	CHECK(cl_join(&c, id->fp, "k=" KEY "x", NULL, NULL) == 403, "an offer with a key too long");
	CHECK(cl_join(&c, id->fp, "k=", NULL, NULL) == 403, "an offer with an empty key");
	/* A site that gave its own name this address (the Host is the site's),
	 * and a site's page that posts here (the Origin is the site's): neither
	 * gets the page, and neither a right key nor a PIN counts from them */
	CHECK(http("GET", "/", "evil.example", NULL, NULL, 0, NULL, 0) == 403, "the page under a site's name");
	CHECK(http("GET", "/", "127.0.0.1", NULL, NULL, 0, NULL, 0) == 403, "the page with no port in the name");
	CHECK(cl_join(&c, id->fp, "k=" KEY, "evil.example", NULL) == 403, "the right key under a site's name");
	CHECK(cl_join(&c, id->fp, "k=" KEY, NULL, "Origin: http://evil.example\r\n") == 403, "the right key from a site's page");
	for (int i = 0; i < 12; i++) {
		char door[24];

		snprintf(door, sizeof door, "pin=%04d", 9000 + i);
		snprintf(out, sizeof out, "/offer?%s", door);
		st = http("POST", out, NULL, "Origin: http://evil.example\r\n", "x", 1, NULL, 0);
		CHECK(st == 403, "a PIN from a site's page");
	}
	CHECK(!strstr(slurp(g_state), "pin closed"), "a site's PINs use up no tries");
	/* Too much: a body of a megabyte, a head of 20000 bytes, bytes that are no request */
	memset(big, 'a', sizeof big);
	CHECK(http("POST", "/offer?k=" KEY, NULL, NULL, big, sizeof big, NULL, 0) != 200, "a body of a megabyte");
	memset(head, 'b', sizeof head);
	memcpy(head, "X-A: ", 5);
	memcpy(head + sizeof head - 3, "\r\n", 3);
	CHECK(http("GET", "/", NULL, head, NULL, 0, NULL, 0) != 200, "a head of 20000 bytes");
	for (int i = 0; i < 20; i++) {
		if ((fd = tcp()) < 0) continue;
		junk((uint8_t *)big, 4096);
		send_all(fd, big, 4096);
		close(fd);
	}
	CHECK(alive(), "zystream lives after them");
	/* Offers with no code, as fast as they go */
	for (int i = 0; i < 200; i++) CHECK(cl_join(&c, id->fp, i & 1 ? "" : "k=aaaaaaaaaaaaaaaa", NULL, NULL) == 403, "an offer with no code, in a flood");
	CHECK(said(g_out, "VIEWERS 1") == 0 && said(g_err, "the encoder starts") == 0, "nobody was let in, and no encoder ran");
	/* Half a request, on as many connections as are taken, and left open */
	for (int i = 0; i < 30; i++) {
		if ((fd = tcp()) < 0) continue;
		send_all(fd, "GET / HTTP/1.1\r\nHost: ", 22);
		idle[open++] = fd;
	}
	usleep(200000);
	st = http("GET", "/", NULL, NULL, NULL, 0, out, sizeof out);
	printf("zystream-hostile: note: with %d half requests left open, the page answers %s\n", open, st == 200 ? "still" : "NOT (until they close or 20 s pass)");
	for (int i = 0; i < open; i++) close(idle[i]);
	usleep(200000);
	CHECK(alive(), "the page answers again when they are closed");
	cl_close(&c);
}

/* ---- the guest gone bad --------------------------------------------------- */

static void guest_wrong_cert(const ident *said_id, const ident *used)
{
	cl c;

	cl_open(&c);
	CHECK(cl_join(&c, said_id->fp, "k=" KEY, NULL, NULL) == 200, "a guest is let in");
	CHECK(cl_stun(&c, true), "its signed request is answered");
	cl_shake(&c, used, 3000);
	CHECK(said_within(g_err, "its certificate is not its offer's", 1, 2000), "a certificate that is not the offer's is refused");
	cl_take(&c, 600, false);
	CHECK(c.rtp == 0 && said(g_out, "VIEWERS 1") == 0, "and gets no picture");
	CHECK(!cl_stun(&c, false), "and is gone: its request is no more answered");
	CHECK(alive(), "zystream lives after it");
	cl_close(&c);
}

/* A hello changed bit by bit, and junk in a record's shape, from a proven address */
static void guest_broken_handshake(const ident *id)
{
	uint8_t base[2100], d[2100];
	const size_t n = hello(id, base, sizeof base);
	cl c;

	cl_open(&c);
	CHECK(cl_join(&c, id->fp, "k=" KEY, NULL, NULL) == 200, "a second guest is let in");
	CHECK(cl_stun(&c, true), "its signed request is answered");
	for (int i = 0; i < 400 && n > 14; i++) {
		size_t len = n;

		memcpy(d, base, n);
		if (i % 4 == 3) len = 1 + rnd() % n;                     /* cut */
		else if (i % 4 == 2) junk(d + 13, n - 13);               /* a record's head, junk inside */
		else for (int k = 0; k <= i % 3; k++) d[rnd() % n] ^= (uint8_t)(1u << (rnd() & 7));
		cl_send(&c, d, len);
		if (i % 8 == 0) cl_take(&c, 2, false);
	}
	for (int i = 0; i < 200; i++) {
		const size_t len = 13 + rnd() % 1500;

		junk(d, len);
		d[0] = (uint8_t)(20 + rnd() % 44);
		d[1] = 0xfe; d[2] = 0xfd;
		cl_send(&c, d, len);
	}
	cl_take(&c, 500, false);
	CHECK(c.rtp == 0 && said(g_out, "VIEWERS 1") == 0, "a broken handshake gets no picture");
	CHECK(alive(), "zystream lives after it");
	cl_close(&c);
}

static void guest_watches_and_abuses(const ident *id, int stranger)
{
	uint8_t d[2100], good[64];
	char origin[80];
	size_t n, gn;
	long before, answered;
	int64_t until, next;
	cl c;

	cl_open(&c);
	snprintf(origin, sizeof origin, "Origin: http://%s\r\n", g_host);
	CHECK(cl_join(&c, id->fp, "pin=" PIN, NULL, origin) == 200, "a guest with the PIN, from the page itself, is let in");
	/* The handshake and RTCP before the address is proven: silence */
	n = hello(id, d, sizeof d);
	for (int i = 0; i < 5; i++) cl_send(&c, d, n);
	cl_take(&c, 300, false);
	CHECK(c.dtls == 0 && c.stun == 0 && c.rtp == 0, "a hello before the signed request gets nothing");
	/* The stranger knows the guest's name (it went over the air), not its password */
	for (int i = 0; i < 20; i++) to_port(stranger, d, binding(d, c.ufrag, "wrongwrongwrongwrongwron", true));
	CHECK(heard(stranger, 300) == 0, "the guest's name with a wrong password gets nothing");
	CHECK(cl_stun(&c, true), "the guest's signed request is answered");
	CHECK(cl_shake(&c, id, 5000), "the handshake");
	CHECK(said_within(g_out, "VIEWERS 1", 1, 3000), "the guest watches");
	cl_take(&c, 1500, false);
	CHECK(c.rtp > 10, "pictures come");
	CHECK(c.reports > 0, "the sender's reports open with the handshake's keys");

	/* RTCP with no seal, of every size; a sealed one with one bit changed; a sealed one cut */
	gn = cl_seal(&c, good, pli(good));
	CHECK(gn == 34, "a sealed PLI");
	for (size_t len = 0; len <= 2048; len += 1 + rnd() % 7) {
		junk(d, len < 8 ? 8 : len);
		d[0] = (uint8_t)(128 + rnd() % 64);
		d[1] = (uint8_t)(200 + rnd() % 7);
		cl_send(&c, d, len);
		if (len % 64 < 7) cl_take(&c, 1, false);
	}
	for (int i = 0; i < 200; i++) {
		memcpy(d, good, gn);
		d[rnd() % gn] ^= (uint8_t)(1u << (rnd() & 7));
		cl_send(&c, d, i % 5 == 4 ? 1 + rnd() % gn : gn);
	}
	/* Sealed, and junk inside: the reader behind the seal */
	for (int i = 0; i < 300; i++) {
		size_t len = 8 + rnd() % 1200;

		junk(d, len);
		d[0] = (uint8_t)(128 + rnd() % 64);
		if (i & 1) { d[1] = (uint8_t)(200 + rnd() % 7); w16(d + 2, rnd() & 1 ? (uint32_t)(len / 4 - 1) : rnd()); }
		len = cl_seal(&c, d, len);
		cl_send(&c, d, len);
		if (i % 16 == 0) cl_take(&c, 1, false);
	}
	before = c.rtp;
	cl_take(&c, 800, false);
	CHECK(c.rtp > before + 5, "pictures go on after RTCP that is junk");
	CHECK(alive(), "zystream lives after it");

	/* The stranger's flood, two seconds: junk, the handshake's kind, and
	 * requests under the guest's name, which cost the sender a tag each */
	before = c.rtp;
	answered = 0;
	until = now_ms() + 2000;
	next = now_ms();
	while (now_ms() < until) {
		for (int i = 0; i < 300; i++) {
			const int kind = i % 3;
			size_t len = 20 + rnd() % 1200;

			if (kind == 0) len = binding(d, c.ufrag, "wrongwrongwrongwrongwron", true);
			else { junk(d, len); if (kind == 1) { d[0] = 22; d[1] = 0xfe; d[2] = 0xfd; } }
			to_port(stranger, d, len);
		}
		cl_take(&c, 0, false);
		if (now_ms() >= next) { answered += cl_stun(&c, false); next = now_ms() + 400; }
	}
	CHECK(c.rtp > before + 10, "pictures go on through a stranger's flood");
	CHECK(answered > 0, "and the guest's requests are answered through it");
	CHECK(heard(stranger, 200) == 0, "and the flood gets nothing back");
	CHECK(said(g_out, "VIEWERS 0") == 1, "and nobody was dropped for it");

	/* Data where a viewer sends none */
	SSL_write(c.ssl, "what a viewer does not send", 27);
	cl_flush(&c);
	CHECK(said_within(g_err, "it sent what a viewer does not send", 1, 2000), "a guest that sends data is dropped");
	cl_take(&c, 300, false);
	before = c.rtp;
	cl_take(&c, 500, false);
	CHECK(c.rtp == before, "and gets no more pictures");
	CHECK(said_within(g_err, "the encoder stops", 1, 2000), "and the encoder stops with nobody watching");
	cl_close(&c);
}

/* A whole new picture, asked for 300 times in a second and a half */
static void guest_asks_without_end(const ident *id)
{
	uint8_t d[64], again[64];
	size_t n = 0;
	const char *p, *last = NULL;
	long pictures = 0, keys = 0;
	int64_t until, next;
	const int stops = said(g_err, "the encoder stops");
	cl c;

	cl_open(&c);
	CHECK(cl_join(&c, id->fp, "k=" KEY, NULL, NULL) == 200, "a guest is let in again");
	CHECK(cl_stun(&c, true) && cl_shake(&c, id, 5000), "and watches");
	cl_take(&c, 300, false);
	until = now_ms() + 1500;
	next = now_ms() + 400;
	for (int i = 0; now_ms() < until; i++) {
		if (i % 3 == 2 && n) cl_send(&c, again, n);              /* a copy of the last one */
		else { n = cl_seal(&c, d, pli(d)); memcpy(again, d, n); cl_send(&c, d, n); }
		cl_take(&c, 5, false);
		if (now_ms() >= next) { cl_stun(&c, false); next = now_ms() + 400; }
	}
	cl_take(&c, 400, false);
	CHECK(c.rtp > 10, "pictures came all the while");
	SSL_shutdown(c.ssl);
	cl_flush(&c);
	CHECK(said_within(g_err, "the encoder stops", stops + 1, 3000), "a guest that says goodbye is gone at once");
	for (p = slurp(g_err); (p = strstr(p, "STAT pictures=")); p++) last = p;
	if (last) sscanf(last, "STAT pictures=%ld", &pictures);
	if (last && (p = strstr(last, " keys="))) sscanf(p, " keys=%ld", &keys);
	printf("zystream-hostile: note: %ld pictures, %ld of them whole, with a whole one asked for without end\n", pictures, keys);
	/* One at the start, one each 300 ms of 1.5 s, and room for a slow computer */
	CHECK(pictures >= 20 && keys >= 2, "a viewer's word for a whole picture is heard");
	CHECK(keys <= 12, "but not more often than the limit");
	cl_close(&c);
}

/* ---- main ----------------------------------------------------------------- */

static void end_it(void)
{
	if (g_pid > 0) kill(g_pid, SIGKILL);
}

int main(int argc, char **argv)
{
	char dir[] = "/tmp/zystream-hostile.XXXXXX", port[12];
	struct sockaddr_in a = { 0 };
	socklen_t al = sizeof a;
	ident one, two;
	int s, st = 0;
	FILE *f;

	if (argc != 3) { fprintf(stderr, "usage: zystream-hostile BIN ROOT\n"); return 2; }
	g_bin = argv[1];
	g_root = argv[2];
	if (access(g_bin, X_OK)) { printf("zystream-hostile: skipped (no %s)\n", g_bin); return 0; }
	signal(SIGPIPE, SIG_IGN);
	if (!mkdtemp(dir)) { perror("mkdtemp"); return 2; }
	snprintf(g_door, sizeof g_door, "%s/door", dir);
	snprintf(g_out, sizeof g_out, "%s/out", dir);
	snprintf(g_err, sizeof g_err, "%s/err", dir);
	snprintf(g_state, sizeof g_state, "%s/state", dir);
	if (!(f = fopen(g_door, "w"))) { perror(g_door); return 2; }
	fprintf(f, "key %s\npin %s\n", KEY, PIN);
	fclose(f);
	chmod(g_door, 0600);

	/* A port that is free now */
	s = socket(AF_INET, SOCK_STREAM, 0);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &al)) { perror("port"); return 2; }
	close(s);
	g_port = ntohs(a.sin_port);
	g_to = a;
	snprintf(port, sizeof port, "%d", g_port);
	snprintf(g_host, sizeof g_host, "127.0.0.1:%d", g_port);

	g_pid = fork();
	if (g_pid == 0) {
		const int o = open(g_out, O_WRONLY | O_CREAT | O_TRUNC, 0600), e = open(g_err, O_WRONLY | O_CREAT | O_TRUNC, 0600);

		dup2(o, 1);
		dup2(e, 2);
		execl(g_bin, g_bin, "--root", g_root, "--addr", "127.0.0.1", "--port", port, "--door", g_door, "--state", g_state,
		      "--test", "--fps", "30", (char *)NULL);
		_exit(127);
	}
	atexit(end_it);
	if (!said_within(g_out, "READY", 1, 10000)) { printf("FAIL zystream did not start: %s\n", slurp(g_err)); return 1; }
	{
		const char *at = said_within(g_err, "on UDP port", 1, 2000) ? strstr(slurp(g_err), "on UDP port ") : NULL;
		const int n = at ? atoi(at + 12) : 0;

		if (n < 1024 || n > 65535) { printf("FAIL zystream has UDP port %d\n", n); return 1; }
		g_media = g_to;
		g_media.sin_port = htons((uint16_t)n);
	}

	g_cctx = SSL_CTX_new(DTLS_client_method());
	if (!g_cctx || SSL_CTX_set_tlsext_use_srtp(g_cctx, "SRTP_AES128_CM_SHA1_80") != 0 || !ident_make(&one) || !ident_make(&two)) {
		fprintf(stderr, "zystream-hostile: no OpenSSL to be a guest with\n");
		return 2;
	}
	s = udp();

	stranger_shapes(s);
	stranger_order(s, &one);
	stranger_http(&one);
	guest_wrong_cert(&one, &two);
	guest_broken_handshake(&one);
	guest_watches_and_abuses(&one, s);
	guest_asks_without_end(&two);
	CHECK(heard(s, 100) == 0, "the stranger never heard anything");

	kill(g_pid, SIGTERM);
	for (int i = 0; i < 100 && waitpid(g_pid, &st, WNOHANG) == 0; i++) usleep(50000);
	CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "zystream ends by itself, with no fault");
	g_pid = 0;
	CHECK(!strstr(slurp(g_err), "Sanitizer") && !strstr(g_text, "runtime error"), "the sanitizers have nothing to say");
	if (fails) {
		const char *e = slurp(g_err);
		const size_t n = strlen(e);

		printf("zystream-hostile: %d failed\n%s\n", fails, n > 1500 ? e + n - 1500 : e);
		return 1;
	}
	unlink(g_door); unlink(g_out); unlink(g_err); unlink(g_state); rmdir(dir);
	printf("zystream-hostile: ok\n");
	return 0;
}
