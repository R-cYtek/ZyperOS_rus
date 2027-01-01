/* SPDX-License-Identifier: GPL-3.0-only */
/* See trim.h. */
#include "trim.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

/* The index of a day's recording, and more than one of MP4_MOST has */
#define INDEX_MOST (256u * 1024 * 1024)

/* Bytes of the index, never read past their end */
typedef struct { const uint8_t *p; size_t n; } span;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }

/* What is in the first box `name` of `in`, from byte `skip` of it on */
static bool box_in(span in, size_t skip, const char *name, span *to)
{
	while (in.n >= skip + 8) {
		const uint32_t size = be32(in.p + skip);

		if (size < 8 || size > in.n - skip) return false;
		if (!memcmp(in.p + skip + 4, name, 4)) {
			*to = (span){ in.p + skip + 8, size - 8 };
			return true;
		}
		skip += size;
	}
	return false;
}

/* A table's lines, `line` bytes each after `head` of the box: how many, or -1 */
static int64_t lines(span t, size_t head, size_t line)
{
	int64_t n;

	if (t.n < head) return -1;
	n = be32(t.p + head - 4);
	return n <= (int64_t)((t.n - head) / line) ? n : -1;
}

typedef struct {
	mp4_row *r;                     /* its packets, in their order */
	int64_t  n;
	uint32_t tick;
	span     entry;                 /* its codec's: avc1 or mp4a */
} track;

/* The packets of the track `trak`, on the clock the player has: its edit list
 * said. False where it is none this knows. */
static bool track_read(span trak, uint32_t stream, uint32_t movie, track *t)
{
	span mdia, mdhd, minf, stbl, stsd, stts, stss = { 0 }, stsc, stsz, stco, edts, elst;
	int64_t n_time, n_key = 0, n_run, n_size, n_chunk, at = 0, start = 0, i = 0, run = 0;
	uint32_t one;

	if (!box_in(trak, 0, "mdia", &mdia) || !box_in(mdia, 0, "mdhd", &mdhd) || mdhd.n < 20 || mdhd.p[0] ||
	    !box_in(mdia, 0, "minf", &minf) || !box_in(minf, 0, "stbl", &stbl) || !box_in(stbl, 0, "stsd", &stsd) ||
	    !box_in(stbl, 0, "stts", &stts) || !box_in(stbl, 0, "stsc", &stsc) || !box_in(stbl, 0, "stsz", &stsz) ||
	    !box_in(stbl, 0, "stco", &stco) || !box_in(stsd, 8, stream == MP4_PICTURE ? "avc1" : "mp4a", &t->entry))
		return false;
	/* Pictures shown in another order than they are in: zyrec has none */
	if (box_in(stbl, 0, "ctts", &edts)) return false;
	if (stream == MP4_PICTURE && (!box_in(stbl, 0, "stss", &stss) || (n_key = lines(stss, 8, 4)) < 1)) return false;
	t->tick = be32(mdhd.p + 12);
	n_time = lines(stts, 8, 8);
	n_run = lines(stsc, 8, 12);
	n_chunk = lines(stco, 8, 4);
	if (stsz.n < 12 || !t->tick || !movie || n_time < 1 || n_run < 1 || n_chunk < 1) return false;
	one = be32(stsz.p + 4);
	n_size = one ? (int64_t)be32(stsz.p + 8) : lines(stsz, 12, 4);
	/* A packet is a byte at least, and a file has no more of them than that */
	if (n_size < 1 || n_size > MP4_MOST / 16) return false;
	if (box_in(trak, 0, "edts", &edts) && box_in(edts, 0, "elst", &elst) && elst.n >= 20 && !elst.p[0]) {
		const int64_t n = lines(elst, 8, 12);

		if (n < 1 || n > 2) return false;
		if (be32(elst.p + 12) == UINT32_MAX) start = n == 2 ? (int64_t)be32(elst.p + 8) * t->tick / movie - (int64_t)be32(elst.p + 24) : 0;
		else start = -(int64_t)be32(elst.p + 12);
	}
	if (!(t->r = calloc((size_t)n_size, sizeof *t->r))) return false;
	t->n = n_size;
	at = start;
	for (int64_t k = 0, left = 0, line = 0; k < n_size; k++) {
		if (!left) {
			if (line >= n_time) return false;
			left = be32(stts.p + 8 + line * 8);
			t->r[k].dur = be32(stts.p + 12 + line * 8);
			line++;
			if (!left) { k--; continue; }
		} else {
			t->r[k].dur = t->r[k - 1].dur;
		}
		left--;
		t->r[k].stream = stream;
		t->r[k].size = one ? one : be32(stsz.p + 12 + k * 4);
		t->r[k].pts = at;
		t->r[k].key = stream != MP4_PICTURE;
		at += t->r[k].dur;
	}
	for (int64_t c = 0; c < n_chunk && i < n_size; c++) {
		int64_t where = be32(stco.p + 8 + c * 4);
		uint32_t many;

		while (run + 1 < n_run && be32(stsc.p + 8 + (run + 1) * 12) <= c + 1) run++;
		many = be32(stsc.p + 12 + run * 12);
		for (; many && i < n_size; many--, i++) {
			t->r[i].at = where;
			where += t->r[i].size;
		}
	}
	if (i < n_size) return false;
	for (int64_t k = 0; k < n_key; k++) {
		const uint32_t which = be32(stss.p + 8 + k * 4);

		if (which < 1 || which > n_size) return false;
		t->r[which - 1].key = 1;
	}
	return true;
}

