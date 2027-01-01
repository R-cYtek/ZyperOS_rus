/* SPDX-License-Identifier: GPL-3.0-only */
/* zyrun: an app in its box (src/zyrun.h says why). Part of the image
 * (plastron's package zyperos puts it in /usr/lib/zyperos), as the root the
 * box is made from is.
 *
 *   zyrun [--net] [--folder SRC NAME]... [--cache DIR]
 *         [--cards STAGE [--send]] [--eq SHARE CONF HOOK] [--rumble DIR [--motor]]
 *         [--keys FILE] [--fb] --app DIR --data DIR -- /app/PROGRAM [ARGS...]
 *   zyrun --probe --kernel LEVEL [--box VERSION]
 *
 * The second starts no app: it says whether this system can hold a box at
 * all (probe, below; src/zyrun.h, "Whether a box can be made here").
 *
 * It builds the box around itself and then becomes the app: the same
 * process, so whoever started it has the app's pid, stops and continues it
 * and reads its status as a port's. The box is four things.
 *
 * A root of its own, in a mount namespace of its own (the steps are
 * portroot's and bubblewrap's: a small tmpfs, what it has bound into it,
 * pivot_root, the old root let go; then the tmpfs made read only). In it:
 *   /usr          the system's, read only, and /lib, /lib64, /bin and /sbin
 *                 the links to it the system has
 *   /boot/closed  only the libraries /usr/lib links to, each read only
 *   /etc          ld.so.cache, asound.conf, powervr.ini and localtime; with --net
 *                 resolv.conf, hosts and ssl too, and with --ca FILE the
 *                 system's certificates file (ZYRUN_CA), read only
 *   /dev          null, zero, full, urandom and random; dri (the
 *                 screen); mali0, pvr_sync and dma_heap where a
 *                 vendor's graphics driver has them; with --fb the frame
 *                 buffer, fb0, made anew and read only as the pad is; and
 *                 a /dev/shm of its own. No disk, no card, no terminal. Each of them read
 *                 only: a device node on a read-only mount still opens for
 *                 writing, which is how a device is used, but no node of
 *                 the system's /dev can be removed, renamed, given another
 *                 mode or joined by a new file. And input, the pad: not the
 *                 system's folder but each of its event nodes made anew,
 *                 another user's and read only, so the app reads the
 *                 buttons and can write no press. And snd, the sound: not
 *                 the system's folder either but the nodes sound is
 *                 played through made anew, each card's control node and
 *                 playback PCMs and the timer the mix waits on, so no
 *                 microphone, sequencer or MIDI node is in a box
 *                 (src/zyrun.h, "The device nodes", has every node and why
 *                 it is written or not).
 *   /proc         the app's own processes and nothing of the kernel's
 *                 (subset=pid, hidepid=4). A kernel before Linux 5.8 knows
 *                 neither: there it is the whole /proc, read only, with
 *                 every other process hidden (hidepid=2, which the image
 *                 sets at boot and zyrun reads back), and zyrun says so. Which it is, zyrun reads from what was mounted, never
 *                 from the mount's answer, and where the whole one is not
 *                 closed there is no box (src/zyrun.h, "/proc in the box").
 *   /sys          the system's, read only: Mesa finds the graphics driver
 *                 through it, and with no /sys an app gets no picture ("EGL
 *                 not initialized"). sysfs alone, not what is mounted in it:
 *                 configfs, where the USB port's function is set, and
 *                 debugfs stay outside.
 *   /tmp          64 MB of RAM
 *   /app          the pack, read only
 *   /data         the app's own folder: no set-id, no device node, nothing
 *                 run from it
 *   /cache        with --cache, what it can make again, as /data
 *   /media/NAME   each folder of the card it asked for, or the player
 *                 picked for it, as /data
 *   /media/.cards with --cards, the stage whoever started the app keeps
 *                 outside for an app with the card permission (src/zyrun.h,
 *                 "A card in the box"), here as a slave of it and read
 *                 only: what its keeper mounts on it or takes off it comes
 *                 and goes in here by the kernel's own hand
 *   /media/Card   a link to the stage's folder of the system card, which
 *                 is there in three layers (tools/zycard.h): its top read
 *                 only, the system's own folders hidden, the folders the
 *                 system runs programs from read only, every other one
 *                 written; a folder the system makes at its top for the
 *                 app is written from the moment it is there
 *   /media/Card 2 a link to the stage's folder of the second card, on a
 *                 handheld with a second slot: the card in the same layers
 *                 while it is in, an empty folder while it is not
 *                 And the stage's two pipes, which the app asks the system
 *                 for a change at a card's top or in Bios by and reads the
 *                 answer from (src/cardask.h): each another user's, the
 *                 first only written and the second only read
 *   /run/zyperos/eq and two files in /tmp
 *                 with --eq, the equalizer a port's sound goes through,
 *                 read only (sd/zyperos/eq-port.sh)
 *   /run/zyperos/rumble
 *                 with --rumble, the folder with the pipe the app asks the
 *                 system for the motor by, read only, the pipe another
 *                 user's and only written (src/zyrun.h, "The motor")
 *   /run/zyperos/keys
 *                 with --keys, a script for the buttons, read only, and a
 *                 folder of /cache for its pictures (src/zyrun.h, "A
 *                 script")
 * Each of the system's folders is bound as that one mount, without what is
 * mounted under it, so its flags are the flags of all of it, and as a mount
 * of the box's own: nothing the system mounts later comes in through one. What the
 * starter left open beyond the three standard files is closed first: an
 * open folder is a way around any root.
 *
 * No right: it stays user 0, which the card's files and the device nodes
 * are for, and gives up every capability, in the three sets and in the
 * bounding set, with no_new_privs and the securebits NOROOT and
 * NO_SETUID_FIXUP locked, so no exec and no set-id file gives one back.
 *
 * A system call filter (src/zyrun.h has its list and its order): a signal
 * goes to the app's own process alone, by its id or by a file's ownership,
 * and never one that continues or stops a process, by any call that names
 * a signal or has the kernel send one later (a stopped app stays stopped);
 * limits and the scheduler are the app's own process's alone; no new
 * namespace, by unshare or by clone; no link made; no message queue;
 * nothing typed into a terminal; the pad read and never changed (no grab,
 * no effect for its motor, no other key or range for the whole system);
 * the sound card's mixer left as it is; a socket is refused, or with --net
 * is one of the two internet families, and a pair of local sockets is a
 * stream or a sequenced packet, never a datagram; a call newer than the
 * list says it is not there.
 *
 * And the first place when memory runs out: its out-of-memory score is the
 * highest, set before anything else, with the right it then gives up, so
 * the app cannot lower it.
 *
 * In the box HOME is /data, XDG_RUNTIME_DIR and TMPDIR are /tmp,
 * ZY_APP_DIR is /app, ZY_DATA_DIR is /data, ZY_CACHE_DIR is /cache where
 * there is one and unset where not, ZY_AWAKE is the file an app asks to
 * be kept awake by (ZYRUN_AWAKE), ZY_RUMBLE is the motor's pipe with
 * --rumble and unset without, ZY_CARD_ASK and ZY_CARD_SAID are the stage's
 * two pipes where it has them and unset where not, and ZY_KEYS and
 * ZY_SHOTS are the script and its pictures' folder with --keys and unset
 * without; the rest of the environment is the starter's. The working
 * folder is /app.
 *
 * Any step that fails ends it with the step's error on stderr and the
 * status ZYRUN_FAILED (125): the app never starts half boxed. Root only, as
 * mounts are.
 *
 * Limits. The filter knows one process id, the app's own. A child the app
 * forks has another, so it can signal the app's own process and no other,
 * itself included (raise() and abort() in it are refused): an app of API
 * level 1 is one process with threads. A thread's priority and CPUs are set by a thread id, which the
 * filter does not know either: 0, the calling thread, and the first thread's
 * id, which is the process's, go on, and any other thread named by its id
 * is refused, by itself too (SDL's thread priority, Mesa's thread pinning:
 * both go on without). clone3 says "no such call", so the C library starts
 * threads with clone, whose flags the filter reads. A kernel before Linux
 * 4.14 does not know the answer that ends a whole process: the filter is
 * built for it with the one that ends the calling thread of a 32-bit
 * program, which on a handheld is that program's end (src/zyrun.h,
 * zyrun_filter). On x86-64, which only make check-zyrun runs it on, the
 * x32 calls have numbers above the list's newest and are answered as a
 * call that is not there. */
