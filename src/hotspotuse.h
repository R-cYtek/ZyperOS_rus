/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTSPOTUSE_H
#define ZYPEROS_HOTSPOTUSE_H

#include "hotspot.h"

/* The three browser pages share one access point. File Transfer and
 * Player 2 each need HTTP port 80, but Share Screen has its own port. */
typedef enum { HOT_FILES = 1, HOT_PLAYER = 2, HOT_WATCH = 4 } hotspot_user;

bool hotspot_acquire(hotspot_user user);
void hotspot_release(hotspot_user user);
bool hotspot_in_use(void);
bool hotspot_held(hotspot_user user);

#endif
