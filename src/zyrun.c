/* SPDX-License-Identifier: GPL-3.0-only */
/* An app's box: its command line and its system call filter (src/zyrun.h
 * says why) */
#include "zyrun.h"
#include "cardown.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

/* The last part of one of the box's own paths under /media */
static const char *last_part(const char *path)
{
	return strrchr(path, '/') + 1;
}

bool zyrun_name_ok(const char *name)
{
	return name && name[0] != '\0' && !strchr(name, '/') &&
	       strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
	       strcmp(name, last_part(ZYRUN_CARD)) != 0 && strcmp(name, last_part(ZYRUN_CARD2)) != 0 &&
	       strcmp(name, last_part(ZYRUN_STAGE)) != 0;
}

bool zyrun_closed_library(const char *name, const char *target)
{
	static const char dir[] = "/boot/closed/";
	const char *so = strstr(name, ".so");

	if (strncmp(name, "lib", 3) || !so || (so[3] && so[3] != '.') || strchr(name, '/')) return false;
	if (strncmp(target, dir, sizeof dir - 1)) return false;
	target += sizeof dir - 1;
	return strspn(target, "0123456789abcdef") == 16 && target[16] == '-' && !strcmp(target + 17, name);
}

enum zyrun_card_kind zyrun_card_top(const char *name)
{
	switch (cardown_top(name)) {
	case CARDOWN_HIDDEN: return ZYRUN_CARD_HIDDEN;
	case CARDOWN_KEPT: return ZYRUN_CARD_KEPT;
	case CARDOWN_GAMES: return ZYRUN_CARD_GAMES;
	case CARDOWN_PLAYER: break;
	}
	return ZYRUN_CARD_OPEN;
}

bool zyrun_card_ports(const char *name)
{
	return cardown_ports(name);
}

bool zyrun_card_runs(const char *name)
{
	return cardown_runs(name);
}

const char *zyrun_card_runs_in(const char *top, size_t i)
{
	return cardown_runs_in(top, i);
}

bool zyrun_program_ok(const char *path)
{
	const char *p;

	if (!path || strncmp(path, "/app/", 5) != 0 || path[5] == '\0') return false;
	/* Each name on the way, between two "/" or at the end */
	for (p = path; (p = strchr(p, '/')) != NULL; p++)
		if (p[1] == '.' && p[2] == '.' && (p[3] == '/' || p[3] == '\0')) return false;
	return path[strlen(path) - 1] != '/';
}

static enum zyrun_bad bad_at(enum zyrun_bad bad, const char *word, const char **at)
{
	if (at) *at = word;
	return bad;
}

enum zyrun_bad zyrun_parse(int argc, char **argv, struct zyrun_plan *plan, const char **at)
{
	int i, f;

