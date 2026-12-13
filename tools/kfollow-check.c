/* SPDX-License-Identifier: GPL-3.0-only */
/* The kernel's log followed into the start's log (src/kfollow.h), against a
 * stand-in for the kernel's ring and /dev/kmsg that does what devkmsg_read
 * does: one record a read, and EPIPE once when the reader's next line was
 * overwritten, the next read going on from the oldest still there.
 *
 * The ring holds what the Pixel 2's and the R36S's kernels hold: 32 KB of
 * text (CONFIG_LOG_BUF_SHIFT=14 with their four cores' share) in blocks of
 * an 8-byte id and the text, 8-byte aligned, and 1024 records at most (one
 * per 32 bytes, PRB_AVGBITS). Its lines are a tester's R36S-V22 start, as
 * its log has them: the built-in Wi-Fi chip on the OTG controller's bus,
 * rtl8xxxu without its firmware, then 425 lines from the USB controller in
 * 20 ms, then the port's next lines. That start's follow, cat into a shell
 * loop that forked twice a line, ended at that burst, and its log had no
 * kernel line for the rest of the session. The burst is 34,000 bytes in
 * the ring (80 a line), more than its 32 KB: a reader that reads as it
 * comes keeps all of it, one asleep through its 20 ms cannot, and is told
 * how many went. */
#include "../src/kfollow.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("  FAIL %s\n", what); fails++; } \
                            else printf("  ok   %s\n", what); } while (0)

/* ---- the stand-in ring and /dev/kmsg ---- */

#define RING_TEXT  32768u
#define RING_DESCS (RING_TEXT >> 5)
#define MAXREC     4096

typedef struct { unsigned prio; unsigned long long seq, usec; char text[200]; char dict[64]; } rec;

typedef struct {
	rec r[MAXREC];
	unsigned long long first, next;   /* the oldest record kept, the next one's number */
	unsigned long long reader;        /* the reader's next */
	int fail_errno;                   /* a read error to give once, 0 none */
	/* what happens while the reader waits: the batches still to write */
	void (*more)(void);
	int batch;
} ring;

static ring R;

#define NYET "dwc2 ff300000.usb: NYET/NAK/ACK/other in non-error case, 0x00000002"
#define BURST 425
/* the burst's lines written each time the reader waits: 21 (a millisecond's)
 * for a reader that runs as they come, BURST for one asleep through it */
static int burst_step = 21, burst_done;

static unsigned blk(const rec *x)
{
	return (unsigned)((8 + strlen(x->text) + 7) & ~7u);
}

static unsigned long long used_text(void)
{
	unsigned long long s, t = 0;

	for (s = R.first; s < R.next; s++) t += blk(&R.r[s % MAXREC]);
	return t;
}

/* printk: the new record in, the oldest out until it fits */
static void kwrite(unsigned prio, unsigned long long usec, const char *text, const char *dict)
{
	rec *x = &R.r[R.next % MAXREC];

	x->prio = prio;
	x->seq = R.next;
	x->usec = usec;
	snprintf(x->text, sizeof x->text, "%s", text);
	snprintf(x->dict, sizeof x->dict, "%s", dict ? dict : "");
	R.next++;
	while (R.next - R.first > RING_DESCS || used_text() > RING_TEXT) R.first++;
}

static long kmsg_read(void *ctx, char *buf, size_t n)
{
	const rec *x;
	int k;

	(void)ctx;
	if (R.fail_errno) {
		errno = R.fail_errno;
		R.fail_errno = 0;
		return -1;
	}
	if (R.reader < R.first) {
		R.reader = R.first;
		errno = EPIPE;
		return -1;
	}
	if (R.reader == R.next) {
		/* the reader would wait: time goes on, or the session ends */
		if (!R.more) return 0;
		R.more();
		return kmsg_read(ctx, buf, n);
	}
	x = &R.r[R.reader % MAXREC];
	k = snprintf(buf, n, "%u,%llu,%llu,-;%s\n%s%s%s", x->prio, x->seq, x->usec, x->text,
	             x->dict[0] ? " " : "", x->dict, x->dict[0] ? "\n" : "");
	if (k < 0 || (size_t)k >= n) { errno = EINVAL; return -1; }
	R.reader++;
	return k;
}

static void reset(void)
{
	memset(&R, 0, sizeof R);
	burst_done = 0;
}

