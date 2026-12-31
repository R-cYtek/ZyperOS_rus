/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LOCALADDRESS_H
#define ZYPEROS_LOCALADDRESS_H

#include "mdns.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>

/* Only a display address, never the QR URL. Keep the port and path on
 * the same endpoint. The responder can yield its name or rename itself. */
static inline bool local_address(char *out, size_t n, const char *typed)
{
	char ip[16];
	struct in_addr parsed;
	const char *name;
	size_t len;
	int k;

	if (!n) return false;
	out[0] = '\0';
	if (!typed || !mdns_ready() || strpbrk(typed, "#?@ \r\n\t")) return false;
	len = strspn(typed, "0123456789.");
	if (!len || len >= sizeof ip || (typed[len] && typed[len] != ':' && typed[len] != '/')) return false;
	memcpy(ip, typed, len);
	ip[len] = '\0';
	if (inet_pton(AF_INET, ip, &parsed) != 1) return false;
	const char *tail = typed + len;
	if (*tail == ':') {
		unsigned port = 0;

		for (tail++; *tail >= '0' && *tail <= '9'; tail++) {
			port = port * 10 + (unsigned)(*tail - '0');
			if (port > 65535) return false;
		}
		if (!port) return false;
	}
	if (*tail && strcmp(tail, "/play/") && strcmp(tail, "/mesh")) return false;
	name = mdns_name_at(ip);
	if (!name || !*name) return false;
	k = snprintf(out, n, "%s%s", name, typed + len);
	if (k >= 0 && (size_t)k < n) return true;
	out[0] = '\0';
	return false;
}

#endif