	memset(plan, 0, sizeof *plan);
	if (at) *at = NULL;
	for (i = 1; i < argc; i++) {
		const char *opt = argv[i];

		if (strcmp(opt, "--") == 0) {
			if (i + 1 < argc) plan->cmd = argv + i + 1;
			break;
		}
		if (strcmp(opt, "--net") == 0) {
			plan->net = true;
		} else if (strcmp(opt, "--fb") == 0) {
			plan->fb = true;
		} else if (strcmp(opt, "--send") == 0) {
			plan->send = true;
		} else if (strcmp(opt, "--motor") == 0) {
			plan->motor = true;
		} else if (strcmp(opt, "--app") == 0 || strcmp(opt, "--data") == 0 || strcmp(opt, "--cache") == 0 ||
		           strcmp(opt, "--cards") == 0 || strcmp(opt, "--keys") == 0 || strcmp(opt, "--rumble") == 0 ||
		           strcmp(opt, "--ca") == 0 || strcmp(opt, "--lights") == 0) {
			const char **to = strcmp(opt, "--app") == 0 ? &plan->app :
			                  strcmp(opt, "--data") == 0 ? &plan->data :
			                  strcmp(opt, "--cache") == 0 ? &plan->cache :
			                  strcmp(opt, "--cards") == 0 ? &plan->cards :
			                  strcmp(opt, "--keys") == 0 ? &plan->keys :
			                  strcmp(opt, "--ca") == 0 ? &plan->ca :
			                  strcmp(opt, "--lights") == 0 ? &plan->lights : &plan->rumble;

			if (i + 1 >= argc) return bad_at(ZYRUN_BAD_VALUE, opt, at);
			if (*to) return bad_at(ZYRUN_BAD_TWICE, opt, at);
			if (argv[i + 1][0] != '/') return bad_at(ZYRUN_BAD_PATH, argv[i + 1], at);
			*to = argv[++i];
		} else if (strcmp(opt, "--eq") == 0) {
			if (i + 3 >= argc) return bad_at(ZYRUN_BAD_VALUE, opt, at);
			if (plan->eq[0]) return bad_at(ZYRUN_BAD_TWICE, opt, at);
			for (f = 0; f < 3; f++) {
				if (argv[i + 1 + f][0] != '/') return bad_at(ZYRUN_BAD_PATH, argv[i + 1 + f], at);
				plan->eq[f] = argv[i + 1 + f];
			}
			i += 3;
		} else if (strcmp(opt, "--folder") == 0) {
			if (i + 2 >= argc) return bad_at(ZYRUN_BAD_VALUE, opt, at);
			if (plan->folders == ZYRUN_FOLDERS) return bad_at(ZYRUN_BAD_MANY, argv[i + 2], at);
			if (argv[i + 1][0] != '/') return bad_at(ZYRUN_BAD_PATH, argv[i + 1], at);
			if (!zyrun_name_ok(argv[i + 2])) return bad_at(ZYRUN_BAD_NAME, argv[i + 2], at);
			for (f = 0; f < plan->folders; f++)
				if (strcmp(plan->folder[f].name, argv[i + 2]) == 0)
					return bad_at(ZYRUN_BAD_TWICE, argv[i + 2], at);
			plan->folder[plan->folders].src = argv[i + 1];
			plan->folder[plan->folders].name = argv[i + 2];
			plan->folders++;
			i += 2;
		} else {
			return bad_at(ZYRUN_BAD_OPTION, opt, at);
		}
	}
	if (!plan->app) return bad_at(ZYRUN_BAD_NO_APP, NULL, at);
	if (!plan->data) return bad_at(ZYRUN_BAD_NO_DATA, NULL, at);
	if (!plan->cmd) return bad_at(ZYRUN_BAD_NO_PROGRAM, NULL, at);
	if (!zyrun_program_ok(plan->cmd[0])) return bad_at(ZYRUN_BAD_PROGRAM, plan->cmd[0], at);
	if (plan->keys && !plan->cache) return bad_at(ZYRUN_BAD_KEYS, plan->keys, at);
	if (plan->send && !plan->cards) return bad_at(ZYRUN_BAD_SEND, NULL, at);
	if (plan->motor && !plan->rumble) return bad_at(ZYRUN_BAD_MOTOR, NULL, at);
	if (plan->ca && !plan->net) return bad_at(ZYRUN_BAD_CA, plan->ca, at);
	return ZYRUN_OK;
}

const char *zyrun_bad_text(enum zyrun_bad bad)
{
	switch (bad) {
	case ZYRUN_OK: return "nothing wrong";
	case ZYRUN_BAD_OPTION: return "an option it does not know";
	case ZYRUN_BAD_VALUE: return "an option with a value missing";
	case ZYRUN_BAD_TWICE: return "given twice";
	case ZYRUN_BAD_PATH: return "a folder or a file not named from /";
	case ZYRUN_BAD_NAME: return "a card folder's name that is not one plain name, or is one of the box's own";
	case ZYRUN_BAD_MANY: return "more card folders than an app can have";
	case ZYRUN_BAD_NO_APP: return "no --app";
	case ZYRUN_BAD_NO_DATA: return "no --data";
	case ZYRUN_BAD_NO_PROGRAM: return "no program after --";
	case ZYRUN_BAD_PROGRAM: return "a program that is not under /app";
	case ZYRUN_BAD_KEYS: return "a script and no cache for its pictures (--keys needs --cache)";
	case ZYRUN_BAD_SEND: return "a send and no pipes to ask it on (--send needs --cards)";
	case ZYRUN_BAD_MOTOR: return "the motor allowed and no pipe to ask it by (--motor needs --rumble)";
	case ZYRUN_BAD_CA: return "a certificates file and no internet (--ca needs --net)";
	}
	return "a command line it does not take";
}

