/* SPDX-License-Identifier: GPL-3.0-only */
/* zystore: the app store's engine on the handheld. store/store.h has the
 * commands, every exit status, the status file's lines and state.txt's;
 * docs/apps.md has the design ("The list", "On the handheld", "On the
 * card").
 *
 * The order every command keeps: a word someone else chose (an id from the
 * command line, a folder from a manifest) is held to its rule before a path
 * is made from it; nothing of a download is in an app's folder before its
 * size, its SHA-256 and its manifest passed; and a step that fails puts
 * back what it changed, so an older build that was on the card still
 * starts. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <curl/curl.h>
#include <openssl/evp.h>

#include "store.h"
#include "deepwalk.h"

#ifndef ZYPEROS_VERSION
#define ZYPEROS_VERSION "0.0"
#endif

/* The check's stand-ins (store/store.h, "The check's build"). In the build
 * an image carries, the names are not even in the program: each use is the
 * constant beside it. */
#ifdef ZYSTORE_CHECK
static const char *knob(const char *name, const char *otherwise)
{
	const char *v = getenv(name);
	return v && v[0] ? v : otherwise;
}
#else
#define knob(name, otherwise) (otherwise)
#endif

static struct {
	char card[300], apps[320], store[340], partial[340];
	char cacert[PATH_MAX];
	const char *keys, *image, *source, *mirror, *zyapp, *running, *free_bytes;
	bool any_scheme;        /* the check's build with its own source or mirror */
	int level;
} C;

static store_status S;
static volatile sig_atomic_t g_stop;
/* SIGUSR1: Cancel. It stops the work as SIGTERM does, and the download it
 * was at goes. */
static volatile sig_atomic_t g_cancel;
static FILE *g_log;
static void *g_arena;

static void on_signal(int sig) { (void)sig; g_stop = 1; }
static void on_cancel(int sig) { (void)sig; g_cancel = 1; g_stop = 1; }

/* Whether what snprintf made is whole in its `cap` bytes. A path that was
 * cut is another path, which may name another file: nothing here opens,
 * moves or removes a name that did not fit, and each place that makes one
 * refuses with its own words. */
static bool whole(int n, size_t cap)
{
	return n >= 0 && (size_t)n < cap;
}

/* One sentence of why, for the log and the status: words, cut where they do
 * not fit their room, which names no file anyone opens */
static void why_say(char *err, size_t errn, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void why_say(char *err, size_t errn, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(err, errn, fmt, ap);
	va_end(ap);
}

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...)
{
	va_list ap;
	char line[900];
	time_t t = time(NULL);
	struct tm tm;

	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	fprintf(stderr, "zystore: %s\n", line);
	if (g_log) {
		/* UTC: run from the launcher and from a shell, the zone differs */
		gmtime_r(&t, &tm);
		fprintf(g_log, "%04d-%02d-%02dT%02d:%02d:%02dZ %s\n", tm.tm_year + 1900, tm.tm_mon + 1,
		        tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, line);
		fflush(g_log);
	}
}

/* Set the state and message, write the status file, and log the message. */
static void say(const char *state, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void say(const char *state, const char *fmt, ...)
{
	va_list ap;

	snprintf(S.state, sizeof S.state, "%s", state);
	va_start(ap, fmt);
	vsnprintf(S.message, sizeof S.message, fmt, ap);
	va_end(ap);
	logf_("%s%s%s: %s", state, S.id[0] ? " " : "", S.id, S.message);
	store_status_write(&S);
}

/* The same for a step that has nothing to say beyond its state */
static void step(const char *state)
{
	snprintf(S.state, sizeof S.state, "%s", state);
	S.message[0] = 0;
	store_status_write(&S);
}

/* ---- files ------------------------------------------------------------------- */

static int mkdirs(const char *path)
{
	char p[PATH_MAX];
	char *s;

	if (snprintf(p, sizeof p, "%s", path) >= (int)sizeof p) return -1;
	for (s = p + 1; *s; s++) {
		if (*s != '/') continue;
		*s = 0;
		if (mkdir(p, 0755) && errno != EEXIST) return -1;
		*s = '/';
	}
	return mkdir(p, 0755) && errno != EEXIST ? -1 : 0;
}

static bool is_file(const char *path)
{
	struct stat st;
	return !lstat(path, &st) && S_ISREG(st.st_mode);
}

static bool is_dir(const char *path)
{
	struct stat st;
	return !lstat(path, &st) && S_ISDIR(st.st_mode);
}

/* A plain file's bytes, whole, when they are `cap` at most: never through a
 * link, never a device or a pipe */
static bool read_whole(const char *path, char *buf, size_t cap, size_t *len)
{
	struct stat st;
	size_t got = 0;
	ssize_t r = 0;
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);

	*len = 0;
	if (fd < 0) return false;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || (uint64_t)st.st_size > cap) { close(fd); return false; }
	while (got < (size_t)st.st_size && (r = read(fd, buf + got, (size_t)st.st_size - got)) > 0) got += (size_t)r;
	close(fd);
	if (r < 0 || got != (size_t)st.st_size) return false;
	*len = got;
	return true;
}

/* A folder's own entry put down on the card, after a rename in it */
static void sync_dir(const char *path)
{
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (fd < 0) return;
	fsync(fd);
	close(fd);
}

/* The bytes as `path`, whole or not at all: a .tmp beside it, synced,
 * renamed in */
