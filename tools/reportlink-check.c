/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-reportlink
 *
 * Report a Bug's link (src/reportlink.c): the Board's short address with the
 * facts About shows, each checked, and small enough that its QR code stays a
 * version 4 (33 squares) with a board and a restart code, 5 with a ticket:
 * squares large enough to scan off the Pixel 2's 2.4-inch screen. */
#include "../src/reportlink.h"
#include "../src/qr.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } } while (0)
#define BASE "https://zyperos.com/board"

static const char *link_of(report_facts f)
{
	static char out[512];
	if (report_link(BASE, &f, out, sizeof out) < 0) return "(did not fit)";
	return out;
}
static void same(report_facts f, const char *want, const char *what)
{
	const char *got = link_of(f);
	if (strcmp(got, want)) printf("  got:  %s\n  want: %s\n", got, want);
	CHECK(!strcmp(got, want), what);
}
static int modules(const char *text)
{
	static unsigned char m[QR_SIZE_MAX * QR_SIZE_MAX];
	return qr_encode(text, m);
}

int main(void)
{
	/* The restart code as lastboot writes it: no-break spaces around its parts */
	const char *code = "K1W\xc2\xa0\xc2\xb7\xc2\xa0" "0.6\xc2\xa0s";
	char word[64];

	same((report_facts){ "pixel2", "1.1.2-rc.3", NULL, code, NULL }, BASE "/r?h=pixel2&v=1.1.2-rc.3&r=K1W", "the Pixel 2: no board, the code's first word");
	same((report_facts){ "pixel2", "1.1.1", NULL, NULL, NULL }, BASE "/r?h=pixel2&v=1.1.1", "no restart code: no r=");
	same((report_facts){ "r36s", "1.1.2-rc.3", "v21", "K1W", NULL }, BASE "/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W", "the Installer's board id: b=");
	same((report_facts){ "r36s", "1.1.1", "panel:4v22", NULL, NULL }, BASE "/r?h=r36s&v=1.1.1&p=4v22", "an older card's panel: p=");
	same((report_facts){ "r36s", "1.1.1", "clone:v1p3a", NULL, NULL }, BASE "/r?h=r36s&v=1.1.1&c=v1p3a", "a clone board: c=");
	same((report_facts){ "brick", "1.1.1", NULL, "H1P", "k7q2m9xa2b" }, BASE "/r?h=brick&v=1.1.1&r=H1P&t=k7q2m9xa2b", "the logs' ticket: t=");
	same((report_facts){ "r36s", "1.1.1", "v21&x=1", NULL, NULL }, BASE "/r?h=r36s&v=1.1.1", "a board with other characters is left out");
	same((report_facts){ "r36s", "1.1 beta", "panel:", NULL, NULL }, BASE "/r?h=r36s", "a version with a space, an empty panel: left out");
	same((report_facts){ "pixel2", "1.1.1", "clone:a/b", "<x>", "../t" }, BASE "/r?h=pixel2&v=1.1.1", "nothing that could change the link");
	{
		char small[20];
		report_facts f = { "pixel2", "1.1.1", NULL, NULL, NULL };
		CHECK(report_link(BASE, &f, small, sizeof small) == -1, "a link too long for its room says so");
	}
	/* The code's size: the squares a phone must read off the screen */
	CHECK(modules(link_of((report_facts){ "r36s", "1.1.2-rc.3", "v21", "K1W", NULL })) <= 33, "a board and a restart code: 33 squares at most");
	CHECK(modules(link_of((report_facts){ "r36s", "1.1.2-rc.3", "panel:4v22", "K1W", NULL })) <= 33, "a panel and a restart code: 33 squares at most");
	CHECK(modules(link_of((report_facts){ "r36s", "1.1.2-rc.3", "v12-panel4", "K1W", "k7q2m9xa2b" })) <= 37, "with a logs ticket: 37 squares at most");

	report_board_from_cmdline("root=/dev/mmcblk0p2 zyperos.slot=a zyperos.board=panel:4v22 quiet", word, sizeof word);
	CHECK(!strcmp(word, "panel:4v22"), "the board's word of the kernel's line");
	report_board_from_cmdline("zyperos.board=v21", word, sizeof word);
	CHECK(!strcmp(word, "v21"), "the word at the line's start");
	report_board_from_cmdline("xzyperos.board=v21 zyperos.slot=a", word, sizeof word);
	CHECK(!strcmp(word, ""), "a word that only ends in it is not it");
	report_board_from_cmdline("zyperos.slot=a", word, sizeof word);
	CHECK(!strcmp(word, ""), "no word: empty");
	report_board_from_cmdline(NULL, word, sizeof word);
	CHECK(!strcmp(word, ""), "no line: empty");

	/* The Board's answer to logs sent: the ticket and its line end alone */
	CHECK(report_ticket("k7q2m9xa2b\n", word, sizeof word) && !strcmp(word, "k7q2m9xa2b"), "a ticket with its line end");
	CHECK(report_ticket("k7q2m9xa2b", word, sizeof word) && !strcmp(word, "k7q2m9xa2b"), "a ticket alone");
	CHECK(!report_ticket("k7q2m9xa2", word, sizeof word) && !word[0], "nine characters are not one");
	CHECK(!report_ticket("k7q2m9xa2bc\n", word, sizeof word), "eleven are not either");
	CHECK(!report_ticket("k7q2m9xa1b\n", word, sizeof word), "a 1 is not in its letters");
	CHECK(!report_ticket("K7Q2M9XA2B\n", word, sizeof word), "nor capitals");
	CHECK(!report_ticket("Logs can be 10 MB at most.\n", word, sizeof word), "a refusal's words are not one");
	CHECK(!report_ticket("k7q2m9xa2b <x>", word, sizeof word), "nothing after it but the line end");
	CHECK(!report_ticket(NULL, word, sizeof word), "no body, no ticket");

	if (failures) { printf("reportlink-check: %d failed\n", failures); return 1; }
	printf("reportlink-check: all held\n");
	return 0;
}
