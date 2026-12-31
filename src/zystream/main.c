/* SPDX-License-Identifier: GPL-3.0-only */
/* zystream: Share Screen's sender. The handheld's picture and sound, live, in
 * a browser on the same network, by WebRTC with nothing of WebRTC but what
 * this folder holds: the one STUN answer (stun.h), the offer and the answer
 * (sdp.h), DTLS by OpenSSL here, and the packets and their seal (rtp.h,
 * srtp.h). The launcher starts it and stops it with SIGTERM:
 *
 *     zystream --root DIR --addr IP --port N --door FILE
 *              (--cap SOCKET | --cap-file FILE | --test) [--fps N] [--half]
 *              [--name NAME] [--lang CODE] [--theme PATH] [--state FILE]
 *              [--pin-wait SECONDS] [--launcher-fd N [--tie PATH]]
 *
 * It serves DIR/watch/ over plain HTTP at / on --addr alone (with the play
 * page's frame from DIR/play/, the page's words in the handheld's language
 * from DIR/i18n/CODE.js as i18n.js, and the handheld's look, PATH, as
 * theme.css: each from its one place, as p2d serves them). Everything else
 * goes by UDP on a port of its own, which the answer names and the system
 * chooses: never the page's, as a browser drops a peer below port 1024 without
 * a word (WebRTC's own rule, in Safari and Chrome). The door is FILE, two lines
 * that the launcher writes for itself alone: "key KEY" (the QR code's, 16
 * letters or more) and "pin NNNN" (the handheld's screen's). They are in a
 * file and not on the command line, where every program on the handheld
 * could read them. A browser gets the page, and then nothing until it has
 * said the key or the PIN: only then is it told a name and a
 * password of its own, and only a packet signed with that password is ever
 * answered on the UDP port (stun.h). ZS_WRONG wrong PINs end the PIN, and the
 * launcher is told: it writes a new one into FILE and sends SIGHUP, at which
 * the door is read again. Who watches goes on watching. A new PIN alone
 * would be five more guesses at once, as often as somebody likes, and four
 * digits do not stand that: so the new PIN is taken only after a wait that
 * this program keeps and nothing resets (--pin-wait seconds, 30 unless said,
 * twice as long the second time), and after the third time no PIN is taken
 * for the rest of the run. That is 15 guesses at 10000 PINs for a share. The
 * key cannot be guessed, and goes on opening.
 *
 * Up to ZS_VIEWERS watch at once, from one encoder: each has its own keys and
 * its own packet numbers. A viewer that has sent nothing for ZS_GONE_MS is
 * gone (a browser asks "are you there" every 2 to 5 seconds, RFC 7675), and
 * with the last one gone the encoder stops: nobody watching costs nothing.
 *
 * The pictures and the sound are the capture's (source.h): --cap is its
 * socket on the handheld. --cap-file is the same memory in a file, and --test
 * a picture made here, both for a run with no capture (tools/zystream-test/).
 * The source is open only while somebody watches. --fps is the most pictures
 * a second (30 unless said), --half the smaller size from the start.
 *
 * What it tells the launcher, a line each on stdout: "READY port", "VIEWERS
 * n" at each change, "PIN-CLOSED" once, "SIZE half" when it went to the
 * smaller picture by itself (its encoder was late for one picture in ten over
 * two seconds), "ENDED" when the capture ended, or gave nothing.
 *
 * A share lives no longer than the program that shows on the handheld that the
 * screen is shared. --launcher-fd is the read end of a pipe whose other end
 * only the launcher holds, for as long as it lives: when the launcher is gone in
 * any way, a crash too, the pipe ends and the share with it, as at SIGTERM.
 * With --tie it can hand the share over first, to portkeys as a port starts,
 * and the launcher after the port takes it back: src/sharetie.h.
 *
 * The same news is kept in FILE (--state), whole at every moment (written
 * beside it and renamed): "pid N", "port N", "addr IP", "viewers N", "pin open|closed|off"
 * (closed: it waits for a new PIN; off: none is taken in this run),
 * "size whole|half", a line each, and "end no-picture" as the last when a
 * viewer came and the capture did not answer, or found no display to read.
 * With that line the file stays after the end, for the launcher to say why.
 * And its orders come as signals: SIGUSR1
 * the smaller picture (a game loses frames), SIGUSR2 the whole one, SIGHUP
 * the door read again, SIGTERM the end, at
 * which the file is removed (if it is still this run's). The launcher reads
 * the file to know who watches, and one that starts ends a share it finds
 * there. And a share nobody could find or stop must not go on: when the door's file is
 * gone (the launcher removes it as it ends a share), this program ends
 * within a second by itself.
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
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

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include "../captive.h"
#include "../httpd.h"
#include "../sharetie.h"
#include "encoder.h"
#include "rtp.h"
#include "sdp.h"
#include "source.h"
#include "srtp.h"
#include "stun.h"

#define ZS_VIEWERS  4
#define ZS_WRONG    5
#define ZS_CLOSURES 3       /* so often the PIN ends; then none for the run */
#define ZS_GONE_MS  8000
#define ZS_KEY_MIN  16
#define ZS_KEY_ASK_MS 300   /* a whole new picture on a viewer's word: so often at most */
#define VIDEO_SSRC  0x5a760001u
#define SOUND_SSRC  0x5a760002u

