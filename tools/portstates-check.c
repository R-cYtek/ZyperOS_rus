/* SPDX-License-Identifier: GPL-3.0-only */
/* check-portstates: what the launcher, its menu and portkeys share about a
 * port's save states (src/portstates.h), against a stand-in for the helper
 * and files in a folder of its own: the answers and their codes, a helper
 * that is slow, silent or gone, the hand-over, the list and the picture. What
 * becomes of the states is tools/portkeep-check.c's. */
#include "portstates.h"

#include <signal.h>
#include <sys/wait.h>

static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static char dir[] = "/tmp/zyperos-portstates-XXXXXX";
static char *in(const char *name)
{
	static char b[8][256];
	static int n;
	char *p = b[n++ % 8];

	snprintf(p, sizeof b[0], "%s/%s", dir, name);
	return p;
}
static void put(const char *name, const char *text)
{
	FILE *f = fopen(in(name), "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) { perror(name); exit(1); }
}
static bool is(const char *name, const char *text)
{
	char b[256] = "";
	FILE *f = fopen(in(name), "r");

	if (!f) return text == NULL;
	if (!fgets(b, sizeof b, f)) b[0] = '\0';
	fclose(f);
	return text && !strcmp(b, text);
}

/* The helper for one call: `say` in pieces cut at '|', then the end; NULL
 * takes the call and says nothing until it is killed */
static pid_t helper(const char *say)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	pid_t p;

	snprintf(a.sun_path, sizeof a.sun_path, "%s", ps_sock());
	unlink(a.sun_path);
	if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 4)) { perror("stand-in"); exit(1); }
	if ((p = fork()) == 0) {
		int c = accept(fd, NULL, NULL);
		char b[256];

		if (read(c, b, sizeof b) <= 0) _exit(1);
		if (!say) for (;;) pause();
		while (*say) {
			size_t n = strcspn(say, "|");

			if (write(c, say, n) < 0) _exit(1);
			say += n + (say[n] == '|');
			usleep(20000);
		}
		_exit(0);
	}
	close(fd);
	return p;
}
static void gone(pid_t p) { kill(p, SIGKILL); waitpid(p, NULL, 0); }

static void answers(void)
{
	char out[256], lost[32];
	ps_call c;
	pid_t p;

	printf("the answers:\n");
	ck(ps_code_of("no video") == PS_video && ps_code_of("no gl a query object") == PS_gl &&
	   ps_code_of("lost held") == PS_held && ps_code_of("started newer") == PS_newer, "a code, with words after it or none");
	ck(ps_code_of("no videos") == PS_failed && ps_code_of("no") == PS_failed && ps_code_of("") == PS_failed,
	   "one not known is failed, never another's");
	p = helper("sav|ed 812 9|000\n");
	ps_ask_wait("save /x", out, sizeof out, 5000);
	ck(!strcmp(out, "saved 812 9000"), "a line in pieces is one answer");
	gone(p);
	p = helper(NULL);
	ck(ps_ask(&c, "can") && ps_answer(&c, out, sizeof out, 0) == 0, "no answer yet: a loop that draws goes on");
	ps_end(&c);
	gone(p);
	p = helper(NULL);
	ps_ask_wait("can", out, sizeof out, 50);
	ck(ps_code_of(out) == PS_hung, "none in its time: hung, never a yes");
	gone(p);
	p = helper("");
	ps_ask_wait("save /x", out, sizeof out, 5000);
	ck(!strncmp(out, "no ", 3), "a helper that ends in the middle: no");
	gone(p);
	unlink(ps_sock());
	ps_ask_wait("save /x", out, sizeof out, 5000);
	ck(!strncmp(out, "no ", 3), "no helper: no");
	ps_go_on(out, sizeof out, lost, sizeof lost);
	ck(!lost[0], "and nothing to say of a load");

	p = helper("back\n");
	ps_go_on(out, sizeof out, lost, sizeof lost);
	ck(!strcmp(out, "back") && !lost[0], "goon, back");
	gone(p);
	p = helper("lost held the pad\n|back\n");
	ps_go_on(out, sizeof out, lost, sizeof lost);
	ck(!strcmp(lost, "held"), "a loaded state lost, the game before it back: its code");
	gone(p);
	p = helper("lost held\n|lost gl\n");
	ps_go_on(out, sizeof out, lost, sizeof lost);
	ck(!lost[0], "both lost: no game to say it over");
	gone(p);
	p = helper("lost held\n");
	ps_go_on(out, sizeof out, lost, sizeof lost);
	ck(!lost[0], "a saved one lost: the same");
	gone(p);
}

/* Every line of it, where is() has the first */
static bool whole(const char *name, const char *text)
{
	char b[256];
	FILE *f = fopen(in(name), "r");
	size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;

	if (f) fclose(f);
	b[n] = '\0';
	return f && !strcmp(b, text);
}

/* The way back into a port after a power-off: the hand-over's fourth and
 * fifth lines, the record's "off", and the helper's word for a state that did
 * not load */