static bool write_whole(const char *path, const char *data, size_t len)
{
	char tmp[PATH_MAX + 8];
	int fd;
	bool ok;

	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
	if (fd < 0) return false;
	ok = write(fd, data, len) == (ssize_t)len && fsync(fd) == 0;
	ok = close(fd) == 0 && ok;
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

/* `name` in the folder `dfd`, and everything in it, gone. Nothing is
 * followed: a link is removed as a link, and a folder on another
 * filesystem than `dev` (something mounted inside) is not gone into.
 * However deep it is: what is removed here is an app's folder, and an app
 * makes folders in folders without end if it likes (src/deepwalk.h). True
 * when nothing of it is left. */
static bool rm_at(int dfd, const char *name, dev_t dev)
{
	unsigned long long bytes = 0;
	struct stat st, opened;
	bool ok;
	int fd;

	if (fstatat(dfd, name, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT;
	if (!S_ISDIR(st.st_mode)) return unlinkat(dfd, name, 0) == 0;
	if (st.st_dev != dev) return false;
	fd = openat(dfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) return false;
	/* The folder opened is the one looked at */
	if (fstat(fd, &opened) != 0 || opened.st_dev != st.st_dev || opened.st_ino != st.st_ino) {
		close(fd);
		return false;
	}
	ok = deepwalk(fd, dev, true, &bytes);
	return unlinkat(dfd, name, AT_REMOVEDIR) == 0 && ok;
}

/* The same for a path of this program's own making */
static bool rm_path(const char *path)
{
	struct stat st;

	if (lstat(path, &st)) return errno == ENOENT;
	return rm_at(AT_FDCWD, path, st.st_dev);
}

static uint64_t card_free(void)
{
	struct statvfs v;

	if (C.free_bytes) return strtoull(C.free_bytes, NULL, 10);
	if (statvfs(C.card, &v)) return UINT64_MAX;
	return (uint64_t)v.f_bavail * v.f_frsize;
}

static void sha_hex(const unsigned char d[32], char out[65])
{
	static const char hex[] = "0123456789abcdef";
	int i;

	for (i = 0; i < 32; i++) {
		out[i * 2] = hex[d[i] >> 4];
		out[i * 2 + 1] = hex[d[i] & 15];
	}
	out[64] = 0;
}

/* SHA-256 of a whole file, in hex. The file's pages are dropped from the
 * cache first, where the system can, so the bytes come off the card and not
 * from memory. */
static bool sha256_file(const char *path, char out[65])
{
	unsigned char buf[1 << 16], d[32];
	unsigned int dn = 0;
	EVP_MD_CTX *ctx;
	ssize_t r = -1;
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	bool ok = false;

	if (fd < 0) return false;
#ifdef POSIX_FADV_DONTNEED
	posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
#endif
	ctx = EVP_MD_CTX_new();
	if (ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1) {
		while ((r = read(fd, buf, sizeof buf)) > 0)
			if (EVP_DigestUpdate(ctx, buf, (size_t)r) != 1) break;
		if (r == 0 && EVP_DigestFinal_ex(ctx, d, &dn) == 1) {
			sha_hex(d, out);
			ok = true;
		}
	}
	EVP_MD_CTX_free(ctx);
	close(fd);
	return ok;
}

/* Whether `path` is the file the list names: a plain file of that size and
 * that SHA-256 */
static bool file_is(const char *path, uint64_t size, const char *sha)
{
	struct stat st;
	char hex[65];

	return !lstat(path, &st) && S_ISREG(st.st_mode) && (uint64_t)st.st_size == size &&
	       sha256_file(path, hex) && !strcmp(hex, sha);
}

/* ---- the network ------------------------------------------------------------- */

static CURL *g_curl;

static void curl_common(CURL *c)
{
	char ua[96];

	snprintf(ua, sizeof ua, "ZyperOS/%s (Apps; +https://github.com/tarikbc/ZyperOS)", ZYPEROS_VERSION);
	curl_easy_reset(c);
	curl_easy_setopt(c, CURLOPT_USERAGENT, ua);
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
	/* Not a total time: a big download on slow Wi-Fi is fine, a stalled one
	 * is not */
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 512L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 45L);
	curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	if (C.cacert[0]) curl_easy_setopt(c, CURLOPT_CAINFO, C.cacert);
#if LIBCURL_VERSION_NUM >= 0x075500
	curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, C.any_scheme ? "https,http,file" : "https");
	curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#endif
}

/* An address as this program asks for it: https and nothing else. The
 * check's build puts its own server in the host's place. */
static bool address(const char *url, char *out, size_t n)
{
	if (strncmp(url, "https://", 8) && !C.any_scheme) return false;
	if (C.mirror && !strncmp(url, "https://", 8)) {
		const char *rest = strchr(url + 8, '/');
		return rest && snprintf(out, n, "%s%s", C.mirror, rest + 1) < (int)n;
	}
	return snprintf(out, n, "%s", url) < (int)n;
}

/* Whether a failed transfer is the network's doing, so the same request is
 * worth making again later: no name, no route, a timeout, an answer cut
 * short. Anything else is an answer that will be the same next time. */
static bool later(CURLcode rc)
{
	switch (rc) {
	case CURLE_COULDNT_RESOLVE_PROXY:
	case CURLE_COULDNT_RESOLVE_HOST:
	case CURLE_COULDNT_CONNECT:
	case CURLE_OPERATION_TIMEDOUT:
	case CURLE_PARTIAL_FILE:
	case CURLE_SEND_ERROR:
	case CURLE_RECV_ERROR:
	case CURLE_GOT_NOTHING:
	case CURLE_SSL_CONNECT_ERROR:
	/* A certificate that is not the catalog's: a network with a sign-in
	 * page of its own answers so, and the catalog was not reached */
	case CURLE_PEER_FAILED_VERIFICATION:
		return true;
	default:
		return false;
	}
}

static int stop_cb(void *u, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un)
{
	(void)u; (void)dt; (void)dn; (void)ut; (void)un;
	return g_stop ? 1 : 0;
}

struct membuf { char *p; size_t n, max; bool over; };

static size_t mem_write(char *d, size_t sz, size_t nm, void *u)
{
	struct membuf *b = u;
	size_t n = sz * nm;
	char *q;

	if (b->n + n > b->max) { b->over = true; return 0; }
	q = realloc(b->p, b->n + n + 1);
	if (!q) return 0;
	b->p = q;
	memcpy(b->p + b->n, d, n);
	b->n += n;
	b->p[b->n] = 0;
	return n;
}

typedef enum {
	GOT,            /* every byte the list says */
	GOT_LATER,      /* the network: what came is kept */
	GOT_STOPPED,    /* told to stop */
	GOT_SPACE,      /* the card is at its floor */
	GOT_BAD,        /* not the file the list names: more bytes, or fewer */
	GOT_FAILED,     /* the server could not give the file, or the card took no write */
	GOT_NONE,       /* the server answered that it has no such file (a list only) */
} got_t;

/* A small text into memory, `max` bytes at most */
static got_t fetch_text(const char *url, struct membuf *b, size_t max, char *err, size_t errn)
{
	char at[1400], eb[CURL_ERROR_SIZE] = "";
	CURLcode rc;

	memset(b, 0, sizeof *b);
	b->max = max;
	if (!address(url, at, sizeof at)) { snprintf(err, errn, "not an https address"); return GOT_FAILED; }
	curl_common(g_curl);
	curl_easy_setopt(g_curl, CURLOPT_URL, at);
	curl_easy_setopt(g_curl, CURLOPT_WRITEFUNCTION, mem_write);
	curl_easy_setopt(g_curl, CURLOPT_WRITEDATA, b);
	curl_easy_setopt(g_curl, CURLOPT_ERRORBUFFER, eb);
	curl_easy_setopt(g_curl, CURLOPT_TIMEOUT, 60L);
	curl_easy_setopt(g_curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(g_curl, CURLOPT_XFERINFOFUNCTION, stop_cb);
	rc = curl_easy_perform(g_curl);
	if (rc == CURLE_OK && b->p) return GOT;
	free(b->p);
	b->p = NULL;
	if (b->over) { snprintf(err, errn, "more bytes than any list has"); return GOT_BAD; }
	if (g_stop) { snprintf(err, errn, "stopped"); return GOT_STOPPED; }
	snprintf(err, errn, "%s", rc == CURLE_OK ? "an empty answer" : eb[0] ? eb : curl_easy_strerror(rc));
	if (rc == CURLE_HTTP_RETURNED_ERROR) {
		long code = 0;

		/* The server is there and says the file is not: a catalog that has
		 * no list for this level yet, which is no fault of the network's */
		curl_easy_getinfo(g_curl, CURLINFO_RESPONSE_CODE, &code);
		if (code == 404 || code == 410) return GOT_NONE;
	}
	return rc != CURLE_OK && later(rc) ? GOT_LATER : GOT_FAILED;
}

typedef struct {
	CURL *c;
	int fd;
	uint64_t at, size;
	bool started, over, full, show;
	char eb[CURL_ERROR_SIZE];
	struct timespec said, looked;
} dl_t;

static long ms_since(const struct timespec *then)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long)(now.tv_sec - then->tv_sec) * 1000 + (now.tv_nsec - then->tv_nsec) / 1000000;
}

static size_t dl_write(char *data, size_t sz, size_t nm, void *u)
{
	dl_t *d = u;
	size_t len = sz * nm;

	if (g_stop) return 0;
	if (!d->started) {
		long code = 0;

		curl_easy_getinfo(d->c, CURLINFO_RESPONSE_CODE, &code);
		/* 206 (or a file:// read, code 0) starts where it was asked; a
		 * server that ignored the range sends the whole file from 0 */
		if (code == 200 && d->at) {
			if (ftruncate(d->fd, 0) || lseek(d->fd, 0, SEEK_SET) != 0) return 0;
			d->at = 0;
		}
		d->started = true;
	}
	if (d->at + len > d->size) { d->over = true; return 0; }   /* more than the list says: not it */
	if (write(d->fd, data, len) != (ssize_t)len) return 0;
	d->at += len;
	/* The card's room every 2 s, as Downloads looks: something else may be
	 * filling it */
	if (ms_since(&d->looked) >= 2000) {
		clock_gettime(CLOCK_MONOTONIC, &d->looked);
		if (card_free() < STORE_FLOOR) { d->full = true; return 0; }
	}
	if (d->show && ms_since(&d->said) >= 250) {
		clock_gettime(CLOCK_MONOTONIC, &d->said);
		S.done = d->at;
		store_status_write(&S);
	}
	return len;
}

/* A download made ready on `c`: `path` opened, and what the transfer needs
 * set. True with `d` open: the transfer is to be made, and dl_end says how
 * it ended. False: there is nothing to transfer, and *got says why (GOT for
 * a file that is whole already). `d` stays where it is until dl_end: the
 * handle holds its address. */
static bool dl_begin(dl_t *d, CURL *c, const char *url, const char *path, uint64_t size, bool resume, bool show,
                     got_t *got, char *err, size_t errn)
{
	char at[1400], range[40];
	struct stat st;

	memset(d, 0, sizeof *d);
	d->c = c;
	d->size = size;
	d->show = show;
	clock_gettime(CLOCK_MONOTONIC, &d->said);
	d->looked = d->said;
	*got = GOT_FAILED;
	if (!address(url, at, sizeof at)) { snprintf(err, errn, "not an https address"); return false; }
	if (!lstat(path, &st)) {
		if (resume && S_ISREG(st.st_mode) && (uint64_t)st.st_size <= size) d->at = (uint64_t)st.st_size;
		else if (!rm_path(path)) { snprintf(err, errn, "cannot clear %s", path); return false; }
	}
	if (show) {
		S.done = d->at;
		S.total = size;
		store_status_write(&S);
	}
	if (d->at == size) { *got = GOT; return false; }
	d->fd = open(path, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0644);
	if (d->fd < 0 || lseek(d->fd, (off_t)d->at, SEEK_SET) < 0) {
		snprintf(err, errn, "cannot write %s: %s", path, strerror(errno));
		if (d->fd >= 0) close(d->fd);
		return false;
	}
	curl_common(c);
	curl_easy_setopt(c, CURLOPT_URL, at);
	if (d->at) {
		/* libcurl keeps its own copy */
		snprintf(range, sizeof range, "%llu-", (unsigned long long)d->at);
		curl_easy_setopt(c, CURLOPT_RANGE, range);
	}
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, dl_write);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, d);
	curl_easy_setopt(c, CURLOPT_ERRORBUFFER, d->eb);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, stop_cb);
	return true;
}

/* The transfer dl_begin made ready ended with `rc`: the file synced and
 * closed, and whether it has every byte the list says */
static got_t dl_end(dl_t *d, CURLcode rc, char *err, size_t errn)
{
	bool wrote = fsync(d->fd) == 0;

	wrote = close(d->fd) == 0 && wrote;
	if (d->show) {
		S.done = d->at;
		store_status_write(&S);
	}
	if (d->over) { snprintf(err, errn, "it is bigger than the list says"); return GOT_BAD; }
	if (d->full) { snprintf(err, errn, "the card is down to its last 200 MB"); return GOT_SPACE; }
	if (g_stop) { snprintf(err, errn, "stopped"); return GOT_STOPPED; }
	if (rc != CURLE_OK) {
		snprintf(err, errn, "%s", d->eb[0] ? d->eb : curl_easy_strerror(rc));
		return later(rc) ? GOT_LATER : GOT_FAILED;
	}
	if (!wrote) { snprintf(err, errn, "the card did not take the write"); return GOT_FAILED; }
	if (d->at != d->size) {
		snprintf(err, errn, "it is %llu bytes, and the list says %llu", (unsigned long long)d->at,
		         (unsigned long long)d->size);
		return GOT_BAD;
	}
	return GOT;
}

/* url's bytes into `path`, which is exactly `size` of them when this says
 * GOT. With resume, what a run before this one left in `path` is kept and
 * the rest is asked for from there, as System Update asks (an HTTP range,
 * one connection). The bytes are synced before it returns; whether they are
 * the right ones is the SHA-256's to say, after. */
