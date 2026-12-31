CHECKS += check-zyrun
#| an app's box (`tools/zyrun.c`, `src/zyrun.h`): the program every app starts through, which gives
#| it a root of its own (the system's libraries, its pack at /app read only, its own folder at
#| /data, a card folder at /media/NAME), takes away every capability and puts a system call filter
#| on it, then becomes the app. Its command line, good and bad (folders named from /, a card
#| folder's NAME one plain name, the program under /app and nowhere else, each option once, the
#| motor's pipe's folder with `--rumble`, the cards' stage with `--cards` and no `--card` or
#| `--card2` any more, a script with `--keys` and never without a cache), and
#| its filter, the bytes the handheld installs, run by a classic BPF interpreter of the check's own
#| on a table of calls by their aarch64 numbers: each call an app never makes answered EPERM (mount
#| and the new mount calls, ptrace, bpf, modules, reboot, namespaces, the clock, another user,
#| io_uring, pidfd calls: the check's own list, which the filter's must equal), kill, tgkill and
#| the two sigqueue calls let through to the app's own process id alone and tkill never, prlimit64,
#| the four sched_set calls and setpriority of a process for its own id or 0 alone, clone refused
#| with any of the eight namespace flags and let through with a thread's or a fork's, clone3
#| answered ENOSYS (so the C library goes on to clone), fcntl's F_SETOWN, F_SETOWN_EX and F_SETSIG
#| and ioctl's FIOSETOWN, SIOCSPGRP, TIOCSTI and TIOCLINUX refused and every other command let
#| through, a socket never or with the internet permission AF_INET and AF_INET6 alone, an ordinary
#| call let through, another architecture's call ending the process, and the thread that made it
#| in the filter built for a kernel before Linux 4.14, which is the same but for that one answer;
#| the sound card's mixer left
#| alone (a control set, locked, made, replaced or taken away and its scale changed refused, what
#| alsa-lib asks of the control node before a PCM and a control read let through); every ioctl of
#| the pad's that has the write direction refused for every app, all 256 numbers of its type with
#| three sizes each (a grab, EVIOCSFF and EVIOCRMFF, EVIOCSKEYCODE in both forms, the EVIOCSABS
#| range, EVIOCSREP, a number no kernel has yet), but the three that are the caller's own file's
#| (EVIOCSCLOCKID, EVIOCSMASK, EVIOCREVOKE), and every ioctl that reads the pad let through; every
#| ioctl of the frame buffer's type refused, all 256 numbers bare and under every direction with
#| three sizes each (another mode, a pan, the screen off, its colors, a wait for the blank), but
#| the one that reads the mode, and a call of another type with 0x46 as its number let through;
#| `--fb` read as the frame buffer's node asked for; the question `--probe`: that option, with
#| `--kernel` and a level, with those and `--box` and a version, or alone, and never beside an app's command line, a status and a line of
#| its own for each thing a system can lack (no_new_privs, the filter, root, a mount namespace, a
#| loop device, squashfs, the limit on processes, the level), and squashfs found in the kernel's
#| list of filesystems as a whole name; what a kernel states about apps (`zyapps=N` in its version
#| text) read as one whole word with a number from 1 to 9999 and as nothing in any other form, and
#| held to the level asked: that one or a higher, never a lower, none stated or none asked; and a
#| card as the box has it, each
#| name at its top hidden (ZyperOS and a staged one, Apps, Developer, every dot folder), kept read
#| only (Emulators, Bios, Ports), a games root (roms) or the app's, in any case of its letters
#| (`tools/zyrun-check.c`); every
#| image carries it in `/usr/lib/zyperos`; and on Linux as root (`sudo -n` where it may), zyrun
#| itself around a program that says what it meets (`tools/zyrun-probe.c`): /app and / read only,
#| /data and the card folder written with nothing run from them, /dev and its folders of nodes
#| read only with a node still written to, a file beside its folders and the accounts not there,
#| /proc its own processes, /sys read only with nothing mounted in it, socket(), kill(1), mount(),
#| unshare() and clone() for a namespace refused, a thread and a child started all the same,
#| init's limits, CPUs and priority refused and its own set, no owner given to a file and nothing
#| typed into a terminal, no capability in any set, no_new_privs on and seccomp in filter mode as the kernel's own calls say them
#| (`prctl`: `/proc` has a line for the first only from Linux 4.10), no file left open by its starter;
#| the same process as was started, nothing of the box left on the computer, and a step that fails
#| giving status 125 with the program never started; then `zyrun --probe` itself: yes (status 0,
#| no word) on the computer that just held a box, where it limits processes and its kernel is made
#| to state the level asked (`tools/uname-said.c`), no (18) where it does not limit them or (20)
#| where no cgroup2 is mounted, no (19)
#| for no level stated, a lower one, none asked and (21) a later box asked for, and the computer's own kernel, whoever asked left with no filter and its rights
#| its own, nothing made or mounted, no (status 12, one line) by a user who is not root, and
#| refused beside an app's command line; with `--fb`, where the computer has a frame buffer: its
#| node in the box another user's and read only, never opened for writing, its mode read, another
#| mode, a pan and the screen off refused on it, the system's own node as it was, and where the
#| computer has none no box (status 125); the frame buffer's refused ioctls answered EPERM in
#| every box and no node of it without `--fb`; then with a cache and the equalizer's three
#| files; with the motor's pipe (`--rumble`): another user's with the one bit that lets it be
#| written, not opened for reading, not changed, removed or joined by another file, the wishes
#| written in the box read outside it, and a plain file in its place refused (status 125); the
#| pad's and the mixer's refused ioctls answered EPERM in the box and the others the kernel's;
#| every node of /dev/input in the box another user's and read only, opened for reading
#| and never for writing (by its name or through /proc/self/fd), its mode and owner not set, not
#| removed, and with a pad made there through /dev/uinput, its press made outside read in the box,
#| its own clock set and its stick's range, its keys and a grab refused on the pad itself; an SDL
#| program in the box (`tools/zyrun-sdlpad.c`, where the computer has SDL2): the pad among SDL's
#| joysticks, opened read only, its press an event, its rumble a failure said and no haptic device;
#| with a script (`--keys`): the file read only in the box where `ZY_KEYS` names it, its pictures'
#| folder in the cache, and neither variable left from the starter without it; with the cards'
#| stage (`--cards`), made there as a keeper makes one (the probe's `--stage`, with the keeper's
#| own steps of `tools/zycard.h`), on a card made there: /media/Card a link into the stage, its top
#| read only, the system's folders empty, Emulators, Bios and the ports read and not written (no
#| `Roms/Ports/x.sh`), a game written into a system's folder on the card itself, nothing run from
#| it; a folder that came to its top with no layer read only, one given its layer on the stage
#| written in the box at once on a mount that runs nothing, the same one renamed under a new layer
#| written by its new name, and removed; the stage's two pipes another user's, the first only
#| written and the second only read, neither changed, removed or joined by another file, a request
#| written in the box read outside and its answer read in the box; a stage with the card bound on
#| it as it is, with one pipe of the two, or with plain files for pipes refused (status 125); and
#| with the second card on the stage: gone in the box by itself when it is taken off the stage
#| outside, its filesystem let go of while the app still runs (a loop device, freed), back when it
#| is put back, where the same card bound as a plain folder stays mounted in the box until the app
#| ends (it says it skipped on a Mac, on an architecture zyrun does not list, or without the right
#| to mount). And what else the box refuses, in the table and tried from inside: a link
#| (`symlinkat`, `linkat`); a message queue of either kind; `personality`; `SIGCONT` and the four
#| stopping signals in `kill`, `tgkill`, `rt_sigqueueinfo` and `rt_tgsigqueueinfo` to its own id,
#| every other signal let through; `clone` with a signal for its parent other than none or
#| `SIGCHLD`, all 256 values; `prctl(PR_SET_PDEATHSIG)` with one of the five; `timer_create` with
#| a `sigevent`, a pointer whose low word alone is nothing too; a pair of local sockets that is
#| no stream or sequenced packet, and `bind` without the internet permission; a call numbered
#| above the newest the lists know (ENOSYS); every `futex` command but the seven an app's libraries
#| ask (ENOSYS, the first 128 with each of its two flags, and `pthread_mutex_init` with priority
#| inheritance says ENOTSUP while the other locks work); `MSG_PEEK` in `recvfrom`, `recvmsg` and
#| `recvmmsg`, alone and beside each other flag (EPERM, and the same bytes then received without
#| it); `sendfile`, `splice`, `tee`, `vmsplice` and `copy_file_range` (ENOSYS, with nothing moved,
#| and a file copied whole by read and write and by the C library's streams); shared memory and
#| semaphores let through. The
#| sound's nodes by their names: a card's control node and playback streams and the timer, never
#| a capture stream, the sequencer or a MIDI node, and in the root half a `/dev/snd` made there
#| with one of each. In the root half too: a child's signals and a signal to a child; a crowd
#| of 24 processes that take no TERM, send `SIGCONT` to the app without end, hand their place
#| to a child every few moments and name themselves to read as another process, stopped whole
#| by one `SIGSTOP` to the group, stopped still a second later, and ended whole by TERM and a
#| KILL 2 s after it; on a kernel with the whole `/proc`, init's environment, memory, root and
#| open files not read; and on a card the folders of the systems whose games are programs
#| (`config/systems.cfg`'s `files` lines) read and not written, renamed or removed, with
#| `Saves/openbor` kept inside a `Saves` the app writes, and a standalone Flycast's script and
#| settings under `Emulators` not written while its saves are. The limit on an app's processes:
#| its number, its one layout, what the kernel's list of controllers says of the pids
#| controller (there, held by a cgroup v1 tree, off, none), and in the box no group's file to
#| write a process into and no mount of one

check-zyrun:
	@sh tools/zyrun-check.sh
