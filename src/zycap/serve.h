/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SERVE_H
#define ZYCAP_SERVE_H

/* The capture's door (CAP_SOCK, src/capshare.h): the readers, and the
 * programs that draw and say whether what they draw may be seen. */
#include "../capshare.h"

#define SERVE_PEERS 12

typedef struct {
	int      fd, output;       /* assigned read-only mapping for this connection */
	uint32_t role;            /* 0: has not said yet */
	uint32_t fps, size;
	bool     share;           /* a reader that needs a share's sign (cap_hello) */
	bool     clear;           /* a screen's word: it may be seen, */
	bool     live;            /* but not kept (CAP_LIVE) */
	bool     all;              /* reader: explicit choice for this share alone */
	bool     sensitive;        /* screen: only that reader may see this frame */
	bool     met;             /* had its welcome */
	bool     asked;           /* a reader to be answered */
	uint8_t  owed[8];         /* a screen's words not answered yet, in their order */
	int      owes;
	char     name[sizeof(((cap_hello *)0)->name) + 1];
} serve_peer;

typedef struct {
	int        door;
	bool       show;          /* shown whatever the screens say: a tool's */
	bool       called;        /* another capture asked whether this one is here (serve_called) */
	bool       held;          /* a screen went that was not to be seen: what it drew may still
	                           * be up, whoever else said so before. Until one says so now. */
	uint64_t   readers_epoch; /* any arrival or departure, even if the count stays the same */
	serve_peer p[SERVE_PEERS];
	int        n;
	char       path[108];
} serve;

/* False where another capture has the door, or there can be none */
bool serve_open(serve *s, const char *path);
void serve_close(serve *s);

/* Waits `ms` at most and takes in who comes, goes and says something. True
 * where one of them is to be answered: call serve_answer once what it asked for
 * holds. */
bool serve_turn(serve *s, int ms);
void serve_answer(serve *s, uint32_t fps, uint32_t size);

int      serve_readers(const serve *s);
uint32_t serve_fps(const serve *s);       /* the most a reader asked for */
uint32_t serve_size(const serve *s);      /* CAP_HALF where all of them did */
bool     serve_hidden(const serve *s);
bool     serve_nobody(const serve *s);    /* hidden, since no screen is there at all */
bool     serve_kept(const serve *s);      /* somebody reads who is no share */
bool     serve_all(const serve *s);         /* exactly one opted-in reader */
bool     serve_live(const serve *s);      /* a screen shows what may only be seen live */
bool     serve_shared(const serve *s);    /* a share reads: its sign is looked for */
/* Once for each time another capture asked and left for this one: a reader
 * comes behind it, which has none if this one goes now */
bool     serve_called(serve *s);

void serve_note(serve *s, uint32_t what, uint32_t fps, uint32_t size);

#endif
