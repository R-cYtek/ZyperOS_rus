/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/homehold.h, which is where it is changed: Home,
 * the launcher, Diatom and portkeys judge MENU+START's hold by the same
 * number. Copy it back here whole; tools/check-copies.py compares. */
#ifndef ZYPEROS_HOMEHOLD_H
#define ZYPEROS_HOMEHOLD_H

/* MENU+START, the way Home (tools/zyhome.c): how long both are held before
 * it goes. One number for the four that judge the hold: zyhome, which acts
 * on it and draws nothing (tools/zychord.h), and the three that own the
 * screen and draw its pill (src/osdbar.h's OSDBAR_HOME) on their own
 * clocks: the launcher on its screens (src/inengine.h's ie_home_hold), Diatom
 * over a game (its src/main.c, a copy of this file) and portkeys over a port
 * (tools/pkkeys.h's pkkeys_home_hold). Each takes it from here, so the pill
 * is full as Home goes, whoever draws it. */
#define HOME_HOLD_MS 1000

#endif