static got_t fetch_file(const char *url, const char *path, uint64_t size, bool resume, bool show,
                        char *err, size_t errn)
{
	dl_t d;
	got_t got;

	if (!dl_begin(&d, g_curl, url, path, size, resume, show, &got, err, errn)) return got;
	return dl_end(&d, curl_easy_perform(g_curl), err, errn);
}

/* ---- the apps on the card ------------------------------------------------------ */

/* zyapp extract PACK DEST: the pack's manifest, icon and texts copied out
 * (tools/zyapp.c). The pack is mounted to read them, which is zyapp's work
 * and needs root. True for status 0: the manifest read by its rules and
 * nothing left out. */
static bool pack_extract(const char *pack, const char *dest, char *err, size_t errn)
{
	int status = 0;
	pid_t pid = fork();

	if (pid < 0) { snprintf(err, errn, "cannot start %s: %s", C.zyapp, strerror(errno)); return false; }
	if (pid == 0) {
		/* Its lines go where this program's go */
		dup2(2, 1);
		execl(C.zyapp, "zyapp", "extract", pack, dest, (char *)NULL);
		_exit(127);
	}
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) { snprintf(err, errn, "lost %s", C.zyapp); return false; }
	if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
	if (WIFEXITED(status) && WEXITSTATUS(status) == 127) snprintf(err, errn, "this system has no %s", C.zyapp);
	else snprintf(err, errn, "zyapp could not read the pack (its line above says why)");
	return false;
}

/* The manifest in the folder `dir`, when it reads by its rules */
static bool manifest_in(const char *dir, zypack_manifest *m, char *why, size_t why_len)
{
	char path[PATH_MAX], text[ZYPACK_FILE_MAX];
	size_t len;

	snprintf(path, sizeof path, "%s/%s", dir, ZYAPP_MANIFEST);
	if (!read_whole(path, text, sizeof text, &len)) {
		if (why && why_len) snprintf(why, why_len, "no %s that can be read", ZYAPP_MANIFEST);
		return false;
	}
	return zypack_parse(text, len, m, why, why_len);
}

/* Whether a pack of the card may be opened at all. Where launch.sh starts
 * the first packs alone (a release candidate on a handheld that no app was
 * tried on), it names them in ZYPEROS_APPS_FIRST, "id=SHA-256" with spaces
 * between, and no other pack is mounted, here as there. The name only takes
 * away: without it every pack may, as in a release. */
static bool pack_may_open(const char *id, const char *pack)
{
	const char *first = getenv("ZYPEROS_APPS_FIRST");
	struct stat st;
	char hex[65];

	if (!first) return true;
	if (lstat(pack, &st) || !S_ISREG(st.st_mode) || st.st_size > STORE_FIRST_MAX || !sha256_file(pack, hex))
		return false;
	if (appfirst_allows(first, id, hex, (long)st.st_size)) return true;
	logf_("%s is none of the first packs; not opened", pack);
	return false;
}

/* An installed app's manifest out of its pack: the truth of what would
 * start, whatever the files beside the pack say. zyapp copies it into a
 * folder made here and now, which holds nothing else, and it is read with
 * the reader zyapp start reads it with (src/zypack.c). zyapp's status is
 * not asked: it is also about the icon and the texts (one left out is
 * status 125), and a manifest that breaks a rule is never copied at all, so
 * the file being there and reading is the whole answer. */
static bool manifest_of_pack(const char *id, const char *pack, zypack_manifest *m)
{
	char tmp[] = "/tmp/zystore.XXXXXX", err[200];
	bool ok;

	if (!pack_may_open(id, pack) || !mkdtemp(tmp)) return false;
	pack_extract(pack, tmp, err, sizeof err);
	ok = manifest_in(tmp, m, NULL, 0);
	rm_path(tmp);
	return ok;
}

/* Whether the list has a stop line for this app, of any build */
static bool stop_names(const appcat *cat, const char *id)
{
	int i;

	for (i = 0; cat && i < cat->nstops; i++)
		if (!strcmp(cat->stops[i].id, id)) return true;
	return false;
}

/* The manifest of the app on the card, which must be this app's. For an
 * app the list (NULL for none) has a stop line for, the pack's own and
 * nothing else: the copy beside the pack is a file of the card's, which
 * anybody can change to name a build the stop does not cover. For any other
 * app the copy install left beside the pack, which costs no mount, and the
 * pack's own where there is none. */
static bool app_manifest(const appcat *cat, const struct zyapp_where *w, const char *id, zypack_manifest *m)
{
	bool ok = stop_names(cat, id) ? manifest_of_pack(id, w->pack, m)
	                              : manifest_in(w->dir, m, NULL, 0) || manifest_of_pack(id, w->pack, m);
	return ok && !strcmp(m->id, id);
}

static bool app_from_card(const struct zyapp_where *w)
{
	char path[PATH_MAX];
	struct stat st;

	snprintf(path, sizeof path, "%s/%s", w->dir, STORE_FROM_CARD);
	return !lstat(path, &st);
}

static unsigned app_allowed(const struct zyapp_where *w)
{
	char text[ZYAPP_ALLOWED_MAX];
	size_t len;

	return read_whole(w->allowed, text, sizeof text, &len) ? zyapp_allowed(text, len) : 0;
}

/* Whether launch.sh is running this app (STORE_RUNNING) */
static bool app_running(const char *id)
{
	char text[ZYPACK_ID_MAX + 8];
	size_t len;

	if (!read_whole(C.running, text, sizeof text - 1, &len)) return false;
	text[len] = 0;
	text[strcspn(text, "\r\n")] = 0;
	return !strcmp(text, id);
}

typedef char app_id[ZYPACK_ID_MAX + 1];

static int cmp_id(const void *a, const void *b) { return strcmp(a, b); }

/* Every app on the card, by its id, in order: a folder of Apps whose name
 * is an id and that holds a pack. The caller frees *out. */
static int apps_on_card(app_id **out)
{
	struct dirent *e;
	app_id *ids = NULL;
	int n = 0, cap = 0;
	DIR *d = opendir(C.apps);

	*out = NULL;
	if (!d) return 0;
	while ((e = readdir(d))) {
		struct zyapp_where w;

		/* A folder of the card's own: a name that is a link to another
		 * place is no app */
		if (e->d_name[0] == '.' || zyapp_where(C.apps, e->d_name, &w) != ZYAPP_OK || !is_dir(w.dir) ||
		    !is_file(w.pack))
			continue;
		if (n == cap) {
			app_id *more = realloc(ids, (size_t)(cap ? cap * 2 : 32) * sizeof *ids);
			if (!more) break;
			ids = more;
			cap = cap ? cap * 2 : 32;
		}
		/* an id, by zyapp_where's own rule: it fits, or it is no app's */
		if (!whole(snprintf(ids[n], sizeof *ids, "%s", e->d_name), sizeof *ids)) continue;
		n++;
	}
	closedir(d);
	if (n) qsort(ids, (size_t)n, sizeof *ids, cmp_id);
	*out = ids;
	return n;
}

/* ---- state.txt ---------------------------------------------------------------- */

/* state.txt from the list (NULL for none) and the apps on the card, written
 * whole. An app whose manifest cannot be read has no line: nothing is known
 * of it, and zyapp says why when it is started. Unless the list has a stop
 * line for it: then it is stopped, as gate will answer. */
static bool state_write(const appcat *cat)
{
	char path[PATH_MAX], line[STORE_LINE];
	app_id *ids;
	int i, n = apps_on_card(&ids);
	char *text = malloc((size_t)(n ? n : 1) * STORE_LINE);
	size_t len = 0;
	bool ok;

	if (!text) { free(ids); return false; }
	for (i = 0; i < n; i++) {
		struct zyapp_where w;
		zypack_manifest m;

		if (zyapp_where(C.apps, ids[i], &w) != ZYAPP_OK) continue;
		if (!app_manifest(cat, &w, ids[i], &m)) {
			/* As gate answers: a stop line for it, and no build to
			 * hold against the line */
			if (stop_names(cat, ids[i])) {
				len += (size_t)snprintf(text + len, STORE_LINE, "%s stopped %s\n", ids[i], STORE_UNREAD);
				continue;
			}
			logf_("%s: its manifest cannot be read; nothing is said of it", ids[i]);
			continue;
		}
		store_state_line(cat, C.level, ids[i], m.build, app_from_card(&w), line, sizeof line);
		memcpy(text + len, line, strlen(line));
		len += strlen(line);
	}
	snprintf(path, sizeof path, "%s/%s", C.store, STORE_STATE);
	ok = write_whole(path, text, len);
	if (!ok) logf_("cannot write %s: %s", path, strerror(errno));
	free(text);
	free(ids);
	return ok;
}

/* ---- the list ------------------------------------------------------------------ */

/* The seq of the list this system's image brought for its level, 0 with none
 * or with one that does not verify. It is read into g_arena: a list read
 * before this is gone after it. */
static long long image_seq(void)
{
	appcat cat;

	return appcat_load_kept(C.image, C.keys, C.level, g_arena, APPCAT_ARENA_MAX, &cat, NULL, 0) == APPCAT_OK ? cat.seq : 0;
}

/* The newest list this handheld has, its signature checked again: the card's
 * kept one, or the image's (STORE_IMAGE_LISTS) where the card keeps none, one
 * that is no list, or an older one. False with why. */
static bool list_load(appcat *cat, char *why, size_t why_len)
{
	long long image = image_seq();
	appcat_result res = appcat_load_kept(C.store, C.keys, C.level, g_arena, APPCAT_ARENA_MAX, cat, why, why_len);

	if (image && (res != APPCAT_OK || cat->seq < image))
		res = appcat_load_kept(C.image, C.keys, C.level, g_arena, APPCAT_ARENA_MAX, cat, why, why_len);
	if (res == APPCAT_NONE) snprintf(why, why_len, "the card keeps no list yet");
	return res == APPCAT_OK;
}

