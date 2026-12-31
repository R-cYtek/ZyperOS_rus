/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-zyrun's first half: an app's box's parts that need no Linux
 * (src/zyrun.h). Its command line, good and bad: the folders named from /,
 * a card folder's NAME one plain name, the program under /app and nowhere
 * else, each option once. And its system call filter, the bytes the handheld
 * installs, run here as the kernel runs them, by a classic BPF interpreter of
 * this file's own, on a call's number, architecture and arguments: each call
 * an app never makes answered EPERM (this file's own table of them, by name
 * and aarch64 number, so a call taken off the filter's list fails here); a
 * signal let through to the app's own process id alone, and tkill never;
 * limits and the scheduler for its own process alone, by its id or by 0;
 * clone refused with any namespace flag and let through with a thread's or
 * a fork's, clone3 answered ENOSYS; sendfile, splice, tee, vmsplice and
 * copy_file_range answered ENOSYS; the fcntl and ioctl commands that give a
 * file an owner to signal or type into a terminal refused, and the sound
 * card's mixer's (a control set, locked, made or taken away), every other
 * let through; every ioctl of the pad's that has the write direction
 * refused, whatever its number and size (a grab, an effect for its motor,
 * another key, an axis's range, the repeat, a number no kernel has yet),
 * but the three that are the caller's own file's, and every ioctl that
 * reads the pad let through; a socket never, or with the internet permission the two
 * internet families alone; every ioctl of the frame buffer's type refused,
 * whatever its number, direction and size (another mode, a pan, the screen
 * off, a number no kernel has yet), but the one that reads the mode; an
 * ordinary call let through; another architecture's call ending the
 * process, and on a kernel before Linux 4.14 the thread that made it, in a
 * filter that is the same but for that one answer. And the probe's words
 * (zyrun --probe): the option alone and nothing beside it, a line and a
 * status of its own for each thing a system can lack, and squashfs found in
 * the kernel's list of filesystems as a whole name. And a card as the box has it: each
 * name at its top hidden, kept read only, a games root or the app's to
 * write, in any case of its letters. */
#include "zyrun.h"
#include "cardown.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* ---- The command line ---- */

static enum zyrun_bad parse(struct zyrun_plan *plan, const char **at, const char *const *words)
{
	char *argv[64];
	int argc = 0;

	argv[argc++] = "zyrun";
	while (*words && argc < 63) argv[argc++] = (char *)*words++;
	argv[argc] = NULL;
	return zyrun_parse(argc, argv, plan, at);
}

#define LINE(...) ((const char *const[]){ __VA_ARGS__, NULL })

static void bad_line(enum zyrun_bad want, const char *word, const char *what, const char *const *words)
{
	struct zyrun_plan plan;
	const char *at;
	enum zyrun_bad got = parse(&plan, &at, words);
	int ok = got == want && ((!word && !at) || (word && at && strcmp(word, at) == 0));

	check(ok, what);
	if (!ok) printf("       got \"%s\" at %s\n", zyrun_bad_text(got), at ? at : "no word");
}

static void command_lines(void)
{
	struct zyrun_plan p;
	const char *at;
	char many[ZYRUN_FOLDERS + 1][8];
	const char *words[3 * (ZYRUN_FOLDERS + 1) + 8];
	int i, n = 0;

	printf("the command line\n");
	check(parse(&p, &at, LINE("--app", "/mnt/SDCARD/Apps/snake", "--data", "/mnt/SDCARD/Apps/.data/snake",
	                          "--", "/app/snake")) == ZYRUN_OK &&
	      !p.net && p.folders == 0 && strcmp(p.app, "/mnt/SDCARD/Apps/snake") == 0 &&
	      strcmp(p.data, "/mnt/SDCARD/Apps/.data/snake") == 0 &&
	      strcmp(p.cmd[0], "/app/snake") == 0 && p.cmd[1] == NULL,
	      "the shortest: the pack, the app's folder, the program; no internet, no card folder");
	check(parse(&p, &at, LINE("--folder", "/mnt/SDCARD/Music", "Music", "--data", "/d", "--net",
	                          "--folder", "/mnt/SDCARD2/My Pictures", "My Pictures", "--app", "/a",
	                          "--", "/app/bin/player", "--app", "/elsewhere", "--", "-v")) == ZYRUN_OK &&
	      p.net && p.folders == 2 && strcmp(p.app, "/a") == 0 && strcmp(p.data, "/d") == 0 &&
	      strcmp(p.folder[0].src, "/mnt/SDCARD/Music") == 0 && strcmp(p.folder[0].name, "Music") == 0 &&
	      strcmp(p.folder[1].src, "/mnt/SDCARD2/My Pictures") == 0 &&
	      strcmp(p.folder[1].name, "My Pictures") == 0 &&
	      strcmp(p.cmd[0], "/app/bin/player") == 0 && strcmp(p.cmd[1], "--app") == 0 &&
	      strcmp(p.cmd[2], "/elsewhere") == 0 && strcmp(p.cmd[3], "--") == 0 &&
	      strcmp(p.cmd[4], "-v") == 0 && p.cmd[5] == NULL,
	      "the options in any order, two card folders, and after -- every word the program's own");

	check(parse(&p, &at, LINE("--cache", "/c/Apps/files/cache", "--cards", "/run/zyperos/cards.77", "--eq",
	                          "/run/zyperos/eq", "/tmp/zyperos_port_eq.conf",
	                          "/tmp/zyperos_port_eq.hook", "--app", "/a", "--data", "/d", "--", "/app/files")) ==
	      ZYRUN_OK && !p.net && strcmp(p.cache, "/c/Apps/files/cache") == 0 &&
	      strcmp(p.cards, "/run/zyperos/cards.77") == 0 &&
	      strcmp(p.eq[0], "/run/zyperos/eq") == 0 && strcmp(p.eq[1], "/tmp/zyperos_port_eq.conf") == 0 &&
	      strcmp(p.eq[2], "/tmp/zyperos_port_eq.hook") == 0 && p.folders == 0,
	      "a cache, the cards' stage and the equalizer's three files");
	check(parse(&p, &at, LINE("--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK &&
	      !p.cache && !p.cards && !p.keys && !p.eq[0] && !p.eq[1] && !p.eq[2],
	      "and none of them where none is given");
	check(parse(&p, &at, LINE("--cache", "/c", "--keys", "/run/zyperos/start.keys", "--app", "/a", "--data", "/d",
	                          "--", "/app/x")) == ZYRUN_OK && strcmp(p.keys, "/run/zyperos/start.keys") == 0,
	      "--keys: a script for the buttons, with a cache for its pictures");
	check(strcmp(ZYRUN_KEYS, "/run/zyperos/keys") == 0 && strcmp(ZYRUN_SHOTS, "/cache/shots") == 0,
	      "the script in the box, and where its pictures go");
	bad_line(ZYRUN_BAD_KEYS, "/k", "a script and no cache", LINE("--keys", "/k", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--keys", "--keys twice",
	         LINE("--cache", "/c", "--keys", "/k", "--keys", "/k", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "start.keys", "a script not named from /",
	         LINE("--cache", "/c", "--keys", "start.keys", "--app", "/a", "--data", "/d", "--", "/app/x"));
	check(parse(&p, &at, LINE("--lights", "/run/zyperos/app_lights", "--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK &&
	      strcmp(p.lights, "/run/zyperos/app_lights") == 0 && !p.rumble && strcmp(ZYRUN_LIGHTS, "/run/zyperos/lights/ask") == 0,
	      "--lights: the folder with the LEDs' pipe, and the pipe's place in the box");
	bad_line(ZYRUN_BAD_TWICE, "--lights", "--lights twice",
	         LINE("--lights", "/l", "--lights", "/l", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "lights", "a folder for the LEDs' pipe not named from /",
	         LINE("--lights", "lights", "--app", "/a", "--data", "/d", "--", "/app/x"));
	check(parse(&p, &at, LINE("--net", "--ca", "/mnt/SDCARD/ZyperOS/cacert.pem", "--app", "/a", "--data", "/d",
	                          "--", "/app/x")) == ZYRUN_OK && p.net && strcmp(p.ca, "/mnt/SDCARD/ZyperOS/cacert.pem") == 0 &&
	      strcmp(ZYRUN_CA, "/etc/zyperos-ca.pem") == 0,
	      "--ca: the system's certificates file, with the internet, at one place in the box");
	check(parse(&p, &at, LINE("--net", "--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK && !p.ca,
	      "and none where none is given");
	bad_line(ZYRUN_BAD_CA, "/c.pem", "a certificates file and no internet", LINE("--ca", "/c.pem", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--ca", "--ca twice",
	         LINE("--net", "--ca", "/c.pem", "--ca", "/c.pem", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "cacert.pem", "a certificates file not named from /",
	         LINE("--net", "--ca", "cacert.pem", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_OPTION, "--card", "--card, which the box took before a card was on a stage: a card comes by a stage alone",
	         LINE("--card", "/mnt/SDCARD", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_OPTION, "--card2", "and --card2",
	         LINE("--card2", "/s", "--app", "/a", "--data", "/d", "--", "/app/x"));
	check(strcmp(ZYRUN_CARD, "/media/Card") == 0 && strcmp(ZYRUN_CARD2, "/media/Card 2") == 0 &&
	      strcmp(ZYRUN_STAGE, "/media/.cards") == 0 && strcmp(ZYRUN_CARD_LINK, ".cards/1") == 0 &&
	      strcmp(ZYRUN_CARD2_LINK, ".cards/2") == 0 && strcmp(ZYRUN_ASK, "/media/.cards/ask") == 0 &&
	      strcmp(ZYRUN_SAID, "/media/.cards/said") == 0,
	      "the two cards in the box, links into the stage, and the stage's two pipes");
	check(parse(&p, &at, LINE("--rumble", "/run/zyperos/app_rumble", "--app", "/a", "--data", "/d", "--",
	                          "/app/x")) == ZYRUN_OK && strcmp(p.rumble, "/run/zyperos/app_rumble") == 0 &&
	      parse(&p, &at, LINE("--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK && !p.rumble,
	      "--rumble: the folder with the app's pipe to portkeys; none where it is not given");
	check(parse(&p, &at, LINE("--rumble", "/run/zyperos/app_rumble", "--app", "/a", "--data", "/d", "--",
	                          "/app/x")) == ZYRUN_OK && !p.motor &&
	      parse(&p, &at, LINE("--rumble", "/run/zyperos/app_rumble", "--motor", "--app", "/a", "--data", "/d", "--",
	                          "/app/x")) == ZYRUN_OK && p.motor && p.rumble,
	      "the pipe says nothing of the motor: --motor is the word for an app that was allowed it, and without it there is none");
	bad_line(ZYRUN_BAD_MOTOR, NULL, "--motor with no pipe to ask the motor by", LINE("--motor", "--app", "/a", "--data", "/d", "--", "/app/x"));
	check(ZYRUN_PAUSED_MARK == 0x5b && ZYRUN_PAUSED_MARK != ZYRUN_RUMBLE_MARK && strcmp(ZYRUN_MOTOR_WORD, "motor") == 0 &&
	      strcmp(ZYRUN_MOTOR_FILE, "motor") == 0,
	      "the second word on that pipe, \"the pause is taken\", has a mark of its own; and the file that says an app was allowed the motor, with its one word");
	check(strcmp(ZYRUN_RUMBLE, "/run/zyperos/rumble/ask") == 0 && ZYRUN_RUMBLE_RECORD == 4 &&
	      ZYRUN_RUMBLE_MARK == 0x5a && ZYRUN_RUMBLE_MS_MOST == 5000,
	      "the pipe in the box and a wish's record: 4 bytes, the mark, 5 s at the most");
	bad_line(ZYRUN_BAD_TWICE, "--rumble", "--rumble twice",
	         LINE("--rumble", "/r", "--rumble", "/r", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "rumble", "the motor's folder not named from /",
	         LINE("--rumble", "rumble", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_VALUE, "--rumble", "--rumble as the last word", LINE("--app", "/a", "--data", "/d", "--rumble"));
	check(parse(&p, &at, LINE("--cards", "/run/zyperos/cards.77", "--send", "--app", "/a", "--data", "/d", "--",
	                          "/app/x")) == ZYRUN_OK && p.send && p.cards &&
	      parse(&p, &at, LINE("--cards", "/run/zyperos/cards.77", "--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK &&
	      !p.send,
	      "--send: the system takes a send to another handheld from this app; not without the word");
	bad_line(ZYRUN_BAD_SEND, NULL, "--send with no pipes to ask a send on", LINE("--send", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--cards", "--cards twice",
	         LINE("--cards", "/c", "--cards", "/c", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--cache", "--cache twice",
	         LINE("--cache", "/c", "--cache", "/e", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--eq", "--eq twice",
	         LINE("--eq", "/s", "/c", "/h", "--eq", "/s", "/c", "/h", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_VALUE, "--eq", "--eq with two files where it takes three",
	         LINE("--app", "/a", "--data", "/d", "--eq", "/s", "/c"));
	bad_line(ZYRUN_BAD_VALUE, "--cards", "--cards as the last word", LINE("--app", "/a", "--data", "/d", "--cards"));
	bad_line(ZYRUN_BAD_PATH, "stage", "a stage not named from /",
	         LINE("--cards", "stage", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "eq.conf", "one of the equalizer's files not named from /",
	         LINE("--eq", "/s", "eq.conf", "/h", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, "Card", "a card folder under the box's name for the card",
	         LINE("--folder", "/m", "Card", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, "Card 2", "or for the second card",
	         LINE("--folder", "/m", "Card 2", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, ".cards", "or for their stage",
	         LINE("--folder", "/m", ".cards", "--app", "/a", "--data", "/d", "--", "/app/x"));

	bad_line(ZYRUN_BAD_NO_APP, NULL, "no word at all",
	         (const char *const[]){ NULL });
	bad_line(ZYRUN_BAD_NO_APP, NULL, "no --app", LINE("--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NO_DATA, NULL, "no --data", LINE("--app", "/a", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NO_PROGRAM, NULL, "no --", LINE("--app", "/a", "--data", "/d"));
	bad_line(ZYRUN_BAD_NO_PROGRAM, NULL, "nothing after --", LINE("--app", "/a", "--data", "/d", "--"));
	bad_line(ZYRUN_BAD_OPTION, "--sys", "an option it does not know",
	         LINE("--sys", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_OPTION, "/app/x", "the program with no -- before it",
	         LINE("--app", "/a", "--data", "/d", "/app/x"));
	bad_line(ZYRUN_BAD_VALUE, "--data", "--data as the last word", LINE("--app", "/a", "--data"));
	bad_line(ZYRUN_BAD_VALUE, "--folder", "--folder with its NAME missing",
	         LINE("--app", "/a", "--data", "/d", "--folder", "/m"));
	bad_line(ZYRUN_BAD_TWICE, "--app", "--app twice",
	         LINE("--app", "/a", "--app", "/b", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "--data", "--data twice",
	         LINE("--app", "/a", "--data", "/d", "--data", "/e", "--", "/app/x"));
	bad_line(ZYRUN_BAD_TWICE, "Music", "two card folders with one NAME",
	         LINE("--folder", "/m", "Music", "--folder", "/n", "Music", "--app", "/a", "--data", "/d",
	              "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "Apps/snake", "a pack not named from /",
	         LINE("--app", "Apps/snake", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "", "an empty folder for the app's own",
	         LINE("--app", "/a", "--data", "", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "--data", "--app with its folder left out takes the next word, which is none",
	         LINE("--app", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PATH, "../Roms", "a card folder not named from /",
	         LINE("--folder", "../Roms", "Roms", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, "a/b", "a NAME with a / in it",
	         LINE("--folder", "/m", "a/b", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, "..", "a NAME that is ..",
	         LINE("--folder", "/m", "..", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, ".", "a NAME that is .",
	         LINE("--folder", "/m", ".", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_NAME, "", "an empty NAME",
	         LINE("--folder", "/m", "", "--app", "/a", "--data", "/d", "--", "/app/x"));
	bad_line(ZYRUN_BAD_PROGRAM, "/usr/bin/sh", "a program of the system's",
	         LINE("--app", "/a", "--data", "/d", "--", "/usr/bin/sh"));
	bad_line(ZYRUN_BAD_PROGRAM, "snake", "a program not named from /app",
	         LINE("--app", "/a", "--data", "/d", "--", "snake"));
	bad_line(ZYRUN_BAD_PROGRAM, "/app/../bin/sh", "a program that leaves /app by ..",
	         LINE("--app", "/a", "--data", "/d", "--", "/app/../bin/sh"));
	bad_line(ZYRUN_BAD_PROGRAM, "/app/bin/../../data/x", "and by .. further in",
	         LINE("--app", "/a", "--data", "/d", "--", "/app/bin/../../data/x"));

	check(zyrun_program_ok("/app/snake") && zyrun_program_ok("/app/bin/snake.bin") &&
	      zyrun_program_ok("/app/..snake") && zyrun_program_ok("/app/a..b/c.."),
	      "a program under /app, in a folder of it, with dots in a name");
	check(!zyrun_program_ok("/app") && !zyrun_program_ok("/app/") && !zyrun_program_ok("/app/bin/") &&
	      !zyrun_program_ok("/application/x") && !zyrun_program_ok("/data/x") &&
	      !zyrun_program_ok("/app/..") && !zyrun_program_ok("/app/a/..") && !zyrun_program_ok(""),
	      "not /app itself, a folder, a name that only starts like it, /data, or a path ending in ..");
	check(zyrun_name_ok("Music") && zyrun_name_ok("My Pictures") && zyrun_name_ok(".hidden") &&
	      zyrun_name_ok("...") && zyrun_name_ok("card") && zyrun_name_ok("Card 3") && !zyrun_name_ok(NULL),
	      "a NAME: a word, one with a space, one that starts with a dot; another case of the box's own is a name");

	check(parse(&p, &at, LINE("--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK && !p.fb &&
	      parse(&p, &at, LINE("--fb", "--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_OK && p.fb &&
	      parse(&p, &at, LINE("--app", "/a", "--data", "/d", "--", "/app/x", "--fb")) == ZYRUN_OK && !p.fb,
	      "--fb: the frame buffer's node asked for; without it none, and after -- it is the program's word");

	/* One more card folder than an app can have */
	words[n++] = "--app";
	words[n++] = "/a";
	words[n++] = "--data";
	words[n++] = "/d";
	for (i = 0; i <= ZYRUN_FOLDERS; i++) {
		snprintf(many[i], sizeof many[i], "f%d", i);
		words[n++] = "--folder";
		words[n++] = "/m";
		words[n++] = many[i];
	}
	words[n++] = "--";
	words[n++] = "/app/x";
	words[n] = NULL;
	bad_line(ZYRUN_BAD_MANY, many[ZYRUN_FOLDERS], "one card folder more than an app can have", words);
	words[n - 5] = "--";
	words[n - 4] = "/app/x";
	words[n - 3] = NULL;
	check(parse(&p, &at, words) == ZYRUN_OK && p.folders == ZYRUN_FOLDERS, "and as many as it can have");
}

/* ---- /proc in the box ---- */

/* A kernel, played: what each step answers, and the steps as they came */
struct kernel {
	int own;           /* the mount with the options: 0 or an errno */
	int plain;         /* the mount with none */
	bool sys;          /* `sys` is in what was mounted */
	bool hidden;       /* the system hid its other processes at boot */
	int ro;            /* the remount */
	bool is_ro;        /* what the mount says after it */
	char did[128];
};
static void did(struct kernel *k, const char *step)
{
	snprintf(k->did + strlen(k->did), sizeof k->did - strlen(k->did), "%s%s", k->did[0] ? " " : "", step);
}
static int k_mount(void *c, const char *options)
{
	struct kernel *k = c;

	did(k, options ? "mount-own" : "mount-plain");
	if (options && strcmp(options, ZYRUN_PROC_OWN) != 0) did(k, "WRONG-OPTIONS");
	return options ? k->own : k->plain;
}
static bool k_whole(void *c)
{
	did(c, "sys?");
	return ((struct kernel *)c)->sys;
}
static int k_ro(void *c)
{
	did(c, "read-only");
	return ((struct kernel *)c)->ro;
}
static bool k_is_ro(void *c)
{
	did(c, "read-only?");
	return ((struct kernel *)c)->is_ro;
}
static bool k_hides(void *c)
{
	did(c, "hidden?");
	return ((struct kernel *)c)->hidden;
}
static void proc_case(struct kernel k, enum zyrun_proc want, int want_err, const char *steps, const char *what)
{
	static const struct zyrun_proc_ops OPS = { k_mount, k_whole, k_hides, k_ro, k_is_ro };
	int err = -1;
	enum zyrun_proc got;

	k.did[0] = '\0';
	got = zyrun_proc_mount(&OPS, &k, &err);
	if (got != want || err != want_err || strcmp(k.did, steps) != 0)
		printf("       got %d, errno %d, steps \"%s\"; wanted %d, %d, \"%s\"\n", (int)got, err, k.did, (int)want,
		       want_err, steps);
	check(got == want && err == want_err && strcmp(k.did, steps) == 0, what);
}
/* Linux 4.9 uses one procfs superblock per PID namespace. Even after
 * unshare(CLONE_NEWNS), mounting it again on its own root fails with
 * EBUSY (fs/namespace.c, do_add_mount). Model both calls at the probe's
 * actual target. The system mounted /proc with the required options. */
static int proc49_mount(void *at, const char *options)
{
	if (options) return EINVAL;
	return !strcmp(at, "/proc") ? EBUSY : 0;
}
static bool proc49_yes(void *at) { (void)at; return true; }
static int proc49_ro(void *at) { (void)at; return 0; }

static void proc_in_the_box(void)
{
	static const struct zyrun_proc_ops old = { proc49_mount, proc49_yes, proc49_yes, proc49_ro, proc49_yes };
	int err;
	static const enum zyrun_proc ALL[] = { ZYRUN_PROC_ITS_OWN, ZYRUN_PROC_WHOLE, ZYRUN_PROC_NO_MOUNT,
		                               ZYRUN_PROC_WRITABLE, ZYRUN_PROC_SHOWS };
	const char *const closed = "mount-own sys? hidden? read-only read-only?";
	char group[64];
	size_t i, j;
	int ok = 1;

	printf("/proc in the box\n");
	check(zyrun_proc_probe(&old, &err) == ZYRUN_PROC_WHOLE && !err,
	      "Linux 4.9: the probe can mount the same procfs without covering its own root");
	proc_case((struct kernel){ .own = 0, .sys = false }, ZYRUN_PROC_ITS_OWN, 0, "mount-own sys?",
	          "Linux 5.8 on: the mount takes its options, no sys is in it: the app's own processes, nothing more to do");
	proc_case((struct kernel){ .own = EINVAL, .plain = 0, .sys = true, .hidden = true, .is_ro = true }, ZYRUN_PROC_WHOLE,
	          0, "mount-own mount-plain sys? hidden? read-only read-only?",
	          "a kernel that refuses the options (EINVAL, the Brick's 4.9): the whole one, the others hidden by the "
	          "system, then read only, each asked of the mount");
	proc_case((struct kernel){ .own = 0, .sys = true, .hidden = true, .is_ro = true }, ZYRUN_PROC_WHOLE, 0, closed,
	          "a kernel that takes the mount and reads no option (the mount succeeds, sys is there): closed the same, "
	          "by what was mounted and not by the mount's answer");
	proc_case((struct kernel){ .own = 0, .sys = true, .hidden = true, .ro = EPERM }, ZYRUN_PROC_WRITABLE, EPERM,
	          "mount-own sys? hidden? read-only", "the whole one that is not made read only: no box, with the kernel's reason");
	proc_case((struct kernel){ .own = 0, .sys = true, .hidden = true, .ro = 0, .is_ro = false }, ZYRUN_PROC_WRITABLE, 0,
	          closed, "a remount that says yes and leaves it writable: no box, by the mount's own flag");
	proc_case((struct kernel){ .own = EINVAL, .sys = true, .hidden = false }, ZYRUN_PROC_SHOWS, 0,
	          "mount-own mount-plain sys? hidden?",
	          "the whole one on a system that did not hide its other processes at boot: no box, and nothing is "
	          "set or remounted for it here");
	proc_case((struct kernel){ .own = EPERM }, ZYRUN_PROC_NO_MOUNT, EPERM, "mount-own",
	          "a mount refused for another reason is no mount: nothing else is tried");
	proc_case((struct kernel){ .own = EINVAL, .plain = ENODEV }, ZYRUN_PROC_NO_MOUNT, ENODEV, "mount-own mount-plain",
	          "nor is a kernel with no /proc at all");
	proc_case((struct kernel){ .own = EINVAL, .plain = EBUSY }, ZYRUN_PROC_NO_MOUNT, EBUSY, "mount-own mount-plain",
	          "a busy mount is still a refusal, never evidence that the existing mount is safe");
	snprintf(group, sizeof group, "rw,gid=%d,hidepid=2", ZYRUN_PROC_GROUP);
	check(zyrun_proc_hides(group) && zyrun_proc_hides("hidepid=2,gid=65533") && !zyrun_proc_hides("rw,hidepid=2") &&
	      !zyrun_proc_hides("rw,gid=65533") && !zyrun_proc_hides("rw,gid=65533,hidepid=1") &&
	      !zyrun_proc_hides("rw,gid=655330,hidepid=2") && !zyrun_proc_hides("rw,gid=65533,hidepid=20") &&
	      !zyrun_proc_hides("rw,gid=0,hidepid=2") && !zyrun_proc_hides("") && !zyrun_proc_hides(NULL),
	      "hidden is hidepid=2 and the group no process is in, each a whole word of the mount's options");
	check(strcmp(ZYRUN_PROC_HIDE, "hidepid=2,gid=65533") == 0 && ZYRUN_PROC_GROUP == 65533 && ZYRUN_PROC_GROUP != 0 &&
	      ZYRUN_PROC_GROUP != ZYRUN_INPUT_OWNER && strcmp(ZYRUN_PROC_OWN, "subset=pid,hidepid=4") == 0,
	      "the options are the ones the text says, and the group is neither root's nor the nodes' other user");
	for (i = 0; i < sizeof ALL / sizeof ALL[0]; i++)
		for (j = 0; j < sizeof ALL / sizeof ALL[0]; j++)
			if (i != j && strcmp(zyrun_proc_text(ALL[i]), zyrun_proc_text(ALL[j])) == 0) ok = 0;
	check(ok && strstr(zyrun_proc_text(ZYRUN_PROC_WRITABLE), "read only") && strstr(zyrun_proc_text(ZYRUN_PROC_SHOWS), "hide") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_PROC), "/proc"),
	      "each end has words of its own, and the probe's answer names /proc");
}

/* ---- Whether a box can be made here ---- */

static void probe_words(void)
{
	static const enum zyrun_lack LACKS[] = {
		ZYRUN_LACK_NO_NEW_PRIVS, ZYRUN_LACK_FILTER, ZYRUN_LACK_ROOT, ZYRUN_LACK_NAMESPACE,
		ZYRUN_LACK_LOOP, ZYRUN_LACK_SQUASHFS, ZYRUN_LACK_ASKED, ZYRUN_LACK_PROC,
		ZYRUN_LACK_LIMIT, ZYRUN_LACK_LEVEL, ZYRUN_LACK_GROUPS, ZYRUN_LACK_BOX,
	};
	/* /proc/filesystems as a handheld's kernel writes it */
	static const char LIST[] = "nodev\tsysfs\nnodev\ttmpfs\nnodev\tproc\n\text4\n\tsquashfs\n\tvfat\n\texfat\n";
	static const char NONE[] = "nodev\tsysfs\nnodev\ttmpfs\n\text4\n\tsquashfs2\n\tnotsquashfs\nnodev\tsquash\n";
	const int n = (int)(sizeof LACKS / sizeof LACKS[0]);
	struct zyrun_plan p;
	const char *at;
	int i, j, ok;

	printf("whether a box can be made here (--probe)\n");
	{
		char *alone[] = { "zyrun", "--probe", NULL }, *more[] = { "zyrun", "--probe", "--net", NULL };
		char *late[] = { "zyrun", "--net", "--probe", NULL }, *none[] = { "zyrun", NULL };
		char *other[] = { "zyrun", "--probes", NULL }, *asks[] = { "zyrun", "--probe", "--kernel", "3", NULL };
		char *empty[] = { "zyrun", "--probe", "--kernel", "", NULL }, *cut[] = { "zyrun", "--probe", "--kernel", NULL };
		char *wrong[] = { "zyrun", "--probe", "--net", "3", NULL };
		char *both[] = { "zyrun", "--probe", "--kernel", "3", "--box", "2", NULL };
		char *half[] = { "zyrun", "--probe", "--kernel", "3", "--box", NULL };
		char *turned[] = { "zyrun", "--probe", "--box", "2", "--kernel", "3", NULL };
		char *other_word[] = { "zyrun", "--probe", "--kernel", "3", "--boxes", "2", NULL };
		const char *level = "left over", *box = "left over";

		check(zyrun_probe_asked(2, alone, &level, &box) && !level && !box, "--probe, alone: the question, with no level and no box named");
		check(zyrun_probe_asked(4, asks, &level, &box) && level && strcmp(level, "3") == 0 && !box &&
		      zyrun_probe_asked(4, empty, &level, &box) && level && !*level && !box,
		      "--probe --kernel and a word: the question, with that word as it is, an empty one too");
		check(zyrun_probe_asked(6, both, &level, &box) && level && strcmp(level, "3") == 0 && box && strcmp(box, "2") == 0,
		      "--box and a word after them: the question, with that word too");
		check(!zyrun_probe_asked(5, half, &level, &box) && !zyrun_probe_asked(6, turned, &level, &box) &&
		      !zyrun_probe_asked(6, other_word, &level, &box),
		      "--box with nothing after it, before --kernel, or another word there: not the question");
		check(!zyrun_probe_asked(3, more, &level, &box) && !zyrun_probe_asked(3, late, &level, &box) &&
		      !zyrun_probe_asked(1, none, &level, &box) && !zyrun_probe_asked(2, other, &level, &box) &&
		      !zyrun_probe_asked(3, cut, &level, &box) && !zyrun_probe_asked(4, wrong, &level, &box),
		      "with another word beside it, with none, --kernel with nothing after it, or a word that only starts "
		      "like it: not the question");
	}
	check(parse(&p, &at, LINE("--probe", "--app", "/a", "--data", "/d", "--", "/app/x")) == ZYRUN_BAD_OPTION &&
	      at && strcmp(at, "--probe") == 0, "and in a command line that starts an app it is an option zyrun "
	      "does not know: no app is started by a line that asks");
	{
		char now[16], next[16];

		snprintf(now, sizeof now, "%d", ZYRUN_BOX);
		snprintf(next, sizeof next, "%d", ZYRUN_BOX + 1);
		check(zyrun_box_holds(NULL) && zyrun_box_holds("1") && zyrun_box_holds(now) && !zyrun_box_holds(next),
		      "the box's version: this one and those before it are held, the next is not, and with none asked it is");
		check(!zyrun_box_holds("") && !zyrun_box_holds("0") && !zyrun_box_holds("02") && !zyrun_box_holds("-1") &&
		      !zyrun_box_holds("1x") && !zyrun_box_holds("10000"), "and a word that is no version is held by none");
	}
	check(ZYRUN_HOLDS == 0, "a system that holds a box: status 0");
	ok = 1;
	for (i = 0; i < n; i++) {
		const char *text = zyrun_lack_text(LACKS[i]);

		if ((int)LACKS[i] <= 0 || (int)LACKS[i] == ZYRUN_FAILED || (int)LACKS[i] >= 126 ||
		    !text || strlen(text) < 20 || strchr(text, '\n')) ok = 0;
		for (j = 0; j < i; j++)
			if (LACKS[j] == LACKS[i] || strcmp(zyrun_lack_text(LACKS[j]), text) == 0) ok = 0;
	}
	check(ok, "each thing a system can lack has a status of its own, never 0, zyrun's own 125 or a shell's, "
	          "and one line of its own");
	ok = 1;
	for (i = 0; i < n; i++)
		if (zyrun_lack_passes(LACKS[i]) != ((int)LACKS[i] == 16 || (int)LACKS[i] == 20)) ok = 0;
	check(ok && !zyrun_lack_passes(ZYRUN_HOLDS), "the two that may be over at the next start, a question that could "
	      "not be asked and no cgroup2 mounted, are 16 and 20, the numbers launch.sh keeps no answer for");
	check(strstr(zyrun_lack_text(ZYRUN_LACK_FILTER), "system call filter") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_FILTER), "CONFIG_SECCOMP_FILTER") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_NAMESPACE), "mount namespace") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_LOOP), "loop device") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_SQUASHFS), "squashfs") &&
	      strstr(zyrun_lack_text(ZYRUN_LACK_ROOT), "root"),
	      "the line names what is missing: the filter by the kernel's option, a mount namespace, a loop device, "
	      "squashfs, root");
	check(zyrun_fs_listed(LIST, "squashfs") && zyrun_fs_listed(LIST, "exfat") && zyrun_fs_listed(LIST, "proc"),
	      "squashfs in the kernel's list of filesystems: found, as one with a device and one with none are");
	check(!zyrun_fs_listed(NONE, "squashfs") && !zyrun_fs_listed(LIST, "squash") && !zyrun_fs_listed(LIST, "nodev") &&
	      !zyrun_fs_listed("", "squashfs") && !zyrun_fs_listed(NULL, "squashfs") && !zyrun_fs_listed(LIST, "") &&
	      !zyrun_fs_listed("squashfs\n", "squashfs") && zyrun_fs_listed("\tsquashfs", "squashfs"),
	      "a name that only starts or ends like it, a part of a name, the word nodev, an empty list: not found; "
	      "a last line with no new line is read");
}

/* What a kernel states about apps, and what a handheld asks (src/zyrun.h) */
static void levels(void)
{
	static const struct { const char *text; int level; } SAYS[] = {
		{ "#1 zyapps=1 SMP PREEMPT Wed Oct 14 00:00:00 UTC 2026", 1 },
		{ "#1 zyapps=12 SMP PREEMPT", 12 }, { "zyapps=9999", 9999 }, { "#1 SMP zyapps=3\n", 3 },
		{ "Linux version 7.1.2 (a@b) (gcc 14.3.0) #1 zyapps=2 SMP PREEMPT Thu Dec 24 2026", 2 },
		{ "#1 SMP PREEMPT Wed Oct 14 00:00:00 UTC 2026", 0 }, { "", 0 }, { NULL, 0 },
		{ "#1 zyapps= SMP", 0 }, { "#1 zyapps=0 SMP", 0 }, { "#1 zyapps=01 SMP", 0 }, { "#1 zyapps=-1 SMP", 0 },
		{ "#1 zyapps=1x SMP", 0 }, { "#1 zyapps=1.2 SMP", 0 }, { "#1 zyapps=10000 SMP", 0 },
		{ "#1 zyapps=100000000001 SMP", 0 }, { "#1 zyapps 1 SMP", 0 }, { "#1 zyapps=one SMP", 0 },
		{ "#1 myzyapps=1 SMP", 0 }, { "#1 ZYAPPS=1 SMP", 0 }, { "#1-zyapps=1 SMP", 0 },
		{ "#1 zyapps=1 zyapps=1 SMP", 0 }, { "#1 zyapps=1 zyapps=2 SMP", 0 }, { "#1 zyapps=2 zyapps=x SMP", 0 },
	};
	static const char ONE[] = "#1 zyapps=1 SMP PREEMPT", TWO[] = "#1 zyapps=2 SMP PREEMPT", NO[] = "#1 SMP PREEMPT";
	static const char *const BAD[] = { NULL, "", "0", "01", "-1", "+1", " 1", "1 ", "1\n", "one", "1x", "10000", "zyapps=1" };
	char why[160], under[160];
	size_t i;
	bool good = true;

	puts("what a kernel states about apps");
	for (i = 0; i < sizeof SAYS / sizeof SAYS[0]; i++)
		if (zyrun_kernel_level(SAYS[i].text) != SAYS[i].level) {
			printf("  \"%s\" is read as level %d\n", SAYS[i].text ? SAYS[i].text : "(none)", zyrun_kernel_level(SAYS[i].text));
			good = false;
		}
	check(good, "a level is one whole word of the version text, zyapps= and 1 to 9999: with no such word, no number, "
	      "a 0, more digits, anything after them, part of another word, or two of them, the kernel states none");
	check(zyrun_level_holds(ONE, "1", why, sizeof why) && !*why && zyrun_level_holds(TWO, "2", why, sizeof why) &&
	      zyrun_level_holds(TWO, "1", why, sizeof why), "the level asked, or one over it: apps may start");
	check(!zyrun_level_holds(ONE, "2", under, sizeof under) && strstr(under, "states level 1") && strstr(under, "need level 2"),
	      "a level under it: no, and both numbers are said");
	check(!zyrun_level_holds(NO, "1", why, sizeof why) && strstr(why, "states no level") && strcmp(why, under) != 0 &&
	      !zyrun_level_holds("", "1", why, sizeof why) && !zyrun_level_holds(NULL, "1", why, sizeof why),
	      "a kernel that states none: no, and that is said");
	good = true;
	for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++)
		if (zyrun_level_holds(TWO, BAD[i], why, sizeof why) || !strstr(why, "names no level") ||
		    zyrun_level_holds(NO, BAD[i], why, sizeof why)) {
			printf("  asked with \"%s\": %s\n", BAD[i] ? BAD[i] : "(nothing)", why);
			good = false;
		}
	check(good, "a handheld that names no level, a 0, or something that is no number from 1 to 9999: no, whatever its "
	      "kernel states");
}

/* ---- A card in the box ---- */

/* How many processes: the number, the one layout, and what the kernel's
 * two lists say of its pids controller (src/zyrun.h, "How many processes") */
static void tasks(void)
{
	/* /proc/cgroups as Linux 4.9 and 7.1 print it: a head line, then a
	 * line a controller */
	static const char HAS[] = "#subsys_name\thierarchy\tnum_cgroups\tenabled\ncpuset\t0\t1\t1\npids\t0\t3\t1\n";
	static const char V1[] = "#subsys_name\thierarchy\tnum_cgroups\tenabled\npids\t4\t3\t1\nfreezer\t0\t1\t1\n";
	static const char OFF[] = "#subsys_name\thierarchy\tnum_cgroups\tenabled\npids\t0\t1\t0\n";
	static const char OTHERS[] = "#subsys_name\thierarchy\tnum_cgroups\tenabled\ncpu\t0\t1\t1\nmypids\t0\t1\t1\n"
	                             "pids_more\t0\t1\t1\n";

	puts("how many processes");
	check(ZYRUN_TASKS_MOST == 512, "an app has 512 processes and threads at the most");
	check(strcmp(ZYRUN_TASKS_MOUNT, "/sys/fs/cgroup") == 0 &&
	      strcmp(ZYRUN_TASKS_PARENT, "/sys/fs/cgroup/zyperos-apps") == 0 &&
	      strcmp(ZYRUN_TASKS_GROUP, "/sys/fs/cgroup/zyperos-apps/app.") == 0,
	      "its group is /sys/fs/cgroup/zyperos-apps/app.<its process>: one mount, one parent of ZyperOS's name, a "
	      "group a run");
	check(zyrun_pids_listed(HAS) == ZYRUN_PIDS_THERE && zyrun_pids_text(ZYRUN_PIDS_THERE) == NULL,
	      "a kernel whose list has the pids controller on, bound to no cgroup v1 tree: there, and nothing to say");
	check(zyrun_pids_listed(V1) == ZYRUN_PIDS_OLD && strstr(zyrun_pids_text(ZYRUN_PIDS_OLD), "cgroup v1"),
	      "one whose pids controller a cgroup v1 tree holds: no limit, said with that reason");
	check(zyrun_pids_listed(OFF) == ZYRUN_PIDS_NONE && zyrun_pids_listed(OTHERS) == ZYRUN_PIDS_NONE &&
	      zyrun_pids_listed("") == ZYRUN_PIDS_NONE && zyrun_pids_listed(NULL) == ZYRUN_PIDS_NONE &&
	      zyrun_pids_listed("pids\t\t1\t1\n") == ZYRUN_PIDS_NONE && zyrun_pids_listed("pids\t0\t1\n") == ZYRUN_PIDS_NONE &&
	      zyrun_pids_listed("pids\t0\t1\t1") == ZYRUN_PIDS_THERE &&
	      strstr(zyrun_pids_text(ZYRUN_PIDS_NONE), "CONFIG_CGROUP_PIDS"),
	      "one with the controller off, with none, with no list, or with a line cut short: no limit, said with the "
	      "options a kernel needs; a name that only holds \"pids\" is another controller");
	check(zyrun_controller_listed("cpuset cpu io memory pids\n", "pids") && zyrun_controller_listed("pids", "pids") &&
	      zyrun_controller_listed("pids memory\n", "pids") && !zyrun_controller_listed("cpuset cpu io memory\n", "pids") &&
	      !zyrun_controller_listed("mypids pids2\n", "pids") && !zyrun_controller_listed("", "pids") &&
	      !zyrun_controller_listed(NULL, "pids") && !zyrun_controller_listed("pids", "") &&
	      !zyrun_controller_listed("pids", NULL),
	      "a group's own list of controllers names pids as a whole word, whichever others a kernel has beside it");
}

static void card(void)
{
	static const struct {
		const char *name;
		enum zyrun_card_kind kind;
	} TOP[] = {
		/* The system's own, and what an app does not read */
		{ "ZyperOS", ZYRUN_CARD_HIDDEN }, { "zyperos", ZYRUN_CARD_HIDDEN }, { "ZYPEROS", ZYRUN_CARD_HIDDEN },
		{ "ZyperOS.next", ZYRUN_CARD_HIDDEN }, { "zyperos.NEXT", ZYRUN_CARD_HIDDEN },
		{ "ZyperOS.prev", ZYRUN_CARD_HIDDEN }, { "ZyperOS.swap", ZYRUN_CARD_HIDDEN },
		{ "ZyperOS.bad", ZYRUN_CARD_HIDDEN }, { "ZYPEROS.OLD", ZYRUN_CARD_HIDDEN },
		{ "ZyperOS.", ZYRUN_CARD_HIDDEN }, { "zyperos.next.2", ZYRUN_CARD_HIDDEN },
		{ "TortOS", ZYRUN_CARD_HIDDEN }, { "tortos", ZYRUN_CARD_HIDDEN },
		{ "Apps", ZYRUN_CARD_HIDDEN }, { "APPS", ZYRUN_CARD_HIDDEN },
		{ "Developer", ZYRUN_CARD_HIDDEN }, { "developer", ZYRUN_CARD_HIDDEN },
		{ ".userdata", ZYRUN_CARD_HIDDEN }, { ".zyperos-system", ZYRUN_CARD_HIDDEN },
		/* src/leftover.h's LEFTOVER_TWINS: kept files of deleted folders, other apps' saves among them */
		{ ".zyperos-twins", ZYRUN_CARD_HIDDEN }, { ".ZyperOS-Twins", ZYRUN_CARD_HIDDEN },
		{ ".Trashes", ZYRUN_CARD_HIDDEN }, { ".x", ZYRUN_CARD_HIDDEN }, { "...", ZYRUN_CARD_HIDDEN },
		{ "", ZYRUN_CARD_HIDDEN },
		/* What the system runs: read, never written */
		{ "Emulators", ZYRUN_CARD_KEPT }, { "emulators", ZYRUN_CARD_KEPT },
		{ "Bios", ZYRUN_CARD_KEPT }, { "BIOS", ZYRUN_CARD_KEPT }, { "bios", ZYRUN_CARD_KEPT },
		{ "Ports", ZYRUN_CARD_KEPT }, { "ports", ZYRUN_CARD_KEPT }, { "PORTS", ZYRUN_CARD_KEPT },
		/* ...and the folders of the systems whose games are programs, at
		 * the top of a card that is its own games root */
		{ "J2ME", ZYRUN_CARD_KEPT }, { "j2me", ZYRUN_CARD_KEPT }, { "OpenBOR", ZYRUN_CARD_KEPT },
		{ "OPENBOR", ZYRUN_CARD_KEPT },
		/* A games root */
		{ "Roms", ZYRUN_CARD_GAMES }, { "roms", ZYRUN_CARD_GAMES }, { "ROMS", ZYRUN_CARD_GAMES },
		{ "rOmS", ZYRUN_CARD_GAMES },
		/* The player's */
		{ "Saves", ZYRUN_CARD_OPEN }, { "Music", ZYRUN_CARD_OPEN }, { "Books", ZYRUN_CARD_OPEN },
		{ "Save States", ZYRUN_CARD_OPEN }, { "Screenshots", ZYRUN_CARD_OPEN }, { "my comics", ZYRUN_CARD_OPEN },
		/* A name that only looks like one of the others */
		{ "ZyperOS2", ZYRUN_CARD_OPEN }, { "ZyperOS Backup", ZYRUN_CARD_OPEN }, { "ZyperO", ZYRUN_CARD_OPEN },
		{ "MyZyperOS.next", ZYRUN_CARD_OPEN },
		/* A player's own folder may be named with the system's name and a
		 * dash: it stays the player's, and an app is shown it */
		{ "ZyperOS-backup", ZYRUN_CARD_OPEN }, { "zyperos-logs.tar.gz", ZYRUN_CARD_OPEN },
		{ "Roms2", ZYRUN_CARD_OPEN }, { "Rom", ZYRUN_CARD_OPEN }, { "App", ZYRUN_CARD_OPEN },
		{ "Port", ZYRUN_CARD_OPEN }, { "Ports ", ZYRUN_CARD_OPEN }, { "Bio", ZYRUN_CARD_OPEN },
		{ "x.userdata", ZYRUN_CARD_OPEN }, { "J2ME2", ZYRUN_CARD_OPEN }, { "Java", ZYRUN_CARD_OPEN },
		{ "OpenBOR 2", ZYRUN_CARD_OPEN }, { "TIC-80", ZYRUN_CARD_OPEN }, { "PICO-8", ZYRUN_CARD_OPEN },
		{ "GBA", ZYRUN_CARD_OPEN },
	};
	/* Every folder config/systems.cfg's files lines give (src/cardruns.h) */
#define X(n) n,
	static const char *const RUNS[] = { CARDOWN_RUNS_NAMES(X) };
#undef X
#define X(t, f) { t, f },
	static const struct { const char *top, *folder; } RUNS_IN[] = { CARDOWN_RUNS_IN(X) };
#undef X
	int i, ok = 1;

	printf("a card in the box\n");
	for (i = 0; i < (int)(sizeof TOP / sizeof TOP[0]); i++) {
		if (zyrun_card_top(TOP[i].name) == TOP[i].kind) continue;
		printf("       \"%s\" at a card's top is %d, not %d\n", TOP[i].name, (int)zyrun_card_top(TOP[i].name),
		       (int)TOP[i].kind);
		ok = 0;
	}
	check(ok, "each name at its top: the system's own and every dot folder hidden, what it runs kept read "
	          "only, roms a games root, the rest the app's, in any case of their letters");
	check(zyrun_card_top(NULL) == ZYRUN_CARD_HIDDEN, "no name at all is no folder an app is given");
	check(zyrun_card_ports("Ports") && zyrun_card_ports("ports") && zyrun_card_ports("PORTS") &&
	      zyrun_card_ports("pOrTs") && !zyrun_card_ports("Port") && !zyrun_card_ports("Ports2") &&
	      !zyrun_card_ports("GBA") && !zyrun_card_ports("") && !zyrun_card_ports(NULL),
	      "in a games root the ports, in any case, are kept read only, and no other folder is");
	ok = 1;
	for (i = 0; i < (int)(sizeof RUNS / sizeof RUNS[0]); i++)
		if (!zyrun_card_runs(RUNS[i]) || zyrun_card_top(RUNS[i]) != ZYRUN_CARD_KEPT) {
			printf("       \"%s\" holds programs (config/systems.cfg) and is not kept\n", RUNS[i]);
			ok = 0;
		}
	check(ok && zyrun_card_runs("J2ME") && zyrun_card_runs("j2me") && zyrun_card_runs("openbor") &&
	      !zyrun_card_runs("GBA") && !zyrun_card_runs("TIC-80") && !zyrun_card_runs("PICO-8") && !zyrun_card_runs("J2ME2") &&
	      !zyrun_card_runs("") && !zyrun_card_runs(NULL),
	      "every folder of a system whose games are programs (config/systems.cfg's files lines: Java's, OpenBOR's, "
	      "the ports) is kept read only in a games root and at a card's top, in any case; a system whose games are "
	      "data is not");
	ok = sizeof RUNS_IN / sizeof RUNS_IN[0] >= 1;
	for (i = 0; i < (int)(sizeof RUNS_IN / sizeof RUNS_IN[0]); i++) {
		int k, found = 0;
		const char *f;

		for (k = 0; (f = zyrun_card_runs_in(RUNS_IN[i].top, (size_t)k)) != NULL; k++)
			if (strcmp(f, RUNS_IN[i].folder) == 0) found = 1;
		/* The folder it is in is the player's: one of another kind would
		 * need no folder kept in it */
		if (!found || zyrun_card_top(RUNS_IN[i].top) != ZYRUN_CARD_OPEN) ok = 0;
	}
	check(ok && zyrun_card_runs_in("Saves", 0) && strcmp(zyrun_card_runs_in("Saves", 0), "openbor") == 0 &&
	      zyrun_card_runs_in("SAVES", 0) && !zyrun_card_runs_in("Saves", 1) && !zyrun_card_runs_in("Music", 0) &&
	      !zyrun_card_runs_in(NULL, 0),
	      "and the folder such a system loads programs from inside one of the player's (Saves/openbor) is kept in "
	      "it, whatever the case of the folder's name");
}

/* ---- The sound's nodes ---- */

static void sound_nodes(void)
{
	static const char *const PLAY[] = {
		"controlC0", "controlC1", "controlC12", "pcmC0D0p", "pcmC0D1p", "pcmC1D0p", "pcmC10D12p",
	};
	static const char *const NONE[] = {
		/* The microphone, the sequencer, raw MIDI, hardware-dependent nodes */
		"pcmC0D0c", "pcmC1D0c", "seq", "sequencer", "midiC0D0", "midiC1D0", "hwC0D0", "hwC0D2",
		/* Names that only look like a node a box has */
		"pcmC0D0", "pcmC0D0pc", "pcmC0D0p2", "pcmCD0p", "pcmC0Dp", "pcmC0D0P", "pcmc0d0p", "pcmC0D0p ",
		"pcmCxD0p", "pcmC0D-1p", "control", "controlC", "controlCx", "controlC0c", "controlC0 ", "controlD0",
		"timer0", "timers", "Timer", "by-path", "by-id", ".", "..", "",
	};
	size_t i;
	int ok = 1;

	printf("the sound's nodes in a box\n");
	for (i = 0; i < sizeof PLAY / sizeof PLAY[0]; i++)
		if (zyrun_snd_node(PLAY[i]) != ZYRUN_SND_PLAY) {
			printf("       %s is not a node sound is played through\n", PLAY[i]);
			ok = 0;
		}
	check(ok, "a card's control node and its playback PCMs, of any card and device (a USB sound device's too): "
	          "made in a box, written");
	check(zyrun_snd_node("timer") == ZYRUN_SND_TIMER, "the timer the mix waits on: made in a box, read");
	ok = 1;
	for (i = 0; i < sizeof NONE / sizeof NONE[0]; i++)
		if (zyrun_snd_node(NONE[i]) != ZYRUN_SND_NONE) {
			printf("       \"%s\" would be made in a box\n", NONE[i]);
			ok = 0;
		}
	check(ok && zyrun_snd_node(NULL) == ZYRUN_SND_NONE,
	      "a capture PCM (the microphone), the sequencer, raw MIDI, a hardware-dependent node, and every name "
	      "that only looks like one of the three: never in a box");
}

/* ---- The filter ---- */

/* A system call as the filter sees it: seccomp_data in 32-bit words (the
 * number, the architecture, the instruction pointer's two, then each
 * argument's low and high) */
struct call {
	uint32_t word[ZYRUN_DATA_SIZE / 4];
};

static struct call call_of(uint32_t arch, uint32_t nr, uint32_t arg0, uint32_t arg1)
{
	struct call c;

	memset(&c, 0, sizeof c);
	c.word[ZYRUN_DATA_NR / 4] = nr;
	c.word[ZYRUN_DATA_ARCH / 4] = arch;
	c.word[ZYRUN_DATA_ARG(0) / 4] = arg0;
	c.word[ZYRUN_DATA_ARG(1) / 4] = arg1;
	return c;
}

/* An answer no filter gives: the program is not one the kernel would take */
#define BROKEN 0xdeadbeefu

/* The kernel's own rules for a seccomp filter (seccomp_check_filter and
 * bpf_check_classic), for the six instructions zyrun uses: no other
 * instruction, a load of a whole word of the call's data, every jump
 * forward and inside the program, a return at its end */
static int well_formed(const struct zyrun_insn *f, int n)
{
	int i;

	if (n < 1 || n > 4096 || f[n - 1].code != ZYRUN_BPF_RET) return 0;
	for (i = 0; i < n; i++) {
		switch (f[i].code) {
		case ZYRUN_BPF_LOAD:
			if (f[i].k % 4 != 0 || f[i].k >= ZYRUN_DATA_SIZE) return 0;
			break;
		case ZYRUN_BPF_AND:
			break;
		case ZYRUN_BPF_JEQ:
		case ZYRUN_BPF_JSET:
		case ZYRUN_BPF_JGT:
			if (i + 1 + f[i].jt >= n || i + 1 + f[i].jf >= n) return 0;
			break;
		case ZYRUN_BPF_RET:
			break;
		default:
			return 0;
		}
	}
	return 1;
}

/* The program run on one call, as the kernel's interpreter runs it */
static uint32_t run(const struct zyrun_insn *f, int n, const struct call *c)
{
	uint32_t a = 0;
	int pc = 0;

	if (!well_formed(f, n)) return BROKEN;
	for (;;) {
		const struct zyrun_insn *in = &f[pc++];

		switch (in->code) {
		case ZYRUN_BPF_LOAD: a = c->word[in->k / 4]; break;
		case ZYRUN_BPF_AND: a &= in->k; break;
		case ZYRUN_BPF_JEQ: pc += a == in->k ? in->jt : in->jf; break;
		case ZYRUN_BPF_JSET: pc += (a & in->k) ? in->jt : in->jf; break;
		case ZYRUN_BPF_JGT: pc += a > in->k ? in->jt : in->jf; break;
		default: return in->k;
		}
	}
}

/* The calls an app never makes, as the kernel numbers them on aarch64
 * (include/uapi/asm-generic/unistd.h) */
static const struct {
	const char *name;
	uint32_t nr;
} NEVER[] = {
	{ "mount", 40 }, { "umount2", 39 }, { "pivot_root", 41 }, { "chroot", 51 },
	{ "open_tree", 428 }, { "move_mount", 429 }, { "fsopen", 430 }, { "fsconfig", 431 },
	{ "fsmount", 432 }, { "fspick", 433 }, { "mount_setattr", 442 }, { "open_tree_attr", 467 },
	{ "ptrace", 117 }, { "process_vm_readv", 270 }, { "process_vm_writev", 271 }, { "kcmp", 272 },
	{ "process_madvise", 440 }, { "pidfd_open", 434 }, { "pidfd_getfd", 438 },
	{ "pidfd_send_signal", 424 }, { "tkill", 130 },
	{ "bpf", 280 }, { "perf_event_open", 241 }, { "userfaultfd", 282 },
	{ "init_module", 105 }, { "finit_module", 273 }, { "delete_module", 106 },
	{ "kexec_load", 104 }, { "kexec_file_load", 294 }, { "reboot", 142 },
	{ "swapon", 224 }, { "swapoff", 225 }, { "acct", 89 }, { "syslog", 116 }, { "vhangup", 58 },
	{ "quotactl", 60 }, { "quotactl_fd", 443 },
	{ "setns", 268 }, { "unshare", 97 },
	{ "keyctl", 219 }, { "add_key", 217 }, { "request_key", 218 },
	{ "settimeofday", 170 }, { "clock_settime", 112 }, { "adjtimex", 171 }, { "clock_adjtime", 266 },
	{ "sethostname", 161 }, { "setdomainname", 162 },
	{ "mknodat", 33 }, { "open_by_handle_at", 265 }, { "name_to_handle_at", 264 },
	{ "setuid", 146 }, { "setgid", 144 }, { "setreuid", 145 }, { "setregid", 143 },
	{ "setresuid", 147 }, { "setresgid", 149 }, { "setfsuid", 151 }, { "setfsgid", 152 },
	{ "setgroups", 159 }, { "setsid", 157 }, { "setpgid", 154 }, { "ioprio_set", 30 },
	{ "io_uring_setup", 425 }, { "io_uring_enter", 426 }, { "io_uring_register", 427 },
	/* A link, by a name of its own or as a file's second name */
	{ "symlinkat", 36 }, { "linkat", 37 },
	{ "personality", 92 },
	/* Message queues, POSIX's and System V's */
	{ "mq_open", 180 }, { "mq_unlink", 181 }, { "mq_timedsend", 182 }, { "mq_timedreceive", 183 },
	{ "mq_notify", 184 }, { "mq_getsetattr", 185 },
	{ "msgget", 186 }, { "msgctl", 187 }, { "msgrcv", 188 }, { "msgsnd", 189 },
};
#define NNEVER ((int)(sizeof NEVER / sizeof NEVER[0]))

/* The calls that signal a process by its id, its first argument, and which
 * argument of each is the signal */
static const struct {
	const char *name;
	uint32_t nr;
	int signal_at;
} SIGNAL[] = {
	{ "kill", 129, 1 }, { "tgkill", 131, 2 }, { "rt_sigqueueinfo", 138, 1 }, { "rt_tgsigqueueinfo", 240, 2 },
};

/* The signals that make a stopped process run again or stop one, and some
 * of the others (linux/signal.h; the same numbers on aarch64 and x86-64) */
static const struct {
	const char *name;
	uint32_t sig;
} STOPS[] = {
	{ "SIGCONT", 18 }, { "SIGSTOP", 19 }, { "SIGTSTP", 20 }, { "SIGTTIN", 21 }, { "SIGTTOU", 22 },
}, GOES[] = {
	{ "no signal (0)", 0 }, { "SIGHUP", 1 }, { "SIGINT", 2 }, { "SIGABRT", 6 }, { "SIGKILL", 9 },
	{ "SIGUSR1", 10 }, { "SIGSEGV", 11 }, { "SIGUSR2", 12 }, { "SIGALRM", 14 }, { "SIGTERM", 15 },
	{ "SIGCHLD", 17 }, { "SIGURG", 23 }, { "SIGRTMIN", 34 }, { "SIGRTMAX", 64 },
};

/* The calls of ordinary shared memory and semaphores, which the sound's
 * mix is made of and which go on */
static const struct {
	const char *name;
	uint32_t nr;
} MIX[] = {
	{ "semget", 190 }, { "semctl", 191 }, { "semtimedop", 192 }, { "semop", 193 },
	{ "shmget", 194 }, { "shmctl", 195 }, { "shmat", 196 }, { "shmdt", 197 },
};

/* The calls that set a process's limits or its place in the scheduler, the
 * process their first argument */
static const struct {
	const char *name;
	uint32_t nr;
} OWN[] = {
	{ "prlimit64", 261 }, { "sched_setaffinity", 122 }, { "sched_setscheduler", 119 },
	{ "sched_setparam", 118 }, { "sched_setattr", 274 },
};

/* clone's flags (linux/sched.h): what the C library starts a thread and a
 * fork with, and the eight that ask for a new namespace */
#define THREAD_FLAGS 0x003d0f00u  /* VM, FS, FILES, SIGHAND, THREAD, SYSVSEM, SETTLS, the two tid ones */
#define FORK_FLAGS   0x01200011u  /* CHILD_SETTID, CHILD_CLEARTID, SIGCHLD */
static const struct {
	const char *name;
	uint32_t flag;
} NEW[] = {
	{ "CLONE_NEWTIME", 0x00000080 }, { "CLONE_NEWNS", 0x00020000 }, { "CLONE_NEWCGROUP", 0x02000000 },
	{ "CLONE_NEWUTS", 0x04000000 }, { "CLONE_NEWIPC", 0x08000000 }, { "CLONE_NEWUSER", 0x10000000 },
	{ "CLONE_NEWPID", 0x20000000 }, { "CLONE_NEWNET", 0x40000000 },
};

/* Commands of fcntl and ioctl, their second argument: refused, and some of
 * the many that go on */
static const struct {
	const char *name;
	uint32_t cmd;
} FCNTL_NEVER[] = {
	{ "F_SETOWN", 8 }, { "F_SETSIG", 10 }, { "F_SETOWN_EX", 15 },
}, FCNTL_FINE[] = {
	{ "F_DUPFD", 0 }, { "F_GETFD", 1 }, { "F_SETFD", 2 }, { "F_GETFL", 3 }, { "F_SETFL", 4 },
	{ "F_SETLK", 6 }, { "F_GETOWN", 9 }, { "F_GETSIG", 11 }, { "F_GETOWN_EX", 16 },
	{ "F_DUPFD_CLOEXEC", 1030 }, { "F_ADD_SEALS", 1033 },
}, IOCTL_NEVER[] = {
	{ "FIOSETOWN", 0x8901 }, { "SIOCSPGRP", 0x8902 }, { "TIOCSTI", 0x5412 }, { "TIOCLINUX", 0x541c },
}, IOCTL_FINE[] = {
	{ "TCGETS", 0x5401 }, { "TIOCGWINSZ", 0x5413 }, { "FIONREAD", 0x541b }, { "FIONBIO", 0x5421 },
	{ "FIOGETOWN", 0x8903 }, { "SIOCGPGRP", 0x8904 },
	{ "DRM_IOCTL_VERSION", 0xc0406400 }, { "DRM_IOCTL_MODE_PAGE_FLIP", 0xc01864b0 },
	{ "DRM_IOCTL_GEM_CLOSE", 0x40086409 }, { "DRM_IOCTL_SET_MASTER", 0x0000641e },
	{ "EVIOCGVERSION", 0x80044501 }, { "SNDRV_PCM_IOCTL_WRITEI_FRAMES", 0x40184150 },
	{ "SNDRV_PCM_IOCTL_HW_PARAMS", 0xc2604111 }, { "SNDRV_PCM_IOCTL_PREPARE", 0x00004140 },
	{ "DMA_BUF_IOCTL_SYNC", 0x40086200 }, { "DMA_HEAP_IOCTL_ALLOC", 0xc0184800 },
	{ "SYNC_IOC_MERGE", 0xc0303e03 }, { "KBASE_IOCTL_VERSION_CHECK", 0xc0048000 },
}, SND_NEVER[] = {
	/* The sound card's control node, where a call changes the card */
	{ "SNDRV_CTL_IOCTL_ELEM_WRITE", 0xc4c85513 }, { "SNDRV_CTL_IOCTL_ELEM_LOCK", 0x40405514 },
	{ "SNDRV_CTL_IOCTL_ELEM_ADD", 0xc1105517 }, { "SNDRV_CTL_IOCTL_ELEM_REPLACE", 0xc1105518 },
	{ "SNDRV_CTL_IOCTL_ELEM_REMOVE", 0xc0405519 }, { "SNDRV_CTL_IOCTL_TLV_WRITE", 0xc008551b },
	{ "SNDRV_CTL_IOCTL_TLV_COMMAND", 0xc008551c },
}, SND_FINE[] = {
	/* ...and where it reads it, or is the open file's own: what alsa-lib
	 * asks of the node before it opens a PCM, and what a software volume
	 * that finds its control asks */
	{ "SNDRV_CTL_IOCTL_PVERSION", 0x80045500 }, { "SNDRV_CTL_IOCTL_CARD_INFO", 0x81785501 },
	{ "SNDRV_CTL_IOCTL_ELEM_LIST", 0xc0505510 }, { "SNDRV_CTL_IOCTL_ELEM_INFO", 0xc1105511 },
	{ "SNDRV_CTL_IOCTL_ELEM_READ", 0xc4c85512 }, { "SNDRV_CTL_IOCTL_ELEM_UNLOCK", 0x40405515 },
	{ "SNDRV_CTL_IOCTL_SUBSCRIBE_EVENTS", 0xc0045516 }, { "SNDRV_CTL_IOCTL_TLV_READ", 0xc008551a },
	{ "SNDRV_CTL_IOCTL_PCM_INFO", 0xc1205531 }, { "SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE", 0x40045532 },
	{ "nr 0x13 of 'A'", 0xc4c84113 }, { "nr 0x13 of 'U', another size", 0xc0045513 },
}, FB_NEVER[] = {
	/* The frame buffer's calls that change the screen for everyone, which
	 * its driver takes from a node open for reading; its other reads, which
	 * nothing in a box needs; and its newer ones, under direction bits */
	{ "FBIOPUT_VSCREENINFO", 0x4601 }, { "FBIOGET_FSCREENINFO", 0x4602 }, { "FBIOGETCMAP", 0x4604 },
	{ "FBIOPUTCMAP", 0x4605 }, { "FBIOPAN_DISPLAY", 0x4606 }, { "FBIO_CURSOR", 0xc0684608 },
	{ "FBIOGET_CON2FBMAP", 0x460f }, { "FBIOPUT_CON2FBMAP", 0x4610 }, { "FBIOBLANK", 0x4611 },
	{ "FBIOGET_VBLANK", 0x80204612 }, { "FBIO_WAITFORVSYNC", 0x40044620 },
	/* The driver's own on the handhelds that have the node (Linux 4.9, sunxi
	 * disp2's dev_fb.c): the screen's memory handed out as a file, and its
	 * physical address */
	{ "FBIO_ALLOC", 0x4613 }, { "FBIO_FREE", 0x4614 }, { "FBIO_CACHE_SYNC", 0x4630 },
	{ "FBIO_ENABLE_CACHE", 0x4631 }, { "FBIO_GET_IONFD", 0x4632 }, { "FBIO_GET_PHY_ADDR", 0x4633 },
	{ "FBIOGET_DMABUF", 0x80084621 },
	{ "a number of the type no kernel has yet", 0x46ee }, { "...and under both directions", 0xc01046ee },
}, FB_FINE[] = {
	{ "DRM's number 0x46", 0xc0106446 }, { "a PCM's number 0x46", 0x40044146 },
	{ "the pad's EVIOCGBIT with a size of 0x46", 0x80464520 }, { "a terminal's 0x5446", 0x5446 },
	{ "a call of type 0x47", 0x4700 }, { "a call of type 0x45, bare", 0x4546 },
}, PAD_NEVER[] = {
	/* Every call of the pad's with the write direction. An effect given to
	 * the kernel, as a 64-bit program sends it, with the size a 32-bit
	 * one's has, with none and with the largest; the effect taken away;
	 * the pad grabbed, and with another size */
	{ "EVIOCSFF", 0x40304580 }, { "EVIOCSFF of 44 bytes", 0x402c4580 }, { "EVIOCSFF of no size", 0x40004580 },
	{ "EVIOCSFF of the largest size", 0x7fff4580 }, { "EVIOCRMFF", 0x40044581 },
	{ "EVIOCGRAB", 0x40044590 }, { "EVIOCGRAB of 8 bytes", 0x40084590 },
	/* The repeat; a key made another key, in both of its forms; an axis's
	 * range, the first axis's, the last one's, and with another size */
	{ "EVIOCSREP", 0x40084503 }, { "EVIOCSKEYCODE", 0x40084504 }, { "EVIOCSKEYCODE_V2", 0x40284504 },
	{ "EVIOCSABS(ABS_X)", 0x401845c0 }, { "EVIOCSABS(ABS_MAX)", 0x401845ff },
	{ "EVIOCSABS(ABS_HAT0X) of no size", 0x400045d0 },
	/* Numbers no kernel has a call for yet, with both directions, and one
	 * of the caller's own three with another size */
	{ "nr 0x82 of 'E', write", 0x40044582 }, { "nr 0x7f of 'E', write", 0x4004457f },
	{ "nr 0x8f of 'E', write", 0x4004458f }, { "nr 0xa1 of 'E', write", 0x400445a1 },
	{ "nr 0x01 of 'E', read and write", 0xc0044501 }, { "nr 0x00 of 'E', write", 0x40004500 },
	{ "EVIOCREVOKE of 8 bytes", 0x40084591 }, { "EVIOCSCLOCKID of 8 bytes", 0x400845a0 },
	{ "EVIOCSMASK of 4 bytes", 0x40044593 },
}, PAD_FINE[] = {
	/* The caller's own file's three; the calls that read the pad, the
	 * motor's neighbors among them: what it can do (EVIOCGBIT of EV_FF),
	 * how many effects it holds, its name, its keys, an axis, the repeat,
	 * which key a button is, its slots; and commands that only share a
	 * refused one's number, in another direction or of another driver */
	{ "EVIOCREVOKE", 0x40044591 }, { "EVIOCSMASK", 0x40104593 }, { "EVIOCSCLOCKID", 0x400445a0 },
	{ "EVIOCGBIT(EV_FF)", 0x80104535 }, { "EVIOCGEFFECTS", 0x80044584 }, { "EVIOCGNAME", 0x80804506 },
	{ "EVIOCGKEY", 0x80604518 }, { "EVIOCGABS(0)", 0x80184540 }, { "EVIOCGID", 0x80084502 },
	{ "EVIOCGREP", 0x80084503 }, { "EVIOCGKEYCODE", 0x80084504 }, { "EVIOCGKEYCODE_V2", 0x80284504 },
	{ "EVIOCGMTSLOTS", 0x8040450a }, { "EVIOCGMASK", 0x80104592 }, { "EVIOCGPROP", 0x80084509 },
	{ "nr 0x80 of 'E', read", 0x80304580 }, { "nr 0x80 of 'E', no direction", 0x00304580 },
	{ "nr 0x80 of 'G'", 0x40304780 }, { "nr 0x80 of 'D'", 0x40304480 },
	{ "nr 0x90 of 'E', read", 0x80044590 }, { "nr 0x90 of 'G'", 0x40044790 },
	{ "nr 0xc0 of 'E', read", 0x801845c0 }, { "nr 0x45 of 'd', write", 0x40046445 },
};

/* Bytes moved between two files with no copy in the program, and the calls
 * that copy a file */
static const struct {
	const char *name;
	uint32_t nr;
} MOVES[] = {
	{ "sendfile", 71 }, { "vmsplice", 75 }, { "splice", 76 }, { "tee", 77 },
	{ "copy_file_range", 285 },
}, COPIES[] = {
	{ "read", 63 }, { "write", 64 }, { "readv", 65 }, { "writev", 66 }, { "pread64", 67 }, { "pwrite64", 68 },
	{ "preadv", 69 }, { "pwritev", 70 }, { "lseek", 62 }, { "ftruncate", 46 }, { "fsync", 82 }, { "pipe2", 59 },
};

/* Calls every program makes */
static const struct {
	const char *name;
	uint32_t nr;
} ORDINARY[] = {
	{ "read", 63 }, { "write", 64 }, { "openat", 56 }, { "close", 57 }, { "mmap", 222 },
	{ "futex", 98 }, { "execve", 221 }, { "ioctl", 29 }, { "exit_group", 94 },
	{ "rt_sigaction", 134 }, { "clock_gettime", 113 }, { "getpid", 172 }, { "fcntl", 25 },
	{ "getpriority", 141 }, { "sched_getaffinity", 123 }, { "sched_yield", 124 }, { "getrlimit", 163 },
};

#define AARCH64 0xc00000b7u  /* AUDIT_ARCH_AARCH64 */
#define ARM     0x40000028u  /* AUDIT_ARCH_ARM: a 32-bit program on the same chip */
#define X86_64  0xc000003eu
#define KILL    0x80000000u  /* SECCOMP_RET_KILL_PROCESS */
#define KILL_THREAD 0x00000000u  /* SECCOMP_RET_KILL_THREAD */
#define EPERM_  0x00050001u  /* SECCOMP_RET_ERRNO | EPERM */
#define ENOSYS_ 0x00050026u  /* SECCOMP_RET_ERRNO | ENOSYS */
#define ALLOW   0x7fff0000u

#define SOCKET      198
#define CLONE       220
#define CLONE3      435
#define SETPRIORITY 140
#define FCNTL       25
#define IOCTL       29
#define FUTEX       98
#define ME          4321u  /* the app's process id */

static uint32_t answer2(const struct zyrun_insn *f, int n, uint32_t nr, uint32_t arg0, uint32_t arg1)
{
	struct call c = call_of(AARCH64, nr, arg0, arg1);

	return run(f, n, &c);
}

/* ...with a third argument, and with the high word of its second */
static uint32_t answer3(const struct zyrun_insn *f, int n, uint32_t nr, uint32_t arg0, uint32_t arg1, uint32_t arg2)
{
	struct call c = call_of(AARCH64, nr, arg0, arg1);

	c.word[ZYRUN_DATA_ARG(2) / 4] = arg2;
	return run(f, n, &c);
}

static uint32_t answer_wide(const struct zyrun_insn *f, int n, uint32_t nr, uint32_t arg1_low, uint32_t arg1_high)
{
	struct call c = call_of(AARCH64, nr, 1, arg1_low);

	c.word[ZYRUN_DATA_ARG(1) / 4 + 1] = arg1_high;
	return run(f, n, &c);
}

/* nr with one argument, the at'th from 0, and every other one `rest` */
static uint32_t answer_at(const struct zyrun_insn *f, int n, uint32_t nr, int at, uint32_t value, uint32_t rest)
{
	struct call c = call_of(AARCH64, nr, rest, rest);
	int i;

	for (i = 2; i < 6; i++) c.word[ZYRUN_DATA_ARG(i) / 4] = rest;
	c.word[ZYRUN_DATA_ARG(at) / 4] = value;
	return run(f, n, &c);
}

/* A signal call with `sig` where it has its signal, to process `to` */
static uint32_t signals(const struct zyrun_insn *f, int n, int which, uint32_t to, uint32_t sig)
{
	/* The argument that is not the signal is a thread's id or a pointer:
	 * any value, one of the five among them */
	return SIGNAL[which].signal_at == 1 ? answer3(f, n, SIGNAL[which].nr, to, sig, 18)
	                                    : answer3(f, n, SIGNAL[which].nr, to, 18, sig);
}

static uint32_t answer(const struct zyrun_insn *f, int n, uint32_t nr, uint32_t arg0)
{
	return answer2(f, n, nr, arg0, 0);
}

/* nr with cmd as its second argument, whatever the first (a file), with
 * and without the internet permission: all the same answer */
static int by_command(const struct zyrun_insn *plain, int nplain, const struct zyrun_insn *net, int nnet,
                      uint32_t nr, uint32_t cmd, uint32_t want)
{
	return answer2(plain, nplain, nr, 0, cmd) == want && answer2(plain, nplain, nr, 7, cmd) == want &&
	       answer2(plain, nplain, nr, ME, cmd) == want && answer2(net, nnet, nr, 3, cmd) == want;
}

static void filter(void)
{
	static const uint32_t families[] = { 0, 1, 2, 10, 16, 17, 38 };
	struct zyrun_insn plain[ZYRUN_FILTER_MAX], net[ZYRUN_FILTER_MAX], other[ZYRUN_FILTER_MAX];
	struct zyrun_insn older[ZYRUN_FILTER_MAX];
	int nplain = zyrun_filter(&zyrun_aarch64, ME, false, ZYRUN_RET_KILL, plain, ZYRUN_FILTER_MAX);
	int nnet = zyrun_filter(&zyrun_aarch64, ME, true, ZYRUN_RET_KILL, net, ZYRUN_FILTER_MAX);
	int nother = zyrun_filter(&zyrun_aarch64, 77, false, ZYRUN_RET_KILL, other, ZYRUN_FILTER_MAX);
	int nolder = zyrun_filter(&zyrun_aarch64, ME, false, ZYRUN_RET_KILL_THREAD, older, ZYRUN_FILTER_MAX);
	struct call c;
	char what[160];
	int i, j, ok;

	printf("the filter as the kernel takes it\n");
	check(sizeof(struct zyrun_insn) == 8 && offsetof(struct zyrun_insn, jt) == 2 &&
	      offsetof(struct zyrun_insn, jf) == 3 && offsetof(struct zyrun_insn, k) == 4,
	      "an instruction is the kernel's sock_filter: 8 bytes, code, jt, jf, k");
	check(nplain > 0 && well_formed(plain, nplain) && nnet > 0 && well_formed(net, nnet),
	      "both filters are programs the kernel takes: known instructions, jumps inside, a return last");
	check(nnet == nplain + 2, "the internet permission adds two instructions: the look at a socket's family in "
	                          "place of a no, and no rule for bind");
	check(nnet <= ZYRUN_FILTER_MAX && nnet <= 4096, "the longer one fits zyrun's room for it and the kernel's 4096");
	check(zyrun_filter(&zyrun_aarch64, ME, true, ZYRUN_RET_KILL, net, nnet - 1) == -1 &&
	      zyrun_filter(&zyrun_aarch64, ME, true, ZYRUN_RET_KILL, net, nnet) == nnet,
	      "a filter that does not fit is none (-1), never a cut one");

	printf("calls an app never makes: EPERM\n");
	ok = 1;
	for (i = 0; i < NNEVER; i++) {
		for (j = 0; j < 3; j++) {
			/* Whatever its first argument is, the app's own id too */
			uint32_t arg0 = j == 0 ? 0 : j == 1 ? ME : 0xffffffffu;

			if (answer(plain, nplain, NEVER[i].nr, arg0) == EPERM_ &&
			    answer(net, nnet, NEVER[i].nr, arg0) == EPERM_)
				continue;
			printf("       %s (%u) is not answered EPERM\n", NEVER[i].name, (unsigned)NEVER[i].nr);
			ok = 0;
			break;
		}
	}
	snprintf(what, sizeof what, "each of the %d, with and without the internet permission", NNEVER);
	check(ok, what);
	/* Each of the filter's is in the table above, so a call added to
	 * src/zyrun.h comes with its line here */
	ok = zyrun_aarch64.nnever == NNEVER;
	for (i = 0; i < zyrun_aarch64.nnever; i++) {
		for (j = 0; j < NNEVER && NEVER[j].nr != zyrun_aarch64.never[i]; j++) {}
		if (j < NNEVER) continue;
		printf("       the filter refuses %u, which this check does not name\n",
		       (unsigned)zyrun_aarch64.never[i]);
		ok = 0;
	}
	check(ok, "and the filter's own list is those, no more and no fewer");

	printf("a signal: to the app's own process alone\n");
	for (i = 0; i < 4; i++) {
		uint32_t nr = SIGNAL[i].nr;

		snprintf(what, sizeof what, "%s to its own id goes on; to 1 (init), 0 (its group), -1 (everyone) "
		         "and another id: EPERM", SIGNAL[i].name);
		check(answer(plain, nplain, nr, ME) == ALLOW && answer(net, nnet, nr, ME) == ALLOW &&
		      answer(plain, nplain, nr, 1) == EPERM_ && answer(plain, nplain, nr, 0) == EPERM_ &&
		      answer(plain, nplain, nr, 0xffffffffu) == EPERM_ &&
		      answer(plain, nplain, nr, ME + 1) == EPERM_ && answer(net, nnet, nr, 1) == EPERM_ &&
		      zyrun_aarch64.self[i] == nr, what);
	}
	check(answer(other, nother, 129, 77) == ALLOW && answer(other, nother, 129, ME) == EPERM_,
	      "the id is the one the filter was built for: another app's filter refuses this one's");
	check(answer(plain, nplain, 130, ME) == EPERM_, "tkill names no process: never, its own thread too");

	printf("stopped is stopped: no signal that continues or stops\n");
	for (i = 0; i < 4; i++) {
		ok = 1;
		for (j = 0; j < (int)(sizeof STOPS / sizeof STOPS[0]); j++)
			if (signals(plain, nplain, i, ME, STOPS[j].sig) != EPERM_ || signals(net, nnet, i, ME, STOPS[j].sig) != EPERM_ ||
			    signals(plain, nplain, i, 1, STOPS[j].sig) != EPERM_) {
				printf("       %s with %s is not answered EPERM\n", SIGNAL[i].name, STOPS[j].name);
				ok = 0;
			}
		for (j = 0; j < (int)(sizeof GOES / sizeof GOES[0]); j++)
			if (signals(plain, nplain, i, ME, GOES[j].sig) != ALLOW || signals(net, nnet, i, ME, GOES[j].sig) != ALLOW ||
			    signals(plain, nplain, i, ME + 1, GOES[j].sig) != EPERM_) {
				printf("       %s with %s to its own id does not go on, or goes on to another\n", SIGNAL[i].name,
				       GOES[j].name);
				ok = 0;
			}
		snprintf(what, sizeof what, "%s to its own id with SIGCONT, SIGSTOP, SIGTSTP, SIGTTIN or SIGTTOU as its "
		         "%s argument: EPERM; with any other signal it goes on", SIGNAL[i].name,
		         SIGNAL[i].signal_at == 1 ? "second" : "third");
		check(ok, what);
	}
	check(ZYRUN_SIGCONT == 18 && ZYRUN_SIGSTOP == 19 && ZYRUN_SIGTSTP == 20 && ZYRUN_SIGTTIN == 21 &&
	      ZYRUN_SIGTTOU == 22 && ZYRUN_SIGCHLD == 17, "the five and SIGCHLD are the kernel's numbers");
	check(answer(plain, nplain, 424, ME) == EPERM_ && answer2(plain, nplain, 424, 3, 18) == EPERM_,
	      "pidfd_send_signal, whatever its signal: never");
	/* prctl(PR_SET_PDEATHSIG, signal): the signal a parent's end sends */
	ok = 1;
	for (j = 0; j < (int)(sizeof STOPS / sizeof STOPS[0]); j++)
		if (answer2(plain, nplain, 167, 1, STOPS[j].sig) != EPERM_ || answer2(net, nnet, 167, 1, STOPS[j].sig) != EPERM_) ok = 0;
	for (j = 0; j < (int)(sizeof GOES / sizeof GOES[0]); j++)
		if (answer2(plain, nplain, 167, 1, GOES[j].sig) != ALLOW) ok = 0;
	check(ok && zyrun_aarch64.prctl == 167 && ZYRUN_PR_SET_PDEATHSIG == 1,
	      "prctl PR_SET_PDEATHSIG with one of the five: EPERM; with SIGTERM, SIGKILL or none it goes on");
	check(answer2(plain, nplain, 167, 15, 18) == ALLOW && answer2(plain, nplain, 167, 38, 1) == ALLOW &&
	      answer2(plain, nplain, 167, 22, 2) == ALLOW && answer2(plain, nplain, 167, 4, 19) == ALLOW,
	      "every other prctl goes on, whatever its second argument: a thread's name, no_new_privs, a filter");
	/* timer_create(clock, sigevent, id): no structure, or none of it */
	check(answer_wide(plain, nplain, 107, 0, 0) == ALLOW && answer_wide(net, nnet, 107, 0, 0) == ALLOW &&
	      zyrun_aarch64.timer_create == 107,
	      "timer_create with no structure for its signal (NULL): SIGALRM, and it goes on");
	check(answer_wide(plain, nplain, 107, 0x1000, 0) == EPERM_ && answer_wide(plain, nplain, 107, 0, 1) == EPERM_ &&
	      answer_wide(plain, nplain, 107, 0xfffff000u, 0x0000ffffu) == EPERM_ && answer_wide(net, nnet, 107, 8, 0) == EPERM_,
	      "with a structure, which could name SIGCONT and which a filter cannot read: EPERM; a pointer whose "
	      "low word alone is nothing is a pointer");
	check(answer(plain, nplain, 110, 0) == ALLOW && answer(plain, nplain, 103, 0) == ALLOW &&
	      answer(plain, nplain, 85, 0) == ALLOW && answer(plain, nplain, 86, 0) == ALLOW,
	      "a timer set or read, setitimer and a timerfd go on");

	printf("limits and the scheduler: the app's own process alone\n");
	for (i = 0; i < 5; i++) {
		uint32_t nr = OWN[i].nr;

		snprintf(what, sizeof what, "%s for its own id and for 0 goes on; for 1, -1 and another id: EPERM",
		         OWN[i].name);
		check(answer(plain, nplain, nr, ME) == ALLOW && answer(plain, nplain, nr, 0) == ALLOW &&
		      answer(net, nnet, nr, ME) == ALLOW && answer(net, nnet, nr, 0) == ALLOW &&
		      answer(plain, nplain, nr, 1) == EPERM_ && answer(plain, nplain, nr, 0xffffffffu) == EPERM_ &&
		      answer(plain, nplain, nr, ME + 1) == EPERM_ && answer(net, nnet, nr, 1) == EPERM_ &&
		      answer(other, nother, nr, ME) == EPERM_ && zyrun_aarch64.own[i] == nr, what);
	}
	check(answer2(plain, nplain, SETPRIORITY, 0, 0) == ALLOW &&
	      answer2(plain, nplain, SETPRIORITY, 0, ME) == ALLOW && answer2(net, nnet, SETPRIORITY, 0, ME) == ALLOW,
	      "setpriority of a process (PRIO_PROCESS), for 0 and for its own id, goes on");
	check(answer2(plain, nplain, SETPRIORITY, 0, 1) == EPERM_ &&
	      answer2(plain, nplain, SETPRIORITY, 0, ME + 1) == EPERM_ &&
	      answer2(net, nnet, SETPRIORITY, 0, 1) == EPERM_ && answer2(other, nother, SETPRIORITY, 0, ME) == EPERM_,
	      "for init and for another id: EPERM");
	check(answer2(plain, nplain, SETPRIORITY, 1, 0) == EPERM_ && answer2(plain, nplain, SETPRIORITY, 2, 0) == EPERM_ &&
	      answer2(plain, nplain, SETPRIORITY, 1, ME) == EPERM_ && answer2(plain, nplain, SETPRIORITY, 3, ME) == EPERM_ &&
	      answer2(net, nnet, SETPRIORITY, 2, 0) == EPERM_ && zyrun_aarch64.setpriority == SETPRIORITY,
	      "and of a group (PRIO_PGRP) or a user (PRIO_USER), its own too: EPERM");

	printf("a new process or thread\n");
	check(answer(plain, nplain, CLONE, THREAD_FLAGS) == ALLOW && answer(net, nnet, CLONE, THREAD_FLAGS) == ALLOW &&
	      answer(plain, nplain, CLONE, FORK_FLAGS) == ALLOW && answer(plain, nplain, CLONE, 0x11) == ALLOW &&
	      zyrun_aarch64.clone == CLONE,
	      "clone with a thread's flags, a fork's, and SIGCHLD alone goes on");
	ok = 1;
	for (i = 0; i < (int)(sizeof NEW / sizeof NEW[0]); i++) {
		if (answer(plain, nplain, CLONE, NEW[i].flag) == EPERM_ &&
		    answer(plain, nplain, CLONE, NEW[i].flag | 0x11) == EPERM_ &&
		    answer(plain, nplain, CLONE, NEW[i].flag | THREAD_FLAGS) == EPERM_ &&
		    answer(net, nnet, CLONE, NEW[i].flag | FORK_FLAGS) == EPERM_)
			continue;
		printf("       clone with %s is not answered EPERM\n", NEW[i].name);
		ok = 0;
	}
	check(ok, "clone with any of the eight namespace flags, CLONE_NEWUSER among them, alone or with others: EPERM");
	check(answer(plain, nplain, CLONE, 0x7e020080u) == EPERM_ && ZYRUN_CLONE_NEW == 0x7e020080u,
	      "and with all eight");
	/* The low byte of the flags: the signal the parent is sent at the
	 * child's end. None (a thread) or SIGCHLD (a fork), and no other. */
	ok = 1;
	for (i = 0; i < 256; i++) {
		uint32_t want = i == 0 || i == 17 ? ALLOW : EPERM_;

		if (answer(plain, nplain, CLONE, (uint32_t)i) == want &&
		    answer(net, nnet, CLONE, 0x00000100u | (uint32_t)i) == want &&
		    answer(plain, nplain, CLONE, (THREAD_FLAGS & ~0xffu) | (uint32_t)i) == want)
			continue;
		printf("       clone with %d as the signal for its parent is not answered %s\n", i,
		       want == ALLOW ? "by going on" : "EPERM");
		ok = 0;
	}
	check(ok && ZYRUN_CLONE_SIGNAL == 0xffu,
	      "clone with a signal for its parent other than none or SIGCHLD (SIGCONT, a stop, any of the 254): EPERM");
	check(answer(plain, nplain, CLONE3, 0) == ENOSYS_ && answer(net, nnet, CLONE3, 0) == ENOSYS_ &&
	      answer2(plain, nplain, CLONE3, 0x10000000, 88) == ENOSYS_ && ZYRUN_NR_CLONE3 == CLONE3,
	      "clone3, whose flags a filter cannot read: ENOSYS, so the C library goes on to clone");

	printf("a file's owner, and a terminal\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof FCNTL_NEVER / sizeof FCNTL_NEVER[0]); i++) {
		if (by_command(plain, nplain, net, nnet, FCNTL, FCNTL_NEVER[i].cmd, EPERM_)) continue;
		printf("       fcntl %s is not answered EPERM\n", FCNTL_NEVER[i].name);
		ok = 0;
	}
	check(ok, "fcntl F_SETOWN, F_SETOWN_EX and F_SETSIG: EPERM");
	ok = zyrun_aarch64.fcntl == FCNTL;
	for (i = 0; i < (int)(sizeof FCNTL_FINE / sizeof FCNTL_FINE[0]); i++) {
		if (by_command(plain, nplain, net, nnet, FCNTL, FCNTL_FINE[i].cmd, ALLOW)) continue;
		printf("       fcntl %s does not go on\n", FCNTL_FINE[i].name);
		ok = 0;
	}
	check(ok, "every other fcntl goes on: flags, locks, F_GETOWN, F_DUPFD_CLOEXEC, seals");
	ok = 1;
	for (i = 0; i < (int)(sizeof IOCTL_NEVER / sizeof IOCTL_NEVER[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, IOCTL_NEVER[i].cmd, EPERM_)) continue;
		printf("       ioctl %s is not answered EPERM\n", IOCTL_NEVER[i].name);
		ok = 0;
	}
	check(ok, "ioctl FIOSETOWN and SIOCSPGRP (an owner), TIOCSTI and TIOCLINUX (a terminal's input): EPERM");
	ok = zyrun_aarch64.ioctl == IOCTL;
	for (i = 0; i < (int)(sizeof IOCTL_FINE / sizeof IOCTL_FINE[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, IOCTL_FINE[i].cmd, ALLOW)) continue;
		printf("       ioctl %s does not go on\n", IOCTL_FINE[i].name);
		ok = 0;
	}
	check(ok, "every other ioctl goes on: a terminal's size, FIONREAD, the screen's, the pad's, the sound's, "
	          "a DMA buffer's, a heap's, a fence's, Mali's");

	printf("the sound card's mixer\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof SND_NEVER / sizeof SND_NEVER[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, SND_NEVER[i].cmd, EPERM_)) continue;
		printf("       ioctl %s is not answered EPERM\n", SND_NEVER[i].name);
		ok = 0;
	}
	check(ok, "a control set, locked, made, replaced or taken away, and its scale changed: EPERM, for every app");
	ok = 1;
	for (i = 0; i < (int)(sizeof SND_FINE / sizeof SND_FINE[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, SND_FINE[i].cmd, ALLOW)) continue;
		printf("       ioctl %s does not go on\n", SND_FINE[i].name);
		ok = 0;
	}
	check(ok, "the control node's other ioctls go on: what alsa-lib asks before it opens a PCM (its version, "
	          "the card, the preferred subdevice), a control read, and a number of another type or size");
	check(ZYRUN_SND_ELEM_WRITE == 0xc4c85513u && ZYRUN_SND_ELEM_LOCK == 0x40405514u &&
	      ZYRUN_SND_ELEM_ADD == 0xc1105517u && ZYRUN_SND_ELEM_REPLACE == 0xc1105518u &&
	      ZYRUN_SND_ELEM_REMOVE == 0xc0405519u && ZYRUN_SND_TLV_WRITE == 0xc008551bu &&
	      ZYRUN_SND_TLV_COMMAND == 0xc008551cu, "the seven are the kernel's numbers (sound/asound.h, 64-bit)");

	printf("the pad\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof PAD_NEVER / sizeof PAD_NEVER[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, PAD_NEVER[i].cmd, EPERM_)) continue;
		printf("       ioctl %s is not answered EPERM\n", PAD_NEVER[i].name);
		ok = 0;
	}
	check(ok, "every ioctl of the pad's with the write direction, whatever its number and size: the pad grabbed "
	          "(EVIOCGRAB), an effect for its motor (EVIOCSFF, EVIOCRMFF), another key (EVIOCSKEYCODE), an "
	          "axis's range (EVIOCSABS), the repeat (EVIOCSREP), a number no kernel has yet: EPERM, for every app");
	ok = 1;
	for (i = 0; i < (int)(sizeof PAD_FINE / sizeof PAD_FINE[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, PAD_FINE[i].cmd, ALLOW)) continue;
		printf("       ioctl %s does not go on\n", PAD_FINE[i].name);
		ok = 0;
	}
	check(ok, "the three of the caller's own file go on (EVIOCSCLOCKID, EVIOCSMASK, EVIOCREVOKE), and every "
	          "ioctl that reads the pad: what it can do, its name, its keys, an axis, its slots; and a command "
	          "that only shares a refused one's number");
	/* 256 numbers and three sizes of each: the whole class but the three */
	ok = 1;
	for (i = 0; i < 256 && ok; i++) {
		static const uint32_t sizes[] = { 0x0000, 0x0004, 0x3fff };
		int k;

		for (k = 0; k < 3; k++) {
			uint32_t w = 0x40004500u | (sizes[k] << 16) | (uint32_t)i, rw = w | 0x80000000u, r = rw & ~0x40000000u;
			int own = w == ZYRUN_EVIOCREVOKE || w == ZYRUN_EVIOCSCLOCKID || w == ZYRUN_EVIOCSMASK;

			if (answer2(plain, nplain, IOCTL, 3, w) != (own ? ALLOW : EPERM_) ||
			    answer2(plain, nplain, IOCTL, 3, rw) != EPERM_ || answer2(net, nnet, IOCTL, 3, r) != ALLOW) {
				printf("       type 'E', number 0x%02x, size 0x%x is not answered by its direction\n", i,
				       (unsigned)sizes[k]);
				ok = 0;
			}
		}
	}
	check(ok, "all 256 numbers of the pad's type, with no size, an int's and the largest: refused with the "
	          "write bit, with and without the read bit, and let through with the read bit alone");
	check(answer2(plain, nplain, FCNTL, 3, 0x40304580) == ALLOW && answer2(plain, nplain, 63, 3, 0x40044590) == ALLOW &&
	      answer2(plain, nplain, 63, 3, 0xc4c85513) == ALLOW &&
	      ZYRUN_EVIOC_WRITE == (0x40304580u & ZYRUN_EVIOC_WRITE_MASK) &&
	      ZYRUN_EVIOC_WRITE == (0x401845ffu & ZYRUN_EVIOC_WRITE_MASK) &&
	      ZYRUN_EVIOCREVOKE == 0x40044591u && ZYRUN_EVIOCSMASK == 0x40104593u && ZYRUN_EVIOCSCLOCKID == 0x400445a0u,
	      "each is an ioctl's command alone: the same number as another call's second argument goes on");

	printf("the frame buffer\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof FB_NEVER / sizeof FB_NEVER[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, FB_NEVER[i].cmd, EPERM_)) continue;
		printf("       ioctl %s is not answered EPERM\n", FB_NEVER[i].name);
		ok = 0;
	}
	check(ok, "another mode (FBIOPUT_VSCREENINFO), a pan (FBIOPAN_DISPLAY), the screen off (FBIOBLANK), its "
	          "colors (FBIOPUTCMAP), a cursor, its fixed facts, a wait for the blank: EPERM, for every app");
	check(by_command(plain, nplain, net, nnet, IOCTL, 0x4600, ALLOW) && ZYRUN_FBIOGET_VSCREENINFO == 0x4600u,
	      "the mode as it is (FBIOGET_VSCREENINFO), the one call SDL's driver makes on the node: goes on");
	/* 256 numbers, bare and under each direction with three sizes: the
	 * whole class but the one */
	ok = 1;
	for (i = 0; i < 256 && ok; i++) {
		static const uint32_t dirs[] = { 0x00000000u, 0x40000000u, 0x80000000u, 0xc0000000u };
		static const uint32_t sizes[] = { 0x0000, 0x0004, 0x3fff };
		int d, k;

		for (d = 0; d < 4; d++)
			for (k = 0; k < 3; k++) {
				uint32_t cmd = dirs[d] | (sizes[k] << 16) | 0x4600u | (uint32_t)i;
				uint32_t want = cmd == ZYRUN_FBIOGET_VSCREENINFO ? ALLOW : EPERM_;

				if (answer2(plain, nplain, IOCTL, 3, cmd) == want && answer2(net, nnet, IOCTL, 3, cmd) == want)
					continue;
				printf("       type 'F', number 0x%02x, direction 0x%x, size 0x%x is not answered %s\n", i,
				       (unsigned)(dirs[d] >> 30), (unsigned)sizes[k], want == ALLOW ? "by going on" : "EPERM");
				ok = 0;
			}
	}
	check(ok, "all 256 numbers of the frame buffer's type, bare and under every direction, with no size, an "
	          "int's and the largest: refused, all but the one");
	ok = 1;
	for (i = 0; i < (int)(sizeof FB_FINE / sizeof FB_FINE[0]); i++) {
		if (by_command(plain, nplain, net, nnet, IOCTL, FB_FINE[i].cmd, ALLOW)) continue;
		printf("       ioctl %s does not go on\n", FB_FINE[i].name);
		ok = 0;
	}
	check(ok, "a call of another type that only has 0x46 as its number or in its size goes on: the screen's, "
	          "the sound's, the pad's, a terminal's");
	check(answer2(plain, nplain, FCNTL, 3, 0x4601) == ALLOW && answer2(plain, nplain, 63, 3, 0x4606) == ALLOW &&
	      (0x4601u & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE && (0x40044620u & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE,
	      "each is an ioctl's command alone: the same number as another call's second argument goes on");

	printf("a socket\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof families / sizeof families[0]); i++)
		if (answer(plain, nplain, SOCKET, families[i]) != EPERM_) ok = 0;
	check(ok, "with no internet permission none: local (1), internet (2, 10), netlink (16), packet (17)");
	check(answer(net, nnet, SOCKET, 2) == ALLOW && answer(net, nnet, SOCKET, 10) == ALLOW,
	      "with it, AF_INET (2) and AF_INET6 (10) go on");
	check(answer(net, nnet, SOCKET, 1) == EPERM_ && answer(net, nnet, SOCKET, 16) == EPERM_ &&
	      answer(net, nnet, SOCKET, 17) == EPERM_ && answer(net, nnet, SOCKET, 38) == EPERM_ &&
	      answer(net, nnet, SOCKET, 0) == EPERM_,
	      "and still no local, netlink, packet or kernel crypto socket");
	check(zyrun_aarch64.socket == SOCKET, "socket is 198");
	/* socketpair(family, type, protocol, pair): the type under its flags */
	check(answer2(plain, nplain, 199, 1, 1) == ALLOW && answer2(plain, nplain, 199, 1, 5) == ALLOW &&
	      answer2(net, nnet, 199, 1, 1) == ALLOW && answer2(plain, nplain, 199, 1, 1 | 02000000) == ALLOW &&
	      answer2(plain, nplain, 199, 1, 5 | 04000 | 02000000) == ALLOW && zyrun_aarch64.socketpair == 199,
	      "a pair of local sockets joined to each other, a stream or a sequenced packet, with SOCK_CLOEXEC and "
	      "SOCK_NONBLOCK too: goes on");
	ok = 1;
	for (i = 0; i < 16; i++) {
		uint32_t want = i == 1 || i == 5 ? ALLOW : EPERM_;

		if (answer2(plain, nplain, 199, 1, (uint32_t)i) != want || answer2(net, nnet, 199, 1, (uint32_t)i | 02000000) != want ||
		    answer2(plain, nplain, 199, 2, (uint32_t)i | 04000) != want)
			ok = 0;
	}
	check(ok && answer2(plain, nplain, 199, 1, 2) == EPERM_ && answer2(net, nnet, 199, 1, 2 | 02000000) == EPERM_,
	      "a datagram pair (2), which can be sent to any address and joined again, a raw one and every other "
	      "type: EPERM, with the internet permission too");
	check(answer(plain, nplain, 200, 3) == EPERM_ && answer(net, nnet, 200, 3) == ALLOW && zyrun_aarch64.bind == 200,
	      "bind, a name for a socket: EPERM with no internet permission, where the one socket an app has is "
	      "such a pair; with it, an internet socket is named");
	check(answer(plain, nplain, 203, 3) == ALLOW && answer(plain, nplain, 206, 3) == ALLOW &&
	      answer(plain, nplain, 211, 3) == ALLOW && answer(plain, nplain, 212, 3) == ALLOW,
	      "what goes over a pair goes on: connect, sendto, sendmsg, recvmsg");

	/* futex(word, command, ...): the command under its two flags, for a word
	 * of this process alone (128) and for the wall clock (256) */
	printf("a lock's wait and its wake\n");
	ok = 1;
	for (i = 0; i < 4; i++) {
		static const uint32_t FLAGS[] = { 0, 128, 256, 128 | 256 };

		for (j = 0; j < 128; j++) {
			int goes = j == 0 || j == 1 || j == 3 || j == 4 || j == 5 || j == 9 || j == 10;
			uint32_t want = goes ? ALLOW : ENOSYS_, op = (uint32_t)j | FLAGS[i];

			if (answer2(plain, nplain, FUTEX, 0, op) == want && answer2(net, nnet, FUTEX, 0, op) == want &&
			    answer_wide(plain, nplain, FUTEX, op, 1) == want && answer2(older, nolder, FUTEX, 0, op) == want)
				continue;
			printf("       futex command %d with flags %u is not answered %s\n", j, (unsigned)FLAGS[i],
			       goes ? "by the kernel" : "ENOSYS");
			ok = 0;
		}
	}
	check(ok && zyrun_aarch64.futex == FUTEX,
	      "futex's waits, its wakes and its two moves of who waits (0, 1, 3, 4, 5, 9, 10), which is what an app's "
	      "libraries ask, go on with each of its flags; every other of the first 128 commands: ENOSYS, as a kernel "
	      "without it answers");
	check(answer2(plain, nplain, FUTEX, 0, 512) == ENOSYS_ && answer2(plain, nplain, FUTEX, 0, 0xffffffffu) == ENOSYS_ &&
	      answer2(net, nnet, FUTEX, 0, 0x80000001u) == ENOSYS_,
	      "and one with a bit no kernel knows: ENOSYS");

	/* recvfrom(socket, buffer, size, flags, ...), recvmsg(socket, message,
	 * flags) and recvmmsg(socket, messages, how many, flags, ...) */
	printf("what is received is taken\n");
	ok = 1;
	for (i = 0; i < 3; i++) {
		static const struct { const char *name; uint32_t nr; int flags_at; } RECV[] = {
			{ "recvfrom", 207, 3 }, { "recvmsg", 212, 2 }, { "recvmmsg", 243, 3 },
		};

		for (j = 0; j < 32; j++) {
			uint32_t bit = (uint32_t)1 << j, want = bit == 2 ? EPERM_ : ALLOW;

			if (answer_at(plain, nplain, RECV[i].nr, RECV[i].flags_at, bit, 0) == want &&
			    answer_at(net, nnet, RECV[i].nr, RECV[i].flags_at, bit, 0) == want &&
			    answer_at(plain, nplain, RECV[i].nr, RECV[i].flags_at, bit | 2, 0) == EPERM_ &&
			    answer_at(net, nnet, RECV[i].nr, RECV[i].flags_at, bit | 2, 0) == EPERM_)
				continue;
			printf("       %s with flags 0x%x\n", RECV[i].name, (unsigned)bit);
			ok = 0;
		}
		/* The flags alone are looked at: a size or a socket of 2 is no flag */
		if (answer_at(plain, nplain, RECV[i].nr, RECV[i].flags_at, 0, 0xffffffffu) != ALLOW ||
		    answer_at(net, nnet, RECV[i].nr, RECV[i].flags_at, 0, 2) != ALLOW || zyrun_aarch64.recv[i].nr != RECV[i].nr)
			ok = 0;
	}
	check(ok, "recvfrom (which recv is), recvmsg and recvmmsg go on with every flag but MSG_PEEK, which is answered "
	          "EPERM, alone and beside each other flag, with and without the internet permission");

	printf("bytes from one file to another\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof MOVES / sizeof MOVES[0]); i++) {
		if (answer(plain, nplain, MOVES[i].nr, 0) == ENOSYS_ && answer(net, nnet, MOVES[i].nr, 3) == ENOSYS_ &&
		    answer(older, nolder, MOVES[i].nr, 0) == ENOSYS_)
			continue;
		printf("       %s (%u) is not answered ENOSYS\n", MOVES[i].name, (unsigned)MOVES[i].nr);
		ok = 0;
	}
	check(ok, "sendfile, vmsplice, splice, tee and copy_file_range: ENOSYS, so a library that knows them goes on to "
	          "read and write");
	ok = 1;
	for (i = 0; i < (int)(sizeof COPIES / sizeof COPIES[0]); i++) {
		if (answer(plain, nplain, COPIES[i].nr, 0) == ALLOW && answer(net, nnet, COPIES[i].nr, 3) == ALLOW) continue;
		printf("       %s (%u) does not go on\n", COPIES[i].name, (unsigned)COPIES[i].nr);
		ok = 0;
	}
	check(ok, "what copies a file goes on: read, write and their like at a place and in parts");

	printf("shared memory and semaphores, which the sound's mix is made of\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof MIX / sizeof MIX[0]); i++)
		if (answer(plain, nplain, MIX[i].nr, 1024) != ALLOW || answer(net, nnet, MIX[i].nr, 0) != ALLOW) {
			printf("       %s does not go on\n", MIX[i].name);
			ok = 0;
		}
	check(ok, "semget, semop, semctl, shmget, shmat, shmctl and shmdt go on: whoever starts the app removes "
	          "what it left of them");

	printf("a call newer than the list\n");
	check(answer(plain, nplain, ZYRUN_NR_NEWEST, 0) == ALLOW && answer(plain, nplain, ZYRUN_NR_NEWEST + 1, 0) == ENOSYS_ &&
	      answer(net, nnet, ZYRUN_NR_NEWEST + 1, 0) == ENOSYS_ && answer(plain, nplain, 1000, 0) == ENOSYS_ &&
	      answer(plain, nplain, 0x40000000u | 63, 0) == ENOSYS_ && answer(plain, nplain, 0xffffffffu, 0) == ENOSYS_ &&
	      zyrun_aarch64.newest == ZYRUN_NR_NEWEST && ZYRUN_NR_NEWEST == 471,
	      "a number above the newest call the lists were written against (471, Linux 7.1): ENOSYS, as an older "
	      "kernel answers it; the newest itself goes on");
	ok = 1;
	for (i = 0; i < zyrun_aarch64.nnever; i++)
		if (zyrun_aarch64.never[i] > ZYRUN_NR_NEWEST) ok = 0;
	check(ok && CLONE3 <= ZYRUN_NR_NEWEST, "and every call the lists name is at or under it: refused by its own rule");

	printf("every other call goes on\n");
	ok = 1;
	for (i = 0; i < (int)(sizeof ORDINARY / sizeof ORDINARY[0]); i++) {
		if (answer(plain, nplain, ORDINARY[i].nr, 0) == ALLOW &&
		    answer(net, nnet, ORDINARY[i].nr, 1) == ALLOW)
			continue;
		printf("       %s (%u) does not go on\n", ORDINARY[i].name, (unsigned)ORDINARY[i].nr);
		ok = 0;
	}
	check(ok, "read, write, openat, close, mmap, futex, execve, ioctl, fcntl, exit_group and their like");

	printf("another architecture\n");
	c = call_of(ARM, 63, 0, 0);
	ok = run(plain, nplain, &c) == KILL && run(net, nnet, &c) == KILL;
	c = call_of(X86_64, 63, 0, 0);
	ok = ok && run(plain, nplain, &c) == KILL;
	c = call_of(0, 129, ME, 0);
	ok = ok && run(plain, nplain, &c) == KILL;
	check(ok, "a 32-bit program's call, or any that is not aarch64's, ends the process, whatever its number");
	/* A kernel before Linux 4.14, which does not know that answer: the same
	 * filter with the thread's end in its place, and nothing else changed */
	c = call_of(ARM, 63, 0, 0);
	ok = nolder == nplain && run(older, nolder, &c) == KILL_THREAD;
	c = call_of(0, 129, ME, 0);
	ok = ok && run(older, nolder, &c) == KILL_THREAD;
	for (i = 0, j = 0; ok && i < nolder; i++) {
		if (memcmp(&older[i], &plain[i], sizeof older[i]) == 0) continue;
		if (older[i].code != plain[i].code || older[i].k != KILL_THREAD || plain[i].k != KILL) ok = 0;
		j++;
	}
	check(ok && j == 1 && ZYRUN_RET_KILL == KILL && ZYRUN_RET_KILL_THREAD == KILL_THREAD,
	      "on a kernel that does not know that answer, the thread that made the call ends and the call is "
	      "never made: the same filter but for that one answer");
	c = call_of(AARCH64, 63, 0, 0);
	check(run(older, nolder, &c) == ALLOW && answer(older, nolder, 40, 0) == EPERM_ &&
	      answer2(older, nolder, IOCTL, 3, 0x4606) == EPERM_ && answer(older, nolder, SOCKET, 2) == EPERM_,
	      "and it refuses and lets through what the other does");
	check(zyrun_aarch64.arch == AARCH64, "the handhelds' is AUDIT_ARCH_AARCH64");
}

static void closed_libraries(void)
{
	check(zyrun_closed_library("libmali.so.0.32.0", "/boot/closed/c281fdb19a4384e4-libmali.so.0.32.0") &&
	      zyrun_closed_library("libEGL.so", "/boot/closed/cd2a2ce9b2593eb9-libEGL.so") &&
	      zyrun_closed_library("libpvrNULL_WSEGL.so", "/boot/closed/6313de319dac321e-libpvrNULL_WSEGL.so"),
	      "the library's own link names its copy on the boot partition");
	check(!zyrun_closed_library("libgbm.so.1", "libmali.so.0.32.0") &&
	      !zyrun_closed_library("libEGL.so.1", "/boot/closed/cd2a2ce9b2593eb9-libEGL.so") &&
	      !zyrun_closed_library("libEGL.so", "/boot/cd2a2ce9b2593eb9-libEGL.so") &&
	      !zyrun_closed_library("libEGL.so", "/boot/closed/../cd2a2ce9b2593eb9-libEGL.so") &&
	      !zyrun_closed_library("libEGL.so", "/boot/closed/cd2a2ce9b2593ebz-libEGL.so") &&
	      !zyrun_closed_library("libEGL.so", "/boot/closed/cd2a2ce9b2593eb-libEGL.so") &&
	      !zyrun_closed_library("libEGL.so", "/boot/closed/") &&
	      !zyrun_closed_library("libEGL.so/other", "/boot/closed/cd2a2ce9b2593eb9-libEGL.so/other") &&
	      !zyrun_closed_library("rgx.fw.22.102.54.38", "/boot/closed/262026355671bc0f-rgx.fw.22.102.54.38"),
	      "no aliases, other paths, wrong sums, folders or firmware");
}

int main(void)
{
	closed_libraries();
	command_lines();
	probe_words();
	levels();
	proc_in_the_box();
	tasks();
	card();
	sound_nodes();
	filter();
	printf("zyrun: %d failed\n", fails);
	return fails != 0;
}
