/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CAPTIVEDNS_H
#define ZYPEROS_CAPTIVEDNS_H

#include <stdbool.h>
#include <stdint.h>

/* The DNS of a network of the handheld's own (captive.h, "Why every name"):
 * one socket, and each question on it answered with the handheld's address.
 * One process has one: the launcher on its hotspot (hotspot.c), p2d on a
 * game's. On the caller's own thread, with no wait anywhere. */

/* The socket, on `ip` and `port` (0: any free one). False where it cannot
 * be had, with errno set: the page still works by its address then, only a
 * phone's sign-in sheet does not open by itself. True too when it is open. */
bool captivedns_open(const uint8_t ip[4], int port);
/* The port it answers on, 0 while there is none */
int captivedns_port(void);
/* The socket, for a poll of the caller's; -1 while there is none */
int captivedns_fd(void);
/* Every question waiting, at most a handful a call. True when one came. */
bool captivedns_poll(void);
void captivedns_close(void);

#endif
