/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Screen's sender without its sockets (src/zystream/): the STUN answer,
 * the browser's offer and our answer, the packets and their seal, checked
 * against bytes made another way, and then against a stranger: every reader
 * of network bytes is fed broken and random input, which must be refused and
 * must never be read past its end (the sanitizers of this build say so).
 *
 * REQ, RESP and SEALED were made with Python's hmac and zlib and with
 * `openssl enc -aes-128-ctr`, not with this code; the same script gives RFC
 * 3711 B.3's session keys from its master key. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/zystream/rtp.h"
#include "../src/zystream/sdp.h"
#include "../src/zystream/srtp.h"
#include "../src/zystream/stun.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint8_t REQ[96] = {0,1,0,76,33,18,164,66,1,2,3,4,5,6,7,8,9,10,11,12,0,6,0,13,117,102,114,97,103,97,98,99,58,112,101,101,114,0,0,0,0,36,0,4,110,127,30,255,128,42,0,8,0,0,0,0,0,0,0,0,0,37,0,0,0,8,0,20,135,241,55,147,45,3,15,159,158,226,229,163,196,18,151,64,181,127,108,54,128,40,0,4,184,157,64,230};
static const uint8_t RESP[64] = {1,1,0,44,33,18,164,66,1,2,3,4,5,6,7,8,9,10,11,12,0,32,0,8,0,1,245,35,225,186,165,15,0,8,0,20,145,65,179,123,206,110,183,249,166,2,45,238,44,253,42,207,238,97,56,38,128,40,0,4,215,113,133,50};
static const uint8_t SEALED[62] = {128,230,255,254,0,1,226,64,90,118,0,1,63,98,115,246,248,152,42,130,78,90,122,123,59,192,235,238,85,222,110,56,201,204,209,248,78,224,11,29,119,37,200,115,23,150,249,117,143,59,69,177,64,205,43,29,231,110,29,147,243,244};
#define UFRAG "ufragabc"
#define PWD   "pwdpwdpwdpwdpwdpwdpwd123"
static const stun_addr FROM = { { 192, 168, 1, 77 }, 54321 };

/* A count that repeats: the same broken input at every run */
static uint32_t rnd_state = 0x9e3779b9u;
static uint32_t rnd(void)
{
	rnd_state ^= rnd_state << 13;
	rnd_state ^= rnd_state >> 17;
	rnd_state ^= rnd_state << 5;
	return rnd_state;
}

static void stun_known(void)
{
	uint8_t out[STUN_OUT], hm[20];
	bool use = false;
	static const uint8_t RFC2202[20] = { 0xef, 0xfc, 0xdf, 0x6a, 0xe5, 0xeb, 0x2f, 0xa2, 0xd2, 0x74, 0x16, 0xd5, 0xf1, 0x84, 0xdf, 0x9c, 0x25, 0x9a, 0x7c, 0x79 };

	CHECK(zs_hmac_sha1("Jefe", 4, "what do ya want for nothing?", 28, hm) && !memcmp(hm, RFC2202, 20));
	CHECK(stun_is(REQ, sizeof REQ));
	CHECK(stun_answer(REQ, sizeof REQ, UFRAG, PWD, &FROM, out, &use) == STUN_OUT);
	CHECK(use);
	CHECK(!memcmp(out, RESP, STUN_OUT));
}

