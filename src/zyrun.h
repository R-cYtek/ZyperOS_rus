/* SPDX-License-Identifier: GPL-3.0-only */
/* An app's box (tools/zyrun.c): the parts of it that need no handheld and no
 * Linux, so that a computer checks them (tools/zyrun-check.c). Its command
 * line read into a plan, and its system call filter built as an array, the
 * same bytes on the handheld as in the check.
 *
 * Why an app has a box: an app comes from someone else, a maker the player
 * does not know, and runs as root as everything on the handheld does (the
 * card's exFAT is root's alone, and so are the screen's, the sound's and the
 * pad's device nodes). So zyrun takes away what root can do before the app
 * is there: a root of its own with nothing in it but the system's libraries,
 * the app's pack and the app's folder; no capability, for good; and a filter
 * on the system calls that would still reach outside (a signal to another
 * process, a socket, a mount). The app then runs as any Linux program does
 * and knows nothing of it. */
#ifndef ZYRUN_H
#define ZYRUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* zyrun's own status, for every step of its own that fails, a command line
 * it does not take among them: the one env, chroot and timeout end with when
 * they, not the program they start, fail. The app never started then. Any
 * other status is the app's own. */
#define ZYRUN_FAILED 125

/* ---- The command line ----
 *
 *   zyrun [--net] [--folder SRC NAME]... [--cache DIR]
 *         [--cards STAGE [--send]] [--eq SHARE CONF HOOK] [--rumble DIR [--motor]]
 *         [--keys FILE] [--fb] --app DIR --data DIR -- /app/PROGRAM [ARGS...]
 *   zyrun --probe --kernel LEVEL [--box VERSION]
 *
 * --app: the pack's folder, /app in the box, read only. --data: the app's
 * own folder, /data. --cache: what it can make again, /cache. --folder: a
 * folder of the card the app asked for or the player picked for it, at
 * /media/NAME. --net: the internet permission.
 * --cards: the stage the cards' keeper holds for an app with the card
 * permission ("A card in the box" below), at ZYRUN_STAGE, with ZYRUN_CARD
 * and ZYRUN_CARD2 the cards on it and the two pipes the app asks the system
 * for a change at a card's top by. --eq: the three files a port's sound goes
 * through the player's equalizer by (sd/zyperos/eq-port.sh), each read only
 * where the plugin and alsa-lib look for it. --rumble: the folder with the
 * pipe an app asks the system for the motor by ("The motor" below), for an
 * app that asked for rumble and was allowed it. --keys: a script for the
 * buttons ("A script" below), with --cache. --fb: the frame buffer's node,
 * read ("The device nodes" below), on a handheld whose SDL asks it for the
 * screen's size. After "--" the program as the box sees it, with its
 * arguments as they are. --probe starts no app ("Whether a box can be made
 * here" below). */

/* The most card folders one app has: its manifest's and the four the
 * player may pick for it */
#define ZYRUN_FOLDERS 8

/* Where the box has the cards of an app with the card permission. Neither
 * name is a card folder's (zyrun_parse refuses it as a NAME). */
#define ZYRUN_CARD        "/media/Card"
#define ZYRUN_CARD2       "/media/Card 2"
/* The cards' stage, and the folder of it each card is on: ZYRUN_CARD and
 * ZYRUN_CARD2 are links to those folders. The system card is on its folder
 * for as long as the app runs; the second card's folder is the card while
 * one is in and an empty folder of the stage's while none is, and is there
 * only on a handheld with a second slot. */
#define ZYRUN_STAGE       "/media/.cards"
#define ZYRUN_STAGE_CARD  "1"
#define ZYRUN_STAGE_CARD2 "2"
/* What the two links say: those folders, from the links' own */
#define ZYRUN_CARD_LINK   ".cards/" ZYRUN_STAGE_CARD
#define ZYRUN_CARD2_LINK  ".cards/" ZYRUN_STAGE_CARD2
/* The two pipes on the stage an app asks the system for a change at a
 * card's top or in Bios by, and is answered by (src/cardask.h): the first
 * another user's with only the bit that lets everyone else write, the
 * second another user's with only the bit that lets everyone else read,
 * on a stage the box has read only. ZY_CARD_ASK and ZY_CARD_SAID in the
 * box name them, and a stage with no such pipes gives neither. */
#define ZYRUN_ASK_PIPE    "ask"
#define ZYRUN_SAID_PIPE   "said"
#define ZYRUN_ASK         ZYRUN_STAGE "/" ZYRUN_ASK_PIPE
#define ZYRUN_SAID        ZYRUN_STAGE "/" ZYRUN_SAID_PIPE

/* The equalizer's three files in the box: the launcher's bands and the
 * boost's gain, where the plugin opens them (src/eqdsp.h's EQ_SHARE_PATH);
 * and the app's ALSA PCMs with the hook that loads them, where launch.sh's
 * port_chain writes a port's, since the hook names the PCMs by that path */
#define ZYRUN_EQ_SHARE "/run/zyperos/eq"
#define ZYRUN_EQ_CONF  "/tmp/zyperos_port_eq.conf"
#define ZYRUN_EQ_HOOK  "/tmp/zyperos_port_eq.hook"

/* Where an app says it is to be kept awake (the SDK's zy_keep_awake): a
 * file of the box's own /tmp, in RAM, whose time the library moves while
 * the app shows frames. portkeys reads it from outside, through the app's
 * root in /proc (tools/portkeys.c, awake_look). ZY_AWAKE in the box. */
#define ZYRUN_AWAKE "/tmp/.zy-awake"

/* Where an app says it wants the network (the SDK's zy_net_wanted): a file
 * of the box's own /tmp that is there while it does. portkeys looks for it
 * the same way as it opens the in-game menu (net_wanted), which then has
 * Turn On Wi-Fi. ZY_NET_WANTED in the box, only for an app with the
 * internet. */
#define ZYRUN_NET_WANTED "/tmp/.zy-net-wanted"

/* ---- A script ----
 *
 * The SDK's library drives an app with no hand on it from a file of steps
 * (ZY_KEYS: sdk/src/keys.c), and on a handheld it reads such a file only
 * from a file system the app has read only, outside its pack: a script is
 * the system's to give. --keys is how it gives one: the file bound read
 * only at ZYRUN_KEYS, with ZY_KEYS naming it and ZY_SHOTS the folder
 * ZYRUN_SHOTS of the app's cache, which is made, for the pictures the
 * script asks for. For the catalog's start test of a pack (zyapp start
 * --keys) and nothing else: no start from the shelf gives one
 * (sd/zyperos/launch.sh's run_app has no such word), and without --keys
 * neither variable is the starter's. */
#define ZYRUN_KEYS       "/run/zyperos/keys"

/* The certificates the system trusts, for an app with the internet
 * permission (--ca FILE, with --net): the system's one file, bound here
 * read only, with ZY_CA_FILE naming it (zy_ca_file). The system's own file
 * is on the card and not in /etc/ssl, which the image has; a box without
 * --net has neither. */
#define ZYRUN_CA         "/etc/zyperos-ca.pem"
#define ZYRUN_SHOTS_NAME "shots"
#define ZYRUN_SHOTS      "/cache/" ZYRUN_SHOTS_NAME

/* ---- The motor ----
 *
 * A motor is run by a write to the pad (force feedback), and the pad is
 * never an app's to write: a write to it is a press ("The device nodes"
 * below). So the system runs the motor for an app, from outside its box:
 * portkeys, which is beside every app (tools/portkeys.c, tools/pkrumble.h).
 *
 * What goes between them is a pipe with a name. Whoever starts the app
 * makes a folder for this run with the pipe ZYRUN_RUMBLE_PIPE in it
 * (launch.sh's run_app), and portkeys reads it. With --rumble the folder is
 * in the box at ZYRUN_RUMBLE_DIR, read only, and the pipe is given to
 * ZYRUN_INPUT_OWNER, who is not the app, with only the write bit of
 * everyone else: user 0 with no capability writes it and can neither read
 * it, change its mode nor put another file in its place. Every app has it
 * where there is a portkeys to read it: it is the app's one pipe to
 * portkeys, and ZY_PAUSED in the box names it for the second word below.
 * ZY_RUMBLE names it too, for an app that was allowed the motor (--motor)
 * and for no other; without --rumble there is no pipe and neither name.
 *
 * What an app writes is a wish, ZYRUN_RUMBLE_RECORD bytes at a time: the
 * mark, a strength from 0 to 100, and a length in milliseconds, its low
 * byte first, ZYRUN_RUMBLE_MS_MOST at the most; a strength or a length of 0
 * is a stop. One write of one record is whole or not at all (it is far
 * under PIPE_BUF). Anything else in the pipe is dropped by its reader. The
 * wish is all an app has: the player's level, how often the motor changes
 * and how long it runs are the system's (tools/pkrumble.h), and the motor
 * stops when the app is stopped or ends, whatever it last wished. The SDK's
 * library writes the same record (sdk/src/internal.h's ZY__RUMBLE_*), and
 * make check-sdk hands what it wrote to the system's reader. */