bool zyrun_probe_asked(int argc, char **argv, const char **level, const char **box)
{
	*level = *box = NULL;
	if ((argc != 2 && argc != 4 && argc != 6) || !argv[1] || strcmp(argv[1], "--probe") != 0) return false;
	if (argc == 2) return true;
	if (!argv[2] || strcmp(argv[2], "--kernel") != 0) return false;
	if (argc == 6 && (!argv[4] || strcmp(argv[4], "--box") != 0)) return false;
	*level = argv[3];
	if (argc == 6) *box = argv[5];
	return true;
}

bool zyrun_box_holds(const char *asked)
{
	const int need = zyrun_level_read(asked);

	return !asked || (need > 0 && need <= ZYRUN_BOX);
}

int zyrun_level_read(const char *text)
{
	int level = 0, i;

	if (!text || text[0] == '0') return 0;
	for (i = 0; text[i]; i++) {
		if (i == 4 || text[i] < '0' || text[i] > '9') return 0;
		level = level * 10 + (text[i] - '0');
	}
	return level;
}

int zyrun_kernel_level(const char *version)
{
	const size_t head = strlen(ZYRUN_LEVEL_WORD);
	const char *at = version;
	int level = 0;

	while (at && *at) {
		const size_t len = strcspn(at, " \t\n");

		if (len >= head && memcmp(at, ZYRUN_LEVEL_WORD, head) == 0) {
			char number[8];

			if (level || len - head >= sizeof number) return 0;
			memcpy(number, at + head, len - head);
			number[len - head] = '\0';
			if ((level = zyrun_level_read(number)) == 0) return 0;
		}
		at += len;
		at += strspn(at, " \t\n");
	}
	return level;
}

bool zyrun_level_holds(const char *version, const char *asked, char *why, size_t n)
{
	const int need = zyrun_level_read(asked), has = zyrun_kernel_level(version);

	if (n) why[0] = '\0';
	if (need > 0 && has >= need) return true;
	if (need == 0)
		snprintf(why, n, "this handheld names no level its apps need of a kernel (device.sh's APPS_KERNEL)");
	else if (has == 0)
		snprintf(why, n, "its kernel states no level for apps, and apps on this handheld need level %d", need);
	else
		snprintf(why, n, "its kernel states level %d for apps, and apps on this handheld need level %d", has, need);
	return false;
}

bool zyrun_lack_passes(enum zyrun_lack lack)
{
	return lack == ZYRUN_LACK_ASKED || lack == ZYRUN_LACK_GROUPS;
}

const char *zyrun_lack_text(enum zyrun_lack lack)
{
	switch (lack) {
	case ZYRUN_HOLDS: return "nothing is missing";
	case ZYRUN_LACK_NO_NEW_PRIVS: return "its kernel lets no process give up new rights (no_new_privs)";
	case ZYRUN_LACK_FILTER: return "its kernel takes no system call filter (seccomp, CONFIG_SECCOMP_FILTER)";
	case ZYRUN_LACK_ROOT: return "asked by a user who is not root, and mounts are root's";
	case ZYRUN_LACK_NAMESPACE: return "its kernel makes no mount namespace (unshare)";
	case ZYRUN_LACK_LOOP: return "its kernel has no loop device (no /dev/loop-control, CONFIG_BLK_DEV_LOOP)";
	case ZYRUN_LACK_SQUASHFS: return "its kernel reads no squashfs (/proc/filesystems, CONFIG_SQUASHFS)";
	case ZYRUN_LACK_ASKED: return "the question could not be asked (no process to ask in)";
	case ZYRUN_LACK_PROC: return "its kernel gives an app no /proc that is closed";
	case ZYRUN_LACK_LIMIT: return "nothing limits how many processes an app makes";
	case ZYRUN_LACK_LEVEL: return "its kernel does not state the level apps on this handheld need";
	case ZYRUN_LACK_GROUPS: return "its start mounted no cgroup2 at " ZYRUN_TASKS_MOUNT ", so an app's processes have no limit";
	case ZYRUN_LACK_BOX: return "its box is older than the ZyperOS folder on the card asks for";
	}
	return "something this zyrun has no word for";
}