/* Who has no password gets silence: every way of being wrong */
static void stun_stranger(void)
{
	uint8_t out[STUN_OUT], in[STUN_IN_MAX + 8];
	bool use;

	CHECK(!stun_answer(REQ, sizeof REQ, UFRAG, "pwdpwdpwdpwdpwdpwdpwd124", &FROM, out, &use));
	CHECK(!stun_answer(REQ, sizeof REQ, "ufragabd", PWD, &FROM, out, &use));
	CHECK(!stun_answer(REQ, sizeof REQ, "ufrag", PWD, &FROM, out, &use));     /* a prefix of the name is not the name */
	CHECK(!stun_answer(REQ, sizeof REQ, "", PWD, &FROM, out, &use));
	CHECK(!stun_answer(REQ, sizeof REQ, UFRAG, "", &FROM, out, &use));
	CHECK(!stun_answer(REQ, 0, UFRAG, PWD, &FROM, out, &use));
	CHECK(!stun_answer(REQ, 19, UFRAG, PWD, &FROM, out, &use));
	/* Each byte changed, one at a time: the tag or the fingerprint says no */
	for (size_t i = 0; i < sizeof REQ; i++) {
		memcpy(in, REQ, sizeof REQ);
		in[i] ^= 0x40;
		CHECK(!stun_answer(in, sizeof REQ, UFRAG, PWD, &FROM, out, &use));
	}
	/* Cut short at every length */
	for (size_t n = 0; n < sizeof REQ; n++) CHECK(!stun_answer(REQ, n, UFRAG, PWD, &FROM, out, &use));
	/* With no tag at all, and with the tag not last */
	memcpy(in, REQ, 64);
	in[2] = 0; in[3] = 44;
	CHECK(!stun_answer(in, 64, UFRAG, PWD, &FROM, out, &use));
	/* A success answer is not a request: nothing is said to our own answers sent back */
	CHECK(!stun_answer(RESP, sizeof RESP, UFRAG, PWD, &FROM, out, &use));
	/* Random bytes with a right head, of every size up to past the most */
	for (int k = 0; k < 200000; k++) {
		const size_t n = rnd() % sizeof in;

		for (size_t i = 0; i < n; i++) in[i] = (uint8_t)rnd();
		if (n >= 20 && (k & 1)) {
			memcpy(in, REQ, 8);
			in[2] = (uint8_t)((n - 20) >> 8);
			in[3] = (uint8_t)(n - 20);
			if (k & 2) memcpy(in + 20, REQ + 20, n - 20 < 20 ? n - 20 : 20);
		}
		CHECK(!stun_answer(in, n, UFRAG, PWD, &FROM, out, &use));
	}
}

/* An offer as Chrome and Safari make it, cut to the lines that matter and a few that do not */
static const char OFFER[] =
	"v=0\r\no=- 46117 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\na=group:BUNDLE 0 1\r\na=msid-semantic: WMS\r\n"
	"m=video 9 UDP/TLS/RTP/SAVPF 96 97 102 103 104 106\r\nc=IN IP4 0.0.0.0\r\na=ice-ufrag:Ab3d\r\na=ice-pwd:0123456789abcdefghijklmn\r\n"
	"a=fingerprint:sha-256 0a:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9:0A:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9\r\n"
	"a=setup:actpass\r\na=mid:0\r\na=recvonly\r\na=rtcp-mux\r\n"
	"a=rtpmap:96 VP8/90000\r\na=rtpmap:97 rtx/90000\r\na=fmtp:97 apt=96\r\n"
	"a=rtpmap:102 H264/90000\r\na=fmtp:102 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42001f\r\n"
	"a=rtpmap:103 H264/90000\r\na=fmtp:103 level-asymmetry-allowed=1;packetization-mode=0;profile-level-id=42e01f\r\n"
	"a=rtpmap:104 H264/90000\r\na=fmtp:104 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f\r\n"
	"a=rtpmap:106 H264/90000\r\na=fmtp:106 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=64001f\r\n"
	"m=audio 9 UDP/TLS/RTP/SAVPF 111 63 9\r\nc=IN IP4 0.0.0.0\r\na=mid:1\r\na=recvonly\r\na=rtcp-mux\r\n"
	"a=rtpmap:111 opus/48000/2\r\na=fmtp:111 minptime=10;useinbandfec=1\r\na=rtpmap:63 red/48000/2\r\na=rtpmap:9 G722/8000\r\n";
static const sdp_ours US = { UFRAG, PWD, "AA:BB", "192.168.1.45", 4096, 1, 2 };