#define ZYRUN_RUMBLE_DIR     "/run/zyperos/rumble"
#define ZYRUN_RUMBLE_PIPE    "ask"
#define ZYRUN_RUMBLE         ZYRUN_RUMBLE_DIR "/" ZYRUN_RUMBLE_PIPE
#define ZYRUN_RUMBLE_RECORD  4
#define ZYRUN_RUMBLE_MARK    0x5a
#define ZYRUN_RUMBLE_MS_MOST 5000
/* A second record on the same pipe, which every app has (the motor's wish
 * is taken only from an app that was allowed the motor): "the pause is
 * taken". Before the app is stopped for the in-game menu it is told
 * (SIGUSR1, tools/portkeys.c's app_pause), and it has a moment to save and
 * to bring its sound to rest. An app cannot say that it is done by
 * stopping itself ("Stopped is stopped"), so it says it here: this mark
 * and three zero bytes, written once its last frame is shown and its sound
 * is at rest. portkeys then stops it at once and does not stand the whole
 * moment. A record that is not exactly this is no such word. */
#define ZYRUN_PAUSED_MARK    0x5b
/* Every app has the pipe, so the pipe says nothing of the motor any more.
 * Whether an app was allowed the motor is said by whoever starts it (zyapp),
 * who knows what it asked for and was given: the file ZYRUN_MOTOR_FILE in
 * the pipe's folder, holding ZYRUN_MOTOR_WORD and a line's end. portkeys
 * takes a wish for the motor only where it reads exactly that; no file, or
 * anything else in it, is no. The folder is read only in the box, so no app
 * writes the file. In the box --motor gives the app ZY_RUMBLE, the name its
 * library runs the motor by, and every app has ZY_PAUSED, the same pipe's
 * name for "the pause is taken". */
#define ZYRUN_MOTOR_FILE     "motor"
#define ZYRUN_MOTOR_WORD     "motor"

/* The LEDs, for an app with the lights permission: a pipe of its own, made
 * and given as the motor's is. What an app writes is a sign,
 * ZYRUN_LIGHTS_RECORD bytes at a time: the mark, the sign
 * (ZYRUN_LIGHT_DONE, ZYRUN_LIGHT_CHEER) and two bytes of 0, which are kept
 * for the value a later sign carries (a level, a color): a reader that
 * does not know a sign or its value drops the record, so a newer app on an
 * older system shows nothing and breaks nothing. Its reader
 * (tools/pkrumble.h, pk_lights) drops anything else, lets one sign through
 * in PK_LIGHTS_GAP_MS, and hands it to the system's own LED program as the
 * launcher's own "done" and "cheer": the player's LED settings, the color,
 * the brightness and a battery warning's place before it are that
 * program's, and no LED's node is in a box. The pipe is in the box at
 * ZYRUN_LIGHTS (--lights DIR, the folder outside it), owned and written as
 * the motor's is, with ZY_LIGHTS naming it; without --lights there is no
 * ZY_LIGHTS and no pipe. */
#define ZYRUN_LIGHTS_DIR    "/run/zyperos/lights"
#define ZYRUN_LIGHTS_PIPE   "ask"
#define ZYRUN_LIGHTS        ZYRUN_LIGHTS_DIR "/" ZYRUN_LIGHTS_PIPE
#define ZYRUN_LIGHTS_RECORD 4
#define ZYRUN_LIGHTS_MARK   0x4c
#define ZYRUN_LIGHT_DONE    1
#define ZYRUN_LIGHT_CHEER   2

struct zyrun_folder {
	const char *src;   /* outside the box */
	const char *name;  /* /media/<name> in it */
};

struct zyrun_plan {
	bool net;
	const char *app;
	const char *data;
	const char *cache;   /* NULL for none */
	const char *cards;   /* the cards' stage outside the box; NULL for none */
	const char *keys;    /* a script's file outside the box; NULL for none */
	const char *ca;      /* the certificates file outside the box; NULL for none */
	const char *eq[3];   /* the share, the PCMs, the hook; all NULL for none */
	const char *rumble;  /* the folder with the app's pipe to portkeys outside the box; NULL for none */
	bool send;           /* --send: the system takes a send to another handheld from this app (ZY_SEND=ask) */
	bool motor;          /* --motor: the app was allowed the motor (ZY_RUMBLE names the pipe) */
	const char *lights;  /* the folder with the LEDs' pipe outside the box; NULL for none */
	bool fb;             /* the frame buffer's node in the box, read */
	struct zyrun_folder folder[ZYRUN_FOLDERS];
	int folders;
	char **cmd;  /* argv's own, from the program on, NULL at its end */
};

enum zyrun_bad {
	ZYRUN_OK = 0,
	ZYRUN_BAD_OPTION,      /* an option it does not know */
	ZYRUN_BAD_VALUE,       /* an option with a value missing */
	ZYRUN_BAD_TWICE,       /* an option that is given once given twice, or one NAME twice */
	ZYRUN_BAD_PATH,        /* a folder or a file not named from / */
	ZYRUN_BAD_NAME,        /* a NAME that is not one plain name, or is the box's own */
	ZYRUN_BAD_MANY,        /* more than ZYRUN_FOLDERS card folders */
	ZYRUN_BAD_NO_APP,
	ZYRUN_BAD_NO_DATA,
	ZYRUN_BAD_NO_PROGRAM,  /* no "--", or nothing after it */
	ZYRUN_BAD_PROGRAM,     /* a program that is not under /app */
	ZYRUN_BAD_KEYS,        /* a script and no cache for its pictures */
	ZYRUN_BAD_SEND,        /* a send and no pipes to ask it on */
	ZYRUN_BAD_MOTOR,       /* the motor allowed and no pipe to ask it by */
	ZYRUN_BAD_CA,          /* a certificates file and no internet */
};

/* argv into plan. Every folder outside the box is named from /; a NAME is
 * one plain name (zyrun_name_ok); the program is under /app
 * (zyrun_program_ok). What is wrong, with the word it is wrong at in *at
 * (NULL where a word is missing); ZYRUN_OK with the plan whole. */
enum zyrun_bad zyrun_parse(int argc, char **argv, struct zyrun_plan *plan, const char **at);

/* What is wrong, as zyrun says it */
const char *zyrun_bad_text(enum zyrun_bad bad);

/* One name of a folder, as it can stand under /media: not empty, no "/",
 * neither "." nor "..", and not one of the box's own there (the last part
 * of ZYRUN_CARD, ZYRUN_CARD2 and ZYRUN_STAGE) */
bool zyrun_name_ok(const char *name);

/* A program as the box sees it: /app/ and a path under it, with no ".." on
 * the way, which would lead out of the pack */
bool zyrun_program_ok(const char *path);

/* A link in the image's /usr/lib to the library's own file on the card
 * (plastron's board/brick/closed-files.sh). Neither name comes from the app. */
bool zyrun_closed_library(const char *name, const char *target);

/* ---- Whether a box can be made here ----
 *
 * `zyrun --probe --kernel LEVEL --box VERSION`, those words alone, starts no app: it asks
 * the running kernel for what a box is made of and says the answer by its
 * status, 0 where this system can hold one. An image carries zyrun and
 * zyapp or it does not, which is said when it is built; whether its kernel
 * can use them only the kernel that runs can say. So the card's launch.sh
 * asks when the first app is started, and where the answer is no the
 * launcher shows no Apps (sd/zyperos/launch.sh, "Whether this system holds
 * a box"). It asks in this order and stops at the first no, with one line
 * that says what is missing:
 *   this box is of VERSION or a later one ("The box's version" below).
 *   Without --box nobody asks for one, and the question is the kernel's;
 *   a process can give up new rights and take a system call filter (asked
 *   in a process of the probe's own, which ends with the question);
 *   it is run by user 0, as mounts are root's;
 *   a mount namespace can be made in a second process of its own;
 *   and in that same process a /proc is mounted as the box mounts it,
 *   over that process's /tmp and gone with it, and looked at: an
 *   app's own processes alone, or the whole one read only with every other
 *   process hidden ("/proc in the box" below). A kernel that gives neither
 *   holds no box;
 *   the kernel has loop devices, which a pack is mounted through;
 *   it reads squashfs, which a pack is;
 *   it limits an app's processes ("How many processes" below);
 *   and it states at least LEVEL, the handheld's own word for what its
 *   apps need of a kernel ("What a kernel states about apps" below).
 *   Without --kernel no level is named, and the answer is no.
 * Nothing is written or left behind, the one mount is the asking process's
 * own and ends with it, and the process that asked is as it was:
 * milliseconds. What it cannot ask without a mount is the pack's
 * compression, xz: make check-zyapp holds that for each handheld whose
 * kernel would pass the rest.
 *
 * True for a command line that is the question; `level` gets the word after
 * --kernel and `box` the one after --box, NULL for none. */
bool zyrun_probe_asked(int argc, char **argv, const char **level, const char **box);

/* ---- The box's version ----
 *
 * The box is the image's, and launch.sh is the card's: a ZyperOS folder can
 * be newer than the system it runs on. So the box has a version, raised with
 * each change of what it allows, and launch.sh names the one that an app of
 * the store needs (APPS_BOX, raised in that same change). A zyrun from
 * before there was one knows no --box, and answers with its usage
 * (ZYRUN_FAILED), as to any option it does not know. */
#define ZYRUN_BOX 2
/* Whether this box is of the version `asked` or a later one. NULL, nobody
 * asked: yes. A word that is no number from 1 to 9999: no. */
bool zyrun_box_holds(const char *asked);

