// SPDX-License-Identifier: GPL-3.0-only
/* check-farplay: src/farplay.c, a server's video in MP4's player, against a
 * daemon and a transfer made up here. What is counted is what the daemon is
 * told: the player's own pause and A's are the same word to it. */
#include "../src/farplay.h"

#include "../src/farvid.h"
#include "../src/mp4c.h"

#include <stdarg.h>
#include <stdio.h>

static int bad;

static void ck(bool ok, const char *fmt, ...)
{
	va_list ap;

	printf(ok ? "  ok   " : "  FAIL ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	bad += !ok;
}

/* ---- the daemon as the launcher knows it ------------------------------------ */

static mu_now now;
static bool opening, asked, will_play;      /* a PLAY unanswered; a RESUME too; what it is told */
static int pauses, resumes;
static unsigned ms;
static void (*polled)(void);

const mu_now *mp4c_now(void) { return &now; }
bool mp4c_opening(void) { return opening; }
bool mp4c_named(void) { return !opening; }
bool mp4c_waiting(void) { return opening || asked; }
bool mp4c_to_play(void) { return opening ? will_play : now.state == MU_PLAYING; }
void mp4c_polled_by(void (*fn)(void)) { polled = fn; }
unsigned plat_now_ms(void) { return ms; }

/* mp4c_toggle's own rule (src/mp4c.c) */
void mp4c_toggle(void)
{
	if (opening ? will_play : now.state == MU_PLAYING) {
		will_play = false;
		pauses++;
	} else {
		will_play = asked = true;
		resumes++;
	}
}

static void answers(void)
{
	opening = asked = false;
	now.state = will_play ? MU_PLAYING : MU_PAUSED;
}

/* ---- the transfer -------------------------------------------------------------- */

static farvid_state is = FARVID_COMES;
static bool lack, waits, told_paused, told_buffers;

farvid_state farvid_now(void) { return is; }
bool farvid_short(double s, bool held) { (void)held; return is < FARVID_NO && s > 0 && lack; }
bool farvid_waits(void) { return is < FARVID_NO && waits; }
void farvid_playback(bool paused, bool buffering) { told_paused = paused; told_buffers = buffering; }

static void pass(unsigned by)
{
	ms += by;
	polled();
}

static void opens(void)
{
	farplay_begin(60);
	now = (mu_now){ .state = MU_STOPPED };
	opening = will_play = true;
	asked = lack = waits = false;
	is = FARVID_COMES;
	pauses = resumes = 0;
	pass(10);
}

static void plays(void)
{
	opens();
	answers();
	pass(10);
	ck(farplay_moves() && !farplay_waits() && !pauses && !told_paused, "it is open and plays");
}

int main(void)
{
	printf("held for want of more, and on again\n");
	opens();
	ck(farplay_moves() && farplay_waits() > 0, "asked for: it is to play, and waits");
	pass(700);
	ck(farplay_waits() >= 700, "for as long as it does: %u", farplay_waits());
	answers();
	pass(10);
	ck(!farplay_waits() && !pauses, "it plays");
	lack = true;
	pass(10);
	ck(pauses == 1 && farplay_moves() && told_buffers && !told_paused, "what is here runs out: held, and it still moves");
	answers();
	for (int i = 0; i < 5; i++) pass(200);
	ck(pauses == 1 && !resumes && farplay_waits() >= 1000, "told once: %d, waits %u", pauses, farplay_waits());
	lack = false;
	pass(10);
	ck(resumes == 1 && farplay_moves() && !told_paused, "enough of it came: on again by itself");
	pass(10);
	ck(!told_paused, "a RESUME with no answer yet is no hold of the player's");
	answers();
	pass(10);
	ck(resumes == 1 && pauses == 1 && !farplay_waits(), "and told once");

	printf("A's hold\n");
	plays();
	farplay_hold();
	ck(!farplay_moves() && !pauses, "the word is the screen's at once");
	pass(10);
	ck(pauses == 1 && told_paused, "and the daemon's");
	answers();
	pass(10);
	pass(10);
	lack = true;
	pass(10);
	lack = false;
	pass(10);
	ck(pauses == 1 && !resumes && !farplay_moves() && !farplay_waits() && told_paused, "nothing but A lets go of it");
	farplay_hold();
	pass(10);
	ck(pauses == 1 && !resumes, "held twice is held");
	farplay_go();
	pass(10);
	answers();
	pass(10);
	ck(resumes == 1 && farplay_moves(), "A goes on");
	farplay_go();
	pass(10);
	ck(resumes == 1 && pauses == 1, "on twice is on");

	printf("A while it is held for want of more\n");
	plays();
	lack = true;
	pass(10);
	answers();
	pass(10);
	farplay_hold();
	pass(10);
	lack = false;
	pass(10);
	pass(10);
	ck(pauses == 1 && !resumes && !farplay_moves(), "it does not go on by itself: %d %d", pauses, resumes);
	farplay_go();
	pass(10);
	ck(resumes == 1, "A goes on");

	printf("A twice before the daemon answered\n");
	plays();
	farplay_hold();
	pass(10);
	farplay_go();
	pass(10);
	ck(pauses == 1 && !resumes && farplay_moves(), "the RESUME waits for the PAUSE");
	answers();
	pass(10);
	ck(resumes == 1, "and goes after it");
	farplay_hold();
	pass(10);
	pass(10);
	ck(pauses == 1 && resumes == 1 && !farplay_moves(), "a hold waits for the RESUME");
	answers();
	pass(10);
	ck(pauses == 2, "and goes after it: %d", pauses);

	printf("A while it opens\n");
	opens();
	farplay_hold();
	pass(10);
	pass(10);
	ck(pauses == 1 && !farplay_moves() && !farplay_waits(), "it is to open held: told once");
	answers();
	pass(10);
	ck(now.state == MU_PAUSED && pauses == 1 && !resumes, "and does");
	farplay_go();
	pass(10);
	answers();
	pass(10);
	ck(resumes == 1 && farplay_moves(), "A plays it");
	opens();
	farplay_hold();
	pass(10);
	farplay_go();
	ck(farplay_moves(), "A twice as it opens: it is to play");
	pass(10);
	answers();
	pass(10);
	answers();
	pass(10);
	ck(now.state == MU_PLAYING, "and does, once it is open");

	printf("a jump\n");
	plays();
	waits = true;
	pass(10);
	pass(600);
	ck(!pauses && farplay_waits() >= 600, "to a place that has not come: the wait is shown, and nothing is told");
	waits = false;
	pass(10);
	ck(!farplay_waits(), "until it has");
	lack = true;
	pass(10);
	answers();
	pass(10);
	lack = false;
	waits = true;
	pass(10);
	pass(10);
	ck(!resumes, "a jump as it is held: not on before its place is here");
	waits = false;
	pass(10);
	ck(resumes == 1, "then on");

	printf("another key than the player's\n");
	plays();
	lack = true;
	pass(10);
	answers();
	pass(10);
	mp4c_toggle();
	answers();
	pass(10);
	ck(now.state == MU_PLAYING && pauses == 2, "the headset lets go of it with nothing here: held again (%d)", pauses);
	plays();
	mp4c_toggle();
	answers();
	pass(10);
	ck(!farplay_moves() && told_paused && !farplay_waits(), "the headset holds it: as A's hold");

	printf("the server's no, and its silence\n");
	plays();
	lack = true;
	pass(10);
	answers();
	pass(10);
	is = FARVID_NO;
	pass(10);
	ck(resumes == 1, "a no: what is here plays");
	plays();
	lack = true;
	is = FARVID_TIMEOUT;
	pass(10);
	ck(!pauses && !resumes, "silence: the player asks, and nothing else is told");

	farplay_end();
	ck(!polled && !farplay_on() && !farplay_waits(), "and it is over");
	printf(bad ? "check-farplay: %d wrong\n" : "check-farplay: ok\n", bad);
	return bad != 0;
}
