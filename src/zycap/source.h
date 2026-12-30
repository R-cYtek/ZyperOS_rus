/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SOURCE_H
#define ZYCAP_SOURCE_H

/* Where the picture and the sound come from: the handheld's panel and codec
 * (handheld.c), or the check's own (tools/zycap-fake.c). The picture is one
 * thread's, the sound another's. */
#include "../capshare.h"
#include "ear.h"

/* What a picture is or would be now: its size, format and shape, with nothing
 * read of what it shows. False for a dark panel. */
bool source_is(bool half, cap_slot *is);

/* The picture that shows now, good until source_done, or NULL; how long the
 * GPU was waited for (0 for one read by the CPU). `is` as source_is has it. */
const uint8_t *source_look(bool half, cap_slot *is, double *waited);
void           source_done(void);

/* A share's sign was on the panel as source_is or source_look last looked
 * (sign.h); looked for only while it is asked */
void source_sign(bool ask);
bool source_signed(void);

/* What reading the pictures cost since the source was last closed, as the end
 * of a line in the log: "" where nothing was counted. Good until the next. */
const char *source_spent(void);

/* Everything the picture took, let go of */
void source_close(void);

/* The codec's ring, for as long as it is asked: false for no sound to be had.
 * source_feed, each SOURCE_TURN_MS, keeps it running while nobody else plays.
 * source_moved: the sound goes to another card now, a DAC plugged in or pulled
 * out, and this one is to be muted and asked for again. */
#define SOURCE_TURN_MS 10
bool source_sound(ear_codec *c, unsigned *rate);
void source_feed(void);
bool source_moved(void);
void source_mute(void);
/* The file with what a Bluetooth headset was sent (headset.h) */
const char *source_headset(void);

/* The source's own arguments (--cpu), true for one of them; and what it is
 * using, for the log */
bool        source_arg(const char *arg);
const char *source_name(void);

#endif