/* ---- /proc in the box ----
 *
 * The box has a /proc of its own mount. What that mount holds is the
 * kernel's to say, and the answer of the mount call is not it: a kernel that
 * does not know an option may refuse the mount (EINVAL), or take the mount
 * and read no option at all, as Linux does between 4.10 and 5.7 for a /proc
 * whose superblock is there already. So the box looks at what it got.
 *
 *   From Linux 5.8, subset=pid,hidepid=4: the app's own processes and
 *   nothing else of the kernel. No `sys` is in it.
 *
 *   Before, `sys` is there: it is the whole /proc. Two things must hold
 *   then, each read from the mount itself, and no box is built where one
 *   does not:
 *     the system's other processes are hidden: hidepid=2 with a group no
 *     process is in (ZYRUN_PROC_HIDE). On those kernels that is a setting
 *     of the system's whole process list and not of one mount, so the
 *     box does not make it: the image mounts its /proc so at boot (its
 *     inittab; the TrimUI Brick's, which the Brick Pro and the Smart Pro
 *     share), the same with an app and without one, and the box reads it
 *     back from its own mount's options. A process with no rights, which
 *     an app is, then sees no other process's entry: not its name, not its
 *     command line. The system's own programs, user 0 with every right,
 *     see all as before (the kernel asks its ptrace rule);
 *     it is read only, by a remount of this mount alone: no kernel
 *     setting, no sysrq-trigger, no core_pattern is opened for writing, by
 *     user 0 or anyone.
 *
 * zyrun_proc_mount is that decision alone, with the mounts behind it given
 * by its caller: zyrun's own, the probe's, and the check's, which plays
 * each kernel. */
#define ZYRUN_PROC_OWN   "subset=pid,hidepid=4"
#define ZYRUN_PROC_GROUP 65533
#define ZYRUN_PROC_HIDE  "hidepid=2,gid=65533"
enum zyrun_proc {
	ZYRUN_PROC_ITS_OWN,     /* its own processes alone */
	ZYRUN_PROC_WHOLE,       /* the whole one, read only, other processes hidden */
	ZYRUN_PROC_NO_MOUNT,    /* it was not mounted */
	ZYRUN_PROC_WRITABLE,    /* the whole one, and it is not read only */
	ZYRUN_PROC_SHOWS,       /* the whole one, and the system did not hide its other processes */
};
struct zyrun_proc_ops {
	int (*mount)(void *ctx, const char *options);  /* a new mount: 0, or the kernel's errno */
	bool (*whole)(void *ctx);                      /* `sys` is in what was mounted */
	bool (*hides)(void *ctx);                      /* the mount's own options say ZYRUN_PROC_HIDE */
	int (*read_only)(void *ctx);                   /* this mount made read only: 0, or errno */
	bool (*is_read_only)(void *ctx);               /* the mount's own flag, asked now */
};
/* `err` gets the errno of the step that did not hold, 0 where it has none */
enum zyrun_proc zyrun_proc_mount(const struct zyrun_proc_ops *ops, void *ctx, int *err);
/* The same mount in the probe's own mount namespace. The operations get
 * the probe's mount point as their context, just as for a running app. */
enum zyrun_proc zyrun_proc_probe(const struct zyrun_proc_ops *ops, int *err);
/* What a mount's options (the last field of its line in mountinfo) say:
 * hidepid=2 and gid=ZYRUN_PROC_GROUP, each a whole word of the list */
bool zyrun_proc_hides(const char *options);
const char *zyrun_proc_text(enum zyrun_proc proc);

/* ---- How many processes ----
 *
 * An app has ZYRUN_TASKS_MOST processes and threads at once, all of them
 * counted together, and no more: the next fork, or the next thread, fails
 * with EAGAIN, as it does for any program at a limit of its user's.
 *
 * Why it needs a limit. Every process in the system is one of the kernel's
 * tasks, and the kernel has a most of them, set from the memory at its
 * start (kernel/fork.c's set_max_threads: the memory over eight thread
 * stacks, about 8192 on a handheld with 1 GB). An app that makes processes
 * or threads without end reaches it in a second, and then no program
 * starts anywhere: not the launcher for the in-game menu, not a shell's
 * child in launch.sh. The usual limit, RLIMIT_NPROC, does not hold an app:
 * it is counted by user and left out for the first user (copy_process:
 * "real_cred->user != INIT_USER"), which an app is, since the card's files
 * are root's. Another real user with root's effective one would be held,
 * but the kernel then starts the app as a set-id program is started
 * (AT_SECURE), and the C library drops $ORIGIN and LD_LIBRARY_PATH there,
 * which is how an app finds its own libraries.
 *
 * So the limit is the kernel's own for a set of processes: the pids
 * controller of cgroup v2, which counts every task of a group, threads
 * too, and fails the fork past pids.max (kernel/cgroup/pids.c, and
 * kernel/cgroup_pids.c in Linux 4.9; CONFIG_CGROUPS and
 * CONFIG_CGROUP_PIDS, no other controller needed).
 *
 * The layout, which is all of it:
 *
 *   ZYRUN_TASKS_MOUNT      the one cgroup2 mount, made once at the system's
 *                          start, before the launcher (plastron's
 *                          zyperos.init), and never made or taken away
 *                          while anything runs. zyapp mounts nothing.
 *   the root group         the whole system stays in it: the launcher, the
 *                          emulator, portkeys, the in-game menu, every game
 *                          and port, an app's cards' keeper. It gets no
 *                          limit and no setting but "+pids" in its
 *                          cgroup.subtree_control, which hands the
 *                          controller on. Whatever other controller a
 *                          kernel has is left as it is.
 *   ZYRUN_TASKS_PARENT     a group of this name alone, the parent of every
 *                          app's, so that what is made, listed and removed
 *                          for apps is under one name of ZyperOS's and
 *                          nothing else at the root is touched. It never
 *                          holds a process: nothing writes one into it
 *                          (Linux 4.9 would refuse the write, a group that
 *                          hands a controller on holding none there; a
 *                          later kernel takes it for this one controller,
 *                          so the checks hold it, not the kernel). It has
 *                          "+pids" for its children, and no limit.
 *   ZYRUN_TASKS_GROUP<pid> one group an app's run, named by the process
 *                          that becomes the app: pids.max set, then that
 *                          one process moved in (its cgroup.procs, which
 *                          takes all of a process's threads), by zyapp,
 *                          after its keeper was started and before zyrun
 *                          builds the box. Everything the app starts is
 *                          born in it. Never an ancestor: not launch.sh,
 *                          which starts games and ports too.
 *
 * Nothing inside can leave or lift it: a process moves by a write to a
 * group's file, and no cgroup file is in a box (its /sys is sysfs alone,
 * with nothing mounted in it; mount is refused). There is no cgroup
 * namespace, no frozen group and no threaded one: a plain group, which
 * every kernel with the controller has. The app is ended by the signals
 * launch.sh ends one with on every kernel; where the kernel has
 * cgroup.kill (Linux 5.14) launch.sh writes it as well, which ends every
 * task of the group whoever its number belongs to by then. The group is
 * removed once it is empty (zyapp sweep, which run_app runs after every
 * end of an app).
 *
 * The number. An app with SDL, sound, the library's eight picture threads
 * and a fetch is under thirty tasks; a Java or a Mono runtime adds a few
 * tens. 512 is more than ten times that, and a sixteenth of what the
 * kernel has on 1 GB, so a full app leaves the system all the room it
 * uses.
 *
 * A kernel without the controller, or a system whose start mounted no
 * cgroup2, gives no limit, and starts no apps: each is a lack as any other
 * (zyrun --probe, ZYRUN_LACK_LIMIT and ZYRUN_LACK_GROUPS), and zyapp ends a handheld's start of
 * an app that could not be put in its group. */
#define ZYRUN_TASKS_MOST   512
#define ZYRUN_TASKS_MOUNT  "/sys/fs/cgroup"
#define ZYRUN_TASKS_PARENT ZYRUN_TASKS_MOUNT "/zyperos-apps"
#define ZYRUN_TASKS_GROUP  ZYRUN_TASKS_PARENT "/app."

/* What the kernel's list of controllers (/proc/cgroups: a line a
 * controller, its name, the hierarchy it is bound to, how many groups, and
 * whether it is on) says of the pids controller */
enum zyrun_pids {
	ZYRUN_PIDS_NONE,   /* no such line, or off: a kernel built without it */
	ZYRUN_PIDS_OLD,    /* bound to a cgroup v1 tree, which hides it from cgroup v2 */
	ZYRUN_PIDS_THERE,  /* there for cgroup v2 */
};
enum zyrun_pids zyrun_pids_listed(const char *list);

/* Whether a group's list of controllers (its cgroup.controllers: names
 * with a space between them) names `name`, whole */
bool zyrun_controller_listed(const char *list, const char *name);

/* Why a kernel gives an app's processes no limit (NULL for one that does) */
const char *zyrun_pids_text(enum zyrun_pids pids);

