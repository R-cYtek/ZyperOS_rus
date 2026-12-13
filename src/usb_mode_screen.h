/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_USB_MODE_SCREEN_H
#define ZYPEROS_USB_MODE_SCREEN_H

/* MENU > USB File Transfer's question with a computer on the cable (DESIGN.md
 * 11.18): Web Portal (the File Transfer page in the computer's browser) or
 * Flash Drive (the card as the computer's USB drive). The screen is
 * src/usb_mode_screen.c. */

#include <stdbool.h>

#include "app.h"
#include "menu.h"

/* Whether A on the row asks (usbport_drive_ask): a port that tells a
 * computer by itself, a computer on it, usbdrive in the image, File Transfer
 * not on behind the shelf. Otherwise the row opens File Transfer. */
bool usb_mode_offered(void);

/* The row asked for it: MENU closes, then the shelf asks (zyperos_menu_for) */
extern bool g_usb_mode_due;

/* Over the lit shelf: A opens the one under the cursor, B or MENU close it */
void usb_mode_ask(app *a);

/* Its rows (Web Portal, Flash Drive and the key hints) and the panel at row
 * `sel`, for the question and its host shot (--usb-mode N) */
int usb_mode_rows(menu_row rows[3]);
void usb_mode_draw(app *a, int sel);

/* Its answers, the rows' order */
enum { USB_MODE_PORTAL, USB_MODE_DRIVE };

/* One frame's keys on the question: Up and Down move `*sel`, round at the
 * ends; A answers with the row under the cursor (USB_MODE_PORTAL or
 * USB_MODE_DRIVE), -1 for no answer yet. B and MENU are the caller's: over
 * the shelf they close it, over File Transfer they close that. Also File
 * Transfer's way in over the cable on a port that is a host by default (the
 * R36S), where the question comes once the computer has the link
 * (usb_xfer_ask), and its words in the log are these same ones */
int usb_mode_keys(app *a, int *sel);
void usb_mode_said_asked(void);
void usb_mode_said(int choice);

#endif
