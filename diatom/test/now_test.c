/* Two Diatoms that start a game at the same moment (src/now.c, by itself): each
 * counts its turns in memory that is a file, and neither may cut the other's.
 *
 * A stands with its file made and mapped, before the file has its name; B opens
 * its own and stands before it writes; then A plays. Under one temporary name
 * for both, B's open had emptied the file A counts in, and A's next turn ended
 * it with SIGBUS. */
#include <signal.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int     to_a[2], to_b[2];
static int     is_b, stood;
static ssize_t slow_write(int fd, const void *p, size_t n);
static int     slow_rename(const char *from, const char *to);

#define write  slow_write
#define rename slow_rename
#include "../src/now.c"
#undef write
#undef rename

static void say(const int *to) { if (write(to[1], "x", 1) != 1) _exit(3); }
static void hear(const int *at) { char c; if (read(at[0], &c, 1) != 1) _exit(3); }

static ssize_t slow_write(int fd, const void *p, size_t n)
{
	if (is_b && !stood++) { say(to_a); hear(to_b); }
	return write(fd, p, n);
}

static int slow_rename(const char *from, const char *to)
{
	if (!is_b && !stood++) { say(to_b); hear(to_a); }
	return rename(from, to);
}

static int fails;
static void held(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static sigjmp_buf out;
static void on_bus(int sig) { siglongjmp(out, sig); }

int main(void)
{
	char dir[] = "/tmp/diatom-now-test-XXXXXX", path[64];
	uint32_t words[2] = { 0, 0 };
	int status = -1, sig, fd;
	pid_t b;

	if (!mkdtemp(dir) || pipe(to_a) || pipe(to_b)) return 2;
	snprintf(path, sizeof path, "%s/now", dir);
	setenv("DIATOM_NOW", path, 1);
	alarm(60);                              /* the other one gone: no answer comes */
	if ((b = fork()) < 0) return 2;
	if (!b) {
		is_b = 1;
		alarm(60);
		hear(to_b);                     /* A has its file mapped */
		diatom_now_begin("core", "b", 60);
		diatom_now_turn(0, 0, 0, 1, 0);
		say(to_a);
		hear(to_b);
		diatom_now_end();
		_exit(0);
	}
	signal(SIGBUS, on_bus);
	signal(SIGSEGV, on_bus);
	diatom_now_begin("core", "a", 60);
	if (!(sig = sigsetjmp(out, 1)))
		for (int i = 0; i < 3; i++) diatom_now_turn(0, 0, 0, 1, 0);
	if (sig) printf("       its turn ended with signal %d\n", sig);
	held(!sig, "a Diatom that starts a game as another one does plays on");
	held(!sig && g_turns && g_turns[0] == (uint32_t)getpid() && g_turns[1] == 3, "and counts its own turns");
	say(to_b);                              /* B writes now, and plays */
	hear(to_a);
	fd = open(g_turns_path, O_RDONLY);
	held(fd >= 0 && read(fd, words, sizeof words) == (ssize_t)sizeof words &&
	     words[0] == (uint32_t)b && words[1] == 1, "the file is the later one's, with its turn");
	if (fd >= 0) close(fd);
	say(to_b);
	held(waitpid(b, &status, 0) == b && status == 0, "which plays on too");
	if (!sig) diatom_now_end();
	held(rmdir(dir) == 0, "and neither leaves a file");
	if (fails) { printf("now: %d FAILED (%s)\n", fails, dir); return 1; }
	printf("ok: two Diatoms at once, each with its own turns\n");
	return 0;
}
