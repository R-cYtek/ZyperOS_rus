/* SPDX-License-Identifier: GPL-3.0-only */
/* The FN switch's jobs, their names and the switch's steps: the pure part of
 * src/fnswitch.h, no SDL, no database, no device. */
#include "fnswitch.h"

#include "i18n.h"

bool fns_offered(fns_job j, fns_caps c)
{
	switch (j) {
	case FNS_MUTE: case FNS_FFWD: case FNS_NOTHING: return true;
	case FNS_NIGHT:  return c.night;
	case FNS_LIGHTS: return c.lights;
	case FNS_WIFI:   return c.wifi;
	case FNS_JOBS:   break;
	}
	return false;
}

int fns_jobs_offered(fns_caps c, fns_job *out)
{
	int j, n = 0;

	for (j = 0; j < FNS_JOBS; j++)
		if (fns_offered((fns_job)j, c)) out[n++] = (fns_job)j;
	return n;
}

const char *fns_job_name(fns_job j)
{
	switch (j) {
	case FNS_MUTE:    return T(S_FNSWITCH_MUTE);
	case FNS_FFWD:    return T(S_HOTKEYS_FFWD);
	case FNS_NIGHT:   return T(S_SYSMENU_NIGHT_MODE);
	case FNS_LIGHTS:  return T(S_FNSWITCH_LIGHTS_OFF);
	case FNS_WIFI:    return T(S_FNSWITCH_WIFI_OFF);
	case FNS_NOTHING: return T(S_CONTROLS_NOTHING);
	case FNS_JOBS:    break;
	}
	return T(S_CONTROLS_NOTHING);
}

const char *fns_job_note(fns_job j)
{
	switch (j) {
	case FNS_MUTE:    return T(S_FNSWITCH_NOTE_MUTE);
	case FNS_FFWD:    return T(S_FNSWITCH_NOTE_FFWD);
	case FNS_NIGHT:   return T(S_FNSWITCH_NOTE_NIGHT);
	case FNS_LIGHTS:  return T(S_FNSWITCH_NOTE_LIGHTS);
	case FNS_WIFI:    return T(S_FNSWITCH_NOTE_WIFI);
	case FNS_NOTHING: return T(S_FNSWITCH_NOTE_NOTHING);
	case FNS_JOBS:    break;
	}
	return T(S_FNSWITCH_NOTE_NOTHING);
}

fns_job fns_step(fns_job held, int on, fns_job job, fns_job *drop, fns_job *take)
{
	fns_job want;

	*drop = FNS_NOTHING;
	*take = FNS_NOTHING;
	/* Not read: whatever holds goes on holding */
	if (on < 0) return held;
	if ((unsigned)job >= FNS_JOBS) job = FNS_NOTHING;
	want = on ? job : FNS_NOTHING;
	/* The first reading (held not known, FNS_JOBS): as if the switch had
	 * just been flipped to where it is, so what was left before this
	 * start is put right - taken when on, let go of when off */
	if ((unsigned)held >= FNS_JOBS) {
		*drop = on ? FNS_NOTHING : job;
		*take = want;
		return want;
	}
	if (want == held) return held;
	/* The old job let go of first, so a change of job with the switch on
	 * never has two at once (Lights Off to Night Mode: the lights come back,
	 * then the screen warms) */
	*drop = held;
	*take = want;
	return want;
}