typedef struct {
	bool    used, ready;            /* let in; its handshake is done */
	char    ufrag[12], pwd[28], fp[SDP_FP];
	struct sockaddr_in to;
	bool    has_to;
	SSL    *ssl;
	BIO    *rb, *wb;
	srtp    keys;
	rtp_stream video, sound;
	bool    with_sound;
	int64_t heard_ms, start_ms;
} viewer;

static const char *g_root, *g_addr, *g_door, *g_where, *g_lang = "en", *g_theme, *g_state;
static char g_key[80], g_pin[16];
static int g_closures, g_pin_wait_s = 30;
static int64_t g_pin_from_ms;              /* the PIN is taken from then on */
static volatile sig_atomic_t g_sig_door;
static volatile sig_atomic_t g_sig_size;   /* 1: half, 2: whole, asked by a signal */
static char g_name_header[96];
static int g_port, g_media, g_fps = 30, g_wrong;   /* the page's port, and the UDP one */
static bool g_test_page, g_pin_closed, g_half, g_has_source, g_show_sensitive;
static bool g_no_picture;                  /* the capture has none to give: the end's reason */
static src_kind g_kind;
static viewer g_v[ZS_VIEWERS];
static int g_udp = -1, g_watching = -1;
/* An offer alone is not a viewer. Keep the last real change even when two
 * viewers trade places in the same pass and the count stays the same. */
static int g_change, g_published;
static char g_events[17];   /* the last sixteen directions, oldest first */
static void viewer_changed(bool joined)
{
	int serial = abs(g_change) + 1;

	if (serial > 999999999) serial = 1;
	g_change = joined ? serial : -serial;
	size_t n = strlen(g_events);
	if (n == sizeof g_events - 1) {
		memmove(g_events, g_events + 1, n);
		n--;
	}
	g_events[n] = joined ? '+' : '-';
}
static sharetie g_tie = { .fd = -1 };
static SSL_CTX *g_ctx;
static char g_fp[SDP_FP];
static volatile sig_atomic_t g_term;
static bool g_want_key;
static int64_t g_asked_ms;                 /* a viewer's last word for a whole new picture that was heard */

static void on_term(int sig) { (void)sig; g_term = 1; }
static void on_size(int sig) { g_sig_size = sig == SIGUSR1 ? 1 : 2; }
static void on_door(int sig) { (void)sig; g_sig_door = 1; }

/* Every wait and every silence here is counted on the clock that only goes
 * forward: the time of day can be set while a share runs (Date & Time, the
 * network's time), and set back it would keep a silent viewer, a share whose
 * door is gone, and a PIN's wait for as long. */
static int64_t now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* The time of day, for the test page alone (/now): it is held against a
 * browser's Date.now, and the test picture's stamp is the same clock's
 * (source.c). A report to a viewer has its own (report). */
static int64_t wall_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_REALTIME, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* The state's file, whole by a rename (the comment at the top) */
static int watching(void);

static void state_keep(void)
{
	char part[600];
	FILE *f;

	if (!g_state || snprintf(part, sizeof part, "%s.part", g_state) >= (int)sizeof part) return;
	if (!(f = fopen(part, "w"))) return;
	fprintf(f, "pid %ld\nport %d\naddr %s\nviewers %d\npin %s\nsize %s\n%s", (long)getpid(), g_port, g_addr, watching(),
		g_pin_closed ? (g_closures >= ZS_CLOSURES ? "off" : "closed") : "open", g_half ? "half" : "whole",
		g_no_picture ? "end no-picture\n" : "");
	fprintf(f, "change %d\nshow %d\nevents %s\n", g_change, g_show_sensitive, g_events);
	if (fclose(f) == 0) rename(part, g_state);
	else unlink(part);
}

static void say(const char *fmt, int n)
{
	printf(fmt, n);
	putchar('\n');
	fflush(stdout);
	state_keep();
}

/* ---- the viewers --------------------------------------------------------- */

static int watching(void)
{
	int n = 0;

	for (int i = 0; i < ZS_VIEWERS; i++) n += g_v[i].used && g_v[i].ready;
	return n;
}

static void drop(viewer *v, const char *why)
{
	if (!v->used) return;
	fprintf(stderr, "zystream: viewer %d leaves: %s\n", (int)(v - g_v), why);
	if (v->ready) viewer_changed(false);
	if (v->ssl) SSL_free(v->ssl);       /* its BIOs with it */
	memset(v, 0, sizeof *v);
}

static void letters(char *out, size_t n)
{
	uint8_t r[32];

	RAND_bytes(r, sizeof r);
	for (size_t i = 0; i < n; i++) out[i] = "abcdefghijklmnopqrstuvwxyz0123456789"[r[i] % 36];
	out[n] = 0;
}

static void to_peer(const viewer *v, const uint8_t *d, size_t n)
{
	if (v->has_to) sendto(g_udp, d, n, 0, (const struct sockaddr *)&v->to, sizeof v->to);
}

static void dtls_flush(viewer *v)
{
	uint8_t b[4096];
	int n;

	while ((n = BIO_read(v->wb, b, sizeof b)) > 0) to_peer(v, b, (size_t)n);
}

/* The browser's certificate is its own making: what counts is that it is the
 * one its offer named (dtls_done) */
static int any_cert(int ok, X509_STORE_CTX *c) { (void)ok; (void)c; return 1; }