#define _GNU_SOURCE
#include "zyrun.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <linux/audit.h>
#include <linux/capability.h>
#include <linux/fb.h>
#include <linux/filter.h>
#include <linux/futex.h>
#include <linux/input.h>
#include <linux/seccomp.h>
#include <linux/securebits.h>
#include <linux/sockios.h>
#include <sound/asound.h>
#include <sys/wait.h>

/* Two names the kernel's ABI has and an older kernel's headers do not: the C
 * library of a handheld on Linux 4.9 is built against that kernel's
 * headers, and zyrun is built for every handheld. Each is the kernel's own
 * fixed number, which a newer kernel under the same program answers by, so
 * it is written here where the header is older than the number.
 *
 * SECCOMP_RET_KILL_PROCESS, SECCOMP_RET_KILL_THREAD and
 * SECCOMP_GET_ACTION_AVAIL: include/uapi/linux/seccomp.h from Linux 4.14.
 * Before it the thread's end was named SECCOMP_RET_KILL, the same 0. */
#ifndef SECCOMP_RET_KILL_PROCESS
#define SECCOMP_RET_KILL_PROCESS 0x80000000U
#endif
#ifndef SECCOMP_RET_KILL_THREAD
#define SECCOMP_RET_KILL_THREAD 0x00000000U
#endif
#ifndef SECCOMP_GET_ACTION_AVAIL
#define SECCOMP_GET_ACTION_AVAIL 2U
#endif
/* kexec_file_load on aarch64: 294 in include/uapi/asm-generic/unistd.h, a
 * number aarch64 has had a call behind since Linux 5.0. An older kernel
 * answers it "no such call"; the filter refuses it by its number all the
 * same, for the kernel the handheld may run next. */
#if defined(__aarch64__) && !defined(SYS_kexec_file_load)
#define SYS_kexec_file_load 294
#endif

/* src/zyrun.h's values are the kernel's */
_Static_assert(sizeof(struct zyrun_insn) == sizeof(struct sock_filter) &&
               offsetof(struct zyrun_insn, code) == offsetof(struct sock_filter, code) &&
               offsetof(struct zyrun_insn, jt) == offsetof(struct sock_filter, jt) &&
               offsetof(struct zyrun_insn, jf) == offsetof(struct sock_filter, jf) &&
               offsetof(struct zyrun_insn, k) == offsetof(struct sock_filter, k),
               "zyrun_insn is sock_filter");
_Static_assert(ZYRUN_BPF_LOAD == (BPF_LD | BPF_W | BPF_ABS) &&
               ZYRUN_BPF_JEQ == (BPF_JMP | BPF_JEQ | BPF_K) &&
               ZYRUN_BPF_JGT == (BPF_JMP | BPF_JGT | BPF_K) &&
               ZYRUN_BPF_JSET == (BPF_JMP | BPF_JSET | BPF_K) &&
               ZYRUN_BPF_AND == (BPF_ALU | BPF_AND | BPF_K) &&
               ZYRUN_BPF_RET == (BPF_RET | BPF_K), "the BPF instructions");
_Static_assert(ZYRUN_RET_KILL == SECCOMP_RET_KILL_PROCESS &&
               ZYRUN_RET_KILL_THREAD == SECCOMP_RET_KILL_THREAD && ZYRUN_RET_KILL_THREAD == SECCOMP_RET_KILL &&
               ZYRUN_RET_EPERM == (SECCOMP_RET_ERRNO | EPERM) &&
               ZYRUN_RET_ENOSYS == (SECCOMP_RET_ERRNO | ENOSYS) &&
               ZYRUN_RET_ALLOW == SECCOMP_RET_ALLOW, "seccomp's answers");
_Static_assert(ZYRUN_DATA_NR == offsetof(struct seccomp_data, nr) &&
               ZYRUN_DATA_ARCH == offsetof(struct seccomp_data, arch) &&
               ZYRUN_DATA_ARG(0) == offsetof(struct seccomp_data, args) &&
               ZYRUN_DATA_ARG(6) == ZYRUN_DATA_SIZE &&
               ZYRUN_DATA_SIZE == sizeof(struct seccomp_data), "seccomp_data");
_Static_assert(ZYRUN_AF_INET == AF_INET && ZYRUN_AF_INET6 == AF_INET6, "the internet families");
/* CLONE_NEWTIME (0x80, Linux 5.6) by its value: an older C library's sched.h
 * has no name for it */
_Static_assert(ZYRUN_CLONE_NEW == (CLONE_NEWNS | CLONE_NEWCGROUP | CLONE_NEWUTS | CLONE_NEWIPC |
                                   CLONE_NEWUSER | CLONE_NEWPID | CLONE_NEWNET | 0x80),
               "the namespace flags of clone");
#ifdef CLONE_NEWTIME
_Static_assert(CLONE_NEWTIME == 0x80, "CLONE_NEWTIME");
#endif
#ifdef SYS_clone3
_Static_assert(SYS_clone3 == ZYRUN_NR_CLONE3, "clone3");
#endif
_Static_assert(ZYRUN_PRIO_PROCESS == PRIO_PROCESS, "setpriority's which");
_Static_assert(ZYRUN_SIGCONT == SIGCONT && ZYRUN_SIGSTOP == SIGSTOP && ZYRUN_SIGTSTP == SIGTSTP &&
               ZYRUN_SIGTTIN == SIGTTIN && ZYRUN_SIGTTOU == SIGTTOU && ZYRUN_SIGCHLD == SIGCHLD,
               "the signals that continue and stop, and a child's end");
_Static_assert(ZYRUN_CLONE_SIGNAL == CSIGNAL && ZYRUN_PR_SET_PDEATHSIG == PR_SET_PDEATHSIG,
               "clone's signal for the parent, and prctl's for the child");
_Static_assert(ZYRUN_SOCK_STREAM == SOCK_STREAM && ZYRUN_SOCK_SEQPACKET == SOCK_SEQPACKET &&
               (SOCK_DGRAM & ZYRUN_SOCK_TYPE_MASK) == SOCK_DGRAM && (SOCK_RAW & ZYRUN_SOCK_TYPE_MASK) == SOCK_RAW &&
               ((SOCK_NONBLOCK | SOCK_CLOEXEC) & ZYRUN_SOCK_TYPE_MASK) == 0,
               "a socket's types, under the two flags a C library adds");
_Static_assert(ZYRUN_FUTEX_COMMAND == (uint32_t)FUTEX_CMD_MASK && ZYRUN_FUTEX_WAIT == FUTEX_WAIT &&
               ZYRUN_FUTEX_WAKE == FUTEX_WAKE && ZYRUN_FUTEX_REQUEUE == FUTEX_REQUEUE &&
               ZYRUN_FUTEX_CMP_REQUEUE == FUTEX_CMP_REQUEUE && ZYRUN_FUTEX_WAKE_OP == FUTEX_WAKE_OP &&
               ZYRUN_FUTEX_WAIT_BITSET == FUTEX_WAIT_BITSET && ZYRUN_FUTEX_WAKE_BITSET == FUTEX_WAKE_BITSET,
               "futex's commands and the flags over them");
