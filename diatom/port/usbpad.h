/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DIATOM_USBPAD_H
#define DIATOM_USBPAD_H

/* What a handheld's port calls beside its own keys for the pads and
 * keyboards plugged in (port/usbpad.c); the host asks diatom_port_usb. */
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>

#include "diatom_port.h"

/* With diatom_port_input_poll and diatom_port_input_reset. `menu`, MENU held
 * on the handheld, and `also`, the buttons that are MENU too
 * (diatom_port_input_menu): a volume key plugged in is brightness under
 * either, as the handheld's own */
void usbpad_poll(bool menu, uint32_t also);
void usbpad_reset(void);
/* The buttons they hold (DIATOM_BIT) */
uint32_t usbpad_held(void);
/* When MENU came up on one in the last poll (diatom_port_input_menu_up) */
uint64_t usbpad_menu_up(void);
/* Their volume and brightness keys (DIATOM_LEVEL_KEY_*), held or pressed
 * since last asked: OR'd into diatom_port_level_keys */
uint32_t usbpad_level_keys(void);
/* The files a wait for them reads, into `p`: how many, USBPAD_FDS at most */
#define USBPAD_FDS 9
int usbpad_fds(struct pollfd *p);

#endif