/* ---- What a kernel states about apps ----
 *
 * Most of what a box needs the probe can ask the kernel that runs. Whether
 * that kernel has the repairs an app's box needs it cannot: a kernel with
 * them and one without look the same from outside. So the kernel states a
 * level, and the handheld's card folder states the level its apps need:
 *
 *   the kernel     one word of its version text (uname -v, /proc/version),
 *                  ZYRUN_LEVEL_WORD and a number: "#1 zyapps=1 SMP ...".
 *                  From one file beside that kernel's sources, plastron's
 *                  board/<board>/linux/apps-level, raised in the change
 *                  that brings a repair. Never in the release (uname -r),
 *                  which the modules carry.
 *   the handheld   APPS_KERNEL in its device.sh, raised in that same
 *                  change. launch.sh hands it on as it is (--kernel).
 *
 * Silence is no: a kernel with no such word, with two, or with anything but
 * a number after it states no level, and a handheld that names none, or
 * something else than a number, starts no apps. A level is 1 to 9999.
 *
 * zyrun --probe refuses under the level (ZYRUN_LACK_LEVEL), and zyapp asks
 * once more at every start of an app, so an answer that was kept starts
 * nothing on another kernel. zyapp start needs the word: with no --kernel
 * it refuses, and only --computer, the catalog's start test, asks nothing.
 *
 * What the level is not: a word about a pack that is only read. `zyapp
 * extract` mounts one to copy its manifest, its icon and its texts out, for
 * the shelf and the store, and asks no level for it. A repair to how the
 * kernel reads a pack has to be in every kernel that ships, whatever level
 * it states. */
#define ZYRUN_LEVEL_WORD "zyapps="
/* A level as it is written, 1 to 9999 with nothing before or after it, or 0
 * for anything else */
int zyrun_level_read(const char *text);
/* The level a kernel's version text states, or 0 for none */
int zyrun_kernel_level(const char *version);
/* Whether a kernel with this version text states at least the level `asked`,
 * as the handheld wrote it (NULL: it named none). Where not, `why` gets the
 * reason in a few words. */
bool zyrun_level_holds(const char *version, const char *asked, char *why, size_t n);

/* What is missing, each with the probe's status for it: none of them
 * ZYRUN_FAILED, which a zyrun from before the probe gives for an option it
 * does not know, nor a shell's for a program it could not run */
enum zyrun_lack {
	ZYRUN_HOLDS = 0,
	ZYRUN_LACK_NO_NEW_PRIVS = 10,  /* PR_SET_NO_NEW_PRIVS refused */
	ZYRUN_LACK_FILTER,             /* no system call filter (CONFIG_SECCOMP_FILTER) */
	ZYRUN_LACK_ROOT,               /* not user 0 */
	ZYRUN_LACK_NAMESPACE,          /* no mount namespace */
	ZYRUN_LACK_LOOP,               /* no loop device (CONFIG_BLK_DEV_LOOP) */
	ZYRUN_LACK_SQUASHFS,           /* no squashfs (CONFIG_SQUASHFS) */
	ZYRUN_LACK_ASKED,              /* the probe could not ask: no process of its own */
	ZYRUN_LACK_PROC,               /* /proc cannot be closed for an app ("/proc in the box") */
	ZYRUN_LACK_LIMIT,              /* no limit for an app's processes ("How many processes") */
	ZYRUN_LACK_LEVEL,              /* the kernel states less than apps here need ("What a kernel states") */
	ZYRUN_LACK_GROUPS,             /* the kernel has the limit, and this start mounted no cgroup2 */
	ZYRUN_LACK_BOX,                /* this box is older than was asked for ("The box's version") */
};

/* Whether the answer is this start's alone and no word about the system: a
 * question that could not be asked, a mount that failed at the boot. The
 * next start asks again; launch.sh's apps_probe keeps none of them, by
 * these same numbers. */
bool zyrun_lack_passes(enum zyrun_lack lack);

/* What the probe says for a lack, after "zyrun: no box on this system: "
 * and before the kernel's own error where it gave one */
const char *zyrun_lack_text(enum zyrun_lack lack);

/* Whether the kernel's list of filesystems (/proc/filesystems: a line a
 * filesystem, its name after a tab, "nodev" before the tab for one with no
 * device) names `name`, whole */
bool zyrun_fs_listed(const char *list, const char *name);

/* ---- A card in the box ----
 *
 * An app with the card permission is a file manager: the player's games,
 * saves, music and pictures are its to list, copy, rename and delete. It
 * is still a stranger's program, and the card holds more than the player's
 * files. Two kinds of place on it are never an app's to change.
 *
 * What the system keeps for itself, which an app does not even read: its
 * own programs and settings, the accounts the player signed in to, every
 * other app's pack and saves, the keys Developer Mode trusts.
 *
 * And what the system runs with every right, outside any box. A file an
 * app could plant or change in one of these is run as root at the player's
 * next press, so the box would be only as strong as that press. All of
 * them, by where the system starts them:
 *
 *   ZyperOS/                 launch.sh, device.sh, the launcher, Diatom and
 *                            its cores (CORES_PATH), portkeys, the scripts
 *                            of the "run:" shelves (config/systems.cfg:
 *                            ZyperOS/openbor/OpenBOR.sh,
 *                            ZyperOS/pico8/PICO-8.sh), PortMaster's files
 *                            put back before each port
 *   ZyperOS.next/ .prev/ .swap/, and every folder named ZyperOS and a
 *   dot and more             a ZyperOS folder System Update staged, keeps
 *                            to go back to or set aside: the next start
 *                            renames one into place and runs it
 *                            (update/apply.sh, plastron's zyperos.init)
 *   TortOS/                  the folder of the name before ZyperOS, which a
 *                            start with no ZyperOS folder takes over
 *                            (zyperos.init)
 *   Developer/               the SSH keys Developer Mode takes in
 *                            (src/devmode.h): a key there is a root login
 *   Emulators/               a "run:" shelf's program a card adds
 *                            (config/systems.cfg: Emulators/Flycast/
 *                            Flycast.sh), started by run_port as a port is
 *   Bios/                    your PICO-8 (Bios/PICO-8/pico8_64, and a zip
 *                            there it is unpacked from: src/pico8.h), and
 *                            the J2ME core's Java runtime, both run as they
 *                            are found
 *   Roms/Ports/              every port's script, which run_port hands to
 *                            bash (sd/zyperos/launch.sh), each port's own
 *                            folder of programs and libraries, and
 *                            PortMaster with its runtimes
 *   Roms/J2ME/, Roms/OpenBOR/, Saves/openbor/
 *                            games that are programs: a system whose engine
 *                            lets a game reach the handheld's files or start
 *                            a program by its own design, no fault needed (a
 *                            jar is Java run by a whole Java machine; a pak's
 *                            scripts write any file, and the engine reads
 *                            scripts beside its saves before the pak's own).
 *                            Which systems those are is said of every system
 *                            in config/systems.cfg, a files line each, and
 *                            the folders are generated from there
 *                            (src/cardruns.h): none is typed here.
 *   the second card's ports  the folder named ports, in any case, in its
 *                            games root: its folder named roms in any case,
 *                            or its top (src/card2.c's card2_games_root,
 *                            src/folderpick.c's roms_dirs_find)
 *
 * The names are one table, src/cardown.h, which a folder the player picks
 * for an app and a folder a manifest names are held to as well: what is
 * hidden or kept here is never bound for an app to write by another way.
 *
 * So a card is in the box as three layers (tools/zycard.h):
 *
 *   its top                  read only. An app lists it and reads the files
 *                            at it. It makes, renames and removes nothing
 *                            there: no new ZyperOS.next, no second folder
 *                            of games in another case of its letters, which
 *                            a second card with ext4 would hold beside the
 *                            first.
 *   each folder at its top   by its name, in any case of its letters, as
 *                            the card's own filesystem (exFAT, FAT) holds
 *                            two cases to be one name (zyrun_card_top):
 *                            HIDDEN   an empty read-only folder in its
 *                                     place: the system's own above, Apps,
 *                                     and every dot folder (.userdata among
 *                                     them)
 *                            KEPT     as the top is: read, never written.
 *                                     Emulators, Bios, and for a second
 *                                     card whose top is its games root
 *                                     Ports and the folders of the systems
 *                                     whose games are programs
 *                            GAMES    a games root (roms, in any case):
 *                                     read only at its own top, and each
 *                                     folder in it the app's to write, but
 *                                     the one named ports in any case
 *                                     (zyrun_card_ports) and the folders
 *                                     of the systems whose games are
 *                                     programs (zyrun_card_runs), which
 *                                     are KEPT
 *                            OPEN     every other one: the app's to write,
 *                                     but for a folder in it that such a
 *                                     system loads programs from
 *                                     (zyrun_card_runs_in: Saves/openbor),
 *                                     KEPT, and made where it is not there,
 *                                     so that no app makes it its own
 *   everywhere               no set-id, no device node, nothing run from it
 *
 * Only a folder is given a layer of its own, and never through a link: a
 * link, a file or anything else at the top stays as the top has it, read
 * only. A name is its bytes; none is left out for what is in it.
 *
 * What comes to the top by another hand after the layers are made (the
 * system makes a dot folder while the app runs) shows as the top does:
 * read only, and its files read. Nothing of the system's own is made at a
 * card's top while an app runs, the launcher not being there, but for
 * System Update's staged system (.zyperos-system), which is signed and
 * holds nothing private.
 *
 * Who makes the layers, and where. Neither card is bound into the box by
 * the box itself. Whoever starts the app leaves a keeper outside it
 * (tools/zyapp.c, cards_keeper): a small process in the system's own mount
 * namespace that holds a stage for the box, a small tmpfs the system's
 * namespace shares, with each card in its three layers on a folder of its
 * own. The box takes the stage as a slave of that (--cards): what the
 * keeper mounts on the stage or takes off it, the kernel mounts and takes
 * off in the box in the same step. No program in the box has a part in it,
 * and none can hold a mount but by a file it keeps open, which ends with
 * the file or with the app. Two things need it.
 *
 * The keeper ends with the app, and the kernel is who tells it: it is a
 * child of the process that becomes the app, and it asks for a signal at
 * its parent's end (PR_SET_PDEATHSIG, which every kernel a handheld runs
 * has). So the end is seen however the app ended, at once, with a child of
 * the app's still running too, and no file the app could close stands for
 * it. The kernel's parent is the thread that made the child, the app's
 * first: an app whose first thread ends while others go on (pthread_exit
 * in main) is told from then on that it has no card, since its keeper has
 * gone and taken the stage. That is all an app can do with it, and it does
 * it to itself. The keeper is a process as any other to the box: the
 * filter lets a signal through to the app's own process alone, ptrace is
 * refused, and a wait for its children tells an app only that the keeper
 * has ended.
 *
 * The second card comes and goes while an app runs. A bind of it in the
 * box's own namespace would be a second mount of its filesystem that the
 * system's own unmount never reaches: cardslot's Eject would say "ejected"
 * with the filesystem still mounted in here, never written out clean, and
 * a card pulled out would stay a dead mount for as long as the app ran.
 * What the system mounts is private (init's mounts are, tools/portroot.c),
 * so nothing follows by itself. The keeper puts the card on the stage for
 * as long as cardslot has it mounted, and takes it off when it has not.
 *
 * And a card's top changes for the app while it runs. A top the app could
 * write is a top where it makes Developer/authorized_keys or a ZyperOS.next
 * the next start runs, so the top stays read only and the app asks: the
 * keeper makes a folder there, renames one or removes an empty one after
 * it has held the name to the one table (src/cardask.h, src/carddo.h),
 * and gives the new folder its layer on the stage, so the app writes in it
 * at once. A layer made in the box as it was built could not be added to
 * from outside; one on the keeper's stage can, which is why the system
 * card is there as well and not only the second one. The same keeper puts
 * a BIOS file a system lists into Bios, which stays read only for the
 * app. */