_Static_assert(ZYRUN_MSG_PEEK == MSG_PEEK, "a receive's flag");
_Static_assert(ZYRUN_F_SETOWN == F_SETOWN && ZYRUN_F_SETSIG == F_SETSIG &&
               ZYRUN_F_SETOWN_EX == F_SETOWN_EX, "fcntl's commands");
_Static_assert(ZYRUN_FIOSETOWN == FIOSETOWN && ZYRUN_SIOCSPGRP == SIOCSPGRP &&
               ZYRUN_TIOCSTI == TIOCSTI && ZYRUN_TIOCLINUX == TIOCLINUX, "ioctl's commands");
/* The pad's: the write bit and evdev's type, which each call that changes
 * the pad has, and the three that are the caller's own file's */
#define PAD_WRITES(cmd) (((uint32_t)(cmd) & ZYRUN_EVIOC_WRITE_MASK) == ZYRUN_EVIOC_WRITE)
_Static_assert(ZYRUN_EVIOC_WRITE_MASK == (((uint32_t)_IOC_WRITE << _IOC_DIRSHIFT) |
                                          ((uint32_t)_IOC_TYPEMASK << _IOC_TYPESHIFT)) &&
               ZYRUN_EVIOC_WRITE == (((uint32_t)_IOC_WRITE << _IOC_DIRSHIFT) | ((uint32_t)'E' << _IOC_TYPESHIFT)),
               "the write direction and evdev's type");
_Static_assert(PAD_WRITES(EVIOCGRAB) && PAD_WRITES(EVIOCSFF) && PAD_WRITES(EVIOCRMFF) &&
               PAD_WRITES(EVIOCSREP) && PAD_WRITES(EVIOCSKEYCODE) && PAD_WRITES(EVIOCSKEYCODE_V2) &&
               PAD_WRITES(EVIOCSABS(0)) && PAD_WRITES(EVIOCSABS(ABS_MAX)),
               "the pad's ioctls that change it for everyone");
_Static_assert(!PAD_WRITES(EVIOCGVERSION) && !PAD_WRITES(EVIOCGID) && !PAD_WRITES(EVIOCGNAME(64)) &&
               !PAD_WRITES(EVIOCGKEY(64)) && !PAD_WRITES(EVIOCGBIT(EV_KEY, 64)) && !PAD_WRITES(EVIOCGABS(0)) &&
               !PAD_WRITES(EVIOCGEFFECTS) && !PAD_WRITES(EVIOCGKEYCODE) && !PAD_WRITES(EVIOCGREP),
               "the pad's ioctls that read it");
_Static_assert(ZYRUN_EVIOCREVOKE == EVIOCREVOKE && ZYRUN_EVIOCSCLOCKID == EVIOCSCLOCKID,
               "the pad's ioctls of the caller's own file");
#ifdef EVIOCSMASK  /* Linux 4.4 */
_Static_assert(ZYRUN_EVIOCSMASK == EVIOCSMASK, "EVIOCSMASK");
#endif
/* The mixer's, on the two architectures alike */
_Static_assert(ZYRUN_SND_ELEM_WRITE == SNDRV_CTL_IOCTL_ELEM_WRITE &&
               ZYRUN_SND_ELEM_LOCK == SNDRV_CTL_IOCTL_ELEM_LOCK &&
               ZYRUN_SND_ELEM_ADD == SNDRV_CTL_IOCTL_ELEM_ADD &&
               ZYRUN_SND_ELEM_REPLACE == SNDRV_CTL_IOCTL_ELEM_REPLACE &&
               ZYRUN_SND_ELEM_REMOVE == SNDRV_CTL_IOCTL_ELEM_REMOVE &&
               ZYRUN_SND_TLV_WRITE == SNDRV_CTL_IOCTL_TLV_WRITE &&
               ZYRUN_SND_TLV_COMMAND == SNDRV_CTL_IOCTL_TLV_COMMAND, "the sound card's control ioctls");