static void sdp_known(void)
{
	sdp_offer o;
	char out[2048];
	int n;

	CHECK(sdp_read(OFFER, sizeof OFFER - 1, &o));
	CHECK(o.n == 2 && o.part[0].video && !o.part[1].video);
	CHECK(o.part[0].pt == 104 && o.part[1].pt == 111);
	CHECK(!strcmp(o.part[0].mid, "0") && !strcmp(o.part[1].mid, "1"));
	CHECK(!strncmp(o.fp, "0A:1B:2C", 8) && strlen(o.fp) == 95);
	n = sdp_answer(&o, &US, out, sizeof out);
	CHECK(n > 0 && (size_t)n == strlen(out));
	CHECK(strstr(out, "a=group:BUNDLE 0 1\r\n") && strstr(out, "a=ice-lite\r\n"));
	CHECK(strstr(out, "m=video 9 UDP/TLS/RTP/SAVPF 104\r\n") && strstr(out, "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n"));
	CHECK(strstr(out, "a=ice-ufrag:" UFRAG "\r\n") && strstr(out, "a=candidate:1 1 udp 2130706431 192.168.1.45 4096 typ host\r\n"));
	/* Two streams, so the picture does not wait for the sound (sdp.h) */
	CHECK(strstr(out, "a=msid:zv v\r\n") && strstr(out, "a=msid:za a\r\n"));
	/* Too small a buffer is told, at every size */
	for (size_t cap = 0; cap < (size_t)n + 1; cap++) CHECK(sdp_answer(&o, &US, out, cap) == -1);
}

static bool reads(const char *text) { sdp_offer o; return sdp_read(text, strlen(text), &o); }

/* Firefox puts the format before the codec. Only the same payload in the
 * same part can complete a pair, even when the picture is the last part. */
static void sdp_firefox(void)
{
	static const char offer[] =
		"a=fingerprint:sha-256 0a:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9:0A:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9\r\n"
		"m=audio 9 UDP/TLS/RTP/SAVPF 109\r\na=mid:0\r\na=rtpmap:109 opus/48000/2\r\n"
		"m=video 9 UDP/TLS/RTP/SAVPF 97 126\r\n"
		"a=fmtp:97 profile-level-id=42e01f;packetization-mode=0\r\n"
		"a=fmtp:126 profile-level-id=42e01f;packetization-mode=1\r\n"
		"a=mid:1\r\na=rtpmap:97 H264/90000\r\na=rtpmap:126 H264/90000\r\n";
	char other[sizeof offer];
	sdp_offer o;

	CHECK(sdp_read(offer, sizeof offer - 1, &o));
	CHECK(o.part[0].pt == 109 && o.part[1].pt == 126);
	/* A format on a different payload cannot complete the pair */
	memcpy(other, offer, sizeof offer);
	memcpy(strstr(other, "fmtp:126"), "fmtp:127", 8);
	CHECK(!reads(other));
}