/* ---- the start ---- */


static void start_lines(void)
{
	int i;

	kwrite(6, 0, "Booting Linux on physical CPU 0x0000000000 [0x410fd034]", NULL);
	for (i = 0; i < 60; i++) {
		char t[120];

		snprintf(t, sizeof t, "a line of the kernel's start, %d of 60", i + 1);
		kwrite(6, 1000 + (unsigned long long)i * 9000, t, NULL);
	}
	kwrite(6, 459884, "dwc2 ff300000.usb: new USB bus registered, assigned bus number 1", "SUBSYSTEM=platform");
	kwrite(6, 600000, "mmc0: new UHS-I speed SDR104 SDHC card at address 59b4", NULL);
	kwrite(6, 761234, "VFS: Mounted root (squashfs filesystem) readonly on device 179:2.", "SUBSYSTEM=block");
	kwrite(7, 800000, "dwc2 ff300000.usb: a debug line", "SUBSYSTEM=platform");
	kwrite(12, 866000, "splash: started", NULL);
	kwrite(12, 1003456, "splash: panel lit at 1.003 s, the mode-set took 9 ms", NULL);
	kwrite(12, 1500000, "zyboot: stage=launcher", NULL);
	kwrite(13, 2103000, "zyperos: first frame at 2.103 s", NULL);
}

/* The batches the stand-in kernel writes while the follow waits */
static void session(void)
{
	int i;

	switch (R.batch++) {
	case 0:
		/* the Wi-Fi chip on the port's bus after File Transfer let it go */
		kwrite(12, 88924083, "usbrole: host: a host for good, nothing holding the port", NULL);
		kwrite(6, 89249387, "usb 1-1: new high-speed USB device number 6 using dwc2", "SUBSYSTEM=usb");
		kwrite(6, 89437411, "usb 1-1: New USB device found, idVendor=0bda, idProduct=b720, bcdDevice= 2.00",
		       "SUBSYSTEM=usb");
		kwrite(6, 89537635, "usb 1-1: This Realtek USB WiFi dongle (0x0bda:0xb720) is untested!", "SUBSYSTEM=usb");
		kwrite(3, 89538000, "usb 1-1: Fatal - failed to load firmware", "SUBSYSTEM=usb");
		/* lines the R36S's follow kept out: a Wi-Fi driver's that names no
		 * USB, a card's, an error */
		kwrite(3, 89540000, "rtw_8821cu 1-1:1.0: failed to get tx report from firmware", "SUBSYSTEM=usb");
		kwrite(6, 89541000, "RTW: rtw_ndev_init(wlan0) if1 mac_addr=00:00:00:00:00:00", NULL);
		kwrite(3, 89542000, "mmc1: error -110 whilst initialising SDIO card", NULL);
		break;
	default:
		/* the controller's burst, 47 us a line */
		if (burst_done < BURST) {
			for (i = 0; i < burst_step && burst_done < BURST; i++, burst_done++)
				kwrite(6, 89565101 + (unsigned long long)burst_done * 47, NYET, "SUBSYSTEM=platform");
			break;
		}
		kwrite(6, 150000000, "usb 1-1: USB disconnect, device number 6", "SUBSYSTEM=usb");
		kwrite(12, 150010000, "usbrole: device: the launcher holds the port for a computer", NULL);
		R.more = NULL;
		break;
	}
}

static char *run(int *status)
{
	static char out[1 << 20];
	FILE *f = fmemopen(out, sizeof out, "w");

	*status = kfollow_run(kmsg_read, NULL, f);
	fclose(f);
	return out;
}

static int count(const char *hay, const char *needle)
{
	int n = 0;

	for (const char *p = hay; (p = strstr(p, needle)); p += strlen(needle)) n++;
	return n;
}

