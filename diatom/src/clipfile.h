/* A clip: the last half minute of a game as a rewind has it, in one file.
 *
 * It is a picture, a whole PNG, with two chunks of its own in it, which any
 * program that shows a picture steps over (their names say so: the PNG
 * specification's private, ancillary chunks). zyMt, right after the
 * picture's header, says in lines of key=value what it is of; zyRw is the
 * tape (rewind.h, rw_pack), packed. Its name ends in .clip, as a program
 * that opens a .png and writes it again would drop both.
 *
 * Pure: files and memory, for Diatom, the launcher and test/clipfile_test.c. */
#ifndef DIATOM_CLIPFILE_H
#define DIATOM_CLIPFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CLIP_META_MOST 4096

/* The two chunks' bytes for pic_png_more: the tape packed, malloc'd */
uint8_t *clip_packed(const uint8_t *tape, size_t n, size_t *out);

/* What a clip says of itself, without its tape: cheap. False for a file that
 * is no clip. */
bool clip_meta(const char *path, char *meta, size_t cap);
/* One of its lines; false (and "") where it is not there */
bool clip_said(const char *meta, const char *key, char *out, size_t cap);
/* A line set, or taken out with "": false with no room for it */
bool clip_say(char *meta, size_t cap, const char *key, const char *value);
/* Its tape, malloc'd, and what it says; NULL for a file that is not whole */
uint8_t *clip_tape(const char *path, char *meta, size_t cap, size_t *n);
/* The whole file with `meta` in place of what it said, malloc'd: for a
 * caller that writes it in one step */
uint8_t *clip_resaid(const char *path, const char *meta, size_t *n);

#endif