static void sdp_stranger(void)
{
	static char big[SDP_OFFER_MAX + 64], out[4096];
	sdp_offer o;
	char *bad;

	CHECK(!reads(""));
	CHECK(!reads("v=0\r\n"));
	/* No picture; two pictures; a part nobody asked for; no fingerprint */
	CHECK(!reads("a=fingerprint:sha-256 0a:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9:0A:1B:2C:3D:4E:5F:60:71:82:93:A4:B5:C6:D7:E8:F9\r\nm=audio 9 X 111\r\na=mid:1\r\na=rtpmap:111 opus/48000/2\r\n"));
	bad = strstr(strcpy(big, OFFER), "m=audio"); memcpy(bad, "m=video", 7);
	CHECK(!reads(big));
	bad = strstr(strcpy(big, OFFER), "m=audio"); memcpy(bad, "m=appli", 7);
	CHECK(!reads(big));
	bad = strstr(strcpy(big, OFFER), "a=fingerprint:sha-256"); bad[2] = 'x';
	CHECK(!reads(big));
	/* A name that would write a line of its own into our answer */
	bad = strstr(strcpy(big, OFFER), "a=mid:0\r\n"); memcpy(bad, "a=mid:0\na", 9);
	CHECK(!reads(big) || (sdp_read(big, strlen(big), &o) && !strchr(o.part[0].mid, '\n')));
	bad = strstr(strcpy(big, OFFER), "a=mid:0"); bad[6] = ' ';
	CHECK(!reads(big));
	CHECK(!reads("m=video 9 X 104\r\na=mid:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\r\n"));
	/* The same name twice; a fingerprint that is not one */
	bad = strstr(strcpy(big, OFFER), "a=mid:1"); bad[6] = '0';
	CHECK(!reads(big));
	bad = strstr(strcpy(big, OFFER), "0a:1B"); bad[2] = ';';
	CHECK(!reads(big));
	bad = strstr(strcpy(big, OFFER), "0a:1B"); bad[0] = 'g';
	CHECK(!reads(big));
	/* H.264 only in a shape we do not send */
	bad = strstr(strcpy(big, OFFER), "a=fmtp:104 level-asymmetry-allowed=1;packetization-mode=1"); bad[56] = '0';
	CHECK(!reads(big));
	/* The missing format appears only in the sound part */
	strcat(big, "a=fmtp:104 packetization-mode=1;profile-level-id=42e01f\r\n");
	CHECK(!reads(big));
	/* Longer than a browser's */
	memset(big, 'a', sizeof big - 1);
	CHECK(!sdp_read(big, sizeof big - 1, &o));
	/* A NUL in a line; the offer cut at every byte; each byte changed; random text */
	memcpy(big, OFFER, sizeof OFFER); big[40] = 0;
	CHECK(!sdp_read(big, sizeof OFFER - 1, &o));
	for (size_t n = 0; n < sizeof OFFER - 1; n++) {
		char *cut = malloc(n + 1);          /* its own block, so a read past n is seen */

		memcpy(cut, OFFER, n);
		if (sdp_read(cut, n, &o)) CHECK(sdp_answer(&o, &US, out, sizeof out) > 0);
		free(cut);
	}
	for (size_t i = 0; i < sizeof OFFER - 1; i++)
		for (int bit = 0; bit < 8; bit += 3) {
			memcpy(big, OFFER, sizeof OFFER);
			big[i] ^= (char)(1 << bit);
			if (sdp_read(big, sizeof OFFER - 1, &o)) {
				const int n = sdp_answer(&o, &US, out, sizeof out);

				/* Whatever was taken, our answer has no line we did not write */
				CHECK(n > 0 && !strstr(out, "\n\n") && !strstr(out, "\r\r"));
				for (int p = 0; p < o.n; p++) CHECK(!strpbrk(o.part[p].mid, " \r\n:="));
			}
		}
	for (int k = 0; k < 20000; k++) {
		const size_t n = rnd() % 600;
		static const char *words[] = { "m=video ", "m=audio ", "a=mid:", "a=rtpmap:", "a=fmtp:", "a=fingerprint:sha-256 ", "\r\n", "\n", " H264/90000", "packetization-mode=1", "profile-level-id=42e01f", "104 ", "0" };
		size_t at = 0;

		while (at < n) {
			const char *w = words[rnd() % 13];
			const size_t wl = strlen(w);

			if (rnd() & 1 && at + wl <= n) { memcpy(big + at, w, wl); at += wl; }
			else big[at++] = (char)rnd();
		}
		if (sdp_read(big, n, &o)) CHECK(sdp_answer(&o, &US, out, sizeof out) > 0);
	}
}

/* The packets of one picture, kept to be put together again */
static struct { uint8_t d[64][RTP_ROOM]; size_t n[64]; uint32_t roc[64]; int count; } got;
static void keep(void *ctx, uint8_t *pkt, size_t n, uint32_t roc)
{
	(void)ctx;
	if (got.count < 64) { memcpy(got.d[got.count], pkt, n); got.n[got.count] = n; got.roc[got.count] = roc; got.count++; }
}

