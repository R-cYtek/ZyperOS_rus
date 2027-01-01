/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTCMD_H
#define ZYPEROS_PORTCMD_H

/* Diagnostics only. A missing helper is not proof a port failed. Never
 * interpret a script, its arguments or its log. The shell already expands
 * a command name before it reports a failed lookup. */
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#define PORTCMD_PREFIX "port: missing command "
#define PORTCMD_OTHER "(name omitted)"
#define PORTCMD_SIZE 49
#define PORTCMD_MAX 64

typedef struct {
	char name[PORTCMD_MAX][PORTCMD_SIZE];
	unsigned used;
} portcmd_list;

static inline bool portcmd_seen(portcmd_list *list, const char *name)
{
	unsigned i;

	for (i = 0; i < list->used; i++)
		if (!strcmp(list->name[i], name)) return true;
	if (list->used == PORTCMD_MAX) return true;
	snprintf(list->name[list->used++], PORTCMD_SIZE, "%s", name);
	return false;
}

/* A report may leave the handheld. A plausible-looking command word
 * could also be a private value mistakenly expanded by a script. Use
 * known helper names for that copy and omit any other word. */
static inline bool portcmd_public(const char *name)
{
	static const char *const known[] = {
		"7z", "7za", "7zr", "awk", "bash", "busybox", "curl", "cut",
		"dialog", "dotnet", "env", "file", "find", "grep", "gzip",
		"iconv", "java", "jq", "killall", "ldd", "lscpu", "mono",
		"mount", "mountpoint", "nice", "nohup", "nproc", "patch", "perl",
		"pgrep", "pidof", "pkill", "pm_finish", "pm_platform_helper",
		"python", "python3", "retroarch", "rsync", "sed", "sh", "sha256sum",
		"stat", "sudo", "swaymsg", "systemctl", "tac", "tar", "taskset",
		"tee", "timeout", "unzip", "wget", "which", "xargs", "xrandr", "zip", "zramctl"
	};
	size_t i;

	for (i = 0; i < sizeof known / sizeof *known; i++)
		if (!strcmp(name, known[i])) return true;
	return false;
}

/* The command in a shell's own diagnostic, or NULL. A path or an unsafe
 * word becomes a fixed note, never a basename. Keep shell exit codes,
 * loader errors, "command -v" probes and ordinary file errors separate. */