static void stamp_write(void)
{
	char path[PATH_MAX], text[32];
	int n = snprintf(text, sizeof text, "%lld\n", (long long)time(NULL));

	snprintf(path, sizeof path, "%s/%s", C.store, STORE_STAMP);
	write_whole(path, text, (size_t)n);
}

/* Whether a day has gone by since the last look that reached the catalog.
 * A stamp from the future is a clock that was set back: it says nothing. */
static bool stamp_due(void)
{
	char path[PATH_MAX], text[32];
	long long then, now = (long long)time(NULL);
	size_t len;

	snprintf(path, sizeof path, "%s/%s", C.store, STORE_STAMP);
	if (!read_whole(path, text, sizeof text - 1, &len)) return true;
	text[len] = 0;
	then = strtoll(text, NULL, 10);
	return then <= 0 || then > now || now - then >= STORE_DAY;
}

/* refresh: this level's list from the catalog, verified and kept. *have is
 * whether `cat` holds a list when it returns: the new one, or the kept one
 * when the new one was not taken. */
static int do_refresh(appcat *cat, bool *have)
{
	char url[1200], path[PATH_MAX], err[300], why[APPCAT_WHY_MAX];
	char *kept = malloc(APPCAT_FILE_MAX);
	size_t kept_len = 0;
	long long seq, image;
	struct membuf b;
	appcat_result res;
	bool same;
	got_t got;

	*have = false;
	step("refreshing");
	snprintf(url, sizeof url, "%sapps-%d.txt", C.source, C.level);
	got = fetch_text(url, &b, APPCAT_FILE_MAX, err, sizeof err);
	if (got != GOT) {
		free(kept);
		*have = list_load(cat, why, sizeof why);
		if (*have) { S.seq = cat->seq; S.apps = cat->napps; }
		if (got == GOT_LATER) {
			say("offline", *have ? "no network (%s): the last good list holds"
			                     : "no network (%s), and the card keeps no list yet", err);
			return ZYSTORE_LATER;
		}
		if (got == GOT_STOPPED) { say("paused", "stopped"); return ZYSTORE_LATER; }
		/* The catalog answered, with no list (none there, or one that is
		 * none): not before tomorrow again. A server that could not answer
		 * said nothing of the list, and the next look asks again */
		if (got == GOT_BAD || got == GOT_NONE) stamp_write();
		if (got == GOT_BAD) say("refused", "the catalog's list is no list: %s", err);
		else if (got == GOT_NONE) say("none-yet", "the catalog has no list for API level %d yet (%s)", C.level, err);
		else say("failed", "the catalog's list could not be had (%s)", err);
		return ZYSTORE_FAILED;
	}
	stamp_write();
	/* The kept list's bytes, to say whether this is a new one */
	snprintf(path, sizeof path, "%s/apps-%d.txt", C.store, C.level);
	if (!kept || !read_whole(path, kept, APPCAT_FILE_MAX, &kept_len)) kept_len = 0;
	same = kept_len == b.n && !memcmp(kept, b.p, b.n);
	free(kept);
	/* The image's list is a floor as the kept one is: a stop it has is not
	 * hidden by an old list. Bytes with no seq go on to appcat_keep, which
	 * says what is wrong with them */
	image = image_seq();
	seq = appcat_seq(b.p, b.n, C.level);
	if (seq > 0 && seq < image) {
		res = APPCAT_OLDER;
		snprintf(why, sizeof why, "its seq %lld is lower than %lld, that of the list this system came with", seq, image);
	} else {
		res = appcat_keep(C.store, C.keys, C.level, b.p, b.n, g_arena, APPCAT_ARENA_MAX, cat, why, sizeof why);
	}
	free(b.p);
	if (res != APPCAT_OK) {
		char kept_why[APPCAT_WHY_MAX];

		/* Not taken: whatever was kept stays, and is still the list */
		*have = list_load(cat, kept_why, sizeof kept_why);
		if (*have) { S.seq = cat->seq; S.apps = cat->napps; }
		if (res == APPCAT_NEWER) say("needs-system", "%s", why);
		else if (res == APPCAT_FILE) say("failed", "%s", why);
		else say("refused", "the list was not taken: %s", why);
		return ZYSTORE_FAILED;
	}
	*have = true;
	S.seq = cat->seq;
	S.apps = cat->napps;
	state_write(cat);
	if (same) {
		say("nothing", "the list is the one kept (seq %lld)", cat->seq);
		return ZYSTORE_NOTHING;
	}
	say("done", "list %lld kept, %d apps", cat->seq, cat->napps);
	return ZYSTORE_OK;
}

/* ---- install and update -------------------------------------------------------- */

/* Every download of `id` in Apps/.partial but `keep` (NULL: all of them):
 * an older build's, which nothing will ask for again */
static void partial_sweep(const char *id, const char *keep_pack, const char *keep_dir)
{
	struct dirent *e;
	DIR *d = opendir(C.partial);

	if (!d) return;
	while ((e = readdir(d))) {
		char path[PATH_MAX];

		if (!store_partial_of(e->d_name, id)) continue;
		if ((keep_pack && !strcmp(e->d_name, keep_pack)) || (keep_dir && !strcmp(e->d_name, keep_dir))) continue;
		snprintf(path, sizeof path, "%s/%s", C.partial, e->d_name);
		rm_path(path);
	}
	closedir(d);
}

/* The allowed file's text for these bits: one word a line, in zyapp's order */
static size_t allowed_text(unsigned bits, char *out, size_t n)
{
	char words[ZYPACK_MORE_MAX], *s;
	size_t len;

	zyapp_allowed_words(bits, words, sizeof words);
	len = (size_t)snprintf(out, n, "%s%s", words, words[0] ? "\n" : "");
	for (s = out; *s; s++)
		if (*s == ' ') *s = '\n';
	return len;
}

/* The pack `part`, checked, and what zyapp copied out of it into `from`,
 * into the app's folder. A new app's folder is made whole beside the
 * downloads and takes its place by one rename. Over an installed app the
 * pack takes the old one's place by one rename, then the manifest and the
 * icon follow; its data and its log are not touched. `grant` is the allowed
 * file's new words. False with the card as it was. */
static bool place(const struct zyapp_where *w, const char *part, const char *from, unsigned grant,
                  char *err, size_t errn)
{
	static const char *const BESIDE[] = { ZYAPP_MANIFEST, "icon.png", "about.txt", "news.txt" };
	char text[ZYAPP_ALLOWED_MAX], old[ZYAPP_ALLOWED_MAX], a[PATH_MAX], b[PATH_MAX];
	size_t len = allowed_text(grant, text, sizeof text), old_len = 0, i;
	bool had_old;

	if (lstat(w->dir, &(struct stat){ 0 }) && errno == ENOENT) {
		if (!whole(snprintf(a, sizeof a, "%s/%s", from, ZYAPP_ALLOWED), sizeof a) ||
		    !whole(snprintf(b, sizeof b, "%s/%s", from, ZYAPP_DATA), sizeof b)) {
			why_say(err, errn, "the app's folder has no path that fits on this card");
			return false;
		}
		if (!write_whole(a, text, len) || (mkdir(b, 0755) && errno != EEXIST)) {
			why_say(err, errn, "cannot make the app's folder: %s", strerror(errno));
			return false;
		}
		if (!whole(snprintf(a, sizeof a, "%s/%s", from, ZYAPP_PACK), sizeof a)) {
			why_say(err, errn, "the pack has no path that fits on this card");
			return false;
		}
		if (rename(part, a)) { why_say(err, errn, "cannot move the pack: %s", strerror(errno)); return false; }
		sync_dir(from);
		if (rename(from, w->dir)) {
			why_say(err, errn, "cannot put the app in %s: %s", w->dir, strerror(errno));
			return false;
		}
		sync_dir(C.apps);
		return true;
	}
	if (!is_dir(w->dir)) { why_say(err, errn, "%s is no folder", w->dir); return false; }
	/* The words first: until the new pack is there they give nothing, since
	 * the old pack does not ask for them (src/zyapp.h), and with the new
	 * pack there they are already the player's yes */
	had_old = read_whole(w->allowed, old, sizeof old, &old_len);
	if (!had_old || old_len != len || memcmp(old, text, len)) {
		if (!write_whole(w->allowed, text, len)) {
			why_say(err, errn, "cannot write %s: %s", w->allowed, strerror(errno));
			return false;
		}
	}
	if (rename(part, w->pack)) {
		why_say(err, errn, "cannot put the pack in %s: %s", w->dir, strerror(errno));
		if (had_old) write_whole(w->allowed, old, old_len);
		else unlink(w->allowed);
		return false;
	}
	/* The pack is in: from here the app is the new build, and what follows
	 * is its words beside it */
	for (i = 0; i < sizeof BESIDE / sizeof BESIDE[0]; i++) {
		/* a name that does not fit is not moved, and not removed either */
		if (!whole(snprintf(a, sizeof a, "%s/%s", from, BESIDE[i]), sizeof a) ||
		    !whole(snprintf(b, sizeof b, "%s/%s", w->dir, BESIDE[i]), sizeof b)) {
			logf_("cannot put %s beside the pack: its path does not fit", BESIDE[i]);
			continue;
		}
		if (is_file(a)) {
			if (rename(a, b)) logf_("cannot put %s beside the pack: %s", BESIDE[i], strerror(errno));
		} else {
			unlink(b);      /* the new pack has none: no older pack's either */
		}
	}
	if (mkdir(w->data, 0755) && errno != EEXIST) logf_("cannot make %s: %s", w->data, strerror(errno));
	sync_dir(w->dir);
	rm_path(from);
	return true;
}

/* One app from the list onto the card: install, or update over the build
 * that is there. `words` is what the player said yes to; `want_build` and
 * `want_folder` the record that yes was given for (--build, --folder; 0 and
 * NULL for none named). The exit status, with the state said. */