enum zyrun_card_kind {
	ZYRUN_CARD_OPEN,
	ZYRUN_CARD_HIDDEN,
	ZYRUN_CARD_KEPT,
	ZYRUN_CARD_GAMES,
};

/* What a folder named `name` at a card's top is, in any case of its ASCII
 * letters */
enum zyrun_card_kind zyrun_card_top(const char *name);

/* Whether a folder named `name` in a games root is its ports: read only */
bool zyrun_card_ports(const char *name);

/* Whether a folder named `name` in a games root is one of a system whose
 * games are programs (config/systems.cfg's files lines): read only */
bool zyrun_card_runs(const char *name);

/* The i-th folder kept read only inside the top folder `top`, which is
 * otherwise the app's to write: where such a system loads programs from
 * beside the games root. NULL past the last. */
const char *zyrun_card_runs_in(const char *top, size_t i);

/* ---- The system call filter ----
 *
 * A seccomp filter is a small program in the kernel's classic BPF, run on
 * every system call with the call's number, its architecture and its
 * arguments in front of it (linux/seccomp.h's seccomp_data). These are the
 * kernel's own values, written out so that the part a Mac checks includes no
 * Linux header; tools/zyrun.c holds each of them to the kernel's headers as
 * it is compiled. */

/* linux/filter.h's sock_filter, field for field */
struct zyrun_insn {
	uint16_t code;
	uint8_t jt;
	uint8_t jf;
	uint32_t k;
};

/* linux/bpf_common.h: load a 32-bit word of the call's data; jump if it
 * equals k, or if it has a bit of k set (jt instructions on, else jf); end
 * with k as the answer */
#define ZYRUN_BPF_LOAD 0x20
#define ZYRUN_BPF_JEQ  0x15
#define ZYRUN_BPF_JSET 0x45
#define ZYRUN_BPF_JGT  0x25  /* ...or if it is greater than k */
#define ZYRUN_BPF_RET  0x06
/* ...and keep only the bits of k of what is loaded */
#define ZYRUN_BPF_AND  0x54

/* linux/seccomp.h: the answers, and where the call's data is. An argument
 * is 64 bits, its low word first on the handhelds (little endian); a process
 * id, a socket's family, clone's flags, a receive's and the command of a
 * futex, an fcntl or an ioctl are an int, which the kernel reads from that
 * word alone. */
#define ZYRUN_RET_KILL   0x80000000u  /* SECCOMP_RET_KILL_PROCESS, from Linux 4.14 */
/* SECCOMP_RET_KILL_THREAD, every kernel's: the answer of a kernel that does
 * not know the one above (zyrun_filter says why it is as strong) */
#define ZYRUN_RET_KILL_THREAD 0x00000000u
#define ZYRUN_RET_EPERM  0x00050001u  /* SECCOMP_RET_ERRNO | EPERM */
#define ZYRUN_RET_ENOSYS 0x00050026u  /* SECCOMP_RET_ERRNO | ENOSYS */
#define ZYRUN_RET_ALLOW  0x7fff0000u  /* SECCOMP_RET_ALLOW */
#define ZYRUN_DATA_NR     0
#define ZYRUN_DATA_ARCH   4
#define ZYRUN_DATA_ARG(i) (16 + 8 * (i))
#define ZYRUN_DATA_SIZE   64

/* linux/audit.h's AUDIT_ARCH_AARCH64: every handheld's */
#define ZYRUN_ARCH_AARCH64 0xc00000b7u

/* The calls an app never makes, each answered EPERM, by their numbers on
 * aarch64 (the kernel's include/uapi/asm-generic/unistd.h). None of them is
 * one a game needs, and each reaches past the box or changes the system:
 * mounts (the new mount calls too) and another root; another process's
 * memory; the kernel's own programs, modules and next kernel; restart, swap,
 * the clock and the host's name; namespaces; the kernel's keys; a device
 * node; a file by its handle, which goes around the folders it was given;
 * the kernel's log; another user or group; tkill, a signal with no process
 * named; a session or a process group of its own, so that every process of
 * an app stays in the one group its starter ends with one signal; and
 * another process's place in the disk's queue.
 *
 * A link, by a name of its own (symlinkat) or as a second name of a file
 * (linkat). No app needs to make one, and a link is what leads a program
 * that trusts a name to another file: on a second card whose filesystem
 * has links (ext4), a link an app left among the games is followed by the
 * launcher, the emulator and every port, which run with every right
 * outside any box. A link that was on the card before the app (the
 * player's own) can still be renamed and removed by it, as any name can:
 * it then leads where the player made it lead, from another name.
 *
 * Message queues, System V's and POSIX's. Their objects are the whole
 * system's, as its System V shared memory and semaphores are (the kernels
 * the handhelds run have no IPC namespace), and they stay when the app has
 * ended. Nothing an app's libraries use is a queue, so the calls are
 * refused; shared memory and semaphores stay, since the sound's mix is made
 * of them (alsa-lib's dmix), and whoever starts the app removes what it
 * left of those (sd/zyperos/launch.sh's run_app, zyapp sweep).
 *
 * And personality, which changes how the kernel lays out and maps the
 * process itself (no address randomisation, every readable page runnable).
 * The first list is numbered by architecture. */
#define ZYRUN_NEVER_OLD(X) \
	X(mount, 40) X(umount2, 39) X(pivot_root, 41) X(chroot, 51) \
	X(ptrace, 117) X(process_vm_readv, 270) X(process_vm_writev, 271) X(kcmp, 272) \
	X(bpf, 280) X(reboot, 142) X(init_module, 105) X(delete_module, 106) \
	X(finit_module, 273) X(kexec_load, 104) X(kexec_file_load, 294) \
	X(swapon, 224) X(swapoff, 225) X(setns, 268) X(unshare, 97) \
	X(keyctl, 219) X(add_key, 217) X(request_key, 218) \
	X(perf_event_open, 241) X(userfaultfd, 282) \
	X(settimeofday, 170) X(clock_settime, 112) X(adjtimex, 171) X(clock_adjtime, 266) \
	X(sethostname, 161) X(setdomainname, 162) X(acct, 89) X(quotactl, 60) \
	X(mknodat, 33) X(open_by_handle_at, 265) X(name_to_handle_at, 264) \
	X(syslog, 116) X(vhangup, 58) X(tkill, 130) \
	X(setuid, 146) X(setgid, 144) X(setreuid, 145) X(setregid, 143) \
	X(setresuid, 147) X(setresgid, 149) X(setfsuid, 151) X(setfsgid, 152) \
	X(setgroups, 159) X(setsid, 157) X(setpgid, 154) X(ioprio_set, 30) \
	X(symlinkat, 36) X(linkat, 37) X(personality, 92) \
	X(mq_open, 180) X(mq_unlink, 181) X(mq_timedsend, 182) X(mq_timedreceive, 183) \
	X(mq_notify, 184) X(mq_getsetattr, 185) \
	X(msgget, 186) X(msgctl, 187) X(msgrcv, 188) X(msgsnd, 189)
/* From Linux 5.1 on a new call has one number on every architecture: signals
 * and processes by a pidfd, io_uring (system calls a filter cannot read the
 * arguments of), the new mount calls */
#define ZYRUN_NEVER_NEW(X) \
	X(pidfd_send_signal, 424) X(io_uring_setup, 425) X(io_uring_enter, 426) \
	X(io_uring_register, 427) X(open_tree, 428) X(move_mount, 429) \
	X(fsopen, 430) X(fsconfig, 431) X(fsmount, 432) X(fspick, 433) \
	X(pidfd_open, 434) X(pidfd_getfd, 438) X(process_madvise, 440) \
	X(mount_setattr, 442) X(quotactl_fd, 443) X(open_tree_attr, 467)

