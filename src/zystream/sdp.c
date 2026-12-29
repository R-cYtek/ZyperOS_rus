/* SPDX-License-Identifier: GPL-3.0-only */
/* See sdp.h. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdp.h"

#define PTS 128   /* all RTP payload numbers, 0 to 127 (number below) */

static bool starts(const char *l, size_t n, const char *with)
{
	const size_t w = strlen(with);

	return n >= w && !memcmp(l, with, w);
}

static bool has(const char *l, size_t n, const char *what)
{
	const size_t w = strlen(what);

	for (size_t i = 0; i + w <= n; i++)
		if (!memcmp(l + i, what, w)) return true;
	return false;
}

/* The number at the line's place `at`, 0 to 127, ended by `end`; -1 for none */
static int number(const char *l, size_t n, size_t at, char end)
{
	int v = 0;
	size_t i = at;

	while (i < n && isdigit((unsigned char)l[i]) && i - at < 3) v = v * 10 + (l[i++] - '0');
	if (i == at || i >= n || l[i] != end || v > 127) return -1;
	return v;
}

bool sdp_read(const char *offer, size_t n, sdp_offer *o)
{
	int cur = -1, videos = 0, sounds = 0;
	/* Firefox gives fmtp before rtpmap. Match both by payload number in
	 * the one video part, whichever line comes first. */
	bool h264[PTS] = {0}, format[PTS] = {0};

	memset(o, 0, sizeof *o);
	if (!n || n > SDP_OFFER_MAX) return false;
	for (size_t at = 0; at < n;) {
		const char *l = offer + at;
		size_t len = 0;

		while (at + len < n && l[len] != '\n') len++;
		at += len + 1;
		if (len && l[len - 1] == '\r') len--;
		if (memchr(l, 0, len)) return false;

		if (starts(l, len, "m=")) {
			const bool v = starts(l, len, "m=video "), a = starts(l, len, "m=audio ");

			/* A part we did not ask for (a data channel) would need a line of
			 * its own in the answer: the page never offers one */
			if (!v && !a) return false;
			if (o->n == SDP_PARTS) return false;
			cur = o->n++;
			o->part[cur].video = v;
			o->part[cur].pt = -1;
			if (v) {
				if (++videos > 1) return false;
			} else sounds++;
			continue;
		}
		if (starts(l, len, "a=fingerprint:sha-256 ")) {
			const char *f = l + 22;
			const size_t fl = len - 22;

			if (fl != SDP_FP - 1) return false;
			for (size_t i = 0; i < fl; i++) {
				if (i % 3 == 2 ? f[i] != ':' : !isxdigit((unsigned char)f[i])) return false;
				o->fp[i] = (char)toupper((unsigned char)f[i]);
			}
			continue;
		}
		if (cur < 0) continue;
		if (starts(l, len, "a=mid:")) {
			const size_t ml = len - 6;

			if (!ml || ml >= sizeof o->part[cur].mid || o->part[cur].mid[0]) return false;
			for (size_t i = 0; i < ml; i++)
				if (!isalnum((unsigned char)l[6 + i])) return false;
			memcpy(o->part[cur].mid, l + 6, ml);
		} else if (o->part[cur].pt < 0 && starts(l, len, "a=rtpmap:")) {
			const int pt = number(l, len, 9, ' ');

			if (pt < 0) continue;
			if (!o->part[cur].video) {
				if (has(l, len, " opus/48000/2")) o->part[cur].pt = pt;
			} else if (has(l, len, " H264/90000")) {
				h264[pt] = true;
				if (format[pt]) o->part[cur].pt = pt;
			}
		} else if (starts(l, len, "a=fmtp:") && o->part[cur].video && o->part[cur].pt < 0) {
			const int pt = number(l, len, 7, ' ');

			if (pt < 0 || !has(l, len, "packetization-mode=1") || !has(l, len, "profile-level-id=42e01f")) continue;
			format[pt] = true;
			if (h264[pt]) o->part[cur].pt = pt;
		}
	}
	if (videos != 1 || sounds > 1 || !o->fp[0]) return false;
	for (int i = 0; i < o->n; i++) {
		if (!o->part[i].mid[0] || o->part[i].pt < 0) return false;
		if (i && !strcmp(o->part[i].mid, o->part[0].mid)) return false;
	}
	return true;
}

static bool add(char *out, size_t cap, int *at, const char *fmt, ...)
{
	va_list a;
	int n;

	va_start(a, fmt);
	n = vsnprintf(out + *at, cap - (size_t)*at, fmt, a);
	va_end(a);
	if (n < 0 || (size_t)n >= cap - (size_t)*at) return false;
	*at += n;
	return true;
}

int sdp_answer(const sdp_offer *o, const sdp_ours *us, char *out, size_t cap)
{
	int at = 0;
	bool ok;

	if (cap < 64 || o->n < 1 || o->n > SDP_PARTS) return -1;
	ok = add(out, cap, &at, "v=0\r\no=- 1 1 IN IP4 0.0.0.0\r\ns=-\r\nt=0 0\r\na=group:BUNDLE");
	for (int i = 0; ok && i < o->n; i++) ok = add(out, cap, &at, " %s", o->part[i].mid);
	ok = ok && add(out, cap, &at, "\r\na=ice-lite\r\n");
	for (int i = 0; ok && i < o->n; i++) {
		const bool v = o->part[i].video;
		const int pt = o->part[i].pt;

		ok = add(out, cap, &at,
			"m=%s 9 UDP/TLS/RTP/SAVPF %d\r\nc=IN IP4 0.0.0.0\r\na=rtcp:9 IN IP4 0.0.0.0\r\n"
			"a=ice-ufrag:%s\r\na=ice-pwd:%s\r\na=fingerprint:sha-256 %s\r\na=setup:passive\r\n"
			"a=mid:%s\r\na=sendonly\r\na=rtcp-mux\r\n",
			v ? "video" : "audio", pt, us->ufrag, us->pwd, us->fp, o->part[i].mid);
		if (v)
			ok = ok && add(out, cap, &at,
				"a=rtpmap:%d H264/90000\r\na=rtcp-fb:%d nack pli\r\n"
				"a=fmtp:%d level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f\r\n", pt, pt, pt);
		else
			ok = ok && add(out, cap, &at, "a=rtpmap:%d opus/48000/2\r\na=fmtp:%d minptime=10;stereo=1\r\n", pt, pt);
		/* A stream of its own each (sdp.h), and the one path to us */
		ok = ok && add(out, cap, &at,
			"a=msid:%s %s\r\na=ssrc:%u cname:z\r\na=candidate:1 1 udp 2130706431 %s %d typ host\r\na=end-of-candidates\r\n",
			v ? "zv" : "za", v ? "v" : "a", v ? us->video_ssrc : us->sound_ssrc, us->ip, us->port);
	}
	return ok ? at : -1;
}
