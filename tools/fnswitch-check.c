/* SPDX-License-Identifier: GPL-3.0-only */
/* The FN switch's jobs (src/fnswitch.h, DESIGN.md 11.82): the database's
 * words and back, which jobs a handheld is offered by what it can do, their
 * names and notes in every language, and each step of the switch: what is
 * let go of and what is taken at the first reading, at each flip and at a
 * change of job. No SDL, no device. */
#include <stdio.h>
#include <string.h>

#include "../src/fnswitch.h"
#include "../src/i18n.h"

static int checks, fails;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

static void words(void)
{
	int j;

	printf("the database's words:\n");
	for (j = 0; j < FNS_JOBS; j++)
		ck(fns_job_parse(fns_job_id((fns_job)j), FNS_NOTHING) == (fns_job)j, "each job's word reads back");
	ck(!strcmp(fns_job_id(FNS_MUTE), "mute") && !strcmp(fns_job_id(FNS_FFWD), "ffwd") &&
	   !strcmp(fns_job_id(FNS_NIGHT), "night") && !strcmp(fns_job_id(FNS_LIGHTS), "lightsoff") &&
	   !strcmp(fns_job_id(FNS_WIFI), "wifioff") && !strcmp(fns_job_id(FNS_NOTHING), "nothing"),
	   "the words as cards keep them, and as boot.env says Wi-Fi Off (wifioff)");
	ck(fns_job_parse(NULL, FNS_MUTE) == FNS_MUTE && fns_job_parse("", FNS_NOTHING) == FNS_NOTHING,
	   "none kept: the handheld's own job");
	ck(fns_job_parse("turbo", FNS_MUTE) == FNS_MUTE, "a word from a newer release: the handheld's own job");
	ck(!strcmp(fns_job_id(FNS_JOBS), "nothing"), "and no job past the list says nothing");
}

static void offered(void)
{
	fns_job jobs[FNS_JOBS];
	const fns_caps all = { true, true, true }, none = { false, false, false };
	int n;

	printf("the jobs a handheld is offered:\n");
	n = fns_jobs_offered(all, jobs);
	ck(n == 6 && jobs[0] == FNS_MUTE && jobs[1] == FNS_FFWD && jobs[2] == FNS_NIGHT && jobs[3] == FNS_LIGHTS &&
	   jobs[4] == FNS_WIFI && jobs[5] == FNS_NOTHING,
	   "every one, Mute first and Nothing last, where it has a display table, lights and Wi-Fi");
	n = fns_jobs_offered(none, jobs);
	ck(n == 3 && jobs[0] == FNS_MUTE && jobs[1] == FNS_FFWD && jobs[2] == FNS_NOTHING,
	   "Mute, Fast Forward and Nothing on any handheld with a switch");
	ck(!fns_offered(FNS_NIGHT, (fns_caps){ false, true, true }) &&
	   !fns_offered(FNS_LIGHTS, (fns_caps){ true, false, true }) &&
	   !fns_offered(FNS_WIFI, (fns_caps){ true, true, false }) && !fns_offered(FNS_JOBS, all),
	   "Night Mode, Lights Off and Wi-Fi Off only where the handheld can");
}