/* The four calls that send a signal to a process by its id, allowed to the
 * app's own process alone, and socket */
#define ZYRUN_NR_KILL              129
#define ZYRUN_NR_TGKILL            131
#define ZYRUN_NR_RT_SIGQUEUEINFO   138
#define ZYRUN_NR_RT_TGSIGQUEUEINFO 240
#define ZYRUN_NR_SOCKET            198

/* ---- Stopped is stopped ----
 *
 * The system stops an app for the in-game menu and for MENU's lock: one
 * SIGSTOP to its whole process group (tools/portkeys.c), which no process
 * of an app can leave (setsid and setpgid above). The kernel stops every
 * process of the group, one that forks at that moment too: a fork that a
 * signal to the group meets is started again after the signal has been
 * taken (kernel/fork.c, copy_process: ERESTARTNOINTR with a signal pending;
 * a newer kernel also keeps a group's signal that comes during a fork for
 * parent and child alike, kernel/signal.c's multiprocess list). There is
 * no second wall of the kernel's behind
 * it: the handhelds' kernels are built without control groups, so there is
 * no freezer. What holds a stopped app stopped is this filter: nothing in a
 * box can send SIGCONT, by any of the ways the kernel has for a process to
 * have a signal sent.
 *
 * The signals, by their numbers on aarch64 and x86-64 alike: SIGCONT, which
 * makes a stopped process run again, and the four that stop one (SIGSTOP,
 * SIGTSTP, SIGTTIN, SIGTTOU), which are the system's to send. They are
 * refused, with EPERM, wherever a call names a signal:
 *
 *   kill, rt_sigqueueinfo     the signal is the second argument
 *   tgkill, rt_tgsigqueueinfo the third
 *   (tkill and pidfd_send_signal are refused whole, above)
 *   clone                     the low byte of its flags is the signal the
 *                             kernel sends the parent when the child ends,
 *                             and an app's child can be ended while it is
 *                             stopped (by its own alarm). Only none, a
 *                             thread's, and SIGCHLD, a fork's, go on.
 *   prctl PR_SET_PDEATHSIG    the signal the kernel sends a child when its
 *                             parent ends, the same way round
 *   timer_create              a timer's signal is in a structure, which a
 *                             filter cannot read, and a timer runs on while
 *                             its process is stopped. With no structure at
 *                             all (NULL) the signal is SIGALRM, and that
 *                             goes on; with one the call is refused, so an
 *                             app's timers by signal are alarm, setitimer
 *                             and timer_create(clock, NULL, ...), and a
 *                             timerfd for everything else.
 *   mq_notify                 refused with the queues, above
 *   fcntl F_SETSIG, F_SETOWN  refused, below
 *
 * So an app does not stop itself either: raise(SIGSTOP) is refused. One
 * that wants to say it is done before a pause has no need to: it is stopped
 * when its time is up (tools/portkeys.c, app_pause). */
#define ZYRUN_SIGCONT 18
#define ZYRUN_SIGSTOP 19
#define ZYRUN_SIGTSTP 20
#define ZYRUN_SIGTTIN 21
#define ZYRUN_SIGTTOU 22
#define ZYRUN_SIGCHLD 17
#define ZYRUN_CLONE_SIGNAL 0x000000ffu  /* linux/sched.h's CSIGNAL */
#define ZYRUN_NR_PRCTL        167
#define ZYRUN_PR_SET_PDEATHSIG 1
#define ZYRUN_NR_TIMER_CREATE 107

/* A pair of local sockets, joined to each other (socketpair): a stream or a
 * sequenced-packet pair, which can be sent to nobody but its other end and
 * joined to nothing else (net/unix/af_unix.c: a connect on one says it is
 * joined, and a send with an address is refused or sent to its other end).
 * A datagram pair is refused: either end of one can be sent to any
 * address, and joined again to any, a local socket of the system's among
 * them by its abstract name, which needs no file the box would have to
 * have. The type is the second argument, under the two flags a C library
 * adds to it (SOCK_NONBLOCK, SOCK_CLOEXEC).
 *
 * And a socket is given a name (bind) only with the internet permission:
 * an app without it has no socket but such a pair, which needs none, and
 * a pair's end named with an abstract name would hold that name against
 * the system. With the permission an internet socket is named as it must
 * be, and a filter does not see which kind of socket a call is for. */
#define ZYRUN_NR_SOCKETPAIR 199
#define ZYRUN_NR_BIND       200
#define ZYRUN_SOCK_TYPE_MASK 0x0000000fu
#define ZYRUN_SOCK_STREAM    1
#define ZYRUN_SOCK_SEQPACKET 5

/* A lock's wait and its wake (futex). Its command is the second argument,
 * under two flags (linux/futex.h): a word of this process alone, and the
 * wall clock. Seven commands go on, which are all that an app's libraries
 * ask (the C library, C++'s, OpenMP's, Mesa, SDL2): the two waits, the three
 * wakes and the two that move who waits from one word to another. Every
 * other is answered ENOSYS, "this kernel has no such call", as a kernel
 * answers a command it does not know. The C library asks once before it
 * makes a mutex with PTHREAD_PRIO_INHERIT, and at ENOSYS pthread_mutex_init
 * says ENOTSUP; at EPERM it would make one, and end the program at the
 * first lock two threads meet at. */
#define ZYRUN_NR_FUTEX 98
#define ZYRUN_FUTEX_COMMAND 0xfffffe7fu  /* all but FUTEX_PRIVATE_FLAG and FUTEX_CLOCK_REALTIME */
#define ZYRUN_FUTEX_WAIT        0
#define ZYRUN_FUTEX_WAKE        1
#define ZYRUN_FUTEX_REQUEUE     3
#define ZYRUN_FUTEX_CMP_REQUEUE 4
#define ZYRUN_FUTEX_WAKE_OP     5
#define ZYRUN_FUTEX_WAIT_BITSET 9
#define ZYRUN_FUTEX_WAKE_BITSET 10

/* What is received is taken: recvfrom, which recv is, recvmsg and recvmmsg
 * go on with every flag but MSG_PEEK, a look that leaves the bytes where
 * they are, which is answered EPERM. No library in the API level's promise
 * asks for one (libcurl, and OpenSSL under it on a stream). A filter does
 * not see which kind of socket a call is for, so it is every socket's. */
#define ZYRUN_NR_RECVFROM 207  /* its flags are the fourth argument */
#define ZYRUN_NR_RECVMSG  212  /* the third */
#define ZYRUN_NR_RECVMMSG 243  /* the fourth */
#define ZYRUN_MSG_PEEK    0x00000002u

/* Bytes moved from one open file to another with no copy in the program:
 * sendfile, splice, tee, vmsplice and copy_file_range, each answered ENOSYS,
 * "this kernel has no such call". No library in the API level's promise makes one, nor any
 * that those need. A library that knows them (C++'s copy_file, GLib's) goes
 * on to read and write at ENOSYS, as on a kernel without them, and would
 * give up at EPERM. */
#define ZYRUN_ABSENT(X) \
	X(sendfile, 71) X(vmsplice, 75) X(splice, 76) X(tee, 77) X(copy_file_range, 285)

/* The newest call this list was written against: rseq_slice_yield, 471, of
 * Linux 7.1 (one number on every architecture since 5.1). A number above it
 * is a call no rule here was thought through for, so it is answered ENOSYS,
 * "this kernel has no such call", which every program already goes on from
 * on an older kernel. When the handhelds' kernel is a newer one, its new
 * calls are read, each put in a list above or let through, and this number
 * moved. */
#define ZYRUN_NR_NEWEST 471

/* The two families a socket can have with the internet permission: AF_INET
 * and AF_INET6. Never a local socket (the launcher's and the system's
 * listen on those), a netlink one or a raw packet one. */
#define ZYRUN_AF_INET  2
#define ZYRUN_AF_INET6 10

/* A new process or thread. clone's flags are its first argument (on aarch64
 * and on x86-64): with a bit that asks for a new namespace (linux/sched.h's
 * CLONE_NEWNS, _NEWCGROUP, _NEWUTS, _NEWIPC, _NEWUSER, _NEWPID, _NEWNET and
 * _NEWTIME) it is answered EPERM, as unshare is. In a user namespace of its
 * own a process has every capability again, over what that namespace owns.
 *
 * clone3 takes its flags in a structure, which a filter cannot read. It is
 * answered ENOSYS, "this kernel has no such call", and not EPERM: the C
 * library asks clone3 first for a thread and goes on to clone
 * only at ENOSYS; at EPERM it gives up, and no app could start a thread. */
#define ZYRUN_NR_CLONE  220
#define ZYRUN_NR_CLONE3 435  /* one number on every architecture */
#define ZYRUN_CLONE_NEW 0x7e020080u

/* The calls that set another process's limits or its place in the
 * scheduler, by a process id as their first argument: for the app's own
 * process, named by its id or by 0, and no other. A thread of the app's own
 * is named by its thread id in these, which the filter does not know: 0 is
 * the calling thread and the process's id is its first thread, and those go
 * on; any other thread named by its id is refused, by itself too. SDL's
 * thread priority and Mesa's thread pinning ask that way and fail, which
 * both go on from. */
