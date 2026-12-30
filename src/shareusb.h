/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHAREUSB_H
#define ZYPEROS_SHAREUSB_H

/* The player chooses the route. An empty host port can only tell a
 * computer is present once held. Never take it just to build the list. */
#include <string.h>
#include "sshlink.h"
#include "usbport.h"

static inline bool shareusb_handheld(void)
{
	usb_power power;

	return plat_usb_power(&power) && power.known && power.fed == USBPOWER_FED_HANDHELD;
}

static inline bool shareusb_available(void)
{
	const usb_port *port = plat_usb_port();
	const usb_peer peer = plat_usb_peer();

	if (peer == USB_PEER_CHARGER || shareusb_handheld()) return false;
	if (peer == USB_PEER_COMPUTER) return true;
	return (port->host_default || port->host_demand) && (usbport_held() || usbport_free());
}

/* The peer read also pumps a pending bind. Neither a stale address nor
 * a link without the handheld's own address is ready for TCP and ICE. */
static inline bool shareusb_address(const char *own, char *addr, unsigned n)
{
	return plat_usb_peer() == USB_PEER_COMPUTER && !shareusb_handheld() &&
	       own && *own && sshlink_if_addr("usb0", addr, n) && !strcmp(addr, own);
}

#endif
