/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's word that a version started (src/sysupdate.c,
 * su_trial_word), for tools/trialword-check.sh.
 *
 *   trialword ROOT SYSTEM-FILE CMDLINE-FILE   says "off" or "stays" */
#include <stdio.h>

#include "../src/sysupdate.h"

int main(int argc, char **argv)
{
	char cmd[1024] = "";
	FILE *f;

	if (argc != 4) return 64;
	if ((f = fopen(argv[3], "r"))) {
		if (!fgets(cmd, sizeof cmd, f)) cmd[0] = 0;
		fclose(f);
	}
	puts(su_trial_word(argv[1], argv[2], cmd) ? "off" : "stays");
	return 0;
}