static void back_after_off(void)
{
	char b[1200], rec[256], code[32], stem[256];

	snprintf(rec, sizeof rec, "%s", in("playing"));
	put("hand", "/card/Ports/A b.sh\n/card/Ports/A b.sh.auto.state\ntaken\n");
	ck(!ps_back(in("hand")) && !ps_off(in("hand")), "a hand-over of three lines goes back into nothing");
	snprintf(b, sizeof b, "/card/A b.sh\n/card/A b.sh.auto.state\ntaken\n\n%s\n", rec);
	put("hand", b);
	ck(!ps_back(in("hand")), "A on the port: no start by itself");
	unlink(rec);
	ck(!ps_off(in("hand")) && access(rec, F_OK) != 0, "off with no record: none is made");
	put("playing", "PORTS\nA b.sh\n");
	ck(ps_off(in("hand")) && whole("playing", "PORTS\nA b.sh\noff\n"), "off goes under the record, its lines kept");
	snprintf(b, sizeof b, "/card/A b.sh\n/card/A b.sh.auto.state\ntaken\nback\n%s\n", rec);
	put("hand", b);
	ck(ps_back(in("hand")), "a start that goes back by itself");
	put("hand", "/card/A b.sh\n/card/A b.sh.auto.state\ntaken\nback\n\n");
	ck(ps_back(in("hand")) && !ps_off(in("hand")), "no record named: no off");

	put("back", "damaged\n/card/A b.sh.auto.state\n");
	ck(ps_back_failed(in("back"), code, sizeof code, stem, sizeof stem) && !strcmp(code, "damaged") &&
	   !strcmp(stem, "/card/A b.sh"), "why it did not load, and whose state");
	ck(access(in("back"), F_OK) != 0 && !ps_back_failed(in("back"), code, sizeof code, stem, sizeof stem), "said once");
	put("back", "damaged\n/card/A b.sh.2.state\n");
	ck(ps_back_failed(in("back"), code, sizeof code, stem, sizeof stem) && !stem[0], "not an Auto state: none is given back");
}

static void files(void)
{
	char stem[256];
	bool took;

	printf("the hand-over and the list:\n");
	ck(!ps_handed(in("hand"), stem, sizeof stem, &took), "no file: a port with no states");
	put("hand", "/card/Ports/A b.sh\n/card/Ports/A b.sh.auto.state\ntaken\n");
	ck(ps_handed(in("hand"), stem, sizeof stem, &took) && !strcmp(stem, "/card/Ports/A b.sh") && took,
	   "where its states go, spaces and all, and that the Auto state was taken");
	put("hand", "/card/Ports/A b.sh\n\n\n");
	ck(ps_handed(in("hand"), stem, sizeof stem, &took) && !took, "a start from the beginning took none");
	put("hand", "/card/Por");
	ck(!ps_handed(in("hand"), stem, sizeof stem, &took), "one cut short: no states, not a wrong place");
	back_after_off();
	put("list", "# Tile World.sh\nStar Farm.sh\r\n");
	ck(ps_listed(in("list"), "/x/Star Farm.sh") && !ps_listed(in("list"), "Star Farm") &&
	   !ps_listed(in("list"), "# Tile World.sh") && !ps_listed(in("none"), "Star Farm.sh"),
	   "on the list by its whole name; a note is no port; no list, none");
}

/* A frame of `w` x `h`, each pixel its own number */
static void still(int w, int h)
{
	unsigned char hdr[8] = { 'Z', 'P', 'S', 'T', (unsigned char)w, 0, (unsigned char)h, 0 };
	FILE *f = fopen(in("still"), "wb");
	uint32_t i;

	fwrite(hdr, 1, 8, f);
	for (i = 0; i < (uint32_t)(w * h); i++) fwrite(&i, 4, 1, f);
	fclose(f);
}

/* `name`, a PNG of 3 x 2, has these pixels, the top row first */
static bool pic_is(const char *name, const unsigned char want[6])
{
	unsigned char b[256], raw[20];
	uLongf n = sizeof raw;
	FILE *f = fopen(in(name), "rb");
	size_t len = f ? fread(b, 1, sizeof b, f) : 0;
	int i;

	if (f) fclose(f);
	/* The signature, IHDR's 25 bytes, then the pixels' chunk; 10 bytes a row */
	if (len < 57 || memcmp(b + 1, "PNG", 3) || b[19] != 3 || b[23] != 2 ||
	    uncompress(raw, &n, b + 41, (uLong)(b[35] << 8 | b[36])) != Z_OK || n != 20) return false;
	for (i = 0; i < 6 && raw[(i / 3) * 10 + 1 + (i % 3) * 3 + 2] == want[i]; i++) { }
	return i == 6;
}

static void picture(void)
{
	printf("the picture:\n");
	still(3, 2);
	put("p.bmp", "the one of before");
	ck(ps_picture(in("still"), in("p.png")) && is("p.bmp", NULL), "written, and the .bmp of before gone");
	ck(pic_is("p.png", (const unsigned char[]){ 0, 1, 2, 3, 4, 5 }), "a landscape panel's as it is");
	still(2, 3);
	ck(ps_picture(in("still"), in("p.png")), "written over the one before");
	/* Upright 3 x 2: the top row is the panel's first column from its foot
	 * (4 2 0), the second its second (5 3 1) */
	ck(pic_is("p.png", (const unsigned char[]){ 4, 2, 0, 5, 3, 1 }), "a turned panel's upright");
	put("still", "ZPST");
	ck(!ps_picture(in("still"), in("q.png")) && is("q.png", NULL) && is("q.png.tmp", NULL),
	   "one cut short: none, and nothing left behind");
}

int main(void)
{
	char cmd[300];

	setvbuf(stdout, NULL, _IONBF, 0);
	if (!mkdtemp(dir)) return 1;
	setenv("ZYPEROS_PORTSTATE_SOCK", in("s"), 1);
	answers();
	files();
	picture();
	if (!fails) {
		snprintf(cmd, sizeof cmd, "rm -r '%s'", dir);
		if (system(cmd)) return 1;
	}
	printf(fails ? "check-portstates: %d failed\n" : "ok: a port's states, asked for and kept\n", fails);
	return fails != 0;
}