/* A descriptor of an esds, and `*in` past its head */
static int desc(span *in, uint32_t *n)
{
	int tag, k = 0;

	if (in->n < 2) return -1;
	tag = in->p[0];
	in->p++, in->n--;
	*n = 0;
	for (; k < 4 && in->n; k++) {
		const uint8_t b = in->p[0];

		in->p++, in->n--;
		*n = *n << 7 | (b & 127);
		if (!(b & 128)) break;
	}
	return *n <= in->n ? tag : -1;
}

/* What the streams are, and their codecs' heads */
static bool streams(const track *v, const track *a, mp4_is *is, span *v_head, span *a_head)
{
	span in;
	uint32_t n;

	memset(is, 0, sizeof *is);
	if (v->entry.n < 78 || a->entry.n < 28) return false;
	is->w = (int32_t)be16(v->entry.p + 24);
	is->h = (int32_t)be16(v->entry.p + 26);
	is->sar_n = is->sar_d = 1;
	if (box_in(v->entry, 78, "pasp", &in) && in.n >= 8) {
		is->sar_n = (int32_t)be32(in.p);
		is->sar_d = (int32_t)be32(in.p + 4);
	}
	if (!box_in(v->entry, 78, "avcC", v_head)) return false;
	is->v_tick = (int32_t)v->tick;
	is->rate = (int32_t)a->tick;
	if (!box_in(a->entry, 28, "esds", &in) || in.n < 4) return false;
	in.p += 4, in.n -= 4;
	if (desc(&in, &n) != 3 || in.n < 3) return false;
	in.p += 3, in.n -= 3;
	if (desc(&in, &n) != 4 || in.n < 13) return false;
	is->bits = (int32_t)be32(in.p + 9);
	in.p += 13, in.n -= 13;
	if (desc(&in, &n) != 5) return false;
	*a_head = (span){ in.p, n };
	is->v_head = (int32_t)v_head->n;
	is->a_head = (int32_t)a_head->n;
	return is->w > 1 && is->h > 1 && is->sar_n > 0 && is->sar_d > 0 && is->v_tick > 0 && is->rate > 0;
}

/* The index of the file, malloc'd: the first there is, as every player takes */
static uint8_t *index_of(int fd, size_t *n, bool *card)
{
	uint8_t h[16], *b;
	int64_t at = 0;

	for (;;) {
		int64_t size, head = 8;
		const ssize_t got = pread(fd, h, sizeof h, (off_t)at);

		if (got < 0) *card = true;
		if (got < 8) return NULL;
		size = be32(h);
		if (size == 1 && got == sizeof h) {
			size = (int64_t)((uint64_t)be32(h + 8) << 32 | be32(h + 12));
			head = 16;
		}
		if (size < head) return NULL;
		if (!memcmp(h + 4, "moov", 4)) {
			if (size - head > INDEX_MOST || !(b = malloc((size_t)(size - head)))) return NULL;
			*n = (size_t)(size - head);
			{
				const ssize_t all = pread(fd, b, *n, (off_t)(at + head));

				if (all == (ssize_t)*n) return b;
				*card = all < 0;        /* fewer: the file ends inside it */
			}
			free(b);
			return NULL;
		}
		at += size;
	}
}

/* The last of the track's that begins at `t` or before, a key one where `key` */
static int64_t before(const track *t, int64_t at, bool key)
{
	int64_t k = 0;

	for (int64_t i = 0; i < t->n && t->r[i].pts <= at; i++)
		if (!key || t->r[i].key) k = i;
	return k;
}