static bool dtls_done(viewer *v)
{
	uint8_t m[SRTP_MATERIAL], md[EVP_MAX_MD_SIZE];
	unsigned mn = 0;
	char fp[SDP_FP] = "";
	X509 *x = SSL_get1_peer_certificate(v->ssl);

	if (x) { X509_digest(x, EVP_sha256(), md, &mn); X509_free(x); }
	if (mn != 32) return false;
	sdp_fp_text(fp, md);
	if (strcmp(fp, v->fp)) return false;
	if (SSL_export_keying_material(v->ssl, m, sizeof m, "EXTRACTOR-dtls_srtp", 19, NULL, 0, 0) != 1) return false;
	if (!srtp_keys(&v->keys, m)) return false;
	v->ready = true;
	viewer_changed(true);
	g_want_key = true;
	fprintf(stderr, "zystream: viewer %d watches, %lld ms after its offer\n", (int)(v - g_v), (long long)(now_ms() - v->start_ms));
	return true;
}

static bool same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b)
{
	return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

/* One datagram; false when none waits */
static bool udp_in(void)
{
	uint8_t d[2048], out[STUN_OUT];
	struct sockaddr_in from;
	socklen_t fl = sizeof from;
	const ssize_t n = recvfrom(g_udp, d, sizeof d, 0, (struct sockaddr *)&from, &fl);
	viewer *v = NULL;

	if (n < 0) return false;
	if (n < 2) return true;
	if (stun_is(d, (size_t)n)) {
		stun_addr a;
		bool use;

		memcpy(a.ip, &from.sin_addr.s_addr, 4);
		a.port = ntohs(from.sin_port);
		for (int i = 0; i < ZS_VIEWERS; i++) {
			if (!g_v[i].used || stun_answer(d, (size_t)n, g_v[i].ufrag, g_v[i].pwd, &a, out, &use) != STUN_OUT) continue;
			if (!g_v[i].has_to || use) { g_v[i].to = from; g_v[i].has_to = true; }
			g_v[i].heard_ms = now_ms();
			sendto(g_udp, out, STUN_OUT, 0, (struct sockaddr *)&from, sizeof from);
			return true;
		}
		return true;                    /* nobody's password: silence */
	}
	/* Everything else only from an address that proved itself by STUN */
	for (int i = 0; i < ZS_VIEWERS && !v; i++)
		if (g_v[i].used && g_v[i].has_to && same_addr(&g_v[i].to, &from)) v = &g_v[i];
	if (!v) return true;
	if (d[0] >= 20 && d[0] < 64) {      /* DTLS (RFC 7983) */
		/* Each datagram is read as it comes (below), so little waits here;
		 * one that would pile up more than a handshake's worth is not kept */
		if (BIO_ctrl_pending(v->rb) > 8192) { drop(v, "too much unread"); return true; }
		BIO_write(v->rb, d, (int)n);
		if (!v->ready) {
			const int r = SSL_do_handshake(v->ssl);

			dtls_flush(v);
			if (r == 1 && !dtls_done(v)) drop(v, "its certificate is not its offer's");
			else if (r != 1 && SSL_get_error(v->ssl, r) != SSL_ERROR_WANT_READ) drop(v, "the handshake failed");
		} else {
			/* After the handshake a browser has nothing to say here but its
			 * goodbye. Whatever came is taken whole now, so nothing of it
			 * waits in memory; a viewer that sends data by this way is none
			 * of ours. */
			uint8_t x[256];
			int got, said = 0;

			while ((got = SSL_read(v->ssl, x, sizeof x)) > 0) said += got;
			if (said) drop(v, "it sent what a viewer does not send");
			else if (SSL_get_shutdown(v->ssl)) drop(v, "it closed");
			else if (SSL_get_error(v->ssl, got) != SSL_ERROR_WANT_READ) drop(v, "its channel broke");
			else dtls_flush(v);
		}
	} else if (d[0] >= 128 && d[0] < 192 && v->ready) {
		rtcp_asks asks;
		const size_t plain = srtcp_open(&v->keys, d, (size_t)n);

		/* A whole picture is many times a picture's size, and every viewer
		 * gets it: a viewer that asks without end would take the picture's
		 * quality from all of them. So one is made on a viewer's word no
		 * more often than a browser's own sender makes one (300 ms); a
		 * browser that still misses it asks again. */
		if (plain && rtcp_read(d, plain, &asks) && (asks.pli || asks.nack) && now_ms() - g_asked_ms >= ZS_KEY_ASK_MS) {
			g_asked_ms = now_ms();
			g_want_key = true;
		}
		if (plain) v->heard_ms = now_ms();
	}
	return true;
}

/* ---- the door and the page ---------------------------------------------- */

/* A word of the door's file, whole or not at all: a secret that is cut is another one */
static bool door_word(char *to, size_t n, const char *word)
{
	const size_t len = strlen(word);

	if (len >= n) return false;
	memcpy(to, word, len + 1);
	return true;
}

/* The door's file: its key and its PIN. False, and the door as it was, for a
 * file that is not whole: a key of ZS_KEY_MIN letters or more and a PIN of 4
 * to 8 digits. A new PIN opens the PIN again. */
static bool door_read(void)
{
	char key[sizeof g_key] = "", pin[sizeof g_pin] = "", line[128];
	FILE *f = fopen(g_door, "r");
	bool whole = true;

	if (!f) return false;
	while (whole && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "key ", 4)) whole = door_word(key, sizeof key, line + 4);
		else if (!strncmp(line, "pin ", 4)) whole = door_word(pin, sizeof pin, line + 4);
	}
	fclose(f);
	if (!whole || strlen(key) < ZS_KEY_MIN || strlen(pin) < 4 || strlen(pin) > 8 || strspn(pin, "0123456789") != strlen(pin)) return false;
	for (const char *c = key; *c; c++)
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) return false;
	/* A new PIN opens the PIN again, after its wait; the third time's does not */
	if (strcmp(pin, g_pin) && g_pin[0] && g_pin_closed && g_closures < ZS_CLOSURES) {
		g_wrong = 0;
		g_pin_closed = false;
		g_pin_from_ms = now_ms() + ((int64_t)g_pin_wait_s * 1000 << (g_closures - 1));
	}
	memcpy(g_key, key, sizeof g_key);
	memcpy(g_pin, pin, sizeof g_pin);
	return true;
}