/* The frame buffer's: its type, and the one that only reads it */
_Static_assert(ZYRUN_FBIOGET_VSCREENINFO == FBIOGET_VSCREENINFO &&
               (FBIOGET_VSCREENINFO & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               ZYRUN_FBIO_TYPE == ((uint32_t)'F' << _IOC_TYPESHIFT) &&
               ZYRUN_FBIO_TYPE_MASK == ((uint32_t)_IOC_TYPEMASK << _IOC_TYPESHIFT),
               "the frame buffer's ioctl that reads its mode, and its type");
_Static_assert((FBIOPUT_VSCREENINFO & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               (FBIOGET_FSCREENINFO & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               (FBIOPAN_DISPLAY & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               (FBIOBLANK & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               (FBIOPUTCMAP & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE &&
               (FBIO_WAITFORVSYNC & ZYRUN_FBIO_TYPE_MASK) == ZYRUN_FBIO_TYPE,
               "the frame buffer's ioctls that change the screen, and its newer ones, have its type");
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "an argument's low word comes first");

#if defined(__aarch64__)
/* The handhelds: the numbers the check runs the filter on */
#define X(name, nr) _Static_assert(SYS_##name == (nr), #name);
ZYRUN_NEVER_OLD(X)
#undef X
_Static_assert(ZYRUN_ARCH_AARCH64 == AUDIT_ARCH_AARCH64 && SYS_kill == ZYRUN_NR_KILL &&
               SYS_tgkill == ZYRUN_NR_TGKILL && SYS_rt_sigqueueinfo == ZYRUN_NR_RT_SIGQUEUEINFO &&
               SYS_rt_tgsigqueueinfo == ZYRUN_NR_RT_TGSIGQUEUEINFO && SYS_socket == ZYRUN_NR_SOCKET,
               "aarch64's numbers");
_Static_assert(SYS_prlimit64 == ZYRUN_NR_PRLIMIT64 && SYS_sched_setaffinity == ZYRUN_NR_SCHED_SETAFFINITY &&
               SYS_sched_setscheduler == ZYRUN_NR_SCHED_SETSCHEDULER &&
               SYS_sched_setparam == ZYRUN_NR_SCHED_SETPARAM && SYS_sched_setattr == ZYRUN_NR_SCHED_SETATTR &&
               SYS_setpriority == ZYRUN_NR_SETPRIORITY && SYS_clone == ZYRUN_NR_CLONE &&
               SYS_fcntl == ZYRUN_NR_FCNTL && SYS_ioctl == ZYRUN_NR_IOCTL,
               "aarch64's numbers, the calls answered by an argument");
_Static_assert(SYS_prctl == ZYRUN_NR_PRCTL && SYS_timer_create == ZYRUN_NR_TIMER_CREATE &&
               SYS_socketpair == ZYRUN_NR_SOCKETPAIR && SYS_bind == ZYRUN_NR_BIND,
               "aarch64's numbers: prctl, timer_create, socketpair, bind");
_Static_assert(SYS_futex == ZYRUN_NR_FUTEX && SYS_recvfrom == ZYRUN_NR_RECVFROM &&
               SYS_recvmsg == ZYRUN_NR_RECVMSG && SYS_recvmmsg == ZYRUN_NR_RECVMMSG,
               "aarch64's numbers: futex, recvfrom, recvmsg, recvmmsg");
#define CALLS zyrun_aarch64
#elif defined(__x86_64__)
/* A computer that runs make check-zyrun: the same calls, by its numbers */
static const uint16_t here_never[] = {
#define X(name, nr) SYS_##name,
	ZYRUN_NEVER_OLD(X)
#undef X
#define X(name, nr) nr,
	ZYRUN_NEVER_NEW(X)
#undef X
	/* The two older calls that make a link, which aarch64 never had */
	SYS_symlink, SYS_link,
};
static const struct zyrun_calls here = {
	.arch = AUDIT_ARCH_X86_64,
	.never = here_never,
	.nnever = (int)(sizeof here_never / sizeof here_never[0]),
	.self = { SYS_kill, SYS_tgkill, SYS_rt_sigqueueinfo, SYS_rt_tgsigqueueinfo },
	.prctl = SYS_prctl,
	.timer_create = SYS_timer_create,
	.socketpair = SYS_socketpair,
	.bind = SYS_bind,
	.futex = SYS_futex,
	.recv = { { SYS_recvfrom, 3 }, { SYS_recvmsg, 2 }, { SYS_recvmmsg, 3 } },
	.newest = ZYRUN_NR_NEWEST,
	.own = { SYS_prlimit64, SYS_sched_setaffinity, SYS_sched_setscheduler, SYS_sched_setparam,
	         SYS_sched_setattr },
	.setpriority = SYS_setpriority,
	.clone = SYS_clone,
	.fcntl = SYS_fcntl,
	.ioctl = SYS_ioctl,
	.socket = SYS_socket,
};
#define CALLS here
#else
#error "zyrun: this architecture's system call numbers are not listed (src/zyrun.h)"
#endif

/* close_range, Linux 5.9: one number on every architecture */
#define NR_CLOSE_RANGE 436

/* Where the box's root is built: a folder of its own in /tmp, named by the
 * process, under a tmpfs in the namespace alone */
#define BUILD "/tmp"
#define OLD   "/old"
static char root[40];
/* The tmpfs is on root and is not the root yet */
static bool building;

/* The step that failed, said; nothing of the box left in the system's /tmp
 * (the namespace and its mounts go with the process) */
static void die(const char *step, const char *what)
{
	fprintf(stderr, "zyrun: %s%s%s: %s\n", step, what ? " " : "", what ? what : "", strerror(errno));
	if (building && umount2(root, MNT_DETACH) == 0) rmdir(root);
	exit(ZYRUN_FAILED);
}

/* First to go when memory runs out, before the launcher and the system */
static void oom_first(void)
{
	int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);

	if (fd < 0 || write(fd, "1000", 4) != 4) die("the out-of-memory score", NULL);
	close(fd);
}

/* Every open file but the three standard ones, closed */
static void close_others(void)
{
	struct dirent *e;
	DIR *d;

	if (syscall(NR_CLOSE_RANGE, 3U, ~0U, 0U) == 0) return;
	if (errno != ENOSYS) die("closing the open files", NULL);
	/* A kernel before 5.9: one by one, from the list of them */
	if (!(d = opendir("/proc/self/fd"))) die("reading", "/proc/self/fd");
	while ((e = readdir(d)) != NULL) {
		char *end;
		long fd = strtol(e->d_name, &end, 10);

		if (end == e->d_name || *end != '\0') continue;
		if (fd > 2 && fd != dirfd(d)) close((int)fd);
	}
	closedir(d);
}

/* dst of the box as it is named while the box is built */
static void under(char to[PATH_MAX], const char *dst)
{
	if (snprintf(to, PATH_MAX, "%s%s", root, dst) >= PATH_MAX) {
		errno = ENAMETOOLONG;
		die("the path of", dst);
	}
}

static void folder(const char *dst)
{
	char to[PATH_MAX];

	under(to, dst);
	if (mkdir(to, 0755) != 0) die("making", dst);
}

/* A tmpfs of the box's own at dst */
static void tmpfs(const char *dst, unsigned long flags, const char *opts)
{
	char to[PATH_MAX];

	folder(dst);
	under(to, dst);
	if (mount("zyrun", to, "tmpfs", flags, opts) != 0) die("a tmpfs on", dst);
}

/* src as dst in the box: that one mount, without what is mounted under it,
 * with flags of its own, and the box's own: where the system shares its
 * mounts, what it mounts under src later does not come in. A bind takes its
 * source's flags, and mount(2) sets a bind's own in a second call. */
static void bind_in(const char *src, const char *dst, unsigned long flags)
{
	char to[PATH_MAX];
	struct stat st;
	int fd;

	under(to, dst);
	if (stat(src, &st) != 0) die("reading", src);
	if (S_ISDIR(st.st_mode)) {
		if (mkdir(to, 0755) != 0) die("making", dst);
	} else {
		if ((fd = open(to, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0644)) < 0) die("making", dst);
		close(fd);
	}
	if (mount(src, to, NULL, MS_BIND, NULL) != 0) die("binding", src);
	if (mount(NULL, to, NULL, MS_PRIVATE, NULL) != 0) die("making private", dst);
	if (flags && mount(NULL, to, NULL, MS_BIND | MS_REMOUNT | flags, NULL) != 0) die("the flags of", dst);
}

/* The pad's nodes (src/zyrun.h, "The device nodes"): each event node the
 * system has, made anew in the box's own /dev, the same device by its
 * numbers, another user's and read only, so the app reads the buttons and
 * writes no press. Asked of each name itself: a link in the system's folder
 * is no node. */
static void input_nodes(void)
{
	char dst[300], to[PATH_MAX];
	struct dirent *e;
	struct stat st;
	DIR *d = opendir("/dev/input");

	if (!d) {
		if (errno == ENOENT) return;
		die("reading", "/dev/input");
	}
	folder("/dev/input");
	while ((e = readdir(d)) != NULL) {
		if (strncmp(e->d_name, "event", 5) != 0) continue;
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISCHR(st.st_mode)) continue;
		snprintf(dst, sizeof dst, "/dev/input/%s", e->d_name);
		under(to, dst);
		if (mknod(to, S_IFCHR | 0444, st.st_rdev) != 0) die("making", dst);
		/* The mode again, whatever the starter's umask took of it */
		if (chown(to, ZYRUN_INPUT_OWNER, ZYRUN_INPUT_OWNER) != 0 || chmod(to, 0444) != 0)
			die("the owner and the mode of", dst);
	}
	closedir(d);
}

/* The sound's nodes (src/zyrun.h, "The device nodes"): of what the system
 * has in /dev/snd, each card's control node and each playback PCM, made
 * anew in the box's own /dev and written by the app, and the timer, made
 * anew, another user's and read. Nothing else of the folder: no capture
 * PCM, no sequencer, no raw MIDI. Asked of each name itself: a link there
 * is no node. A system with no sound has no /dev/snd, and its box none. */
static void snd_nodes(void)
{
	char dst[300], to[PATH_MAX];
	struct dirent *e;
	struct stat st;
	DIR *d = opendir("/dev/snd");

	if (!d) {
		if (errno == ENOENT) return;
		die("reading", "/dev/snd");
	}
	folder("/dev/snd");
	while ((e = readdir(d)) != NULL) {
		const enum zyrun_snd kind = zyrun_snd_node(e->d_name);
		const bool timer = kind == ZYRUN_SND_TIMER;

		if (kind == ZYRUN_SND_NONE) continue;
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISCHR(st.st_mode)) continue;
		snprintf(dst, sizeof dst, "/dev/snd/%s", e->d_name);
		under(to, dst);
		if (mknod(to, S_IFCHR | (timer ? 0444 : 0600), st.st_rdev) != 0) die("making", dst);
		/* The mode again, whatever the starter's umask took of it */
		if (chown(to, timer ? ZYRUN_INPUT_OWNER : 0, timer ? ZYRUN_INPUT_OWNER : 0) != 0 ||
		    chmod(to, timer ? 0444 : 0600) != 0)
			die("the owner and the mode of", dst);
	}
	closedir(d);
}

/* The frame buffer's node (src/zyrun.h, "The device nodes"), with --fb:
 * made anew in the box's own /dev as the pad's are, the same device by its
 * numbers, another user's and read only. A handheld that is given --fb and
 * has no such node has no box: its SDL would find no screen. */
static void fb_node(void)
{
	char to[PATH_MAX];
	struct stat st;

	if (lstat(ZYRUN_FB, &st) != 0) die("reading", ZYRUN_FB);
	if (!S_ISCHR(st.st_mode)) {
		errno = ENODEV;
		die("the frame buffer is no device node:", ZYRUN_FB);
	}
	under(to, ZYRUN_FB);
	if (mknod(to, S_IFCHR | 0444, st.st_rdev) != 0) die("making", ZYRUN_FB);
	if (chown(to, ZYRUN_INPUT_OWNER, ZYRUN_INPUT_OWNER) != 0 || chmod(to, 0444) != 0)
		die("the owner and the mode of", ZYRUN_FB);
}

/* The motor's pipe (src/zyrun.h, "The motor"): the folder whoever started
 * the app made for this run, read only in the box, and the pipe in it made
 * another user's with the one bit that lets everyone else write, before the
 * box gives up its rights. So the app writes its wishes and can neither
 * read them back, change the pipe nor put another in its place. Asked of
 * the name itself: a link or a plain file there is no pipe. */
/* The folder `dir` with an app's pipe `name` in it (the motor's, the
 * LEDs'), bound read only at `at`: the pipe is written by the app and
 * never read, changed or put aside by it */
static void wish_in(const char *dir, const char *name, const char *at, const char *no_pipe)
{
	char pipe[PATH_MAX];
	struct stat st;

	if (snprintf(pipe, sizeof pipe, "%s/%s", dir, name) >= (int)sizeof pipe) {
		errno = ENAMETOOLONG;
		die("the path of", dir);
	}
	if (lstat(pipe, &st) != 0) die("reading", pipe);
	if (!S_ISFIFO(st.st_mode)) {
		errno = EINVAL;
		die(no_pipe, pipe);
	}
	if (chown(pipe, ZYRUN_INPUT_OWNER, ZYRUN_INPUT_OWNER) != 0 || chmod(pipe, 0002) != 0)
		die("the owner and the mode of", pipe);
	bind_in(dir, at, MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC);
}

/* One of the stage's two pipes, made another user's with the one bit that
 * lets everyone else write it, or read it, before the box gives up its
 * rights: the app then has that one way with it and can neither change it
 * nor put another in its place, the stage being read only in the box.
 * Asked of the name itself: a link or a plain file there is no pipe. */
static void stage_pipe(const char *path, mode_t mode)
{
	struct stat st;

	if (lstat(path, &st) != 0) die("reading", path);
	if (!S_ISFIFO(st.st_mode)) {
		errno = EINVAL;
		die("the cards' pipe is no pipe:", path);
	}
	if (chown(path, ZYRUN_INPUT_OWNER, ZYRUN_INPUT_OWNER) != 0 || chmod(path, mode) != 0)
		die("the owner and the mode of", path);
}

/* The cards' stage (src/zyrun.h, "A card in the box"): the stage and what
 * is on it, as slaves of the system's, so a card and each layer of one
 * comes and goes in the box as the stage's keeper puts it there and takes
 * it away. The stage itself read only in here, what is on it with the
 * flags its keeper gave each layer; and the cards' names in the box, links
 * to the stage's folders. True where the stage has the two pipes. */
static bool cards_in(const char *stage)
{
	static const struct { const char *folder, *name, *link; } card[] = {
		{ ZYRUN_STAGE_CARD, ZYRUN_CARD, ZYRUN_CARD_LINK },
		{ ZYRUN_STAGE_CARD2, ZYRUN_CARD2, ZYRUN_CARD2_LINK },
	};
	char to[PATH_MAX], path[PATH_MAX], said[PATH_MAX];
	const unsigned long closed = MS_NOSUID | MS_NODEV | MS_NOEXEC;
	struct statvfs v;
	struct stat st;
	bool pipes;
	size_t i;

	if (snprintf(path, sizeof path, "%s/" ZYRUN_ASK_PIPE, stage) >= (int)sizeof path ||
	    snprintf(said, sizeof said, "%s/" ZYRUN_SAID_PIPE, stage) >= (int)sizeof said) {
		errno = ENAMETOOLONG;
		die("the path of", stage);
	}
	/* Both pipes or neither: half a way to ask is none */
	pipes = lstat(path, &st) == 0;
	if (pipes != (lstat(said, &st) == 0)) {
		errno = EINVAL;
		die("the stage has one of its two pipes and not the other:", stage);
	}
	if (pipes) {
		stage_pipe(path, 0002);
		stage_pipe(said, 0004);
	}
	folder(ZYRUN_STAGE);
	under(to, ZYRUN_STAGE);
	if (mount(stage, to, NULL, MS_BIND | MS_REC, NULL) != 0) die("binding", stage);
	if (mount(NULL, to, NULL, MS_REC | MS_SLAVE, NULL) != 0) die("making a slave of", stage);
	if (mount(NULL, to, NULL, MS_BIND | MS_REMOUNT | MS_RDONLY | closed, NULL) != 0)
		die("making read only", ZYRUN_STAGE);
	for (i = 0; i < sizeof card / sizeof card[0]; i++) {
		if (snprintf(path, sizeof path, "%s/%s", stage, card[i].folder) >= (int)sizeof path) {
			errno = ENAMETOOLONG;
			die("the path of", stage);
		}
		if (lstat(path, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
		/* The system card is on its folder from before the box, in its
		 * layers, whose top is read only. A folder that is written at
		 * its top is a card nobody layered: never handed to an app. */
		if (i == 0 && (statvfs(path, &v) != 0 || !(v.f_flag & ST_RDONLY))) {
			errno = EINVAL;
			die("the card on its stage is not read only at its top:", path);
		}
		under(to, card[i].name);
		if (symlink(card[i].link, to) != 0) die("the link", card[i].name);
	}
	return pipes;
}

/* A script for the buttons (src/zyrun.h, "A script"): the file itself, a
 * plain one, read only where ZY_KEYS will name it, and the folder of the
 * cache its pictures go to, made in the cache as it is outside */
static void keys_in(const struct zyrun_plan *plan)
{
	char shots[PATH_MAX];
	struct stat st;

	if (lstat(plan->keys, &st) != 0) die("reading", plan->keys);
	if (!S_ISREG(st.st_mode)) {
		errno = EINVAL;
		die("the script is no plain file:", plan->keys);
	}
	if (snprintf(shots, sizeof shots, "%s/" ZYRUN_SHOTS_NAME, plan->cache) >= (int)sizeof shots) {
		errno = ENAMETOOLONG;
		die("the path of", plan->cache);
	}
	if (mkdir(shots, 0755) != 0 && errno != EEXIST) die("making", shots);
	bind_in(plan->keys, ZYRUN_KEYS, MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC);
}

/* The same, where the system has it */
static void bind_if(const char *path, unsigned long flags)
{
	struct stat st;

	if (stat(path, &st) == 0) bind_in(path, path, flags);
	else if (errno != ENOENT && errno != ENOTDIR) die("reading", path);
}

/* The image has links in /usr/lib where a driver's libraries go. The
 * boot partition (read-only FAT) holds their bytes. Follow the image's
 * list, never the card's: no other slot's files, firmware or boot folder. */
static void closed_libraries(void)
{
	DIR *d = opendir("/usr/lib");
	struct dirent *e;
	bool made = false;

	if (!d) die("reading", "/usr/lib");
	for (;;) {
		char target[PATH_MAX];
		struct stat st;
		ssize_t n;

		errno = 0;
		e = readdir(d);
		if (!e) {
			if (errno) die("reading", "/usr/lib");
			break;
		}
		if (e->d_type != DT_LNK && e->d_type != DT_UNKNOWN) continue;
		n = readlinkat(dirfd(d), e->d_name, target, sizeof target);
		if (n < 0 && errno == EINVAL) continue;
		if (n < 0) die("reading the link", e->d_name);
		if (n == sizeof target) {
			errno = ENAMETOOLONG;
			die("reading the link", e->d_name);
		}
		target[n] = '\0';
		if (!zyrun_closed_library(e->d_name, target)) continue;
		if (lstat(target, &st) != 0) die("reading", target);
		if (!S_ISREG(st.st_mode)) {
			errno = EINVAL;
			die("the library is no plain file:", target);
		}
		if (!made) {
			folder("/boot");
			folder("/boot/closed");
			made = true;
		}
		bind_in(target, target, MS_RDONLY | MS_NOSUID | MS_NODEV);
	}
	closedir(d);
}

/* /lib, /bin and their like: the link the system has there, or the folder
 * itself where it is one */
static void same(const char *path)
{
	char to[PATH_MAX], link[PATH_MAX];
	ssize_t n = readlink(path, link, sizeof link - 1);

	if (n >= 0) {
		link[n] = '\0';
		under(to, path);
		if (symlink(link, to) != 0) die("the link", path);
	} else if (errno == EINVAL) {
		bind_in(path, path, MS_RDONLY);
	} else if (errno != ENOENT) {
		die("reading", path);
	}
}

/* /proc as the kernel gave it, for zyrun_proc_mount (src/zyrun.h, "/proc in
 * the box"): each step on the one folder `at`, the box's /proc or, for the
 * probe, a separate mount point in the asking process's namespace */
#define PROC_FLAGS (MS_NOSUID | MS_NODEV | MS_NOEXEC)
static int proc_new(void *at, const char *options)
{
	return mount("proc", at, "proc", PROC_FLAGS, options) == 0 ? 0 : errno;
}
static bool proc_whole(void *at)
{
	char sys[PATH_MAX];
	struct stat st;

	/* A path too long to ask is taken for the whole one: it is then closed */
	if (snprintf(sys, sizeof sys, "%s/sys", (const char *)at) >= (int)sizeof sys) return true;
	return lstat(sys, &st) == 0;
}
static int proc_read_only(void *at)
{
	return mount(NULL, at, NULL, MS_BIND | MS_REMOUNT | MS_RDONLY | PROC_FLAGS, NULL) == 0 ? 0 : errno;
}
static bool proc_is_read_only(void *at)
{
	struct statvfs v;

	return statvfs(at, &v) == 0 && (v.f_flag & ST_RDONLY) != 0;
}
/* The options of the mount at `at`, by its own line of mountinfo, read
 * through the /proc just mounted: the last line with that mount point */
static bool proc_hides(void *at)
{
	char file[PATH_MAX], line[2048], found[256] = "";
	FILE *f;

	if (snprintf(file, sizeof file, "%s/self/mountinfo", (const char *)at) >= (int)sizeof file) return false;
	if (!(f = fopen(file, "re"))) return false;
	while (fgets(line, sizeof line, f)) {
		char point[PATH_MAX], type[64], options[256];
		const char *rest = strstr(line, " - ");

		if (!rest || sscanf(line, "%*s %*s %*s %*s %4095s", point) != 1 || strcmp(point, at) != 0) continue;
		if (sscanf(rest + 3, "%63s %*s %255s", type, options) != 2 || strcmp(type, "proc") != 0) continue;
		snprintf(found, sizeof found, "%s", options);
	}
	fclose(f);
	return zyrun_proc_hides(found);
}
static const struct zyrun_proc_ops PROC_OPS = {
	proc_new, proc_whole, proc_hides, proc_read_only, proc_is_read_only,
};

/* The box's root, built under the tmpfs at root: every source is still
 * named as the system names it */
static bool build(const struct zyrun_plan *plan)
{
	static const char *const etc[] = { "/etc/ld.so.cache", "/etc/asound.conf", "/etc/localtime", "/etc/powervr.ini" };
	static const char *const etc_net[] = { "/etc/resolv.conf", "/etc/hosts", "/etc/ssl" };
	static const char *const dev[] = {
		"/dev/null", "/dev/zero", "/dev/full", "/dev/urandom", "/dev/random",
		"/dev/dri",
		"/dev/mali0", "/dev/pvr_sync", "/dev/dma_heap",
	};
	const unsigned long closed = MS_NOSUID | MS_NODEV | MS_NOEXEC;
	char to[PATH_MAX];
	enum zyrun_proc proc;
	bool pipes = false;
	size_t i;
	int f, e;

	bind_in("/usr", "/usr", MS_RDONLY);
	closed_libraries();
	same("/lib");
	same("/lib64");
	same("/bin");
	same("/sbin");

	folder("/etc");
	for (i = 0; i < sizeof etc / sizeof etc[0]; i++) bind_if(etc[i], MS_RDONLY);
	for (i = 0; plan->net && i < sizeof etc_net / sizeof etc_net[0]; i++) bind_if(etc_net[i], MS_RDONLY);
	/* The certificates the system trusts: its one file, read only */
	if (plan->net && plan->ca) bind_in(plan->ca, ZYRUN_CA, MS_RDONLY | closed);

	/* /dev: the nodes and the folders of nodes bound one by one, each read
	 * only (the system's /dev is one filesystem, and user 0 owns its
	 * folders), never nodev; then nothing more made in it */
	tmpfs("/dev", MS_NOSUID | MS_NOEXEC, "size=64k,mode=0755");
	for (i = 0; i < sizeof dev / sizeof dev[0]; i++) bind_if(dev[i], MS_RDONLY | MS_NOSUID | MS_NOEXEC);
	input_nodes();
	snd_nodes();
	if (plan->fb) fb_node();
	tmpfs("/dev/shm", closed, "size=16m,mode=1777");
	under(to, "/dev");
	if (mount(NULL, to, NULL, MS_BIND | MS_REMOUNT | MS_RDONLY | MS_NOSUID | MS_NOEXEC, NULL) != 0)
		die("making read only", "/dev");

	/* /proc: a mount of its own, told by what is in it and never by what
	 * the mount answered (src/zyrun.h, "/proc in the box"). The whole one
	 * that is not read only, or that shows the system's other processes,
	 * is no box */
	folder("/proc");
	under(to, "/proc");
	proc = zyrun_proc_mount(&PROC_OPS, to, &e);
	if (proc != ZYRUN_PROC_ITS_OWN && proc != ZYRUN_PROC_WHOLE) {
		fprintf(stderr, "zyrun: no box: %s%s%s\n", zyrun_proc_text(proc), e ? ": " : "", e ? strerror(e) : "");
		if (building && umount2(root, MNT_DETACH) == 0) rmdir(root);
		exit(ZYRUN_FAILED);
	}
	if (proc == ZYRUN_PROC_WHOLE) fprintf(stderr, "zyrun: this kernel's /proc has no subset=pid: %s\n", zyrun_proc_text(proc));
	bind_in("/sys", "/sys", MS_RDONLY | closed);

	tmpfs("/tmp", MS_NOSUID | MS_NODEV, "size=64m,mode=1777");
	bind_in(plan->app, "/app", MS_RDONLY | MS_NOSUID | MS_NODEV);
	bind_in(plan->data, "/data", closed);
	if (plan->cache) bind_in(plan->cache, "/cache", closed);
	if (plan->folders || plan->cards) folder("/media");
	for (f = 0; f < plan->folders; f++) {
		if (snprintf(to, sizeof to, "/media/%s", plan->folder[f].name) >= (int)sizeof to) {
			errno = ENAMETOOLONG;
			die("the path of", plan->folder[f].name);
		}
		bind_in(plan->folder[f].src, to, closed);
	}
	if (plan->cards) pipes = cards_in(plan->cards);
	if (plan->eq[0] || plan->rumble || plan->lights || plan->keys) {
		folder("/run");
		folder("/run/zyperos");
	}
	if (plan->rumble) wish_in(plan->rumble, ZYRUN_RUMBLE_PIPE, ZYRUN_RUMBLE_DIR, "the motor's pipe is no pipe:");
	if (plan->lights) wish_in(plan->lights, ZYRUN_LIGHTS_PIPE, ZYRUN_LIGHTS_DIR, "the LEDs' pipe is no pipe:");
	if (plan->keys) keys_in(plan);
	if (plan->eq[0]) {
		/* Where the plugin opens its bands, and where the hook names the
		 * PCMs: /tmp is the box's own, so both of its files are made in it */
		bind_in(plan->eq[0], ZYRUN_EQ_SHARE, MS_RDONLY | closed);
		bind_in(plan->eq[1], ZYRUN_EQ_CONF, MS_RDONLY | closed);
		bind_in(plan->eq[2], ZYRUN_EQ_HOOK, MS_RDONLY | closed);
	}
	return pipes;
}

/* No right: not now, not after an exec, not from a set-id file */
static void no_rights(void)
{
	struct __user_cap_header_struct head = { _LINUX_CAPABILITY_VERSION_3, 0 };
	struct __user_cap_data_struct none[_LINUX_CAPABILITY_U32S_3];
	int cap;

	if (setgroups(0, NULL) != 0) die("giving up its groups", NULL);
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) die("no_new_privs", NULL);
	if (prctl(PR_SET_SECUREBITS, SECBIT_NOROOT | SECBIT_NOROOT_LOCKED | SECBIT_NO_SETUID_FIXUP |
	          SECBIT_NO_SETUID_FIXUP_LOCKED | SECBIT_KEEP_CAPS_LOCKED, 0, 0, 0) != 0)
		die("the securebits", NULL);
	if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) != 0) die("the ambient capabilities", NULL);
	/* Every capability this kernel has; past its last it says EINVAL */
	for (cap = 0; cap < 64; cap++)
		if (prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) != 0 && errno != EINVAL) die("the bounding set", NULL);
	memset(none, 0, sizeof none);
	if (syscall(SYS_capset, &head, none) != 0) die("giving up its capabilities", NULL);
}