static int get_app(const appcat *cat, const char *id, unsigned words, bool update, long want_build,
                   const char *want_folder)
{
	char name[ZYPACK_ID_MAX + 24], dname[ZYPACK_ID_MAX + 24], part[PATH_MAX], tmpd[PATH_MAX], folder[PATH_MAX];
	char err[400], why[STORE_WHY > ZYPACK_WHY_MAX ? STORE_WHY : ZYPACK_WHY_MAX], hex[65];
	const appcat_app *rec = appcat_find(cat, id);
	zypack_manifest on_card, inside;
	struct zyapp_where w;
	unsigned asks, allowed = 0, more, grant;
	uint64_t have = 0, room, need;
	struct stat st;
	const char *reason, *pin = getenv("ZYPEROS_STORE_PIN");
	bool installed;
	got_t got;

	snprintf(S.id, sizeof S.id, "%s", id);
	S.build = 0;
	S.version[0] = 0;
	S.done = S.total = 0;
	if (!rec) {
		say("unknown", "the list has no such app");
		return ZYSTORE_FAILED;
	}
	S.build = rec->build;
	snprintf(S.version, sizeof S.version, "%s", rec->version);
	if (appcat_stopped(cat, id, rec->build, &reason)) {
		say("stopped", "%s", reason);
		return ZYSTORE_STOPPED;
	}
	if (!store_starts(rec, C.level)) {
		if (!strcmp(rec->runtime, "native") && rec->api <= C.level) {
			say("needs-system", "this system cannot start build %ld of %s", rec->build, id);
			return ZYSTORE_FAILED;
		}
		say("needs-system", "it needs %s%s, which this ZyperOS does not start yet",
		    strcmp(rec->runtime, "native") ? "the runtime " : "a later API level",
		    strcmp(rec->runtime, "native") ? rec->runtime : "");
		return ZYSTORE_FAILED;
	}
	if (zyapp_where(C.apps, id, &w) != ZYAPP_OK ||
	    !store_partial_name(id, rec->build, ".zyper", name, sizeof name) ||
	    !store_partial_name(id, rec->build, ".d", dname, sizeof dname)) {
		say("failed", "no path for it on this card");
		return ZYSTORE_FAILED;
	}
	/* Its place is a folder of this card's Apps, or nothing yet: never a
	 * link that would put its files somewhere else */
	if (!lstat(w.dir, &st) && !S_ISDIR(st.st_mode)) {
		say("refused", "Apps/%s is not a folder of this card's Apps: nothing installed", id);
		return ZYSTORE_FAILED;
	}
	snprintf(part, sizeof part, "%s/%s", C.partial, name);
	snprintf(tmpd, sizeof tmpd, "%s/%s", C.partial, dname);
	installed = is_file(w.pack);
	asks = store_record_asks(rec);

	if (!update) {
		if (installed) {
			say("nothing", "it is on the card already");
			return ZYSTORE_NOTHING;
		}
		more = asks & ~words;
		grant = asks & words;
	} else {
		if (!installed) {
			say("nothing", "it is not on the card");
			return ZYSTORE_NOTHING;
		}
		if (app_from_card(&w)) {
			say("nothing", "it is from the card: the store leaves it as it is");
			return ZYSTORE_NOTHING;
		}
		if (!app_manifest(cat, &w, id, &on_card)) {
			say("failed", "the manifest of the build on the card cannot be read");
			return ZYSTORE_FAILED;
		}
		if (rec->build <= on_card.build) {
			say("nothing", "the card has build %ld, and the store has nothing newer", on_card.build);
			return ZYSTORE_NOTHING;
		}
		allowed = app_allowed(&w);
		more = store_more(&on_card, allowed, rec) & ~words;
		/* What it had and still asks for stays; what is new is the
		 * player's yes of now */
		grant = (allowed | words) & asks;
		if (!more && app_running(id)) {
			say("running", "it is running: its update waits until it ends");
			return ZYSTORE_FAILED;
		}
	}
	/* A yes is for the record it was read from. The list may be another
	 * since: a newer build of the app, or one whose card folder has
	 * another name. Then nothing that was said yes to stands, and
	 * everything this record asks the player for is asked again; what
	 * started this program is not the only one to hold that. */
	if ((want_build && rec->build != want_build) || (want_folder && strcmp(rec->folder, want_folder))) {
		zyapp_allowed_words(update ? store_more(&on_card, allowed, rec) : asks, S.more, sizeof S.more);
		if (want_build && rec->build != want_build)
			say("asks", "the yes was for build %ld, and the store has build %ld: asked again", want_build, rec->build);
		else
			say("asks", "the yes was for the card folder %s, and the store's record has %s: asked again",
			    want_folder, rec->folder[0] ? rec->folder : "none");
		return ZYSTORE_ASKS;
	}
	/* A changed build or folder keeps the question above. Other bytes
	 * under the very same build cannot use its permission. */
	if (pin && *pin && strcmp(pin, rec->sha256)) {
		say("refused", "the pack changed since the question");
		return ZYSTORE_FAILED;
	}
	if (more) {
		zyapp_allowed_words(more, S.more, sizeof S.more);
		if (update) say("asks", "build %ld asks for more: %s", rec->build, S.more);
		else say("asks", "it asks for more than was allowed: %s", S.more);
		return ZYSTORE_ASKS;
	}

	/* An older build's download is nobody's now. Then the room: the pack
	 * on the card, less what is here of it already, and the floor. An
	 * update needs it too: the build on the card stays until the new one
	 * is checked. */
	partial_sweep(id, name, NULL);
	if (!lstat(part, &st)) {
		if (S_ISREG(st.st_mode) && (uint64_t)st.st_size <= (uint64_t)rec->size) have = (uint64_t)st.st_size;
		else rm_path(part);
	}
	room = (uint64_t)(rec->on_card > rec->size ? rec->on_card : rec->size);
	need = room - (have < room ? have : room) + STORE_FLOOR;
	if (card_free() < need) {
		S.need = need;
		say("space", "it needs %llu bytes free, the card's last 200 MB among them",
		    (unsigned long long)need);
		return ZYSTORE_SPACE;
	}
	if (mkdirs(C.partial)) {
		say("failed", "cannot make %s: %s", C.partial, strerror(errno));
		return ZYSTORE_FAILED;
	}

	S.total = (uint64_t)rec->size;
	S.done = have;
	say("downloading", "%s %s, build %ld, %ld bytes", id, rec->version, rec->build, rec->size);
	got = fetch_file(rec->url, part, (uint64_t)rec->size, true, true, err, sizeof err);
	if (g_cancel) {
		rm_path(part);
		say("cancelled", "cancelled; what came of it is gone");
		return ZYSTORE_FAILED;
	}
	switch (got) {
	case GOT:
		break;
	case GOT_LATER:
		say("offline", "no network (%s): what came waits for the next try", err);
		return ZYSTORE_LATER;
	case GOT_STOPPED:
		say("paused", "stopped: what came waits for the next try");
		return ZYSTORE_LATER;
	case GOT_SPACE:
		S.need = STORE_FLOOR + ((uint64_t)rec->size - S.done);
		say("space", "%s", err);
		return ZYSTORE_SPACE;
	case GOT_BAD:
		rm_path(part);
		say("refused", "the download is not the pack the list names: %s", err);
		return ZYSTORE_FAILED;
	case GOT_FAILED:
	case GOT_NONE:
		say("failed", "the pack could not be had: %s", err);
		return ZYSTORE_FAILED;
	}

	step("verifying");
	if (!sha256_file(part, hex) || strcmp(hex, rec->sha256)) {
		rm_path(part);
		say("refused", "the download is not the pack the list names: its SHA-256 is another");
		return ZYSTORE_FAILED;
	}
	/* The bytes have matched the signed record. Keep the device restriction
	 * on the verified download before opening it, including a resumed file. */
	if (!appfirst_allows(getenv("ZYPEROS_APPS_FIRST"), id, hex, rec->size)) {
		rm_path(part);
		say("needs-system", "this system cannot start build %ld of %s", rec->build, id);
		return ZYSTORE_FAILED;
	}
	/* The manifest inside, copied out beside the downloads, and held to
	 * the record: the list and the pack must say the same of the app */
	if (!rm_path(tmpd) || mkdir(tmpd, 0755)) {
		say("failed", "cannot make %s: %s", tmpd, strerror(errno));
		return ZYSTORE_FAILED;
	}
	if (!pack_extract(part, tmpd, err, sizeof err)) {
		rm_path(part);
		rm_path(tmpd);
		say("refused", "the pack's manifest cannot be read: %s", err);
		return ZYSTORE_FAILED;
	}
	if (!manifest_in(tmpd, &inside, why, sizeof why)) {
		rm_path(part);
		rm_path(tmpd);
		say("refused", "the pack's manifest cannot be read: %s", why);
		return ZYSTORE_FAILED;
	}
	if (!store_match(rec, &inside, why, sizeof why)) {
		rm_path(part);
		rm_path(tmpd);
		say("refused", "%s", why);
		return ZYSTORE_FAILED;
	}

	step("installing");
	/* Started while it downloaded: its pack is mounted, and stays the one
	 * it runs from. The checked download waits for the next run. */
	if (update && app_running(id)) {
		rm_path(tmpd);
		say("running", "it is running: its update waits until it ends");
		return ZYSTORE_FAILED;
	}
	if (!place(&w, part, tmpd, grant, err, sizeof err)) {
		rm_path(part);
		rm_path(tmpd);
		say("failed", "%s", err);
		return ZYSTORE_FAILED;
	}
	/* Its card folder, at the card's top, by the manifest that is now on
	 * the card and by the rule once more. One that is there is the
	 * player's already. */
	if ((grant & ZYAPP_FOLDER) && inside.folder[0]) {
		if (!store_card_folder(C.card, inside.folder, folder, sizeof folder))
			logf_("%s: \"%s\" is no card folder an app may name; none made", id, inside.folder);
		else if (mkdir(folder, 0755) && errno != EEXIST)
			logf_("%s: cannot make %s: %s", id, folder, strerror(errno));
	}
	state_write(cat);
	say("done", update ? "updated to %s, build %ld" : "installed %s, build %ld", rec->version, rec->build);
	return ZYSTORE_OK;
}

