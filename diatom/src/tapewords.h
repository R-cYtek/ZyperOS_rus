/* SPDX-License-Identifier: GPL-3.0-only */
/* A tape's words in the player's language (tapelook.h). Diatom has no font and
 * no strings, so the launcher draws each line (ZyperOS's src/tapewords.c) and
 * this carries the pixels, as loadpic.h does for a loading picture. English
 * has no file: its words are the recorder's own letters (tapefont.h).
 *
 * A line is found by its English words, so what says them is the same in every
 * language. REW, FF, SLOW, INDEX, STILL and JOG are a recorder's marks and stay.
 *
 * The file, little-endian, written whole and renamed into place:
 *
 *   0  "DTTW", u16 version 1, u16 n
 *   n times:
 *      u8 plain        1: for the plain line alone (VHS Effect off)
 *      u8 len, len bytes: the English words, a newline between two lines
 *      u8 lines        1 or 2
 *      lines times: u16 w, h, cap top, cap height, then w * h of alpha */
#ifndef DIATOM_TAPEWORDS_H
#define DIATOM_TAPEWORDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TAPEWORDS_MAGIC   "DTTW"
#define TAPEWORDS_VERSION 1
#define TAPEWORDS_MAX     128
#define TAPEWORDS_MAX_W   2048
#define TAPEWORDS_MAX_H   128

typedef struct {
	int w, h, cap_y, cap_h;
	const uint8_t *px;
} tape_word;

/* The words of `path`; NULL, "" or a file that is not one: English */
bool tapewords_load(const char *path);
bool tapewords_on(void);
/* The line drawn for the first `len` bytes of `key`, NULL for none */
const tape_word *tapewords_find(const char *key, size_t len, int line, bool plain);

#endif