/* The filter, for this process and what it becomes */
static void filter(bool net)
{
	struct zyrun_insn built[ZYRUN_FILTER_MAX];
	struct sock_filter insns[ZYRUN_FILTER_MAX];
	struct sock_fprog prog;
	/* The answer that ends a whole process, where this kernel has it. It is
	 * asked, never taken from the kernel's version: the question itself is
	 * Linux 4.14's, as the answer is, so a kernel that does not know the
	 * question (EINVAL) does not know the answer either, and one that knows
	 * the question says so of each answer */
	uint32_t whole = SECCOMP_RET_KILL_PROCESS;
	uint32_t ends = syscall(SYS_seccomp, SECCOMP_GET_ACTION_AVAIL, 0U, &whole) == 0 ? ZYRUN_RET_KILL
	                                                                               : ZYRUN_RET_KILL_THREAD;
	int n = zyrun_filter(&CALLS, (uint32_t)getpid(), net, ends, built, ZYRUN_FILTER_MAX);

	if (n < 0) {
		errno = E2BIG;
		die("the system call filter", NULL);
	}
	memcpy(insns, built, (size_t)n * sizeof insns[0]);
	prog.len = (unsigned short)n;
	prog.filter = insns;
	if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) != 0) die("the system call filter (seccomp)", NULL);
}