bool zyrun_fs_listed(const char *list, const char *name)
{
	size_t n = name ? strlen(name) : 0;
	const char *line = list;

	if (!list || n == 0) return false;
	while (*line) {
		const char *end = strchr(line, '\n');
		size_t len = end ? (size_t)(end - line) : strlen(line);
		/* The name is what follows the line's tab */
		const char *tab = memchr(line, '\t', len);

		if (tab && (size_t)(line + len - (tab + 1)) == n && memcmp(tab + 1, name, n) == 0) return true;
		if (!end) break;
		line = end + 1;
	}
	return false;
}

/* Digits from *at on, at least one: past them, or NULL */
static const char *digits(const char *at)
{
	if (*at < '0' || *at > '9') return NULL;
	while (*at >= '0' && *at <= '9') at++;
	return at;
}

enum zyrun_snd zyrun_snd_node(const char *name)
{
	const char *at;

	if (!name) return ZYRUN_SND_NONE;
	if (strcmp(name, "timer") == 0) return ZYRUN_SND_TIMER;
	if (strncmp(name, "controlC", 8) == 0)
		return (at = digits(name + 8)) != NULL && *at == '\0' ? ZYRUN_SND_PLAY : ZYRUN_SND_NONE;
	if (strncmp(name, "pcmC", 4) == 0 && (at = digits(name + 4)) != NULL && *at == 'D' &&
	    (at = digits(at + 1)) != NULL && strcmp(at, "p") == 0)
		return ZYRUN_SND_PLAY;
	return ZYRUN_SND_NONE;
}

enum zyrun_pids zyrun_pids_listed(const char *list)
{
	const char *line = list;

	while (line && *line) {
		const char *end = strchr(line, '\n');
		const size_t len = end ? (size_t)(end - line) : strlen(line);

		/* "pids", a tab, the hierarchy, a tab, the groups, a tab, on or off */
		if (len > 5 && memcmp(line, "pids\t", 5) == 0) {
			const char *at = line + 5, *stop = line + len;
			unsigned long hierarchy = 0;
			int tabs = 0;

			for (; at < stop && *at >= '0' && *at <= '9'; at++) hierarchy = hierarchy * 10 + (unsigned long)(*at - '0');
			if (at == line + 5) return ZYRUN_PIDS_NONE;
			for (; at < stop && tabs < 2; at++)
				if (*at == '\t') tabs++;
			if (tabs < 2 || at >= stop || *at != '1' || (at + 1 < stop && at[1] != '\r')) return ZYRUN_PIDS_NONE;
			return hierarchy == 0 ? ZYRUN_PIDS_THERE : ZYRUN_PIDS_OLD;
		}
		if (!end) break;
		line = end + 1;
	}
	return ZYRUN_PIDS_NONE;
}

bool zyrun_controller_listed(const char *list, const char *name)
{
	const size_t n = name ? strlen(name) : 0;
	const char *at = list;

	if (!list || n == 0) return false;
	while (*at) {
		const size_t len = strcspn(at, " \t\n");

		if (len == n && memcmp(at, name, n) == 0) return true;
		at += len;
		at += strspn(at, " \t\n");
	}
	return false;
}

const char *zyrun_pids_text(enum zyrun_pids pids)
{
	switch (pids) {
	case ZYRUN_PIDS_THERE: return NULL;
	case ZYRUN_PIDS_OLD:
		return "its kernel's pids controller is bound to a cgroup v1 tree, which keeps it from cgroup v2";
	case ZYRUN_PIDS_NONE: break;
	}
	return "its kernel has no pids controller (CONFIG_CGROUPS, CONFIG_CGROUP_PIDS)";
}