static bool pin_ok(const char *said)
{
	if (g_pin_closed || !g_pin[0] || strlen(said) != strlen(g_pin)) return false;
	return zs_same((const uint8_t *)said, (const uint8_t *)g_pin, strlen(g_pin));
}

static bool key_ok(const char *said)
{
	const size_t n = strlen(g_key);

	return strlen(said) == n && zs_same((const uint8_t *)said, (const uint8_t *)g_key, n);
}

static void offer(httpd_req *r)
{
	char said[80], out[2048], ip[20];
	size_t n = 0;
	const char *body = httpd_body(r, &n);
	sdp_offer o;
	sdp_ours us;
	viewer *v = NULL;
	int len;

	if (*httpd_query(r, "k", said, sizeof said)) {
		if (!key_ok(said)) { httpd_reply_status(r, 403, "no"); return; }
	} else if (*httpd_query(r, "pin", said, sizeof said)) {
		if (!g_pin_closed && now_ms() < g_pin_from_ms) {
			/* The wait after a new PIN: no PIN is looked at, and none is counted */
			httpd_reply(r, 403, "text/plain", "locked", 6, "Cache-Control: no-store\r\n");
			return;
		}
		if (!pin_ok(said)) {
			/* The page's gate says which: "wrong" with the tries left, or "closed" */
			char why[24];
			int n;

			if (!g_pin_closed && ++g_wrong >= ZS_WRONG) { g_pin_closed = true; g_closures++; say("PIN-CLOSED%.0d", 0); }
			n = g_pin_closed ? snprintf(why, sizeof why, "closed") : snprintf(why, sizeof why, "wrong %d", ZS_WRONG - g_wrong);
			httpd_reply(r, 403, "text/plain", why, (size_t)n, "Cache-Control: no-store\r\n");
			return;
		}
	} else { httpd_reply_status(r, 403, "no"); return; }
	if (!body || !sdp_read(body, n, &o)) {
		fprintf(stderr, "zystream: cannot answer the browser's offer (%zu bytes)\n", n);
		httpd_reply(r, 400, "text/plain", "offer", 5, "Cache-Control: no-store\r\n");
		return;
	}
	for (int i = 0; i < ZS_VIEWERS && !v; i++)
		if (!g_v[i].used) v = &g_v[i];
	if (!v) { httpd_reply_status(r, 503, "full"); return; }
	memset(v, 0, sizeof *v);
	v->used = true;
	v->start_ms = v->heard_ms = now_ms();
	letters(v->ufrag, 8);
	letters(v->pwd, 24);
	memcpy(v->fp, o.fp, sizeof v->fp);
	v->video.ssrc = VIDEO_SSRC;
	v->sound.ssrc = SOUND_SSRC;
	for (int i = 0; i < o.n; i++) {
		if (o.part[i].video) v->video.pt = (uint8_t)o.part[i].pt;
		else { v->sound.pt = (uint8_t)o.part[i].pt; v->with_sound = true; }
	}
	RAND_bytes((uint8_t *)&v->video.seq, 2);
	RAND_bytes((uint8_t *)&v->sound.seq, 2);
	v->video.seq &= 0x7fff;
	v->sound.seq &= 0x7fff;
	v->ssl = SSL_new(g_ctx);
	v->rb = BIO_new(BIO_s_mem());
	v->wb = BIO_new(BIO_s_mem());
	if (!v->ssl || !v->rb || !v->wb) { drop(v, "no memory"); httpd_reply_status(r, 500, "no"); return; }
	BIO_set_mem_eof_return(v->rb, -1);
	BIO_set_mem_eof_return(v->wb, -1);
	SSL_set_bio(v->ssl, v->rb, v->wb);
	SSL_set_verify(v->ssl, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, any_cert);
	/* One handshake a viewer: a second one is work a viewer could ask of us without end */
	SSL_set_options(v->ssl, SSL_OP_NO_QUERY_MTU | SSL_OP_NO_RENEGOTIATION);
	DTLS_set_link_mtu(v->ssl, RTP_MTU);
	SSL_set_accept_state(v->ssl);
	snprintf(ip, sizeof ip, "%s", g_addr);
	us = (sdp_ours){ v->ufrag, v->pwd, g_fp, ip, g_media, VIDEO_SSRC, SOUND_SSRC };
	len = sdp_answer(&o, &us, out, sizeof out);
	if (len < 0) { drop(v, "the answer does not fit"); httpd_reply_status(r, 500, "no"); return; }
	/* Whose screen it is, told only to who was let in */
	httpd_reply(r, 200, "application/sdp", out, (size_t)len, g_name_header);
}