static void names(void)
{
	static const char *const en[FNS_JOBS] = { "Mute", "Fast Forward", "Night Mode", "Lights Off", "Wi-Fi Off",
	                                          "Nothing" };
	int l, j;

	printf("their names and notes:\n");
	i18n_set(lang_parse("en"));
	for (j = 0; j < FNS_JOBS; j++) {
		char what[96];

		snprintf(what, sizeof what, "%s: its English name", en[j]);
		ck(!strcmp(fns_job_name((fns_job)j), en[j]), what);
	}
	/* Fast Forward, Night Mode and Nothing are the words of where those are
	 * named: the hotkey, Night Mode's row, a button set to nothing */
	ck(fns_job_name(FNS_FFWD) == T(S_HOTKEYS_FFWD) && fns_job_name(FNS_NIGHT) == T(S_SYSMENU_NIGHT_MODE) &&
	   fns_job_name(FNS_NOTHING) == T(S_CONTROLS_NOTHING), "the words of the hotkey, the row and a button's");
	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (j = 0; j < FNS_JOBS; j++) {
			const char *name = fns_job_name((fns_job)j), *note = fns_job_note((fns_job)j);
			size_t len = note ? strlen(note) : 0;
			char what[96];
			int k;

			snprintf(what, sizeof what, "%s: %s has a name and a note", lang_code((lang)l), en[j]);
			ck(name && *name && len > 0, what);
			snprintf(what, sizeof what, "%s: %s's note is a sentence", lang_code((lang)l), en[j]);
			ck(len > 0 && (note[len - 1] == '.' || !strcmp(note + len - 3, "\xe3\x80\x82")), what);
			for (k = 0; k < j; k++) {
				snprintf(what, sizeof what, "%s: %s and %s have names of their own", lang_code((lang)l),
				         en[j], en[k]);
				ck(strcmp(name, fns_job_name((fns_job)k)) != 0, what);
			}
		}
	}
	i18n_set(lang_parse("en"));
}

/* One step and what it did */
static int step(fns_job *held, int on, fns_job job, fns_job want_drop, fns_job want_take, fns_job want_held)
{
	fns_job drop, take;

	*held = fns_step(*held, on, job, &drop, &take);
	return drop == want_drop && take == want_take && *held == want_held;
}

static void steps(void)
{
	fns_job h;

	printf("the switch's steps:\n");
	h = FNS_JOBS;
	ck(step(&h, -1, FNS_MUTE, FNS_NOTHING, FNS_NOTHING, FNS_JOBS), "not read: nothing, and still not known");
	ck(step(&h, 1, FNS_NIGHT, FNS_NOTHING, FNS_NIGHT, FNS_NIGHT), "the first reading on: the job taken");
	ck(step(&h, 1, FNS_NIGHT, FNS_NOTHING, FNS_NOTHING, FNS_NIGHT), "read again on: nothing more");
	ck(step(&h, -1, FNS_NIGHT, FNS_NOTHING, FNS_NOTHING, FNS_NIGHT), "a reading that failed: it holds");
	ck(step(&h, 0, FNS_NIGHT, FNS_NIGHT, FNS_NOTHING, FNS_NOTHING), "flipped off: let go of");
	ck(step(&h, 0, FNS_NIGHT, FNS_NOTHING, FNS_NOTHING, FNS_NOTHING), "read again off: nothing");
	ck(step(&h, 0, FNS_LIGHTS, FNS_NOTHING, FNS_NOTHING, FNS_NOTHING), "a new job with the switch off: nothing yet");
	ck(step(&h, 1, FNS_LIGHTS, FNS_NOTHING, FNS_LIGHTS, FNS_LIGHTS), "flipped on: the new job taken");
	ck(step(&h, 1, FNS_WIFI, FNS_LIGHTS, FNS_WIFI, FNS_WIFI),
	   "a new job with the switch on: the old let go of, the new taken, never two at once");
	ck(step(&h, 1, FNS_NOTHING, FNS_WIFI, FNS_NOTHING, FNS_NOTHING), "Nothing with the switch on: let go of");
	ck(step(&h, 1, FNS_MUTE, FNS_NOTHING, FNS_MUTE, FNS_MUTE), "and Mute taken as any other");
	h = FNS_JOBS;
	ck(step(&h, 0, FNS_LIGHTS, FNS_LIGHTS, FNS_NOTHING, FNS_NOTHING),
	   "the first reading off: the job let go of, so what was left before the start is put right");
	h = FNS_JOBS;
	ck(step(&h, 0, FNS_NOTHING, FNS_NOTHING, FNS_NOTHING, FNS_NOTHING), "the first reading off on Nothing: nothing");
	h = FNS_JOBS;
	ck(step(&h, 1, FNS_JOBS, FNS_NOTHING, FNS_NOTHING, FNS_NOTHING), "a job past the list: Nothing");
}

int main(void)
{
	words();
	offered();
	names();
	steps();
	if (fails) {
		printf("fnswitch: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("fnswitch: %d checks passed\n", checks);
	return 0;
}