static const uint16_t aarch64_never[] = {
#define X(name, nr) nr,
	ZYRUN_NEVER_OLD(X)
	ZYRUN_NEVER_NEW(X)
#undef X
};

static const uint16_t aarch64_absent[] = {
#define X(name, nr) nr,
	ZYRUN_ABSENT(X)
#undef X
};

const struct zyrun_calls zyrun_aarch64 = {
	.arch = ZYRUN_ARCH_AARCH64,
	.never = aarch64_never,
	.nnever = (int)(sizeof aarch64_never / sizeof aarch64_never[0]),
	.absent = aarch64_absent,
	.nabsent = (int)(sizeof aarch64_absent / sizeof aarch64_absent[0]),
	.self = { ZYRUN_NR_KILL, ZYRUN_NR_TGKILL, ZYRUN_NR_RT_SIGQUEUEINFO, ZYRUN_NR_RT_TGSIGQUEUEINFO },
	.prctl = ZYRUN_NR_PRCTL,
	.timer_create = ZYRUN_NR_TIMER_CREATE,
	.socketpair = ZYRUN_NR_SOCKETPAIR,
	.bind = ZYRUN_NR_BIND,
	.futex = ZYRUN_NR_FUTEX,
	.recv = { { ZYRUN_NR_RECVFROM, 3 }, { ZYRUN_NR_RECVMSG, 2 }, { ZYRUN_NR_RECVMMSG, 3 } },
	.newest = ZYRUN_NR_NEWEST,
	.own = { ZYRUN_NR_PRLIMIT64, ZYRUN_NR_SCHED_SETAFFINITY, ZYRUN_NR_SCHED_SETSCHEDULER,
	         ZYRUN_NR_SCHED_SETPARAM, ZYRUN_NR_SCHED_SETATTR },
	.setpriority = ZYRUN_NR_SETPRIORITY,
	.clone = ZYRUN_NR_CLONE,
	.fcntl = ZYRUN_NR_FCNTL,
	.ioctl = ZYRUN_NR_IOCTL,
	.socket = ZYRUN_NR_SOCKET,
};

struct prog {
	struct zyrun_insn *out;
	int cap;
	int n;
};

/* One instruction more; past cap they are counted and not written */
static void put(struct prog *p, uint16_t code, uint8_t jt, uint8_t jf, uint32_t k)
{
	if (p->n < p->cap) {
		p->out[p->n].code = code;
		p->out[p->n].jt = jt;
		p->out[p->n].jf = jf;
		p->out[p->n].k = k;
	}
	p->n++;
}

/* The call nr, answered by one of its arguments: in when that argument's
 * word is one of the n values, out when it is none of them. Every other
 * call falls through to what follows, its number still loaded. */
static void by_arg(struct prog *p, uint16_t nr, int arg, const uint32_t *values, int n,
                   uint32_t in, uint32_t out)
{
	int i;

	put(p, ZYRUN_BPF_JEQ, 0, (uint8_t)(n + 3), nr);
	put(p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(arg));
	for (i = 0; i < n; i++) put(p, ZYRUN_BPF_JEQ, (uint8_t)(n - i), 0, values[i]);
	put(p, ZYRUN_BPF_RET, 0, 0, out);
	put(p, ZYRUN_BPF_RET, 0, 0, in);
}

