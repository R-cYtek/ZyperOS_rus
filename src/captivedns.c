/* SPDX-License-Identifier: GPL-3.0-only */
/* The DNS of a network of the handheld's own. See captivedns.h. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "captive.h"
#include "captivedns.h"

#define A_CALL 16        /* questions a call, so a flood never holds a frame */

static int     g_fd = -1, g_port;
static uint8_t g_ip[4];

bool captivedns_open(const uint8_t ip[4], int port)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	int one = 1, fl;

	if (g_fd >= 0) return true;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	memcpy(&a.sin_addr, ip, 4);
	memcpy(g_ip, ip, 4);
	g_fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (g_fd < 0) return false;
	fl = fcntl(g_fd, F_GETFL, 0);
	if (fl >= 0) fcntl(g_fd, F_SETFL, fl | O_NONBLOCK);
	fcntl(g_fd, F_SETFD, FD_CLOEXEC);
	setsockopt(g_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	if (bind(g_fd, (struct sockaddr *)&a, sizeof a)) {
		const int why = errno;

		captivedns_close();
		errno = why;
		return false;
	}
	g_port = getsockname(g_fd, (struct sockaddr *)&a, &al) ? port : ntohs(a.sin_port);
	return true;
}

int captivedns_port(void) { return g_port; }
int captivedns_fd(void)   { return g_fd; }

bool captivedns_poll(void)
{
	uint8_t q[512], out[512];
	bool came = false;

	for (int k = 0; g_fd >= 0 && k < A_CALL; k++) {
		struct sockaddr_in from;
		socklen_t fl = sizeof from;
		const ssize_t n = recvfrom(g_fd, q, sizeof q, 0, (struct sockaddr *)&from, &fl);
		size_t len;

		if (n <= 0) break;
		came = true;
		len = captive_dns_answer(q, (size_t)n, g_ip, out, sizeof out);
		if (len) sendto(g_fd, out, len, 0, (struct sockaddr *)&from, fl);
	}
	return came;
}

void captivedns_close(void)
{
	if (g_fd >= 0) close(g_fd);
	g_fd = -1;
	g_port = 0;
}
