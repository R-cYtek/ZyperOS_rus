/* SPDX-License-Identifier: GPL-3.0-only */
/* See serve.h. */
#include "serve.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define LEAVES_MS 200

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0           /* SIGPIPE is ignored (zycap.c) */
#endif

static void own(int fd)
{
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

bool serve_open(serve *s, const char *path)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char dir[sizeof s->path], *slash;
	int probe, r;

	memset(s, 0, sizeof *s);
	s->door = -1;
	if (strlen(path) >= sizeof a.sun_path || strlen(path) >= sizeof s->path) return false;
	snprintf(s->path, sizeof s->path, "%s", path);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	snprintf(dir, sizeof dir, "%s", path);
	if ((slash = strrchr(dir, '/')) && slash != dir) {
		*slash = '\0';
		mkdir(dir, 0755);
	}
	/* One that answers is a capture that runs; one that does not was left by
	 * a crash, and makes way */
	for (int again = 0; ; again++) {
		if ((probe = socket(AF_UNIX, CAP_SOCK_KIND, 0)) < 0) return false;
		r = connect(probe, (struct sockaddr *)&a, sizeof a);
		close(probe);
		if (r != 0) break;
		/* One that leaves as a new recording begins answers too, a moment
		 * long */
		if (again) return false;
		nanosleep(&(struct timespec){ 0, LEAVES_MS * 1000000l }, NULL);
	}
	unlink(path);
	if ((s->door = socket(AF_UNIX, CAP_SOCK_KIND, 0)) < 0) return false;
	own(s->door);
	if (bind(s->door, (struct sockaddr *)&a, sizeof a) != 0 || chmod(path, 0600) != 0 || listen(s->door, 8) != 0) {
		close(s->door);
		s->door = -1;
		return false;
	}
	return true;
}

static void drop(serve *s, int i)
{
	if (s->p[i].role == CAP_READER) s->readers_epoch++;
	close(s->p[i].fd);
	s->p[i] = s->p[--s->n];
}

void serve_close(serve *s)
{
	while (s->n) drop(s, 0);
	if (s->door < 0) return;
	/* The name first: after the door it could be the next capture's */
	unlink(s->path);
	close(s->door);
	s->door = -1;
}

int serve_readers(const serve *s)
{
	int n = 0;

	for (int i = 0; i < s->n; i++) n += s->p[i].role == CAP_READER;
	return n;
}

uint32_t serve_fps(const serve *s)
{
	uint32_t most = 0;

	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_READER && s->p[i].fps > most) most = s->p[i].fps;
	return most;
}

uint32_t serve_size(const serve *s)
{
	bool any = false;

	for (int i = 0; i < s->n; i++) {
		if (s->p[i].role != CAP_READER) continue;
		if (s->p[i].size != CAP_HALF) return CAP_WHOLE;
		any = true;
	}
	return any ? CAP_HALF : CAP_WHOLE;
}

bool serve_kept(const serve *s)
{
	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_READER && !s->p[i].share) return true;
	return false;
}

bool serve_all(const serve *s)
{
	bool one = false;

	for (int i = 0; i < s->n; i++) {
		const serve_peer *p = &s->p[i];

		if (p->role != CAP_READER) continue;
		if (!p->all || one) return false;
		one = true;
	}
	return one;
}

bool serve_live(const serve *s)
{
	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_SCREEN && s->p[i].live) return true;
	return false;
}

bool serve_hidden(const serve *s)
{
	bool clear = false, live = false;

	if (s->show) return false;
	if (s->held) return true;
	for (int i = 0; i < s->n; i++) {
		if (s->p[i].role != CAP_SCREEN) continue;
		if (!s->p[i].clear) return true;
		if (s->p[i].sensitive && !serve_all(s)) return true;
		clear = true;
		live |= s->p[i].live;
	}
	return !clear || (live && serve_kept(s));
}

bool serve_nobody(const serve *s)
{
	if (s->show || s->held) return false;
	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_SCREEN) return false;
	return true;
}

bool serve_shared(const serve *s)
{
	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_READER && s->p[i].share) return true;
	return false;
}

bool serve_called(serve *s)
{
	const bool was = s->called;

	s->called = false;
	return was;
}

static uint32_t rate(uint32_t fps) { return fps < 1 ? 1 : fps > 60 ? 60 : fps; }

/* One message of a peer's; false for one that is gone or talks nonsense. *said
 * where a reader's or a screen's word waits for its answer. */