int zyrun_filter(const struct zyrun_calls *calls, uint32_t pid, bool net, uint32_t ends,
                 struct zyrun_insn *out, int cap)
{
	/* An ioctl's commands that are never an app's, each compared whole: an
	 * owner for a file, a terminal's input, the sound card's mixer */
	const uint32_t ioctls[] = {
		ZYRUN_FIOSETOWN, ZYRUN_SIOCSPGRP, ZYRUN_TIOCSTI, ZYRUN_TIOCLINUX,
		ZYRUN_SND_ELEM_WRITE, ZYRUN_SND_ELEM_LOCK, ZYRUN_SND_ELEM_ADD, ZYRUN_SND_ELEM_REPLACE,
		ZYRUN_SND_ELEM_REMOVE, ZYRUN_SND_TLV_WRITE, ZYRUN_SND_TLV_COMMAND,
	};
	/* The pad's that touch the caller's own file alone */
	const uint32_t pad[] = { ZYRUN_EVIOCREVOKE, ZYRUN_EVIOCSMASK, ZYRUN_EVIOCSCLOCKID };
	/* The frame buffer's one that only reads it */
	const uint32_t fb[] = { ZYRUN_FBIOGET_VSCREENINFO };
	/* The futex commands an app's libraries ask */
	const uint32_t futexes[] = {
		ZYRUN_FUTEX_WAIT, ZYRUN_FUTEX_WAKE, ZYRUN_FUTEX_REQUEUE, ZYRUN_FUTEX_CMP_REQUEUE,
		ZYRUN_FUTEX_WAKE_OP, ZYRUN_FUTEX_WAIT_BITSET, ZYRUN_FUTEX_WAKE_BITSET,
	};
	const int nfutexes = (int)(sizeof futexes / sizeof futexes[0]);
	const uint32_t fcntls[] = { ZYRUN_F_SETOWN, ZYRUN_F_SETOWN_EX, ZYRUN_F_SETSIG };
	const uint32_t families[] = { ZYRUN_AF_INET, ZYRUN_AF_INET6 };
	const uint32_t me[] = { 0, pid };
	/* The signals that continue or stop a process, and where each of the
	 * four calls of calls->self has its signal */
	const uint32_t stops[] = { ZYRUN_SIGCONT, ZYRUN_SIGSTOP, ZYRUN_SIGTSTP, ZYRUN_SIGTTIN, ZYRUN_SIGTTOU };
	const int nstops = (int)(sizeof stops / sizeof stops[0]);
	static const int signal_at[4] = { 1, 2, 1, 2 };
	const int nioctls = (int)(sizeof ioctls / sizeof ioctls[0]), npad = (int)(sizeof pad / sizeof pad[0]);
	const int nfb = (int)(sizeof fb / sizeof fb[0]);
	struct prog p = { out, cap, 0 };
	int i;