static bool room(int fd, int64_t need, uint64_t keep)
{
	struct statvfs s;

	return fstatvfs(fd, &s) == 0 && (uint64_t)s.f_bavail * s.f_frsize >= (uint64_t)need + keep;
}

trim_is trim_into(const char *in, int64_t from, int64_t to, const char *part, int fd, uint64_t keep)
{
	track v = { 0 }, a = { 0 };
	int64_t v0, v1, a0, a1, v_from, a_from, i, k, bytes = 0, given = 0;
	span moov, mvhd, trak, hdlr, v_head, a_head;
	bool card = false;
	uint8_t *index = NULL, *b = NULL;
	size_t n = 0, cap = 0;
	trim_is r = TRIM_NONE;
	cut *list = NULL;
	mp4_out o;
	mp4_rows rows;
	mp4_is is;
	const int f = open(in, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);

	if (f < 0) return TRIM_CARD;
	if (!(index = index_of(f, &n, &card))) {
		r = card ? TRIM_CARD : TRIM_NONE;
		goto out;
	}
	moov = (span){ index, n };
	if (!box_in(moov, 0, "mvhd", &mvhd) || mvhd.n < 20 || mvhd.p[0]) goto out;
	for (size_t at = 0; at + 8 <= moov.n;) {
		const uint32_t size = be32(moov.p + at);
		span mdia;

		if (size < 8 || size > moov.n - at) goto out;
		trak = (span){ moov.p + at + 8, size - 8 };
		if (!memcmp(moov.p + at + 4, "trak", 4) && box_in(trak, 0, "mdia", &mdia) && box_in(mdia, 0, "hdlr", &hdlr) && hdlr.n >= 12) {
			const bool pic = !memcmp(hdlr.p + 8, "vide", 4);
			track *t = pic ? &v : &a;

			if ((!pic && memcmp(hdlr.p + 8, "soun", 4)) || t->r) goto out;
			if (!track_read(trak, pic ? MP4_PICTURE : MP4_SOUND, be32(mvhd.p + 12), t)) goto out;
		}
		at += size;
	}
	if (!v.r || !a.r || !streams(&v, &a, &is, &v_head, &a_head)) goto out;

	v_from = from * is.v_tick / 1000;
	a_from = from * is.rate / 1000;
	v0 = before(&v, v_from, true);
	v1 = before(&v, to * is.v_tick / 1000 - 1, false) + 1;
	/* One before the first that is heard: its decoder has it to begin from */
	a0 = before(&a, a_from, false);
	if (a0 > 0) a0--;
	a1 = before(&a, to * is.rate / 1000 - 1, false) + 1;
	if (v.r[v1 - 1].pts < v_from || a1 <= a0) goto out;
	for (i = v0; i < v1; i++) bytes += v.r[i].size;
	for (i = a0; i < a1; i++) bytes += a.r[i].size;
	r = TRIM_CARD;
	if (!room(fd, bytes + MP4_AFTER(v1 - v0 + a1 - a0, 0), keep)) {
		errno = ENOSPC;
		goto out;
	}
	if (!(list = cut_open(part, fd, &is, v_head.p, a_head.p))) goto out;
	mp4_to(&o, fd, 0);
	mp4_begin(&o);
	/* As they are in the file, but for the key picture, which is first */
	for (i = v0, k = a0; i < v1 || k < a1;) {
		const bool pic = i < v1 && (i == v0 || k >= a1 || v.r[i].at < a.r[k].at);
		mp4_row p = pic ? v.r[i++] : a.r[k++];
		const int64_t was = p.at;

		if (p.size > cap) {
			uint8_t *more = realloc(b, p.size);

			if (!more) goto out;
			b = more;
			cap = p.size;
		}
		if (pread(f, b, p.size, (off_t)was) != (ssize_t)p.size) goto out;
		p.at = o.at;
		p.pts -= pic ? v_from : a_from;
		mp4_put(&o, b, p.size);
		cut_row(list, &p);
		if (o.bad) goto out;
		/* A row reaches the card after the bytes it names */
		if (o.at - given > 4 * 1024 * 1024) {
			given = o.at;
			if (!mp4_flush(&o) || !cut_give(list)) goto out;
		}
	}
	if (mp4_flush(&o) && cut_all(list, &rows)) r = TRIM_OK;
out:
	if (r != TRIM_OK) fprintf(stderr, "zyrec: %s: no part of it: %s\n", in, r == TRIM_CARD ? strerror(errno) : "not a recording of ours");
	cut_close(list, r != TRIM_OK);
	free(b);
	free(index);
	free(v.r);
	free(a.r);
	close(f);
	return r;
}