/* ---- remove -------------------------------------------------------------------- */

/* An app's folder while it is emptied: src/appshelf.h's APPS_GONE, which the
 * launcher's Remove App uses the same way (make check-zystore holds the two
 * to one word) */
#define STORE_GONE ".gone-"
static void gone_name(char *out, size_t n, const char *id, int nth)
{
	if (nth == 0) snprintf(out, n, STORE_GONE "%s", id);
	else snprintf(out, n, STORE_GONE "%s.%d", id, nth);
}
/* What removals of this app that were cut short left in Apps: gone now.
 * True where something of it was there. */
static bool gone_sweep(const char *id)
{
	char gone[sizeof STORE_GONE + ZYPACK_ID_MAX + 3];
	struct stat top, old;
	bool was = false;
	int apps = open(C.apps, O_RDONLY | O_DIRECTORY | O_CLOEXEC), n;

	if (apps < 0) return false;
	if (fstat(apps, &top) == 0) {
		for (n = 0; n < 10; n++) {
			gone_name(gone, sizeof gone, id, n);
			if (fstatat(apps, gone, &old, AT_SYMLINK_NOFOLLOW) != 0) continue;
			was = true;
			rm_at(apps, gone, top.st_dev);
		}
		if (was) fsync(apps);
	}
	close(apps);
	return was;
}