/* One of the page's own files: one plain name, no dot first */
static bool name_ok(const char *s)
{
	if (!*s || *s == '.' || strlen(s) > 40) return false;
	for (; *s; s++)
		if (!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '.' && *s != '-') return false;
	return true;
}

static const char *mime_for(const char *name)
{
	const char *dot = strrchr(name, '.');

	if (dot && !strcmp(dot, ".html")) return "text/html; charset=utf-8";
	if (dot && !strcmp(dot, ".css")) return "text/css; charset=utf-8";
	if (dot && !strcmp(dot, ".js")) return "text/javascript; charset=utf-8";
	if (dot && !strcmp(dot, ".ttf")) return "font/ttf";
	if (dot && !strcmp(dot, ".svg")) return "image/svg+xml";
	return "application/octet-stream";
}

/* Whether `said` is this program's own address, "IP:PORT" (with `scheme`
 * before it, for an Origin) */
static bool ours(const char *said, const char *scheme)
{
	char want[64];

	snprintf(want, sizeof want, "%s%s:%d", scheme, g_addr, g_port);
	return said && !strcmp(said, want);
}

/* Whether `host` is the handheld's name on the network with this port,
 * "zyperos.local:81", or "zyperos-2.local:81" where two are on it
 * (src/mdns.h). No site on the internet has a name that ends in .local. */
static bool by_name(const char *host)
{
	char tail[24];

	if (!host || strncasecmp(host, "zyperos", 7)) return false;
	host += 7;
	if (*host == '-') host += 1 + strspn(host + 1, "0123456789");
	snprintf(tail, sizeof tail, ".local:%d", g_port);
	return !strcasecmp(host, tail);
}

static void on_request(httpd_req *r, bool done, void *ctx)
{
	const char *m = httpd_method(r), *p = httpd_path(r);
	const char *origin = httpd_header(r, "Origin");
	char path[600];

	(void)ctx;
	/* By the name, as the screen gives it while port 80 is somebody else's:
	 * led to the address, which goes on when the name does not. Nothing else
	 * is answered by it. */
	if (by_name(httpd_header(r, "Host")) && !strcmp(m, "GET")) {
		snprintf(path, sizeof path, "Location: http://%s:%d/\r\nCache-Control: no-store\r\n", g_addr, g_port);
		if (!done) httpd_want_body(r, HTTPD_BODY_NONE, NULL);
		httpd_reply(r, 302, "text/plain", "", 0, path);
		return;
	}
	/* The page is asked for by the handheld's own address, as the QR code and
	 * the screen give it, and its offer comes from that page. A site on the
	 * internet that a browser on this network has open can do neither: not
	 * give its own name this address and so read what the page reads (the
	 * Host is then its name), and not send PINs from its own page to use up
	 * the tries (the Origin is then its own). */
	if (!ours(httpd_header(r, "Host"), "") || (origin && !ours(origin, "http://"))) {
		if (!done) httpd_want_body(r, HTTPD_BODY_NONE, NULL);
		httpd_reply_status(r, 403, "no");
		return;
	}
	if (!strcmp(m, "POST") && (!strcmp(p, "/offer") || (g_test_page && !strcmp(p, "/result")))) {
		if (!done) { httpd_want_body(r, HTTPD_BODY_MEM, NULL); return; }
		if (!strcmp(p, "/offer")) { offer(r); return; }
		{
			size_t n = 0;
			const char *b = httpd_body(r, &n);

			fprintf(stderr, "RESULT %.*s\n", (int)n, b ? b : "");
			httpd_reply(r, 200, "text/plain", "ok", 2, NULL);
		}
		return;
	}
	if (strcmp(m, "GET")) { httpd_reply_status(r, 405, "no"); return; }
	if (g_test_page && !strcmp(p, "/now")) {
		/* The clock, and what the test picture's 32 bits of time are counted from */
		const int64_t now = wall_ms();
		const int n = snprintf(path, sizeof path, "%lld %lld", (long long)now, (long long)(now & ~(int64_t)0xffffffff));

		httpd_reply(r, 200, "text/plain", path, (size_t)n, "Cache-Control: no-store\r\n");
		return;
	}
	/* Where the page stood before, for an address that somebody kept */
	if (!strcmp(p, "/w") || !strcmp(p, "/w/")) { httpd_reply(r, 302, "text/plain", "", 0, "Location: /\r\n"); return; }
	/* One name after the slash and no folder (name_ok): the page's files are
	 * all there is, and nothing beside them or above them */
	if (*p != '/') { httpd_reply_status(r, 404, "no"); return; }
	p++;
	if (!*p) p = "index.html";
	if (!name_ok(p)) { httpd_reply_status(r, 404, "no"); return; }
	if (!strcmp(p, "i18n.js")) snprintf(path, sizeof path, "%s/i18n/%s.js", g_root, g_lang);
	else if (!strcmp(p, "theme.css")) {
		/* None is a look like any: an empty sheet, so a browser reports no fault for it */
		if (!g_theme) { httpd_reply(r, 200, "text/css; charset=utf-8", "", 0, "Cache-Control: no-store\r\n"); return; }
		snprintf(path, sizeof path, "%s", g_theme);
	} else if (!strcmp(p, "captive.js")) {
		/* File Transfer's note in a phone's sign-in sheet, on the handheld's
		 * own network alone; anywhere else an empty script, as hare's */
		if (strcmp(g_addr, CAPTIVE_ADDR)) { httpd_reply(r, 200, "text/javascript; charset=utf-8", "", 0, "Cache-Control: no-store\r\n"); return; }
		snprintf(path, sizeof path, "%s/captive.js", g_root);
	} else if (!strcmp(p, "frame.css") || !strcmp(p, "frame.js") || !strcmp(p, "menu.ttf") || !strcmp(p, "title.ttf") || !strcmp(p, "zyper.svg"))
		snprintf(path, sizeof path, "%s/play/%s", g_root, p);          /* the play page's, in their one place */
	else snprintf(path, sizeof path, "%s/watch/%s", g_root, p);
	httpd_reply_static(r, path, mime_for(p));
}