int main(void)
{
	int st;
	char *out;

	printf("kfollow: a start, then the burst that ended the R36S's follow, read as it comes (32 KB ring):\n");
	reset();
	start_lines();
	R.more = session;
	out = run(&st);
	CHECK(st == 0, "the follow went on to the session's end");
	CHECK(strstr(out, "kernel: [    0.761234] VFS: Mounted root (squashfs filesystem) readonly on device 179:2.\n"
	                  "kernel: [    0.866000] splash: started\n"
	                  "kernel: [    1.003456] splash: panel lit at 1.003 s, the mode-set took 9 ms\n"
	                  "kernel: [    1.500000] zyboot: stage=launcher\n"
	                  "kernel: [    2.103000] zyperos: first frame at 2.103 s\n") != NULL,
	      "the start's lines with their times: root, splash, panel lit, steps, first frame");
	CHECK(!strstr(out, "a debug line"), "the kernel's debug lines left out");
	CHECK(strstr(out, "kernel: [   89.538000] usb 1-1: Fatal - failed to load firmware\n") != NULL,
	      "the Wi-Fi chip's driver on the port's bus");
	CHECK(strstr(out, "rtw_8821cu 1-1:1.0: failed to get tx report") && strstr(out, "RTW: rtw_ndev_init"),
	      "a Wi-Fi driver's lines that name no USB (rtw88, Realtek's own)");
	CHECK(strstr(out, "mmc0: new UHS-I") && strstr(out, "mmc1: error -110"), "the cards' lines");
	CHECK(count(out, NYET) == BURST, "all 425 of the burst's lines");
	CHECK(!strstr(out, "lines lost"), "and nothing said lost");
	CHECK(strstr(out, "kernel: [  150.000000] usb 1-1: USB disconnect, device number 6\n") &&
	      strstr(out, "usbrole: device: the launcher holds the port"),
	      "the lines after the burst: the follow did not end there");

	printf("kfollow: the same burst, the reader asleep through its 20 ms:\n");
	reset();
	burst_step = BURST;
	start_lines();
	R.more = session;
	out = run(&st);
	{
		char want[160];
		int had = count(out, NYET);

		snprintf(want, sizeof want, "kernel log: %d lines lost: the kernel's ring went round before they were read\n",
		         BURST - had);
		printf("  (%d of its %d lines kept, %d said lost)\n", had, BURST, BURST - had);
		CHECK(had > 0 && had < BURST, "as many of its lines as the ring held");
		CHECK(strstr(out, want) != NULL, "and the ones that went said once, as many as went");
		CHECK(count(out, "lines lost") == 1, "one line for the loss");
		CHECK(strstr(out, "usb 1-1: USB disconnect, device number 6\n") != NULL, "and the follow read on after it");
		CHECK(st == 0, "to the session's end");
	}
	burst_step = 21;

	printf("kfollow: a follow that starts after the ring went round:\n");
	reset();
	for (int i = 0; i < 1500; i++) kwrite(6, (unsigned long long)i * 1000, "a line of a long start", NULL);
	out = run(&st);
	{
		char want[160];

		snprintf(want, sizeof want, "kernel log: its first %llu lines were gone before it was followed\n", R.first);
		CHECK(R.first > 0 && strstr(out, want) == out + strlen("kernel: [") + 14,
		      "says how many lines were gone before it began, first");
	}

	printf("kfollow: a read interrupted, a read that fails, a record twice:\n");
	reset();
	start_lines();
	R.fail_errno = EINTR;
	out = run(&st);
	CHECK(st == 0 && strstr(out, "zyperos: first frame"), "EINTR read past");
	reset();
	start_lines();
	R.fail_errno = EIO;
	out = run(&st);
	CHECK(st == 1 && strstr(out, "kernel: kernel log: the follow ended: "), "another error ends it, and says so");
	{
		kfollow k = { 0 };
		char line[256];
		const char *r1 = "6,5,1000,-;one\n", *r0 = "6,4,900,-;none\n";

		k.next = 5;
		k.started = true;
		CHECK(kfollow_record(&k, r1, strlen(r1), line, sizeof line) && !strcmp(line, "kernel: [    0.001000] one\n"),
		      "a record as one line");
		CHECK(kfollow_record(&k, r1, strlen(r1), line, sizeof line) == 0, "the same record again: not twice");
		CHECK(kfollow_record(&k, r0, strlen(r0), line, sizeof line) == 0, "an older one: not either");
		CHECK(kfollow_record(&k, "junk", 4, line, sizeof line) == 0, "not a record: nothing");
		CHECK(kfollow_keep(12) && kfollow_keep(15) && kfollow_keep(3) && !kfollow_keep(7),
		      "the rule: a program's lines all, the kernel's all but debug");
	}

	if (fails) {
		printf("kfollow-check: %d failed\n", fails);
		return 1;
	}
	printf("kfollow-check: all passed\n");
	return 0;
}