	/* Another architecture's calls have other numbers: none of them */
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARCH);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, calls->arch);
	put(&p, ZYRUN_BPF_RET, 0, 0, ends);
	/* From here the call's number is what is loaded */
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_NR);
	/* A number above the newest call the lists know: no such call */
	put(&p, ZYRUN_BPF_JGT, 0, 1, calls->newest);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ENOSYS);

	/* A futex, the call a program with threads makes most, by its command
	 * without the two flags: the listed ones go on. After the call's own
	 * compare: the load, the mask, the nfutexes, then the two answers. */
	put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(nfutexes + 4), calls->futex);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	put(&p, ZYRUN_BPF_AND, 0, 0, ZYRUN_FUTEX_COMMAND);
	for (i = 0; i < nfutexes; i++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(nfutexes - i), 0, futexes[i]);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ENOSYS);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);

	/* An ioctl, by its command: the ones never an app's, each to the EPERM
	 * at the end; the pad's own three and the frame buffer's one, each to
	 * the answer before it; then the write bit and the type alone, and
	 * every call of the pad's that is left with them is refused; then the
	 * command again and its type alone, and every call of the frame
	 * buffer's that is left is refused. After the load: the nioctls, the
	 * npad, the nfb, then seven: the pad's mask and its compare, the load
	 * again, the frame buffer's mask and its compare, and the two answers. */
	put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(1 + nioctls + npad + nfb + 7), calls->ioctl);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	for (i = 0; i < nioctls; i++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(nioctls - 1 - i + npad + nfb + 6), 0, ioctls[i]);
	for (i = 0; i < npad; i++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(npad - 1 - i + nfb + 5), 0, pad[i]);
	for (i = 0; i < nfb; i++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(nfb - 1 - i + 5), 0, fb[i]);
	put(&p, ZYRUN_BPF_AND, 0, 0, ZYRUN_EVIOC_WRITE_MASK);
	put(&p, ZYRUN_BPF_JEQ, 4, 0, ZYRUN_EVIOC_WRITE);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	put(&p, ZYRUN_BPF_AND, 0, 0, ZYRUN_FBIO_TYPE_MASK);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, ZYRUN_FBIO_TYPE);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	/* An fcntl, the same way */
	by_arg(&p, calls->fcntl, 1, fcntls, 3, ZYRUN_RET_EPERM, ZYRUN_RET_ALLOW);
	/* A receive, by its flags: with none that leaves the bytes there */
	for (i = 0; i < 3; i++) {
		put(&p, ZYRUN_BPF_JEQ, 0, 4, calls->recv[i].nr);
		put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(calls->recv[i].flags));
		put(&p, ZYRUN_BPF_JSET, 1, 0, ZYRUN_MSG_PEEK);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	}
	/* clone, by its flags: none that asks for a namespace, and the signal
	 * for its parent none or SIGCHLD */
	put(&p, ZYRUN_BPF_JEQ, 0, 7, calls->clone);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(0));
	put(&p, ZYRUN_BPF_JSET, 3, 0, ZYRUN_CLONE_NEW);
	put(&p, ZYRUN_BPF_AND, 0, 0, ZYRUN_CLONE_SIGNAL);
	put(&p, ZYRUN_BPF_JEQ, 2, 0, 0);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, ZYRUN_SIGCHLD);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	/* clone3: "no such call", so the C library asks clone */
	put(&p, ZYRUN_BPF_JEQ, 0, 1, ZYRUN_NR_CLONE3);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ENOSYS);

	for (i = 0; i < calls->nabsent; i++) {
		put(&p, ZYRUN_BPF_JEQ, 0, 1, calls->absent[i]);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ENOSYS);
	}
	for (i = 0; i < calls->nnever; i++) {
		put(&p, ZYRUN_BPF_JEQ, 0, 1, calls->never[i]);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	}
	/* A signal: to this process, by its id, and none of the five that
	 * continue or stop. After the call's own compare: the process's load
	 * and compare, the signal's load, the nstops, then the two answers. */
	for (i = 0; i < 4; i++) {
		int s;

		put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(nstops + 5), calls->self[i]);
		put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(0));
		put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(nstops + 2), pid);
		put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(signal_at[i]));
		for (s = 0; s < nstops; s++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(nstops - s), 0, stops[s]);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	}
	/* prctl: not one of the five as the signal a parent's end sends */
	put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(nstops + 5), calls->prctl);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(0));
	put(&p, ZYRUN_BPF_JEQ, 0, (uint8_t)(nstops + 1), ZYRUN_PR_SET_PDEATHSIG);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	for (i = 0; i < nstops; i++) put(&p, ZYRUN_BPF_JEQ, (uint8_t)(nstops - i), 0, stops[i]);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	/* timer_create: with no structure that names a signal, both words of
	 * the pointer nothing */
	put(&p, ZYRUN_BPF_JEQ, 0, 6, calls->timer_create);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	put(&p, ZYRUN_BPF_JEQ, 0, 2, 0);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1) + 4);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, 0);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	/* socketpair: a stream or a sequenced-packet pair */
	put(&p, ZYRUN_BPF_JEQ, 0, 6, calls->socketpair);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	put(&p, ZYRUN_BPF_AND, 0, 0, ZYRUN_SOCK_TYPE_MASK);
	put(&p, ZYRUN_BPF_JEQ, 2, 0, ZYRUN_SOCK_STREAM);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, ZYRUN_SOCK_SEQPACKET);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	/* Limits and the scheduler: this process's, by its id or by 0 */
	for (i = 0; i < 5; i++) by_arg(&p, calls->own[i], 0, me, 2, ZYRUN_RET_ALLOW, ZYRUN_RET_EPERM);
	/* setpriority: the same, and of a process, not of a group or a user */
	put(&p, ZYRUN_BPF_JEQ, 0, 7, calls->setpriority);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(0));
	put(&p, ZYRUN_BPF_JEQ, 0, 3, ZYRUN_PRIO_PROCESS);
	put(&p, ZYRUN_BPF_LOAD, 0, 0, ZYRUN_DATA_ARG(1));
	put(&p, ZYRUN_BPF_JEQ, 2, 0, 0);
	put(&p, ZYRUN_BPF_JEQ, 1, 0, pid);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	/* A socket: none, or the two internet families */
	if (net) {
		by_arg(&p, calls->socket, 0, families, 2, ZYRUN_RET_ALLOW, ZYRUN_RET_EPERM);
	} else {
		put(&p, ZYRUN_BPF_JEQ, 0, 1, calls->socket);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
		/* ...and no name for the one kind of socket it has */
		put(&p, ZYRUN_BPF_JEQ, 0, 1, calls->bind);
		put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_EPERM);
	}
	put(&p, ZYRUN_BPF_RET, 0, 0, ZYRUN_RET_ALLOW);
	return p.n <= cap ? p.n : -1;
}