static void rtp_known(void)
{
	static uint8_t au[4 + 30 + 4 + 5000], back[5000];
	rtp_stream s = { .ssrc = 0x5a760001u, .pt = 104, .seq = 0xfffe };
	size_t bn = 0;

	/* A small NAL, then one that needs pieces */
	au[3] = 30; au[4] = 0x67;
	for (int i = 1; i < 30; i++) au[4 + i] = (uint8_t)i;
	au[34 + 2] = 5000 >> 8; au[34 + 3] = 5000 & 255; au[38] = 0x65;
	for (int i = 1; i < 5000; i++) au[38 + i] = (uint8_t)(i * 7);
	got.count = 0;
	CHECK(rtp_h264(&s, au, sizeof au, 9000, keep, NULL));
	CHECK(got.count == 6 && got.n[0] == 12 + 30 && got.d[0][12] == 0x67);
	CHECK(!(got.d[0][1] & 0x80) && (got.d[5][1] & 0x80));            /* the mark on the last alone */
	CHECK(got.roc[0] == 0 && got.roc[1] == 0 && got.roc[2] == 1);    /* the count goes round with the number */
	CHECK(s.seq == 4 && s.roc == 1 && s.packets == 6);
	back[bn++] = (uint8_t)((got.d[1][12] & 0xe0) | (got.d[1][13] & 0x1f));
	for (int i = 1; i < 6; i++) {
		CHECK(got.n[i] <= RTP_MTU && (got.d[i][12] & 0x1f) == 28);
		CHECK(!!(got.d[i][13] & 0x80) == (i == 1) && !!(got.d[i][13] & 0x40) == (i == 5));
		memcpy(back + bn, got.d[i] + 14, got.n[i] - 14);
		bn += got.n[i] - 14;
	}
	CHECK(bn == 5000 && !memcmp(back, au + 38, 5000));
	/* Lengths that do not add up are refused, and nothing is read past the end */
	for (size_t n = 1; n < 80; n++) {
		uint8_t *cut = malloc(n);

		memcpy(cut, au, n < sizeof au ? n : sizeof au);
		if (n != 34) CHECK(!rtp_h264(&s, cut, n, 0, keep, NULL));
		free(cut);
	}
	for (int k = 0; k < 20000; k++) {
		const size_t n = rnd() % 3000;
		uint8_t *r = malloc(n + 1);

		for (size_t i = 0; i < n; i++) r[i] = (uint8_t)rnd();
		if (n > 4 && (k & 1)) { r[0] = r[1] = 0; r[2] &= 7; }
		got.count = 0;
		rtp_h264(&s, r, n, 0, keep, NULL);
		for (int i = 0; i < got.count; i++) CHECK(got.n[i] >= 13 && got.n[i] <= RTP_MTU);
		free(r);
	}
	CHECK(!rtp_sound(&s, au, 0, 0, keep, NULL) && !rtp_sound(&s, au, RTP_MTU, 0, keep, NULL));
}

static void rtcp_stranger(void)
{
	static const uint8_t PLI[12] = { 0x81, 206, 0, 2, 0, 0, 0, 1, 0x5a, 0x76, 0, 1 };
	static const uint8_t NACK[16] = { 0x81, 205, 0, 3, 0, 0, 0, 1, 0x5a, 0x76, 0, 1, 0, 9, 0, 0 };
	uint8_t two[28], sr[RTCP_SR];
	rtp_stream s = { .ssrc = 7, .packets = 3, .octets = 99 };
	rtcp_asks a;

	CHECK(rtcp_read(PLI, sizeof PLI, &a) && a.pli == 1 && a.nack == 0);
	memcpy(two, NACK, 16); memcpy(two + 16, PLI, 12);
	CHECK(rtcp_read(two, sizeof two, &a) && a.pli == 1 && a.nack == 1);
	for (size_t n = 0; n < sizeof two; n++)
		if (n != 16) CHECK(!rtcp_read(two, n, &a));
	rtcp_report(&s, 0x0102030405060708ull, 42, sr);
	CHECK(rtcp_read(sr, sizeof sr, &a) && !a.pli && !a.nack && sr[1] == 200 && sr[11] == 4 && sr[27] == 99);
	for (int k = 0; k < 200000; k++) {
		const size_t n = rnd() % 200;
		uint8_t *r = malloc(n + 1);

		for (size_t i = 0; i < n; i++) r[i] = (uint8_t)rnd();
		if (n && (k & 1)) { r[0] = (uint8_t)(0x80 | (r[0] & 31)); if (n > 3) r[2] = 0, r[3] &= 15; }
		rtcp_read(r, n, &a);
		free(r);
	}
}

