/* SPDX-License-Identifier: GPL-3.0-only */
/* cc -std=c11 -Isrc tools/localaddress-check.c -o localaddress-check */
#include "localaddress.h"

#include <assert.h>

static bool ready;
static const char *current;

bool mdns_ready(void) { return ready; }
const char *mdns_name_at(const char *addr)
{
	return !strcmp(addr, "192.168.1.42") ? current : NULL;
}

int main(void)
{
	char out[96] = "last address";

	current = "zyperos.local";
	assert(!local_address(out, sizeof out, "192.168.1.42") && !*out);
	ready = true;
	assert(local_address(out, sizeof out, "192.168.1.42") && !strcmp(out, current));
	assert(local_address(out, sizeof out, "192.168.1.42:8080/mesh"));
	assert(!strcmp(out, "zyperos.local:8080/mesh"));
	current = "zyperos-2.local";
	assert(local_address(out, sizeof out, "192.168.1.42/play/"));
	assert(!strcmp(out, "zyperos-2.local/play/"));
	assert(local_address(out, sizeof out, "192.168.1.42:9001"));
	assert(!strcmp(out, "zyperos-2.local:9001"));
	assert(!local_address(out, sizeof out, "192.168.1.42/mesh#test") && !*out);
	assert(!local_address(out, sizeof out, "192.168.1.42/play/?test") && !*out);
	assert(!local_address(out, sizeof out, "192.168.1.43") && !*out);
	assert(!local_address(out, 8, "192.168.1.42:9001") && !*out);
	assert(!local_address(out, sizeof out, "192.168.1.42:0") && !*out);
	assert(!local_address(out, sizeof out, "192.168.1.42:65536") && !*out);
	assert(!local_address(out, sizeof out, "192.168.1.42/other") && !*out);
	assert(local_address(out, sizeof out, "192.168.1.42:65535/play/") && !strcmp(out, "zyperos-2.local:65535/play/"));
	current = NULL;
	assert(!local_address(out, sizeof out, "192.168.1.42") && !*out);
	return 0;
}