/* ---- the pictures and the sound, to every viewer ------------------------- */

static void send_sealed(void *ctx, uint8_t *pkt, size_t n, uint32_t roc)
{
	viewer *v = ctx;
	const size_t sealed = srtp_seal(&v->keys, pkt, n, roc);

	if (sealed) to_peer(v, pkt, sealed);
}

static void report(viewer *v, rtp_stream *s, uint32_t ts)
{
	uint8_t pk[RTCP_SR + SRTCP_TAIL];
	struct timespec t;
	size_t n;

	/* A report's time is a time of day by its rule (RFC 3550) */
	clock_gettime(CLOCK_REALTIME, &t);
	rtcp_report(s, (uint64_t)((uint32_t)t.tv_sec + 2208988800u) << 32 | (uint32_t)((uint64_t)t.tv_nsec * 4294967296ull / 1000000000ull), ts, pk);
	n = srtcp_seal(&v->keys, pk, RTCP_SR);
	if (n) to_peer(v, pk, n);
}

/* The sound's count as the picture's time: 90000 a second from 48000 */
static uint32_t video_ts(int64_t at) { return (uint32_t)(at * 15 / 8); }

/* What the source has now: the newest picture, and the sound in pieces of
 * ENC_SOUND. A gap in the sound's count starts a piece anew, so a piece is
 * never made of two places. */
static void pump(void)
{
	static int16_t pcm[ENC_SOUND * 2];
	static int fill;
	static int64_t pcm_at, last_sr, last_picture;
	src_picture p;
	int64_t at;
	int n;
	bool have = src_next(&p);

	/* A screen that stands still gives no picture (the capture gives none
	 * twice). The last one goes again: at once for a viewer who came or
	 * asked, and once a second so that every viewer knows the share lives. */
	if (!have && now_ms() - last_picture > (g_want_key ? 50 : 1000)) have = src_again(&p);
	/* One picture per turn. If encoding takes a whole frame or longer,
	 * another picture is always ready. Sound, viewer requests and the
	 * check for a smaller size must still run. src_next takes the newest
	 * picture on the next turn. */
	if (have) {
		const uint8_t *au;
		size_t len;

		if (enc_picture(&p, g_fps, g_want_key, &au, &len)) {
			g_want_key = false;
			last_picture = now_ms();
			for (int i = 0; i < ZS_VIEWERS; i++)
				if (g_v[i].used && g_v[i].ready) rtp_h264(&g_v[i].video, au, len, video_ts(p.at), send_sealed, &g_v[i]);
		}
	}
	while ((n = src_sound(pcm + fill * 2, ENC_SOUND - fill, &at)) > 0) {
		uint8_t op[400];
		int len;

		if (fill && at != pcm_at + fill) {          /* a gap: what was kept is dropped */
			memmove(pcm, pcm + fill * 2, (size_t)n * 2 * sizeof pcm[0]);
			fill = 0;
		}
		if (!fill) pcm_at = at;
		fill += n;
		if (fill < ENC_SOUND) continue;
		fill = 0;
		len = enc_sound(pcm, op, sizeof op);
		for (int i = 0; len > 0 && i < ZS_VIEWERS; i++)
			if (g_v[i].used && g_v[i].ready && g_v[i].with_sound) rtp_sound(&g_v[i].sound, op, (size_t)len, (uint32_t)pcm_at, send_sealed, &g_v[i]);
	}
	if (now_ms() - last_sr > 1000) {
		const int64_t now = src_now();

		for (int i = 0; i < ZS_VIEWERS; i++) {
			if (!g_v[i].used || !g_v[i].ready) continue;
			report(&g_v[i], &g_v[i].video, video_ts(now));
			if (g_v[i].with_sound) report(&g_v[i], &g_v[i].sound, (uint32_t)now);
		}
		last_sr = now_ms();
	}
}

static void source_stop(void)
{
	enc_stat s;

	if (!g_has_source) return;
	enc_stats(&s);
	if (s.pictures)
		fprintf(stderr, "zystream: STAT pictures=%lld seconds=%.1f encode_ms_mean=%.2f encode_ms_max=%.2f late=%lld keys=%lld kbit_s=%.0f\n",
			(long long)s.pictures, s.seconds, s.us / 1000.0 / s.pictures, s.us_max / 1000.0, (long long)s.late, (long long)s.keys,
			s.bytes * 8.0 / 1000 / (s.seconds > 0 ? s.seconds : 1));
	enc_close();
	src_close();
	g_has_source = false;
	fprintf(stderr, "zystream: the encoder stops\n");
}

/* ---- main ---------------------------------------------------------------- */