/* ---- Whether a box can be made here (src/zyrun.h) ---- */

/* A lack, said in one line with the kernel's own error where it gave one
 * (e, 0 for none), and its status */
static int lacks(enum zyrun_lack lack, int e)
{
	fprintf(stderr, "zyrun: no box on this system: %s%s%s\n", zyrun_lack_text(lack), e ? ": " : "",
	        e ? strerror(e) : "");
	return (int)lack;
}

/* No new rights, then a filter that lets every call go on: what the box's
 * own filter is put on by, with nothing refused */
static int ask_filter(void)
{
	struct sock_filter all[] = { { BPF_RET | BPF_K, 0, 0, SECCOMP_RET_ALLOW } };
	struct sock_fprog prog = { 1, all };

	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) return lacks(ZYRUN_LACK_NO_NEW_PRIVS, errno);
	if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) != 0) return lacks(ZYRUN_LACK_FILTER, errno);
	return ZYRUN_HOLDS;
}

/* A mount namespace, and in it the /proc a box would get, mounted away
 * from the system's /proc and looked at as the box looks at it.
 * Nothing of it reaches the system's mounts (made a slave first, as the box
 * does), and it ends with this process. */
static int ask_namespace(void)
{
	enum zyrun_proc proc;
	int e;

	if (unshare(CLONE_NEWNS) != 0) return lacks(ZYRUN_LACK_NAMESPACE, errno);
	if (mount(NULL, "/", NULL, MS_REC | MS_SLAVE, NULL) != 0) return lacks(ZYRUN_LACK_NAMESPACE, errno);
	proc = zyrun_proc_probe(&PROC_OPS, &e);
	if (proc != ZYRUN_PROC_ITS_OWN && proc != ZYRUN_PROC_WHOLE) {
		fprintf(stderr, "zyrun: %s\n", zyrun_proc_text(proc));
		return lacks(ZYRUN_LACK_PROC, e);
	}
	return ZYRUN_HOLDS;
}