static inline const char *portcmd_read(const char *line, char name[PORTCMD_SIZE], bool report)
{
	static const char word[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	static const char *const shells[] = { "sh: ", "ash: ", "dash: ", "bash: ", "/bin/bash: ", "/bin/sh: " };
	static const char *const wrappers[] = { "env: ", "timeout: ", "nohup: ", "xargs: " };
	const char *s = NULL, *end, *p;
	size_t i, len = strcspn(line, "\r\n");

	if (!len) return NULL;
	end = line + len;
	if (!strncmp(line, PORTCMD_PREFIX, sizeof PORTCMD_PREFIX - 1)) {
		if (!report) return NULL;  /* never read our own summaries back */
		s = line + sizeof PORTCMD_PREFIX - 1;
	} else {
		/* Bash, ash and their sourced helpers: "file: line 7: ...". */
		p = strstr(line, ": line ");
		if (p && p != line) {
			p += 7;
			i = strspn(p, "0123456789");
			if (i && !strncmp(p + i, ": ", 2)) s = p + i + 2;
		}
		/* A script run by dash prefixes the line number with its own
		 * path, including the PortMaster sudo helper's exec failure. */
		if (!s && (p = strstr(line, ": ")) && p != line &&
		    (memchr(line, '/', (size_t)(p - line)) ||
		     (p - line >= 3 && !memcmp(p - 3, ".sh", 3)) ||
		     (p - line == 4 && !memcmp(line, "sudo", 4)))) {
			p += 2;
			i = strspn(p, "0123456789");
			if (i && !strncmp(p + i, ": ", 2)) s = p + i + 2;
		}
		if (!s) for (i = 0; i < sizeof shells / sizeof *shells; i++) {
			size_t k = strlen(shells[i]), digits;

			if (strncmp(line, shells[i], k)) continue;
			s = line + k;
			digits = strspn(s, "0123456789");
			if (digits && !strncmp(s + digits, ": ", 2)) s += digits + 2;
			break;
		}
		if (s) {
			if (!strncmp(s, "exec: ", 6)) s += 6;
			if (end >= s && (size_t)(end - s) >= 19 && !memcmp(end - 19, ": command not found", 19)) end -= 19;
			else if (end >= s && (size_t)(end - s) >= 11 && !memcmp(end - 11, ": not found", 11)) end -= 11;
			else return NULL;
		} else {
			/* BusyBox env, timeout and nohup name a failed exec. */
			static const char intro[] = "can't execute '", tail[] = "': No such file or directory";

			for (i = 0; i < sizeof wrappers / sizeof *wrappers; i++) {
				size_t k = strlen(wrappers[i]);

				if (!strncmp(line, wrappers[i], k) && !strncmp(line + k, intro, sizeof intro - 1)) {
					s = line + k + sizeof intro - 1;
					break;
				}
			}
			if (!s || end < s || (size_t)(end - s) < sizeof tail - 1 ||
			    memcmp(end - (sizeof tail - 1), tail, sizeof tail - 1)) return NULL;
			end -= sizeof tail - 1;
		}
	}
	if (s >= end || (size_t)(end - s) >= PORTCMD_SIZE || !strchr(word, *s)) return PORTCMD_OTHER;
	for (p = s; p < end; p++)
		if (!strchr(word, *p) && !strchr("._+-", *p)) return PORTCMD_OTHER;
	memcpy(name, s, (size_t)(end - s));
	name[end - s] = 0;
	return !report || portcmd_public(name) ? name : PORTCMD_OTHER;
}

/* Capture the file size once, before appending anything. The offset
 * comes from launch.sh, never from the port. The first and last 256 KiB
 * of a noisy run include setup and shutdown. Never parse half a line. */
static inline void portcmd_span(FILE *in, off_t at, off_t bytes, bool cut, portcmd_list *list)
{
	char buf[4096], line[1024], word[PORTCMD_SIZE];
	size_t n = 0;

	if (fseeko(in, at, SEEK_SET) != 0) return;
	while (bytes > 0 && list->used < PORTCMD_MAX) {
		size_t i, got = fread(buf, 1, bytes > (off_t)sizeof buf ? sizeof buf : (size_t)bytes, in);

		if (!got) break;
		bytes -= (off_t)got;
		for (i = 0; i < got; i++) {
			if (buf[i] == '\n' || buf[i] == '\r') {
				if (!cut && n) {
					const char *name;

					line[n] = 0;
					name = portcmd_read(line, word, false);
					if (name) portcmd_seen(list, name);
				}
				n = 0;
				cut = false;
			} else if (!buf[i] || n == sizeof line - 1) cut = true;
			else if (!cut) line[n++] = buf[i];
		}
	}
}

static inline void portcmd_notes(FILE *in, const char *from, FILE *out)
{
	const off_t window = 256 * 1024;
	portcmd_list list = { 0 };
	off_t end, at;
	long long offset;
	unsigned i;

	if (!from || !*from || from[strspn(from, "0123456789")]) return;
	errno = 0;
	offset = strtoll(from, NULL, 10);
	if (errno || fseeko(in, 0, SEEK_END) != 0 || (end = ftello(in)) < 0 || offset >= end) return;
	at = (off_t)offset;
	if (end - at <= window * 2) portcmd_span(in, at, end - at, false, &list);
	else {
		portcmd_span(in, at, window, false, &list);
		portcmd_span(in, end - window - 1, window + 1, true, &list);
	}
	/* Leave a complete boundary even after an unterminated progress line. */
	if (list.used && (fseeko(in, end - 1, SEEK_SET) != 0 || fgetc(in) != '\n')) fputc('\n', out);
	for (i = 0; i < list.used; i++) fprintf(out, PORTCMD_PREFIX "%s\n", list.name[i]);
}

#endif