/* ---- /proc in the box ---- */

static bool proc_word(const char *options, const char *word)
{
	const size_t n = strlen(word);
	const char *p = options;

	while (p && *p) {
		const char *end = strchr(p, ',');
		const size_t len = end ? (size_t)(end - p) : strlen(p);

		if (len == n && memcmp(p, word, n) == 0) return true;
		p = end ? end + 1 : NULL;
	}
	return false;
}

bool zyrun_proc_hides(const char *options)
{
	char group[32];

	if (!options) return false;
	snprintf(group, sizeof group, "gid=%d", ZYRUN_PROC_GROUP);
	return proc_word(options, "hidepid=2") && proc_word(options, group);
}

enum zyrun_proc zyrun_proc_mount(const struct zyrun_proc_ops *ops, void *ctx, int *err)
{
	int e = ops->mount(ctx, ZYRUN_PROC_OWN);

	*err = 0;
	/* A kernel that does not know the options and says so */
	if (e == EINVAL) e = ops->mount(ctx, NULL);
	if (e != 0) {
		*err = e;
		return ZYRUN_PROC_NO_MOUNT;
	}
	/* What was mounted says which /proc it is, whatever the mount answered */
	if (!ops->whole(ctx)) return ZYRUN_PROC_ITS_OWN;
	/* The whole one. The system hid its other processes at boot, or it
	 * did not: read from this mount, never set here. Then read only, and
	 * asked of the mount again */
	if (!ops->hides(ctx)) return ZYRUN_PROC_SHOWS;
	e = ops->read_only(ctx);
	if (e != 0 || !ops->is_read_only(ctx)) {
		*err = e;
		return ZYRUN_PROC_WRITABLE;
	}
	return ZYRUN_PROC_WHOLE;
}

enum zyrun_proc zyrun_proc_probe(const struct zyrun_proc_ops *ops, int *err)
{
	/* Older kernels share procfs across mounts in one PID namespace.
	 * Mounting that same filesystem on its own root gives EBUSY. Cover
	 * /tmp only in the probe child: like the app's new root, it is
	 * outside procfs, and there is no directory to create or remove. */
	static char at[] = "/tmp";
	return zyrun_proc_mount(ops, at, err);
}

const char *zyrun_proc_text(enum zyrun_proc proc)
{
	switch (proc) {
	case ZYRUN_PROC_ITS_OWN: return "its own processes alone";
	case ZYRUN_PROC_WHOLE: return "the whole /proc, read only, with every other process hidden (a kernel before Linux 5.8)";
	case ZYRUN_PROC_NO_MOUNT: return "/proc was not mounted";
	case ZYRUN_PROC_WRITABLE: return "the whole /proc could not be made read only";
	case ZYRUN_PROC_SHOWS: return "the whole /proc shows the system's other processes: this system did not mount its /proc with " ZYRUN_PROC_HIDE " at boot";
	}
	return "something this zyrun has no word for";
}
