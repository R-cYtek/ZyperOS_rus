/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usb_modeswitch from usbrole (src/rule.h, ur_switch_*), replayed: the
 * kernel's events as a plug of an RTL8821CU adapter that starts as a CD
 * drive (0bda:1a2b) sends them, and the dispatcher's config folders as
 * usb_modeswitch_data lays them out. Only the whole device's bind asks for
 * the switch, with its name and its id; never its add (its interfaces not
 * made yet), an interface's events or another subsystem's; and only an id
 * the dispatcher has a config for, plain or with an attribute to match, in
 * either of its folders.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/rule.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* A uevent as the kernel sends it: the header, then each field, every one
 * ended by a 0 (sizeof takes the last one's) */
#define EV(s) s, sizeof s - 1

static const char bind_cd[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1\0ACTION=bind\0"
	"DEVPATH=/devices/platform/ff300000.usb/usb1/1-1\0SUBSYSTEM=usb\0"
	"DEVNAME=bus/usb/001/002\0DEVTYPE=usb_device\0DRIVER=usb\0"
	"PRODUCT=bda/1a2b/200\0TYPE=0/0/0\0BUSNUM=001\0DEVNUM=002\0SEQNUM=1290\0";
static const char add_cd[] =
	"add@/devices/platform/ff300000.usb/usb1/1-1\0ACTION=add\0"
	"DEVPATH=/devices/platform/ff300000.usb/usb1/1-1\0SUBSYSTEM=usb\0"
	"DEVNAME=bus/usb/001/002\0DEVTYPE=usb_device\0"
	"PRODUCT=bda/1a2b/200\0TYPE=0/0/0\0BUSNUM=001\0DEVNUM=002\0SEQNUM=1287\0";
static const char bind_iface[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1/1-1:1.0\0ACTION=bind\0"
	"DEVPATH=/devices/platform/ff300000.usb/usb1/1-1/1-1:1.0\0SUBSYSTEM=usb\0"
	"DEVTYPE=usb_interface\0DRIVER=rtw88_8821cu\0PRODUCT=bda/c811/200\0TYPE=0/0/0\0"
	"INTERFACE=255/255/255\0MODALIAS=usb:v0BDApC811d0200dc00dsc00dp00icFFiscFFipFFin00\0";
static const char bind_hub_port[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1/1-1.3\0ACTION=bind\0"
	"DEVPATH=/devices/platform/ff300000.usb/usb1/1-1/1-1.3\0SUBSYSTEM=usb\0"
	"DEVTYPE=usb_device\0DRIVER=usb\0PRODUCT=bda/C811/200\0";
static const char bind_other[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1/1-1:1.0/net/wlan0\0ACTION=bind\0"
	"SUBSYSTEM=net\0DEVTYPE=usb_device\0PRODUCT=bda/1a2b/200\0";
static const char bind_no_product[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1\0ACTION=bind\0SUBSYSTEM=usb\0"
	"DEVTYPE=usb_device\0DRIVER=usb\0";
static const char bind_bad_product[] =
	"bind@/devices/platform/ff300000.usb/usb1/1-1\0ACTION=bind\0SUBSYSTEM=usb\0"
	"DEVTYPE=usb_device\0PRODUCT=10bda/1a2b/200\0";

static void events(void)
{
	char name[64], id[16];

	CHECK(ur_switch_event(EV(bind_cd), name, sizeof name, id, sizeof id) == 1,
	      "the CD drive's bind asks for no switch");
	CHECK(!strcmp(name, "1-1") && !strcmp(id, "0bda:1a2b"), "the CD drive's bind: %s, %s", name, id);
	CHECK(ur_switch_event(EV(add_cd), name, sizeof name, id, sizeof id) == 0,
	      "its add asks for a switch, before its interfaces are made");
	CHECK(ur_switch_event(EV(bind_iface), name, sizeof name, id, sizeof id) == 0,
	      "an interface's bind asks for a switch");
	CHECK(ur_switch_event(EV(bind_hub_port), name, sizeof name, id, sizeof id) == 1 &&
	      !strcmp(name, "1-1.3") && !strcmp(id, "0bda:c811"),
	      "a device on a hub's port: %s, %s", name, id);
	CHECK(ur_switch_event(EV(bind_other), name, sizeof name, id, sizeof id) == 0,
	      "another subsystem's bind asks for a switch");
	CHECK(ur_switch_event(EV(bind_no_product), name, sizeof name, id, sizeof id) == 0,
	      "a bind with no PRODUCT asks for a switch");
	CHECK(ur_switch_event(EV(bind_bad_product), name, sizeof name, id, sizeof id) == 0,
	      "a vendor of five digits read as an id");
	CHECK(ur_switch_event(bind_cd, 20, name, sizeof name, id, sizeof id) == 0,
	      "a header cut short read as an event");
	CHECK(ur_switch_event(EV(bind_cd), name, 3, id, sizeof id) == 0,
	      "a name with no room written");
	CHECK(ur_switch_event(EV(bind_cd), name, sizeof name, id, 9) == 0,
	      "an id with no room written");
}

static void touch(const char *dir, const char *file)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, file);
	f = fopen(path, "w");
	if (!f) { perror(path); exit(1); }
	fputs("StandardEject=1\n", f);
	fclose(f);
}

static void gone(const char *dir, const char *file)
{
	char path[512];

	snprintf(path, sizeof path, "%s/%s", dir, file);
	unlink(path);
}

static void configs(void)
{
	char root[] = "/tmp/switch-check.XXXXXX", etc[512], share[512];
	const char *both[3], *none[] = { "/nonexistent/usb_modeswitch.d", NULL };

	if (!mkdtemp(root)) { perror("mkdtemp"); exit(1); }
	snprintf(etc, sizeof etc, "%s/etc", root);
	snprintf(share, sizeof share, "%s/share", root);
	mkdir(etc, 0755);
	mkdir(share, 0755);
	both[0] = etc; both[1] = share; both[2] = NULL;
	/* usb_modeswitch_data's own names, its CD-mode Realtek ones among them */
	touch(share, "0bda:1a2b");
	touch(share, "0bda:a192");
	touch(share, "05c6:1000:uMa=Option");
	touch(etc, "1234:5678");

	CHECK(ur_switch_config(both, "0bda:1a2b") == 1, "0bda:1a2b's config not found");
	CHECK(ur_switch_config(both, "05c6:1000") == 1, "a config with an attribute to match not found");
	CHECK(ur_switch_config(both, "1234:5678") == 1, "the override folder's config not found");
	CHECK(ur_switch_config(both, "0bda:c811") == 0, "the Wi-Fi device itself has a config");
	CHECK(ur_switch_config(both, "") == 0, "an empty id matched");
	CHECK(ur_switch_config(none, "0bda:1a2b") == 0, "a folder that is not there has a config");

	gone(etc, "1234:5678");
	gone(share, "0bda:1a2b");
	gone(share, "0bda:a192");
	gone(share, "05c6:1000:uMa=Option");
	rmdir(etc);
	rmdir(share);
	rmdir(root);
}

int main(void)
{
	events();
	configs();
	if (fails) {
		fprintf(stderr, "switch-check: %d failed\n", fails);
		return 1;
	}
	printf("switch-check: the CD drive's bind switched by name and id, its add, interfaces and "
	       "other events never; configs found plain, with an attribute and in the override folder\n");
	return 0;
}