static int do_remove(const appcat *cat, const char *id)
{
	char real_apps[PATH_MAX], real_dir[PATH_MAX], want[PATH_MAX + ZYPACK_ID_MAX + 2];
	struct zyapp_where w;
	struct stat st, top;
	bool gone_ok;
	int apps;

	snprintf(S.id, sizeof S.id, "%s", id);
	if (zyapp_where(C.apps, id, &w) != ZYAPP_OK) {
		say("failed", "no path for it on this card");
		return ZYSTORE_FAILED;
	}
	if (lstat(w.dir, &st)) {
		partial_sweep(id, NULL, NULL);
		/* What a removal that was cut short left of it is finished here too */
		if (gone_sweep(id)) {
			state_write(cat);
			say("done", "removed: what an earlier removal had left of it");
			return ZYSTORE_OK;
		}
		say("nothing", "it is not on the card");
		return ZYSTORE_NOTHING;
	}
	/* What goes is one folder of Apps and nothing that is anywhere else: a
	 * name that is a link, or that the card resolves to another place than
	 * <card>/Apps/<id>, removes nothing */
	if (!S_ISDIR(st.st_mode) || !realpath(C.apps, real_apps) || !realpath(w.dir, real_dir) ||
	    snprintf(want, sizeof want, "%s/%s", real_apps, id) >= (int)sizeof want || strcmp(want, real_dir)) {
		say("refused", "Apps/%s is not a folder of this card's Apps: nothing removed", id);
		return ZYSTORE_FAILED;
	}
	if (app_running(id)) {
		say("running", "it is running: nothing removed");
		return ZYSTORE_FAILED;
	}
	step("removing");
	apps = open(C.apps, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (apps < 0 || fstat(apps, &top)) {
		if (apps >= 0) close(apps);
		say("failed", "cannot open %s: %s", C.apps, strerror(errno));
		return ZYSTORE_FAILED;
	}
	/* Out of every list in one step, under a name that is no app's
	 * (src/appshelf.h's APPS_GONE and its id), and emptied there: what a
	 * power cut leaves is no app with half of its files and no data that no
	 * screen lists, and the next start finishes it (launch.sh, apps_gone).
	 * What an earlier cut left goes first, and where it does not go the
	 * next free name is taken. The rename is on the card before the first
	 * file goes: on a card with no journal the deletes could be there and
	 * the rename not. A card that takes no rename (read only, or with no
	 * room for the longer name): nothing of the app is touched, and it
	 * says so. */
	{
		char gone[sizeof STORE_GONE + ZYPACK_ID_MAX + 3];
		struct stat old;
		bool moved = false;
		int n, e = 0;

		for (n = 0; n < 10 && !moved; n++) {
			gone_name(gone, sizeof gone, id, n);
			rm_at(apps, gone, top.st_dev);
			if (fstatat(apps, gone, &old, AT_SYMLINK_NOFOLLOW) == 0) continue;
			moved = renameat(apps, id, apps, gone) == 0;
			e = errno;
			if (!moved) break;
		}
		if (!moved) {
			close(apps);
			say("failed", "Apps/%s could not be moved aside to be removed, and is as it was: %s", id,
			    e ? strerror(e) : "what earlier removals left is in the way");
			return ZYSTORE_FAILED;
		}
		fsync(apps);
		gone_ok = rm_at(apps, gone, top.st_dev);
	}
	if (!gone_ok) {
		close(apps);
		state_write(cat);
		say("failed", "not all of Apps/%s could be removed: %s", id, strerror(errno));
		return ZYSTORE_FAILED;
	}
	fsync(apps);
	close(apps);
	partial_sweep(id, NULL, NULL);
	state_write(cat);
	say("done", "removed, with its data");
	return ZYSTORE_OK;
}

/* ---- art ------------------------------------------------------------------------ */

/* Transfers at once: enough that one slow file holds up no other, few enough
 * for a handheld's Wi-Fi and a card that syncs each file */
#define ART_AT_ONCE 4

/* One file of the look: the icon (n 0) or picture n of an app */
typedef struct {
	const appcat_app *rec;
	int n;
} art_file;

/* One transfer of ART_AT_ONCE */
typedef struct {
	CURL *c;
	bool busy;
	const art_file *f;
	dl_t d;
	char path[PATH_MAX], part[PATH_MAX + 8];
} art_slot;

/* How the look goes: what `finish` and `next` count */
typedef struct {
	int fetched, bad, failed;
	int rc;                 /* ZYSTORE_OK while it goes on, else what ended it */
} art_run;

static const appcat_file *art_what(const art_file *f)
{
	return f->n ? &f->rec->shots[f->n - 1] : &f->rec->icon;
}

static const char *art_name(const char *path)
{
	return strrchr(path, '/') + 1;
}

/* A transfer's file held to the list, and in place at once when it is the
 * one the list names: the screen shows each as it comes. Its size and its
 * SHA-256 are checked before it has its name. */
static void art_finish(art_run *r, art_slot *s, got_t got, char *err, size_t errn)
{
	const appcat_file *f = art_what(s->f);
	const char *id = s->f->rec->id;

	if (got == GOT && !file_is(s->part, (uint64_t)f->size, f->sha256)) {
		got = GOT_BAD;
		snprintf(err, errn, "its SHA-256 is another");
	}
	if (got == GOT && rename(s->part, s->path)) {
		got = GOT_FAILED;
		snprintf(err, errn, "%s", strerror(errno));
	}
	if (got == GOT) {
		r->fetched++;
		S.files_done++;
		store_status_write(&S);
		return;
	}
	rm_path(s->part);
	if (r->rc != ZYSTORE_OK) return;        /* the look ended already, and said why */
	switch (got) {
	case GOT_LATER:
	case GOT_STOPPED:
		say(got == GOT_LATER ? "offline" : "paused", "%s", got == GOT_LATER ? err : "stopped");
		r->rc = ZYSTORE_LATER;
		break;
	case GOT_SPACE:
		S.need = (uint64_t)f->size + STORE_FLOOR;
		say("space", "%s", err);
		r->rc = ZYSTORE_SPACE;
		break;
	case GOT_BAD:
		logf_("%s: %s is not the picture the list names: %s", id, art_name(s->path), err);
		r->bad++;
		break;
	default:
		logf_("%s: %s could not be had: %s", id, art_name(s->path), err);
		r->failed++;
		break;
	}
}

/* The next file that is to be fetched, made ready in `s`; false when none is
 * left, or the look ended here. `flying`: the bytes other transfers have on
 * their way to the card. */
static bool art_next(art_run *r, art_slot *s, const art_file **at, const art_file *end, uint64_t flying)
{
	char err[300];

	for (; r->rc == ZYSTORE_OK && *at < end; (*at)++) {
		const appcat_file *f = art_what(*at);
		const char *id = (*at)->rec->id;
		const int n = (*at)->n;
		got_t got;

		/* A picture whose path does not fit is not fetched, and no file
		 * of a cut name is removed in its place */
		if (!whole(n ? snprintf(s->path, sizeof s->path, "%s/art/%s/%d.png", C.store, id, n)
		             : snprintf(s->path, sizeof s->path, "%s/art/%s/icon.png", C.store, id), sizeof s->path)) {
			logf_("%s: picture %d has no path that fits on this card", id, n);
			r->failed++;
			continue;
		}
		if (n ? n > (*at)->rec->nshots : !(*at)->rec->icon.sha256[0]) {
			unlink(s->path);   /* an older version's */
			continue;
		}
		if (file_is(s->path, (uint64_t)f->size, f->sha256)) {
			S.files_done++;
			continue;
		}
		if (card_free() < flying + (uint64_t)f->size + STORE_FLOOR) {
			S.need = (uint64_t)f->size + STORE_FLOOR;
			say("space", "the card is down to its last 200 MB");
			r->rc = ZYSTORE_SPACE;
			return false;
		}
		/* The path fits (above), and `part` has room for five more */
		const size_t len = strlen(s->path);

		memcpy(s->part, s->path, len);
		memcpy(s->part + len, ".part", sizeof ".part");
		s->f = *at;
		if (dl_begin(&s->d, s->c, f->url, s->part, (uint64_t)f->size, false, false, &got, err, sizeof err)) {
			(*at)++;
			return true;
		}
		art_finish(r, s, got, err, sizeof err);
	}
	return false;
}

/* The files of `list`, in its order, a few at a time on connections that are
 * kept from one file to the next (one multi handle for all of them) */
static void art_fetch(art_run *r, const art_file *list, int n)
{
	static art_slot slot[ART_AT_ONCE];
	const art_file *at = list, *end = list + n;
	CURLM *m = curl_multi_init();
	int i, flying = 0, running = 0, left;
	char err[300];
	bool ready = m != NULL;

	memset(slot, 0, sizeof slot);
	for (i = 0; i < ART_AT_ONCE && ready; i++) ready = (slot[i].c = curl_easy_init()) != NULL;
	if (!ready) {
		say("failed", "no curl");
		r->rc = ZYSTORE_FAILED;
	}
	while (r->rc == ZYSTORE_OK) {
		CURLMcode mc;
		CURLMsg *msg;

		if (g_stop) {
			say("paused", "stopped");
			r->rc = ZYSTORE_LATER;
			break;
		}
		for (i = 0; i < ART_AT_ONCE && at < end && r->rc == ZYSTORE_OK; i++) {
			uint64_t coming = 0;
			int k;

			if (slot[i].busy) continue;
			for (k = 0; k < ART_AT_ONCE; k++)
				if (slot[k].busy) coming += slot[k].d.size - slot[k].d.at;
			if (!art_next(r, &slot[i], &at, end, coming)) break;
			slot[i].busy = true;
			flying++;
			curl_multi_add_handle(m, slot[i].c);
		}
		if (r->rc != ZYSTORE_OK || !flying) break;
		mc = curl_multi_perform(m, &running);
		/* It comes back when a byte does, when a signal does (Cancel, a
		 * game that starts), or to look at a stalled transfer's time */
		if (mc == CURLM_OK && running == flying) mc = curl_multi_poll(m, NULL, 0, 250, NULL);
		if (mc != CURLM_OK) {
			say("failed", "%s", curl_multi_strerror(mc));
			r->rc = ZYSTORE_FAILED;
			break;
		}
		while ((msg = curl_multi_info_read(m, &left))) {
			CURL *c = msg->easy_handle;
			CURLcode rc = msg->data.result;

			if (msg->msg != CURLMSG_DONE) continue;
			for (i = 0; i < ART_AT_ONCE - 1 && slot[i].c != c; i++) {}
			curl_multi_remove_handle(m, c);
			slot[i].busy = false;
			flying--;
			art_finish(r, &slot[i], dl_end(&slot[i].d, rc, err, sizeof err), err, sizeof err);
		}
	}
	/* What was still coming when the look ended: nothing of it stays */
	for (i = 0; i < ART_AT_ONCE; i++) {
		if (slot[i].busy) {
			curl_multi_remove_handle(m, slot[i].c);
			close(slot[i].d.fd);
			rm_path(slot[i].part);
		}
		if (slot[i].c) curl_easy_cleanup(slot[i].c);
	}
	if (m) curl_multi_cleanup(m);
}

/* The icons of the apps `ids` first, all of them, then their pictures, the
 * first app's first: the one in front of the player. */
static int do_art(const appcat *cat, const char *const *ids, int nids)
{
	static art_file list[STORE_ART_APPS * (1 + APPCAT_SHOTS)];
	const appcat_app *rec[STORE_ART_APPS];
	char dir[PATH_MAX];
	art_run r = { 0 };
	int i, k, n = 0, nrec = 0;

	snprintf(S.id, sizeof S.id, "%s", ids[0]);
	for (i = 0; i < nids; i++) {
		const appcat_app *a = appcat_find(cat, ids[i]);

		for (k = 0; k < nrec && rec[k] != a; k++) {}
		if (k < nrec) continue;           /* named twice: one file has one download */
		if (a) rec[nrec++] = a;
		else logf_("%s: the list has no such app", ids[i]);
	}
	if (!nrec) {
		say("unknown", "the list has no such app");
		return ZYSTORE_FAILED;
	}
	S.files_total = S.files_done = 0;
	for (i = 0; i < nrec; i++) {
		if (!whole(snprintf(dir, sizeof dir, "%s/art/%s", C.store, rec[i]->id), sizeof dir)) {
			say("failed", "its pictures have no path that fits on this card");
			return ZYSTORE_FAILED;
		}
		if (mkdirs(dir) || !is_dir(dir)) {
			say("failed", "cannot make %s: %s", dir, strerror(errno));
			return ZYSTORE_FAILED;
		}
		S.files_total += (rec[i]->icon.sha256[0] ? 1 : 0) + rec[i]->nshots;
		list[n++] = (art_file){ rec[i], 0 };
	}
	for (i = 0; i < nrec; i++)
		for (k = 1; k <= APPCAT_SHOTS; k++) list[n++] = (art_file){ rec[i], k };
	step("fetching");
	art_fetch(&r, list, n);
	if (r.rc != ZYSTORE_OK) return r.rc;
	if (r.bad) {
		say("refused", "%d of the pictures are not the ones the list names; none of those is kept", r.bad);
		return ZYSTORE_FAILED;
	}
	if (r.failed) {
		say("failed", "%d of the pictures could not be had", r.failed);
		return ZYSTORE_FAILED;
	}
	if (!r.fetched) {
		say("nothing", "every picture is there");
		return ZYSTORE_NOTHING;
	}
	say("done", "%d pictures fetched", r.fetched);
	return ZYSTORE_OK;
}

/* ---- auto ----------------------------------------------------------------------- */

/* What runs by itself: the list once a day at most, then each installed
 * app's update that asks for nothing new, one at a time. An update that
 * asks for more waits for the player (the store asks), and a running app's
 * for the app to end. The network going, or the card down to its floor,
 * ends the run: the next one goes on from there. */
static int do_auto(void)
{
	char why[APPCAT_WHY_MAX];
	appcat cat;
	bool have = false;
	app_id *ids;
	int i, n, failed = 0, rc;

	snprintf(S.cmd, sizeof S.cmd, "auto");
	if (stamp_due()) {
		rc = do_refresh(&cat, &have);
		if (rc == ZYSTORE_LATER) return rc;   /* no network: no update either */
	} else {
		have = list_load(&cat, why, sizeof why);
	}
	if (!have) {
		say("nolist", "the card keeps no list this system trusts");
		return ZYSTORE_FAILED;
	}
	S.seq = cat.seq;
	S.apps = cat.napps;
	S.counted = true;
	n = apps_on_card(&ids);
	for (i = 0; i < n; i++) {
		const appcat_app *rec;
		struct zyapp_where w;
		zypack_manifest m;

		if (g_stop) {
			free(ids);
			S.id[0] = 0;
			say("paused", "stopped");
			return ZYSTORE_LATER;
		}
		if (zyapp_where(C.apps, ids[i], &w) != ZYAPP_OK || app_from_card(&w) ||
		    !app_manifest(&cat, &w, ids[i], &m))
			continue;
		rec = appcat_update_for(&cat, ids[i], m.build);
		if (!rec || !store_starts(rec, C.level)) continue;
		if (store_more(&m, app_allowed(&w), rec)) {
			logf_("%s: build %ld asks for more; it waits for a yes", ids[i], rec->build);
			S.waiting++;
			continue;
		}
		if (app_running(ids[i])) {
			logf_("%s: it is running; its update waits until it ends", ids[i]);
			continue;
		}
		rc = get_app(&cat, ids[i], 0, true, 0, NULL);
		if (rc == ZYSTORE_OK) {
			S.updated++;
		} else if (rc == ZYSTORE_LATER || rc == ZYSTORE_SPACE) {
			/* get_app said which, with what this run did so far */
			free(ids);
			return rc;
		} else {
			failed++;
		}
	}
	free(ids);
	S.id[0] = 0;
	S.version[0] = 0;
	S.build = 0;
	S.done = S.total = 0;
	state_write(&cat);
	if (failed) {
		say(S.updated ? "done" : "failed", "%d updated, %d wait for a yes, %d failed (the log says why)",
		    S.updated, S.waiting, failed);
		return S.updated ? ZYSTORE_OK : ZYSTORE_FAILED;
	}
	say(S.updated ? "done" : "nothing", "%d updated, %d wait for a yes", S.updated, S.waiting);
	return S.updated ? ZYSTORE_OK : ZYSTORE_NOTHING;
}

/* ---- gate ----------------------------------------------------------------------- */

/* May this app start? Asked by launch.sh before every start, and answered
 * from two things alone: the kept list, when its signature still passes,
 * and the build the pack itself says it is. state.txt is not read, nor the
 * manifest beside the pack: both are on the card, and anybody's to change.
 * A card with no list this system trusts starts its apps, since a handheld
 * that is never on a network still works (docs/apps.md, "Leaving"), and so
 * does an app the list has no stop line for, whose pack is then not even
 * opened. But where a stop line names the app, a pack whose build cannot be
 * read does not start: the answer to "is this the stopped build?" is never
 * yes by default. */
static int do_gate(const char *id)
{
	char why[APPCAT_WHY_MAX];
	struct zyapp_where w;
	zypack_manifest m;
	const char *reason;
	appcat cat;
	int lock;

	if (zyapp_where(C.apps, id, &w) != ZYAPP_OK) return ZYSTORE_USAGE;
	if (!appcat_has_key(C.keys) || !list_load(&cat, why, sizeof why)) return ZYSTORE_OK;
	/* The pack is read only when the list has a word about this app */
	if (!stop_names(&cat, id)) return ZYSTORE_OK;
	if (!app_manifest(&cat, &w, id, &m)) {
		fprintf(stderr, "zystore: %s: the list stops a build of it, and its pack's manifest cannot be read\n", id);
		reason = STORE_UNREAD;
	} else if (!appcat_stopped(&cat, id, m.build, &reason)) {
		return ZYSTORE_OK;
	}
	printf("%s\n", reason);
	/* And state.txt says so again, whatever it said, when no other copy is
	 * at it */
	if (is_dir(C.store)) {
		char path[PATH_MAX];

		snprintf(path, sizeof path, "%s/lock", C.store);
		lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
		if (lock >= 0) {
			if (!flock(lock, LOCK_EX | LOCK_NB)) state_write(&cat);
			close(lock);
		}
	}
	return ZYSTORE_STOPPED;
}

/* ---- main ----------------------------------------------------------------------- */

static int usage(void)
{
	fprintf(stderr, "usage: zystore refresh|state|auto|status [--card DIR] [--cacert FILE]\n"
	                "       zystore gate|remove ID [--card DIR] [--cacert FILE]\n"
	                "       zystore art ID [ID ...] [--card DIR] [--cacert FILE]\n"
	                "       zystore install|update ID --allow \"WORDS\" [--build N] [--folder NAME]\n"
	                "                                 [--card DIR] [--cacert FILE]\n");
	return ZYSTORE_USAGE;
}

int main(int argc, char **argv)
{
	static const char *const WITH_ID[] = { "gate", "install", "update", "remove", "art" };
	static const char *const ON_NET[] = { "refresh", "install", "update", "art", "auto" };
	const char *cmd = NULL, *id = NULL, *card = "/mnt/SDCARD", *cacert = NULL, *allow = "";
	const char *build = NULL, *want_folder = NULL, *ids[STORE_ART_APPS];
	long want_build = 0;
	char p[PATH_MAX], why[APPCAT_WHY_MAX];
	bool with_id = false, on_net = false, have = false, curl_up = false;
	int i, lock, nids = 0, rc = ZYSTORE_FAILED;
	appcat cat;
	size_t k;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "--card") && i + 1 < argc) card = argv[++i];
		else if (!strcmp(a, "--cacert") && i + 1 < argc) cacert = argv[++i];
		else if (!strcmp(a, "--allow") && i + 1 < argc) allow = argv[++i];
		else if (!strcmp(a, "--build") && i + 1 < argc) build = argv[++i];
		else if (!strcmp(a, "--folder") && i + 1 < argc) want_folder = argv[++i];
		else if (a[0] != '-' && !cmd) cmd = a;
		else if (a[0] != '-' && (!nids || (!strcmp(cmd, "art") && nids < STORE_ART_APPS))) ids[nids++] = a;
		else return usage();
	}
	if (!cmd) return usage();
	if (nids) id = ids[0];
	for (k = 0; k < sizeof WITH_ID / sizeof WITH_ID[0]; k++) with_id = with_id || !strcmp(cmd, WITH_ID[k]);
	for (k = 0; k < sizeof ON_NET / sizeof ON_NET[0]; k++) on_net = on_net || !strcmp(cmd, ON_NET[k]);
	if (!with_id && strcmp(cmd, "refresh") && strcmp(cmd, "state") && strcmp(cmd, "auto") && strcmp(cmd, "status"))
		return usage();
	/* --build and --folder say which record a yes was for (get_app): a
	 * build's number and a card folder's name by their rules, with install
	 * and update alone. The folder is only ever compared with the list's. */
	if (build || want_folder) {
		char *end = NULL;

		if (strcmp(cmd, "install") && strcmp(cmd, "update")) return usage();
		if (build) {
			want_build = strtol(build, &end, 10);
			if (!build[0] || *end || build[0] < '1' || build[0] > '9' || want_build < 1 || want_build > ZYPACK_BUILD_MAX)
				return usage();
		}
		if (want_folder && !zypack_folder_ok(want_folder)) return usage();
	}
	/* The id before anything is made from it: an app's id and nothing else
	 * (src/zypack.h), so no word of the command line is ever a path */
	if (with_id ? !id || !zypack_id_ok(id) : id != NULL) {
		if (with_id) fprintf(stderr, "zystore: \"%s\" is no app's id\n", id ? id : "");
		return usage();
	}
	for (i = 1; i < nids; i++)
		if (!zypack_id_ok(ids[i])) {
			fprintf(stderr, "zystore: \"%s\" is no app's id\n", ids[i]);
			return usage();
		}
	/* Every path this builds is the card's (256 bytes at most), a name of
	 * this program's own, and an id (32): well inside each buffer */
	if (card[0] != '/' || strlen(card) > 256 || !is_dir(card)) {
		fprintf(stderr, "zystore: %s is no card\n", card);
		return usage();
	}
	snprintf(C.card, sizeof C.card, "%s", card);
	while (strlen(C.card) > 1 && C.card[strlen(C.card) - 1] == '/') C.card[strlen(C.card) - 1] = 0;
	snprintf(C.apps, sizeof C.apps, "%s/Apps", C.card);
	snprintf(C.store, sizeof C.store, "%s/.store", C.apps);
	snprintf(C.partial, sizeof C.partial, "%s/.partial", C.apps);
	if (cacert) snprintf(C.cacert, sizeof C.cacert, "%s", cacert);
	else snprintf(C.cacert, sizeof C.cacert, "%s/ZyperOS/cacert.pem", C.card);
	C.level = ZYAPP_API;
	C.keys = knob("ZYSTORE_CHECK_KEYS", APPCAT_KEYS);
	C.image = knob("ZYSTORE_CHECK_IMAGE", STORE_IMAGE_LISTS);
	C.source = knob("ZYSTORE_CHECK_SOURCE", STORE_SOURCE);
	C.mirror = knob("ZYSTORE_CHECK_MIRROR", NULL);
	C.zyapp = knob("ZYSTORE_CHECK_ZYAPP", STORE_ZYAPP);
	C.running = knob("ZYSTORE_CHECK_RUNNING", STORE_RUNNING);
	C.free_bytes = knob("ZYSTORE_CHECK_FREE", NULL);
	C.any_scheme = C.mirror != NULL || strcmp(C.source, STORE_SOURCE) != 0;

	if (!(g_arena = malloc(APPCAT_ARENA_MAX))) {
		fprintf(stderr, "zystore: out of memory\n");
		return ZYSTORE_FAILED;
	}
	if (!strcmp(cmd, "gate")) {
		rc = do_gate(id);
		free(g_arena);
		return rc;
	}
	if (mkdirs(C.store)) {
		fprintf(stderr, "zystore: cannot make %s: %s\n", C.store, strerror(errno));
		free(g_arena);
		return ZYSTORE_FAILED;
	}
	snprintf(p, sizeof p, "%s/%s", C.store, STORE_STATUS);
	if (!strcmp(cmd, "status")) {
		FILE *f = fopen(p, "r");
		int c;

		free(g_arena);
		if (!f) { puts("state idle"); return ZYSTORE_OK; }
		while ((c = fgetc(f)) != EOF) putchar(c);
		fclose(f);
		return ZYSTORE_OK;
	}
	snprintf(p, sizeof p, "%s/lock", C.store);
	lock = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
		fprintf(stderr, "zystore: another copy is running\n");
		if (lock >= 0) close(lock);
		free(g_arena);
		return ZYSTORE_BUSY;
	}
	snprintf(p, sizeof p, "%s/%s", C.store, STORE_STATUS);
	S.path = strdup(p);
	snprintf(S.cmd, sizeof S.cmd, "%s", cmd);
	if (id) snprintf(S.id, sizeof S.id, "%s", id);
	snprintf(p, sizeof p, "%s/log", C.store);
	{
		struct stat sb;

		if (!stat(p, &sb) && sb.st_size > (256 << 10)) {
			char old[PATH_MAX + 4];

			snprintf(old, sizeof old, "%s.1", p);
			rename(p, old);
		}
	}
	g_log = fopen(p, "a");
	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);
	signal(SIGHUP, on_signal);
	signal(SIGUSR1, on_cancel);
	signal(SIGPIPE, SIG_IGN);

	if (on_net) {
		if (!appcat_has_key(C.keys)) {
			say("nostore", "this system has no store: its image has no key of the store's");
			rc = ZYSTORE_NO_STORE;
			goto out;
		}
		curl_global_init(CURL_GLOBAL_DEFAULT);
		curl_up = true;
		g_curl = curl_easy_init();
		if (!g_curl) {
			say("failed", "no curl");
			goto out;
		}
	}
	if (!strcmp(cmd, "refresh")) {
		rc = do_refresh(&cat, &have);
	} else if (!strcmp(cmd, "auto")) {
		/* Behind the launcher and a running game */
		setpriority(PRIO_PROCESS, 0, 10);
		rc = do_auto();
	} else if (!strcmp(cmd, "state")) {
		have = list_load(&cat, why, sizeof why);
		if (!have) logf_("no list: %s", why);
		if (state_write(have ? &cat : NULL)) {
			step("done");
			rc = ZYSTORE_OK;
		} else {
			say("failed", "cannot write %s", STORE_STATE);
		}
	} else if (!strcmp(cmd, "remove")) {
		have = list_load(&cat, why, sizeof why);
		rc = do_remove(have ? &cat : NULL, id);
	} else if (!list_load(&cat, why, sizeof why)) {
		snprintf(S.id, sizeof S.id, "%s", id);
		say("nolist", "%s", why);
	} else if (!strcmp(cmd, "art")) {
		rc = do_art(&cat, ids, nids);
	} else {
		rc = get_app(&cat, id, store_words(allow), !strcmp(cmd, "update"), want_build, want_folder);
	}
out:
	if (g_curl) curl_easy_cleanup(g_curl);
	if (curl_up) curl_global_cleanup();
	if (g_log) fclose(g_log);
	free((char *)S.path);
	free(g_arena);
	close(lock);
	return rc;
}