/* A question asked in a process of its own, which ends with it: what it
 * gave up or took on is gone with it, and the asker is as it was */
static int in_child(int (*ask)(void))
{
	int status;
	pid_t pid;

	fflush(stderr);
	if ((pid = fork()) < 0) return lacks(ZYRUN_LACK_ASKED, errno);
	if (pid == 0) _exit(ask());
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) return lacks(ZYRUN_LACK_ASKED, errno);
	if (!WIFEXITED(status)) return lacks(ZYRUN_LACK_ASKED, 0);
	return WEXITSTATUS(status);
}

/* `level`: what the handheld asks of its kernel (--kernel), and `box` what
 * the card's launch.sh asks of this box (--box), NULL for none */
static int probe(const char *level, const char *box)
{
	char list[4096], why[160];
	const char *no_limit;
	struct utsname kernel;
	ssize_t n = 0, got;
	int fd, lack;

	if (!zyrun_box_holds(box)) return lacks(ZYRUN_LACK_BOX, 0);
	if ((lack = in_child(ask_filter)) != ZYRUN_HOLDS) return lack;
	if (geteuid() != 0) return lacks(ZYRUN_LACK_ROOT, 0);
	if ((lack = in_child(ask_namespace)) != ZYRUN_HOLDS) return lack;
	/* The node zyapp asks for a free loop device by (tools/zyapp.c), which
	 * a kernel with loop devices has from its start */
	if (access("/dev/loop-control", F_OK) != 0 && access("/sys/class/misc/loop-control", F_OK) != 0)
		return lacks(ZYRUN_LACK_LOOP, 0);
	if ((fd = open("/proc/filesystems", O_RDONLY | O_CLOEXEC)) < 0) return lacks(ZYRUN_LACK_SQUASHFS, errno);
	while (n < (ssize_t)sizeof list - 1 && (got = read(fd, list + n, sizeof list - 1 - (size_t)n)) > 0) n += got;
	close(fd);
	list[n] = '\0';
	if (!zyrun_fs_listed(list, "squashfs")) return lacks(ZYRUN_LACK_SQUASHFS, 0);
	/* The limit on an app's processes (src/zyrun.h, "How many processes").
	 * A kernel with no control groups has no such file. */
	n = 0;
	if ((fd = open("/proc/cgroups", O_RDONLY | O_CLOEXEC)) >= 0) {
		while (n < (ssize_t)sizeof list - 1 && (got = read(fd, list + n, sizeof list - 1 - (size_t)n)) > 0) n += got;
		close(fd);
	}
	list[n] = '\0';
	no_limit = zyrun_pids_text(zyrun_pids_listed(list));
	if (no_limit) {
		fprintf(stderr, "zyrun: no box on this system: %s: %s\n", zyrun_lack_text(ZYRUN_LACK_LIMIT), no_limit);
		return ZYRUN_LACK_LIMIT;
	}
	/* A file only the top of a cgroup2 mount has */
	if (access(ZYRUN_TASKS_MOUNT "/cgroup.controllers", F_OK) != 0) return lacks(ZYRUN_LACK_GROUPS, 0);
	/* Last, what the kernel can only say of itself (src/zyrun.h, "What a
	 * kernel states about apps") */
	if (uname(&kernel) != 0) return lacks(ZYRUN_LACK_LEVEL, errno);
	if (!zyrun_level_holds(kernel.version, level, why, sizeof why)) {
		fprintf(stderr, "zyrun: no box on this system: %s\n", why);
		return ZYRUN_LACK_LEVEL;
	}
	return ZYRUN_HOLDS;
}