static void srtp_known(void)
{
	uint8_t mat[SRTP_MATERIAL], pkt[80], rr[8 + 12 + SRTCP_TAIL], copy[sizeof rr];
	srtp s, peer;
	size_t n;

	for (int i = 0; i < SRTP_MATERIAL; i++) mat[i] = (uint8_t)i;
	CHECK(srtp_keys(&s, mat));
	/* An RTP packet whose number is about to go round, under the third count */
	pkt[0] = 0x80; pkt[1] = 0xe6; pkt[2] = 0xff; pkt[3] = 0xfe;
	pkt[4] = 0; pkt[5] = 1; pkt[6] = 0xe2; pkt[7] = 0x40;
	pkt[8] = 0x5a; pkt[9] = 0x76; pkt[10] = 0; pkt[11] = 1;
	for (int i = 0; i < 40; i++) pkt[12 + i] = (uint8_t)i;
	CHECK(srtp_seal(&s, pkt, 52, 3) == sizeof SEALED && !memcmp(pkt, SEALED, sizeof SEALED));
	CHECK(srtp_seal(&s, pkt, 11, 0) == 0);

	/* The browser's side of the same keys: its RTCP is what we open. Its keys
	 * are ours with the two halves of the material changed over. */
	memcpy(mat, (uint8_t[SRTP_MATERIAL]){ 0 }, SRTP_MATERIAL);
	for (int i = 0; i < 16; i++) { mat[i] = (uint8_t)(16 + i); mat[16 + i] = (uint8_t)i; }
	for (int i = 0; i < 14; i++) { mat[32 + i] = (uint8_t)(46 + i); mat[46 + i] = (uint8_t)(32 + i); }
	CHECK(srtp_keys(&peer, mat));
	memset(rr, 0, sizeof rr);
	rr[0] = 0x81; rr[1] = 206; rr[3] = 2; rr[7] = 9; rr[11] = 1; rr[12] = 0xaa;
	n = srtcp_seal(&peer, rr, 12);
	CHECK(n == 12 + SRTCP_TAIL && rr[12 - 4] != 0);
	memcpy(copy, rr, sizeof rr);
	CHECK(srtcp_open(&s, rr, n) == 12 && rr[1] == 206 && rr[11] == 1);
	/* The same packet again is a replay */
	memcpy(rr, copy, sizeof rr);
	CHECK(srtcp_open(&s, rr, n) == 0);
	/* A newer one with any byte changed, or cut short, is refused, and refusing leaves the place in the count */
	memset(rr, 0, sizeof rr);
	rr[0] = 0x81; rr[1] = 206; rr[3] = 2; rr[7] = 9; rr[11] = 1;
	n = srtcp_seal(&peer, rr, 12);
	memcpy(copy, rr, sizeof rr);
	for (size_t i = 0; i < n; i++) {
		memcpy(rr, copy, sizeof rr);
		rr[i] ^= 1;
		CHECK(srtcp_open(&s, rr, n) == 0);
	}
	for (size_t cut = 0; cut < n; cut++) {
		memcpy(rr, copy, sizeof rr);
		CHECK(srtcp_open(&s, rr, cut) == 0);
	}
	memcpy(rr, copy, sizeof rr);
	CHECK(srtcp_open(&s, rr, n) == 12);
	for (int k = 0; k < 20000; k++) {
		uint8_t r[64];
		const size_t rn = rnd() % sizeof r;

		for (size_t i = 0; i < rn; i++) r[i] = (uint8_t)rnd();
		CHECK(srtcp_open(&s, r, rn) == 0);
	}
}

int main(void)
{
	stun_known();
	stun_stranger();
	sdp_known();
	sdp_firefox();
	sdp_stranger();
	rtp_known();
	rtcp_stranger();
	srtp_known();
	if (fails) { printf("zystream-check: %d failed\n", fails); return 1; }
	printf("zystream-check: ok\n");
	return 0;
}