static bool cert_make(void)
{
	EVP_PKEY *k = EVP_EC_gen("P-256");
	X509 *x = X509_new();
	X509_NAME *name = X509_NAME_new();
	uint8_t md[EVP_MAX_MD_SIZE];
	unsigned mn = 0;
	bool ok = k && x && name;

	if (!ok) goto out;
	ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
	X509_gmtime_adj(X509_getm_notBefore(x), -86400);
	X509_gmtime_adj(X509_getm_notAfter(x), 86400 * 30);
	X509_set_pubkey(x, k);
	X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const uint8_t *)"zyperos", -1, -1, 0);
	X509_set_subject_name(x, name);
	X509_set_issuer_name(x, name);
	ok = X509_sign(x, k, EVP_sha256()) && X509_digest(x, EVP_sha256(), md, &mn) && mn == 32;
	if (!ok) goto out;
	sdp_fp_text(g_fp, md);
	g_ctx = SSL_CTX_new(DTLS_server_method());
	/* A browser's certificate is a few hundred bytes: no viewer makes us keep the 100 KB OpenSSL allows */
	if (g_ctx) SSL_CTX_set_max_cert_list(g_ctx, 8192);
	ok = g_ctx && SSL_CTX_use_certificate(g_ctx, x) == 1 && SSL_CTX_use_PrivateKey(g_ctx, k) == 1 &&
	     SSL_CTX_set_tlsext_use_srtp(g_ctx, "SRTP_AES128_CM_SHA1_80") == 0;
	/* The context keeps what it uses */
out:
	X509_NAME_free(name);
	X509_free(x);
	EVP_PKEY_free(k);
	return ok;
}