int main(int argc, char **argv)
{
	struct zyrun_plan plan;
	char path[PATH_MAX];
	const char *at, *level, *box;
	enum zyrun_bad bad;
	bool pipes;

	/* Before anything of a box: the probe changes nothing of its own
	 * process either */
	if (zyrun_probe_asked(argc, argv, &level, &box)) return probe(level, box);
	oom_first();
	if ((bad = zyrun_parse(argc, argv, &plan, &at)) != ZYRUN_OK) {
		fprintf(stderr, "zyrun: %s%s%s\n", zyrun_bad_text(bad), at ? ": " : "", at ? at : "");
		fprintf(stderr, "usage: zyrun [--net] [--folder SRC NAME]... [--cache DIR] [--cards STAGE [--send]]\n"
		                "             [--eq SHARE CONF HOOK] [--rumble DIR [--motor]] [--keys FILE] [--fb]\n"
		                "             --app DIR --data DIR -- /app/PROGRAM [ARGS...]\n"
		                "       zyrun --probe --kernel LEVEL [--box VERSION]\n");
		return ZYRUN_FAILED;
	}
	close_others();

	if (unshare(CLONE_NEWNS) != 0) die("a mount namespace", NULL);
	/* Nothing mounted in here goes out. What the system mounts from now on
	 * comes in only where it shares a mount for that, and of those the box
	 * keeps one, the cards' stage (cards_in): every other mount the
	 * box is made of is made private as it is bound (bind_in). A slave and
	 * not private here, since a private mount can follow nothing again. */
	if (mount(NULL, "/", NULL, MS_REC | MS_SLAVE, NULL) != 0) die("making / a slave", NULL);
	snprintf(root, sizeof root, BUILD "/.zyrun.%ld", (long)getpid());
	if (mkdir(root, 0755) != 0 && errno != EEXIST) die("making", root);
	if (mount("zyrun", root, "tmpfs", MS_NOSUID, "size=2m,mode=0755") != 0) {
		int e = errno;

		rmdir(root);
		errno = e;
		die("a tmpfs on", root);
	}
	building = true;
	pipes = build(&plan);

	/* The tmpfs is the root, the system's a folder in it; the folder the
	 * tmpfs was on is a plain one again and goes; then the system's root is
	 * let go, with every mount on it */
	folder(OLD);
	under(path, OLD);
	if (syscall(SYS_pivot_root, root, path) != 0) die("pivot_root into the box", NULL);
	building = false;
	if (chdir("/") != 0) die("the box's root", NULL);
	if (snprintf(path, sizeof path, OLD "%s", root) >= (int)sizeof path || rmdir(path) != 0)
		die("removing", root);
	if (umount2(OLD, MNT_DETACH) != 0) die("letting go of the system's root", NULL);
	if (rmdir(OLD) != 0) die("removing", OLD);
	/* Its own root read only: nothing new beside /app and /data */
	if (mount(NULL, "/", NULL, MS_REMOUNT | MS_RDONLY | MS_NOSUID, "size=2m,mode=0755") != 0)
		die("making / read only", NULL);

	no_rights();
	filter(plan.net);

	if (setenv("HOME", "/data", 1) != 0 || setenv("XDG_RUNTIME_DIR", "/tmp", 1) != 0 ||
	    setenv("TMPDIR", "/tmp", 1) != 0 || setenv("ZY_APP_DIR", "/app", 1) != 0 ||
	    setenv("ZY_DATA_DIR", "/data", 1) != 0 || setenv("ZY_AWAKE", ZYRUN_AWAKE, 1) != 0 ||
	    (plan.net ? setenv("ZY_NET_WANTED", ZYRUN_NET_WANTED, 1) : unsetenv("ZY_NET_WANTED")) != 0 ||
	    (plan.cache ? setenv("ZY_CACHE_DIR", "/cache", 1) : unsetenv("ZY_CACHE_DIR")) != 0 ||
	    (plan.motor ? setenv("ZY_RUMBLE", ZYRUN_RUMBLE, 1) : unsetenv("ZY_RUMBLE")) != 0 ||
	    (plan.rumble ? setenv("ZY_PAUSED", ZYRUN_RUMBLE, 1) : unsetenv("ZY_PAUSED")) != 0 ||
	    (plan.lights ? setenv("ZY_LIGHTS", ZYRUN_LIGHTS, 1) : unsetenv("ZY_LIGHTS")) != 0 ||
	    (pipes ? setenv("ZY_CARD_ASK", ZYRUN_ASK, 1) : unsetenv("ZY_CARD_ASK")) != 0 ||
	    (pipes ? setenv("ZY_CARD_SAID", ZYRUN_SAID, 1) : unsetenv("ZY_CARD_SAID")) != 0 ||
	    (pipes && plan.send ? setenv("ZY_SEND", "ask", 1) : unsetenv("ZY_SEND")) != 0 ||
	    (plan.keys ? setenv("ZY_KEYS", ZYRUN_KEYS, 1) : unsetenv("ZY_KEYS")) != 0 ||
	    (plan.net && plan.ca ? setenv("ZY_CA_FILE", ZYRUN_CA, 1) : unsetenv("ZY_CA_FILE")) != 0 ||
	    (plan.keys ? setenv("ZY_SHOTS", ZYRUN_SHOTS, 1) : unsetenv("ZY_SHOTS")) != 0)
		die("the environment", NULL);
	if (chdir("/app") != 0) die("the working folder", "/app");
	execv(plan.cmd[0], plan.cmd);
	die("starting", plan.cmd[0]);
	return ZYRUN_FAILED;
}