#define ZYRUN_NR_PRLIMIT64          261
#define ZYRUN_NR_SCHED_SETAFFINITY  122
#define ZYRUN_NR_SCHED_SETSCHEDULER 119
#define ZYRUN_NR_SCHED_SETPARAM     118
#define ZYRUN_NR_SCHED_SETATTR      274
/* setpriority(which, who, value): a process alone (which PRIO_PROCESS, not a
 * group's or a user's), and who as above */
#define ZYRUN_NR_SETPRIORITY 140
#define ZYRUN_PRIO_PROCESS   0

/* A signal by ownership: a file's owner is the process the kernel sends
 * SIGIO and SIGURG to, with the right of whoever set it, so user 0 could
 * name init. fcntl's F_SETOWN, F_SETOWN_EX and F_SETSIG (which signal) and
 * ioctl's FIOSETOWN and SIOCSPGRP are answered EPERM. So are two ioctls of a
 * terminal: TIOCSTI, which types into it as if its user had, and TIOCLINUX,
 * the console's own (its pasting does the same). Every other fcntl and ioctl
 * goes on. The command is the second argument of both. */
#define ZYRUN_NR_FCNTL 25
#define ZYRUN_NR_IOCTL 29
#define ZYRUN_F_SETOWN    8
#define ZYRUN_F_SETSIG    10
#define ZYRUN_F_SETOWN_EX 15
#define ZYRUN_FIOSETOWN   0x8901
#define ZYRUN_SIOCSPGRP   0x8902
#define ZYRUN_TIOCSTI     0x5412
#define ZYRUN_TIOCLINUX   0x541c

/* The pad. Its nodes are in every box, read only (below, "The device
 * nodes"), since the buttons are read from them. Read only is not enough:
 * evdev answers an ioctl without asking how the file was opened
 * (drivers/input/evdev.c's evdev_do_ioctl has no look at the file's mode),
 * so the file an app reads the buttons by also takes every call that
 * changes the pad for the whole system:
 *
 *   EVIOCGRAB       takes every event of the pad for the caller alone. An
 *                   app that grabbed the pad, and the power key's node
 *                   beside it, would leave portkeys and MENU+START nothing
 *                   to read: no in-game menu, no Quit, no POWER.
 *   EVIOCSFF, EVIOCRMFF
 *                   give the pad's motor an effect and take one away. The
 *                   motor is the system's to run for an app ("The motor"
 *                   above), never an app's from inside its box.
 *   EVIOCSKEYCODE, EVIOCSKEYCODE_V2
 *                   change which key a button is, for every reader: MENU
 *                   made another key is no MENU for the system.
 *   EVIOCSABS(axis) sets an axis's range, middle and dead zone: the sticks
 *                   as the launcher and every game after the app read them.
 *   EVIOCSREP       sets the keys' repeat.
 *
 * All of these, and no other call of evdev's, have the write direction
 * (_IOW: linux/input.h). So the class is closed, not the calls counted: an
 * ioctl of type 'E' with the write bit is answered EPERM, whatever its
 * number and size, so a call a later kernel adds is refused too. But for
 * the three that touch only the caller's own open file, each compared
 * whole, as the kernel compares it:
 *
 *   EVIOCSCLOCKID   the clock its own events are stamped by
 *                   (evdev_set_clk_type: the client's)
 *   EVIOCSMASK      which events it is handed (evdev_set_mask: the client's)
 *   EVIOCREVOKE     its own file made dead (evdev_revoke: the client's, a
 *                   grab of its own let go, its own effects taken away)
 *
 * SDL's joystick, game controller and event code make none of the refused
 * ones but the motor's (its rumble then says it failed), and every call
 * that reads the pad (the _IOR ones: its name, its keys, an axis) goes on.
 *
 * A filter sees the command and not the file it goes to. Type 'E' is
 * evdev's and, in its first sixteen numbers, Xen's event channel's
 * (Documentation/userspace-api/ioctl/ioctl-number.rst), which no handheld
 * has; the screen's calls are type 'd', the sound's 'A', 'U', 'T', 'H' and
 * 'W', a DMA buffer's 'b', a heap's 'H', a fence's '>', Mali's 0x80. So no
 * call an app needs is refused with them. */
#define ZYRUN_EVIOC_WRITE_MASK 0x4000ff00u  /* the write bit and the type */
#define ZYRUN_EVIOC_WRITE      0x40004500u  /* _IOC_WRITE, 'E' */
#define ZYRUN_EVIOCREVOKE      0x40044591u  /* _IOW('E', 0x91, int) */
#define ZYRUN_EVIOCSMASK       0x40104593u  /* _IOW('E', 0x93, struct input_mask) */
#define ZYRUN_EVIOCSCLOCKID    0x400445a0u  /* _IOW('E', 0xa0, int) */

/* The frame buffer. /dev/fb0 is in a box only with --fb, on a handheld
 * whose SDL reads the screen's size from it and draws through a vendor's
 * EGL ("The device nodes" below), and it is there to be asked, never to be
 * drawn into. Its node is read only, but a frame buffer's calls do not ask
 * how the node was opened: fb_ioctl takes FBIOPUT_VSCREENINFO (another
 * mode, for the launcher and every game after the app), FBIOPAN_DISPLAY
 * (another page on the panel), FBIOBLANK (the screen off) and FBIOPUTCMAP
 * from a file open for reading. So the filter holds them.
 *
 * The frame buffer's calls are type 'F' (linux/fb.h): the old ones a bare
 * number from 0x4600 with no direction and no size, the newer ones (a wait
 * for the vertical blank, a vendor's own) the same type under direction
 * bits. The class is closed as the pad's is: an ioctl whose type is 'F' is
 * answered EPERM, whatever else its command says, so a vendor's driver's
 * own calls are refused with the rest. But for one, compared whole:
 *
 *   FBIOGET_VSCREENINFO  the mode as it is: the screen's size and depth.
 *                        The one call SDL's driver for these handhelds
 *                        makes on the node (plastron's
 *                        board/brick/patches/sdl2, PVRFB_VideoInit), which
 *                        it opens for reading and closes again: no fixed
 *                        facts asked, no pan, no wait for the blank, no
 *                        memory mapped.
 *
 * The driver of the handhelds that have this node (Linux 4.9, sunxi disp2's
 * dev_fb.c) answers seven calls of its own on it, and every one is of type
 * 'F' (0x4613, 0x4614, 0x4630 to 0x4633, and _IOR('F', 0x21)): the screen's
 * memory handed out as a file of its own, and its physical address, among
 * them. Refused with the rest, by the class.
 *
 * The picture itself does not go through this node. The vendor's EGL
 * library there is closed, and was read by its strings only: it names
 * /dev/dri/card%d and renderD%d, and never fb0. Its first run in a box on
 * such a handheld has the last word.
 *
 * Type 'F' is the frame buffer's alone on a handheld
 * (Documentation/userspace-api/ioctl/ioctl-number.rst: linux/fb.h, and two
 * PC graphics cards' drivers): none of the other nodes a box has takes a
 * call of it (the pad's are 'E', the screen's 'd', the sound's 'A', 'U',
 * 'T', 'H' and 'W', a heap's 'H', a fence's '>', Mali's 0x80), and no
 * terminal, socket or file call is numbered 0x46xx. */
#define ZYRUN_FB              "/dev/fb0"
#define ZYRUN_FBIO_TYPE_MASK  0x0000ff00u  /* the type alone */
#define ZYRUN_FBIO_TYPE       0x00004600u  /* 'F' */
#define ZYRUN_FBIOGET_VSCREENINFO 0x4600u

/* The sound card's mixer. /dev/snd is in every box, written, since sound is
 * played by writes and ioctls on a PCM's node; and its control node is in
 * it, since alsa-lib opens that node, for both ways, before it opens any
 * PCM (snd_pcm_hw_open: snd_ctl_hw_open with no read-only mode and no
 * second try, then one call on it, SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE,
 * which is the open file's own). The control node is the card's mixer too:
 * the system's volume, its output switch, the control a software volume
 * goes by. The node's mode would not hold it, as the pad's does not: ALSA's
 * control answers an ioctl without asking how the file was opened
 * (sound/core/control.c has no look at the file's mode). So the calls that
 * change the card are refused here, each compared whole, as the kernel
 * compares it (snd_ctl_ioctl), and every other call of the node goes on:
 *
 *   ELEM_WRITE      sets a control: the volume, the output
 *   ELEM_LOCK       makes a control the caller's alone, so the system's own
 *                   write of the volume would fail for as long as the app
 *                   ran
 *   ELEM_ADD, ELEM_REPLACE, ELEM_REMOVE
 *                   make a control of the user's kind, or take one away: the
 *                   software volume's
 *   TLV_WRITE, TLV_COMMAND
 *                   change such a control's scale
 *
 * What an app's sound goes through needs none of them: its "default" is
 * plug, the equalizer's plugin, plug and the mix (sd/zyperos/eq-port.sh,
 * /etc/asound.conf), and of those only the mix's card opens the control
 * node, for the one call above. SDL's ALSA code makes no control call.
 * alsa-lib writes a control in two places: a channel map a program sets
 * itself (snd_pcm_set_chmap), which then says it failed, and a software
 * volume that has to make its control (pcm_softvol.c's add_user_ctl), which
 * no app's sound goes through; one that only finds its control there reads
 * it. Type 'U' is the control node's, uinput's and usbfs's, and the box has
 * neither of the last two. The numbers are aarch64's and x86-64's alike. */