static bool hear(serve *s, serve_peer *p, bool *said, bool *more)
{
	union { cap_hello hello; cap_want want; cap_say say; } m;
	const size_t n = !p->role ? sizeof m.hello : p->role == CAP_READER ? sizeof m.want : sizeof m.say;
	ssize_t got;

	*more = false;
	/* The rest at the next turn, once these are answered */
	if (p->owes == (int)sizeof p->owed) return true;
	got = recv(p->fd, &m, n, 0);
	if (got < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
	if (got != (ssize_t)n) return false;
	*more = true;
	if (!p->role) {
		if (m.hello.magic != CAP_MAGIC || m.hello.version != CAP_VERSION ||
		    (m.hello.role != CAP_READER && m.hello.role != CAP_SCREEN))
			return false;
		p->role = m.hello.role;
		p->output = -1;
		if (p->role == CAP_READER) s->readers_epoch++;
		p->fps = rate(m.hello.fps);
		p->size = m.hello.size == CAP_HALF ? CAP_HALF : CAP_WHOLE;
		p->share = m.hello.share == CAP_SHARE || m.hello.share == CAP_SHARE_ALL;
		p->all = m.hello.share == CAP_SHARE_ALL;
		memcpy(p->name, m.hello.name, sizeof m.hello.name);
		p->name[sizeof p->name - 1] = '\0';
		fprintf(stderr, "zycap: %s %s\n", p->role == CAP_READER ? "reader" : "screen", p->name);
		p->asked = *said = true;
	} else if (p->role == CAP_READER) {
		p->fps = rate(m.want.fps);
		p->size = m.want.size == CAP_HALF ? CAP_HALF : CAP_WHOLE;
		p->asked = *said = true;
	} else {
		p->sensitive = m.say.say == CAP_SENSITIVE;
		p->live = p->sensitive || m.say.say == CAP_LIVE;
		p->clear = p->live || m.say.say == CAP_CLEAR;
		p->owed[p->owes++] = p->live ? m.say.say : p->clear ? CAP_CLEAR : CAP_HIDE;
		*said = true;
	}
	return true;
}

/* All that peer `i` has said, and that it went; *clear where a screen says it
 * may be looked at. Of several words the last one is what it says. */
static void hear_all(serve *s, int i, bool *said, bool *clear)
{
	bool more = true, now = false;

	while (more)
		if (!hear(s, &s->p[i], said, &more)) {
			fprintf(stderr, "zycap: %s is gone\n", s->p[i].name[0] ? s->p[i].name : "a caller");
			/* A reader and a screen say who they are as they come: one
			 * that went without a word is serve_open's of another */
			if (!s->p[i].role) s->called = true;
			if (s->p[i].role == CAP_SCREEN && (!s->p[i].clear || s->p[i].live)) {
				s->held = true;
				now = false;      /* what it said before that lets nothing go */
			}
			drop(s, i);
			break;
		} else if (more && s->p[i].role == CAP_SCREEN) {
			/* A live-only frame may still have another program behind it.
			 * Only a fully clear frame can release a handover block. */
			now = s->p[i].clear && !s->p[i].live;
		}
	if (now) *clear = true;
}

bool serve_turn(serve *s, int ms)
{
	struct pollfd f[SERVE_PEERS + 1];
	bool said = false;
	bool clear = false;
	const int n = s->n;

	f[0] = (struct pollfd){ s->door, POLLIN, 0 };
	for (int i = 0; i < n; i++) f[i + 1] = (struct pollfd){ s->p[i].fd, POLLIN, 0 };
	if (poll(f, (nfds_t)n + 1, ms) <= 0) return false;
	for (int i = n - 1; i >= 0; i--)
		if (f[i + 1].revents) hear_all(s, i, &said, &clear);
	if (clear) s->held = false;
	/* Everybody who waits there and not the first alone: behind a share's
	 * reader can be a menu that waited for this turn too long, and whose page
	 * is up by now */
	for (int fd; f[0].revents && (fd = accept(s->door, NULL, NULL)) >= 0; ) {
		if (s->n < SERVE_PEERS) {
			own(fd);
			s->p[s->n++] = (serve_peer){ .fd = fd };
			/* What it said as it came, before another picture: a screen
			 * that is there now hides, and so does one that waited for
			 * this turn too long and has gone */
			clear = false;
			hear_all(s, s->n - 1, &said, &clear);
			if (clear) s->held = false;
		} else close(fd);
	}
	return said;
}

/* The welcome, a reader's with the memory's descriptor */
static void welcome(serve_peer *p, uint32_t fps, uint32_t size)
{
	cap_welcome w = { CAP_MAGIC, CAP_VERSION, 1, fps, size };
	union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr h; } c;
	struct iovec v = { &w, sizeof w };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1 };

	if (p->role == CAP_READER) {
		struct cmsghdr *h;

		memset(&c, 0, sizeof c);
		m.msg_control = c.b;
		m.msg_controllen = sizeof c.b;
		h = CMSG_FIRSTHDR(&m);
		h->cmsg_level = SOL_SOCKET;
		h->cmsg_type = SCM_RIGHTS;
		h->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(h), &p->output, sizeof(int));
	}
	(void)!sendmsg(p->fd, &m, MSG_NOSIGNAL);   /* one that went is seen at the next turn */
}

void serve_answer(serve *s, uint32_t fps, uint32_t size)
{
	for (int i = 0; i < s->n; i++) {
		serve_peer *p = &s->p[i];

		if (p->asked && !p->met) {
			welcome(p, fps, size);
			p->met = true;
		} else if (p->asked) {
			const cap_note a = { CAP_CHANGED, fps, size };

			(void)!send(p->fd, &a, sizeof a, MSG_NOSIGNAL);
		}
		p->asked = false;
		for (int k = 0; k < p->owes; k++) {
			const cap_say a = { p->owed[k] };

			(void)!send(p->fd, &a, sizeof a, MSG_NOSIGNAL);
		}
		p->owes = 0;
	}
}

void serve_note(serve *s, uint32_t what, uint32_t fps, uint32_t size)
{
	const cap_note a = { what, fps, size };

	for (int i = 0; i < s->n; i++)
		if (s->p[i].met && s->p[i].role == CAP_READER) (void)!send(s->p[i].fd, &a, sizeof a, MSG_NOSIGNAL);
}
