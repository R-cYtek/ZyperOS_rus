/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORTLINK_H
#define ZYPEROS_REPORTLINK_H

#include <stddef.h>

/* MENU > About > Report a Bug's link: the Board's short report address,
 * zyperos.com/board/r, with one-letter keys, so the QR code a phone reads
 * off a 2.4-inch screen has few, large squares (33 a side with a board and a
 * restart code, 37 with a logs ticket). The Board opens its bug form filled
 * in from it. Only what About already shows goes in: the handheld, the
 * version, the board, the Last Restart code; no name, no network. Plain C,
 * no SDL, so tools/reportlink-check.c holds it on the host. */

typedef struct {
	const char *handheld;  /* the profile's id: pixel2, r36s, brick... */
	const char *version;   /* ZYPEROS_VERSION */
	const char *board;     /* zyperos.board= from the kernel's line: the Installer's
	                          board id (v21), panel:ID or clone:ID; NULL for none */
	const char *restart;   /* lastboot's code ("K1W · 0.6 s"), or NULL */
	const char *ticket;    /* the Board's ticket for the logs sent, or NULL */
} report_facts;

/* `base` (https://zyperos.com/board) + "/r?h=..&v=..&b=..&r=..&t=.." into
 * `out`: the board as b=, p= or c=, the restart code's first word alone
 * (K1W). A value with anything but letters, digits, '.', '_' and '-' is left
 * out. Returns the length, or -1 when it does not fit in `n`. */
int report_link(const char *base, const report_facts *f, char *out, size_t n);

/* The word zyperos.board=VALUE of a kernel line into `out`, "" when none */
void report_board_from_cmdline(const char *line, char *out, size_t n);

#endif