#define ZYRUN_SND_ELEM_WRITE   0xc4c85513u  /* _IOWR('U', 0x13, struct snd_ctl_elem_value) */
#define ZYRUN_SND_ELEM_LOCK    0x40405514u  /* _IOW('U', 0x14, struct snd_ctl_elem_id) */
#define ZYRUN_SND_ELEM_ADD     0xc1105517u  /* _IOWR('U', 0x17, struct snd_ctl_elem_info) */
#define ZYRUN_SND_ELEM_REPLACE 0xc1105518u  /* _IOWR('U', 0x18, struct snd_ctl_elem_info) */
#define ZYRUN_SND_ELEM_REMOVE  0xc0405519u  /* _IOWR('U', 0x19, struct snd_ctl_elem_id) */
#define ZYRUN_SND_TLV_WRITE    0xc008551bu  /* _IOWR('U', 0x1b, struct snd_ctl_tlv) */
#define ZYRUN_SND_TLV_COMMAND  0xc008551cu  /* _IOWR('U', 0x1c, struct snd_ctl_tlv) */

/* ---- The device nodes ----
 *
 * A read-only mount does not stop a write to a device: the kernel asks a
 * mount for write access for a plain file, a folder, a link, and never for
 * a node, whose bytes go to its driver. So the folders of nodes bound read
 * only into the box (no node made, renamed or removed in them) are still
 * written through, each node by what its own mode allows user 0, which is
 * what an app is. That is wanted for some and not for the pad:
 *
 *   /dev/input/event*   read, never written. A write to one is a press:
 *                       the kernel hands every reader of the node the
 *                       events written to it (evdev's write), so an app
 *                       could press MENU, POWER or a volume key for the
 *                       system, or A for the player. The system's own
 *                       folder is not bound. Each event node it has is
 *                       made anew in the box's own /dev (the same device,
 *                       by its numbers), owned by ZYRUN_INPUT_OWNER, who is
 *                       not the app, with mode 0444, before the box gives
 *                       up its rights: user 0 with no capability is then
 *                       anyone else to that node, reads it and can neither
 *                       write it nor change its mode, and /dev is read
 *                       only, so it cannot be removed or replaced. A pad
 *                       that comes after the box is built (Bluetooth) is
 *                       in the app's box at its next start.
 *   /dev/dri            written: a frame is drawn and shown by ioctls on a
 *                       node open for both ways (Mesa, KMS).
 *   /dev/fb0            read, and only with --fb: on a handheld whose
 *                       picture goes to the panel through a vendor's EGL
 *                       and not through KMS, SDL's driver reads the
 *                       screen's size from the frame buffer and gives up
 *                       without it. The system's node is not bound: it is
 *                       made anew in the box's own /dev as the pad's are,
 *                       ZYRUN_INPUT_OWNER's with mode 0444, so the app
 *                       opens it for reading alone and no byte of the
 *                       screen's memory is written or mapped to be written
 *                       through it. Its calls that change the screen are
 *                       held by the filter ("The frame buffer" above),
 *                       since they do not ask how the node was opened.
 *   /dev/mali0, /dev/pvr_sync, /dev/dma_heap
 *                       written, where a vendor's graphics driver has
 *                       them, for the same reason.
 *   /dev/snd            not the system's folder: the nodes an app's sound
 *                       is played through, each made anew in the box's
 *                       own /dev as the pad's are (the same device, by its
 *                       numbers), and no other. What its "default" opens,
 *                       read in alsa-lib 1.2.15 (plug, the equalizer's
 *                       plugin, plug, dmix on the card: sd/zyperos/
 *                       eq-port.sh, /etc/asound.conf):
 *                         controlC<card>      written: alsa-lib opens it
 *                                             for both ways before it
 *                                             opens a PCM (pcm_hw.c,
 *                                             snd_pcm_hw_open), so one
 *                                             made read only would leave
 *                                             an app with no sound, and
 *                                             would not hold the mixer
 *                                             either: the filter does
 *                                             ("The sound card's mixer")
 *                         pcmC<card>D<dev>p   written: a playback PCM
 *                         timer               read, another user's as the
 *                                             pad's nodes are: the mix
 *                                             waits on the PCM's timer
 *                                             and cannot be made without
 *                                             it (pcm_direct.c,
 *                                             snd_pcm_direct_initialize_
 *                                             poll_fd; timer_hw.c opens
 *                                             it for reading)
 *                       Every card's, a USB sound device's the same. Never
 *                       a capture PCM (pcmC*D*c: the microphone, which no
 *                       permission word covers), the sequencer (seq), raw
 *                       MIDI (midiC*), a hardware-dependent node (hwC*) or
 *                       anything else the folder holds. A card that comes
 *                       after the box is built is in the app's box at its
 *                       next start. The playback PCM is the hardware's own:
 *                       an app can play into it past the system's
 *                       equalizer and a volume made in software, which
 *                       are steps of its "default" and no wall; a volume
 *                       that is a control of the card's mixer it cannot
 *                       change.
 *   /dev/null, /dev/zero, /dev/full
 *                       written: that is what they are for, and nothing
 *                       is behind them.
 *   /dev/urandom, /dev/random
 *                       written: a write adds to the kernel's entropy and
 *                       gives nobody any of it, which every user may do. */
#define ZYRUN_INPUT_OWNER 65534

/* What a name in the system's /dev/snd is to a box ("The device nodes"
 * above, /dev/snd): a node sound is played through, made anew and written;
 * the timer, made anew and read; or nothing a box has */
enum zyrun_snd {
	ZYRUN_SND_NONE,
	ZYRUN_SND_PLAY,   /* controlC<card>, pcmC<card>D<device>p */
	ZYRUN_SND_TIMER,  /* timer */
};
enum zyrun_snd zyrun_snd_node(const char *name);

/* One architecture's numbers for the filter */
struct zyrun_calls {
	uint32_t arch;           /* its AUDIT_ARCH_ */
	const uint16_t *never;   /* each answered EPERM */
	int nnever;
	const uint16_t *absent;  /* each answered ENOSYS */
	int nabsent;
	uint16_t self[4];        /* kill, tgkill, rt_sigqueueinfo, rt_tgsigqueueinfo */
	uint16_t prctl;
	uint16_t timer_create;
	uint16_t socketpair;
	uint16_t bind;
	uint16_t futex;
	struct {
		uint16_t nr;
		uint16_t flags;  /* which argument its flags are, from 0 */
	} recv[3];               /* recvfrom, recvmsg, recvmmsg */
	uint16_t newest;         /* the last number that is a call the list knows */
	uint16_t own[5];         /* prlimit64, sched_setaffinity, _setscheduler, _setparam, _setattr */
	uint16_t setpriority;
	uint16_t clone;
	uint16_t fcntl;
	uint16_t ioctl;
	uint16_t socket;
};

/* The handhelds' */
extern const struct zyrun_calls zyrun_aarch64;

/* More than any filter built here is long; the kernel takes 4096 */
#define ZYRUN_FILTER_MAX 512

/* The filter for a process whose id is pid, into out: how many instructions,
 * -1 where cap is too few. In order:
 *   a call of another architecture (a 32-bit program's numbers mean other
 *   calls) is answered `ends`: ZYRUN_RET_KILL, which ends the process,
 *   where the running kernel knows that answer, and ZYRUN_RET_KILL_THREAD
 *   on a kernel before Linux 4.14, which ends the thread that made the
 *   call (tools/zyrun.c asks the kernel which it has). The older answer is
 *   as strong here. Under either the call is never made, and nothing the
 *   app set up is run for it: no handler, as the signal seccomp's trap
 *   sends would run one where the app had set it, and so let an app go on
 *   past the call. And the thread's end is the process's on a handheld: an
 *   aarch64 process makes calls of one architecture from its exec to its
 *   end, a 32-bit program is a process that was just exec'd, an exec
 *   leaves a process one thread, and its first call of any kind is the
 *   one that ends it;
 *   a call whose number is above calls->newest is answered ENOSYS;
 *   futex is answered ENOSYS unless its command is one of the seven above;
 *   each of calls->recv is answered EPERM with MSG_PEEK among its flags;
 *   ioctl and fcntl, the two of these a game makes most, are answered EPERM
 *   for the commands above, the mixer's among them, every one of the
 *   pad's that has the write direction but its three and every one of the
 *   frame buffer's but its one, and go on for every other;
 *   clone is answered EPERM with a namespace flag, or with a signal for
 *   its parent that is neither none nor SIGCHLD, and clone3 ENOSYS;
 *   each of calls->absent is answered ENOSYS;
 *   each of calls->never is answered EPERM;
 *   each of calls->self is answered EPERM unless its first argument, the
 *   process it signals, is pid, and with pid too where the signal is one
 *   of the five that continue or stop ("Stopped is stopped" above);
 *   prctl is answered EPERM for PR_SET_PDEATHSIG with one of the five;
 *   timer_create is answered EPERM unless its second argument is NULL;
 *   socketpair is answered EPERM unless its type is a stream or a
 *   sequenced packet, and bind is answered EPERM without net;
 *   each of calls->own, and setpriority for a process, is answered EPERM
 *   unless the process it names is pid or 0;
 *   socket is answered EPERM, or with net unless its family is one of the
 *   two above;
 *   every other call goes on.
 * A call's number is loaded once: each rule that looks at an argument ends
 * in an answer. */
int zyrun_filter(const struct zyrun_calls *calls, uint32_t pid, bool net, uint32_t ends,
                 struct zyrun_insn *out, int cap);

#endif