int main(int argc, char **argv)
{
	struct sockaddr_in a = { 0 };
	socklen_t al = sizeof a;
	int sources = 0;
	const char *name = "";
	int64_t looked = 0, door_seen = 0, held_at = 0;
	bool nothing = false;

	for (int i = 1; i < argc; i++) {
		const char *v = i + 1 < argc ? argv[i + 1] : NULL;

		if (!strcmp(argv[i], "--root") && v) g_root = v, i++;
		else if (!strcmp(argv[i], "--addr") && v) g_addr = v, i++;
		else if (!strcmp(argv[i], "--port") && v) g_port = atoi(v), i++;
		else if (!strcmp(argv[i], "--door") && v) g_door = v, i++;
		else if (!strcmp(argv[i], "--pin-wait") && v) g_pin_wait_s = atoi(v), i++;
		else if (!strcmp(argv[i], "--fps") && v) g_fps = atoi(v), i++;
		else if (!strcmp(argv[i], "--cap") && v) g_kind = SRC_CAPTURE, g_where = v, sources++, i++;
		else if (!strcmp(argv[i], "--cap-file") && v) g_kind = SRC_FILE, g_where = v, g_test_page = true, sources++, i++;
		else if (!strcmp(argv[i], "--test")) g_kind = SRC_TEST, g_test_page = true, sources++;
		else if (!strcmp(argv[i], "--half")) g_half = true;
		else if (!strcmp(argv[i], "--show-sensitive")) g_show_sensitive = true;
		else if (!strcmp(argv[i], "--name") && v) name = v, i++;
		else if (!strcmp(argv[i], "--lang") && v) g_lang = v, i++;
		else if (!strcmp(argv[i], "--theme") && v) g_theme = v, i++;
		else if (!strcmp(argv[i], "--state") && v) g_state = v, i++;
		else if (!strcmp(argv[i], "--launcher-fd") && v && atoi(v) > 2) g_tie.fd = atoi(v), i++;
		else if (!strcmp(argv[i], "--tie") && v) g_tie.path = v, i++;
		else sources = 9, i = argc;
	}
	if (!g_root || !g_addr || g_port < 1 || g_port > 65535 || !g_door || sources != 1 || g_fps < 1 || g_fps > 60 || g_pin_wait_s < 1 || g_pin_wait_s > 3600) {
		fprintf(stderr, "usage: zystream --root DIR --addr IP --port N --door FILE (--cap SOCKET | --cap-file FILE | --test) [--fps N] [--half] [--show-sensitive] [--name NAME] [--lang CODE] [--theme PATH] [--state FILE] [--launcher-fd N [--tie PATH]]\n");
		return 2;
	}
	/* A language is a file's name, and a name goes into a header: plain letters only */
	for (const char *c = g_lang; *c; c++)
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '-') || c - g_lang > 11) { g_lang = "en"; break; }
	{
		char clean[48];
		size_t k = 0;

		for (const char *c = name; *c && k < sizeof clean - 1; c++)
			if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == ' ' || *c == '-') clean[k++] = *c;
		clean[k] = 0;
		snprintf(g_name_header, sizeof g_name_header, "Cache-Control: no-store\r\n%s%s%s", k ? "X-Zyper-Name: " : "", clean, k ? "\r\n" : "");
	}
	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	signal(SIGHUP, on_door);
	signal(SIGUSR1, on_size);
	signal(SIGUSR2, on_size);
	a.sin_family = AF_INET;            /* and no port: the system chooses one */
	if (!door_read()) { fprintf(stderr, "zystream: no door in %s\n", g_door); return 1; }
	if (inet_pton(AF_INET, g_addr, &a.sin_addr) != 1 || !cert_make()) { fprintf(stderr, "zystream: cannot start\n"); return 1; }
	g_udp = socket(AF_INET, SOCK_DGRAM, 0);
	if (g_udp < 0 || bind(g_udp, (struct sockaddr *)&a, sizeof a) || getsockname(g_udp, (struct sockaddr *)&a, &al) || fcntl(g_udp, F_SETFL, O_NONBLOCK) || !httpd_start_on(g_addr, &g_port, 1)) {
		fprintf(stderr, "zystream: port %d is not free\n", g_port);
		return 1;
	}
	/* The page is never drawn inside another site's, and asks nothing of one */
	httpd_always(g_test_page
		? "Content-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; frame-ancestors 'none'\r\nReferrer-Policy: no-referrer\r\n"
		: "Content-Security-Policy: default-src 'self'; frame-ancestors 'none'\r\nReferrer-Policy: no-referrer\r\n");
	if (g_tie.fd >= 0) fcntl(g_tie.fd, F_SETFL, O_NONBLOCK);
	g_media = ntohs(a.sin_port);
	say("READY %d", g_port);
	fprintf(stderr, "zystream: the picture and the sound on UDP port %d\n", g_media);

	while (!g_term) {
		struct pollfd p[4] = { { httpd_fd(), POLLIN, 0 }, { g_udp, POLLIN, 0 }, { -1, POLLIN, 0 }, { g_tie.fd, POLLIN, 0 } };
		const tie_by held = g_tie.by;
		const int64_t now = now_ms();
		int w;
		int wait = g_has_source ? src_wait_ms() : 20;

		if (httpd_conn_count() > 0 && wait > 2) wait = 2;
		if (g_has_source) p[2].fd = src_fd();
		if (poll(p, 4, wait) < 0) p[3].revents = 0;         /* a signal: nothing was looked at */
		if (!sharetie_turn(&g_tie, p[3].revents, now_ms())) { fprintf(stderr, "zystream: the launcher is gone: the share ends\n"); break; }
		if (g_tie.by != held) fprintf(stderr, "zystream: held by %s\n", g_tie.by == TIE_HELD ? "the launcher" : g_tie.by == TIE_LENT ? "portkeys" : "nobody yet");
		if (g_tie.by == TIE_HELD) {
			nothing = false;
			if (held != TIE_HELD) held_at = now;
		}
		httpd_poll(on_request, NULL, NULL);
		/* What waits now, and no more than 64 in a turn: a stranger's flood
		 * does not keep the pictures from going out */
		for (int i = 0; i < 64 && udp_in(); i++) {}
		if (g_sig_door) {
			g_sig_door = 0;
			if (door_read()) state_keep();
		}
		if (now - door_seen >= 1000) {
			door_seen = now;
			if (access(g_door, F_OK) != 0) { fprintf(stderr, "zystream: the door is gone: the share ends\n"); break; }
		}
		if (g_sig_size) {
			const bool half = g_sig_size == 1;

			g_sig_size = 0;
			if (half != g_half) {
				g_half = half;
				if (g_has_source) src_want(g_fps, g_half);
				state_keep();
			}
		}
		for (int i = 0; i < ZS_VIEWERS; i++) {
			viewer *v = &g_v[i];

			if (!v->used) continue;
			if (now - v->heard_ms > ZS_GONE_MS) { drop(v, "silent"); continue; }
			if (!v->ready && v->has_to && DTLSv1_handle_timeout(v->ssl) > 0) dtls_flush(v);
		}
		w = watching();
		if (w != g_watching || g_change != g_published) {
			g_published = g_change;
			say("VIEWERS %d", g_watching = w);
		}
		/* Between two programs nobody starts the capture, and there is nothing to read */
		if (w && !g_has_source && g_tie.by != TIE_BETWEEN) {
			if (!src_open_choice(g_kind, g_where, g_fps, g_half, g_show_sensitive)) {
				fprintf(stderr, "zystream: no source\n");
				g_no_picture = true;
				say("ENDED%.0d", 0);
				break;
			}
			g_has_source = true;
			g_want_key = true;
			looked = now;
			fprintf(stderr, "zystream: the encoder starts\n");
		}
		if (!w && g_has_source) source_stop();
		if (!g_has_source) continue;
		src_unseen(g_tie.blind || nothing);
		pump();
		if (src_ended()) { say("ENDED%.0d", 0); break; }
		/* Between two programs there is no display to read, and a port can
		 * have one that is not read: it is said, and the home's is back */
		if (g_tie.by == TIE_LENT && src_nothing(SRC_NOTHING_MS)) nothing = true;
		else if (g_tie.by == TIE_HELD && now - held_at >= SRC_NOTHING_MS && src_nothing(SRC_NOTHING_MS)) {
			fprintf(stderr, "zystream: the capture finds no display to read\n");
			g_no_picture = true;
			say("ENDED%.0d", 0);
			break;
		}
		/* Late for one picture in ten over two seconds: the smaller picture */
		if (now - looked >= 2000) {
			int pictures;
			const int late = enc_late_since(&pictures);

			looked = now;
			if (!g_half && pictures >= 20 && late * 10 > pictures) {
				g_half = true;
				src_want(g_fps, true);
				say("SIZE half%.0d", 0);
			}
		}
	}
	source_stop();
	sharetie_end(&g_tie);
	httpd_stop();
	/* The state's file goes with us, unless a newer share has written its own
	 * there, or it says why there was no picture */
	if (g_state && !g_no_picture) {
		char text[64] = "", mine[32];
		FILE *f = fopen(g_state, "r");

		if (f) { if (!fgets(text, sizeof text, f)) text[0] = 0; fclose(f); }
		snprintf(mine, sizeof mine, "pid %ld\n", (long)getpid());
		if (!strcmp(text, mine)) unlink(g_state);
	}
	return g_no_picture;
}
