/* SPDX-License-Identifier: GPL-3.0-only */
/* The shutter over your PICO-8: see pkshutter.h. */
#include "pkshutter.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "fileio.h"
#include "pcm_out.h"
#include "mixbus.h"
#include "uisound.h"

/* A slice, mixed and written at a time: 10 ms, as the launcher's player */
#define SLICE (UIS_RATE / 100)

static int16_t *g_pcm[DS_VOICES];
static int      g_frames[DS_VOICES];

/* One writer to the UI output. A shutter and a viewer change occupy
 * separate voices. Only the latest viewer cue can be in flight. */
enum { SHOT, VIEWER, VOICES };
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static bool g_busy;
static struct {
	uis_voice cue[VOICES];
	char device[64];
	bool left, right;
} g_job;

/* As the launcher's player opens its output (src/uisound_out.c): 40 ms of
 * buffer, started on the first slice, so the shutter is heard at once */
static pcm_out g_out = {
	.who = "portkeys: shutter", .rate = UIS_RATE, .buffer_us = 40000, .start = SLICE,
	.samples = 512, .ahead = UIS_RATE * 30 / 1000, .poll_ms = 2, .tail_ms = 20,
};

bool pkshutter_load(const char *dir)
{
	char path[600];
	int v, n = 0;

	for (v = 0; v < DS_VOICES; v++) {
		size_t len;
		char *buf;

		if (g_pcm[v]) { n++; continue; }
		snprintf(path, sizeof path, "%s/%s/%s.wav", dir, DS_VOICE_ID[v], DS_SOUND_ID[DS_SOUND_SHUTTER]);
		if (!(buf = file_read(path, 1L << 20, &len))) continue;
		g_pcm[v] = uisound_wav((const uint8_t *)buf, len, &g_frames[v]);
		free(buf);
		if (g_pcm[v]) n++;
	}
	if (n < DS_VOICES)
		fprintf(stderr, "portkeys: %d of %d shutters read from %s\n", n, DS_VOICES, dir);
	return n > 0;
}

/* Take one slice without holding a lock across any device operation.
 * uisound_mix compacts its array. Keep the two slot identities here. */
static bool take_slice(int16_t *slice)
{
	uis_voice x[VOICES];
	int n = 0;

	pthread_mutex_lock(&g_lock);
	for (int i = 0; i < VOICES; i++) {
		uis_voice *v = &g_job.cue[i];
		if (!v->pcm) continue;
		x[n++] = *v;
		v->pos += SLICE;
		if (v->pos >= v->frames) v->pcm = NULL;
	}
	pthread_mutex_unlock(&g_lock);
	if (n) uisound_mix(x, n, slice, SLICE, g_job.left, g_job.right);
	return n != 0;
}

static bool play_pending(void)
{
	int16_t slice[2 * SLICE];
	bool ok;

#ifdef __linux__
	const bool shared = mix_enabled() && getenv("ZYPEROS_MIX_PCM");
	mix_client bus = { 0 };
	if (shared) ok = mix_join(&bus, MIX_UI);
	else
#endif
		ok = pcm_out_open(&g_out, g_job.device);
	while (ok && take_slice(slice)) {
#ifdef __linux__
		if (shared) ok = mix_write_all(&bus, slice, SLICE);
		else
#endif
			ok = pcm_out_write(&g_out, slice, SLICE);
	}
#ifdef __linux__
	if (shared) mix_leave(&bus, ok);
#endif
	/* Drained, so its end is heard: a close drops what is still buffered */
	if (g_out.pcm || g_out.dev) pcm_out_close(&g_out, ok);
	fprintf(stderr, "portkeys: UI sound %s on %s\n", ok ? "played" : "did not play", g_job.device);
	return ok;
}

static void *player(void *unused)
{
	(void)unused;
	for (;;) {
		const bool ok = play_pending();

		/* A cue may have arrived while the device was draining. Its own
		 * request starts the next pass. Never retry a failed output. */
		pthread_mutex_lock(&g_lock);
		if (!ok) memset(g_job.cue, 0, sizeof g_job.cue);
		if (!g_job.cue[SHOT].pcm && !g_job.cue[VIEWER].pcm) {
			g_busy = false;
			pthread_mutex_unlock(&g_lock);
			return NULL;
		}
		pthread_mutex_unlock(&g_lock);
	}
}

bool pkshutter_pop(const int16_t *mono, int frames, float scale)
{
#ifdef __linux__
	static mix_client pop;
	static int16_t samples[2 * MIX_CAP];
	if (!mono || frames <= 0 || frames > (int)MIX_CAP) return false;
	if (mix_lost(&pop)) mix_leave(&pop, false);
	if (!mix_join(&pop, MIX_UI)) return false;
	for (int i = 0; i < frames; i++) {
		float v = mono[i] * scale;
		samples[2*i] = samples[2*i+1] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
	mix_discard(&pop);
	return mix_write(&pop, samples, (unsigned)frames) == (unsigned)frames;
#else
	(void)mono; (void)frames; (void)scale;
	return false;
#endif
}

static bool submit(int slot, const int16_t *pcm, int frames, const char *device, bool left, bool right)
{
	pthread_t th;
	bool ok = false;

	if (!pcm || frames <= 0 || !device || !*device) return false;
	pthread_mutex_lock(&g_lock);
	if (g_busy) {
		if (strcmp(g_job.device, device) || left != g_job.left || right != g_job.right) goto out;
		if (slot == SHOT && g_job.cue[SHOT].pcm) goto out;
	} else {
		snprintf(g_job.device, sizeof g_job.device, "%s", device);
		g_job.left = left;
		g_job.right = right;
		if (pthread_create(&th, NULL, player, NULL) != 0) goto out;
		pthread_detach(th);
		g_busy = true;
	}
	g_job.cue[slot] = (uis_voice){ pcm, frames, 0, 32768 };
	ok = true;
out:
	pthread_mutex_unlock(&g_lock);
	return ok;
}

bool pkshutter_play(int voice, const char *device, bool left, bool right)
{
	if (voice < 0 || voice >= DS_VOICES) return false;
	return submit(SHOT, g_pcm[voice], g_frames[voice], device, left, right);
}

bool pkshutter_cue(const int16_t *pcm, int frames, const char *device, bool left, bool right)
{
	return submit(VIEWER, pcm, frames, device, left, right);
}

bool pkshutter_busy(void)
{
	bool busy;

	pthread_mutex_lock(&g_lock);
	busy = g_busy;
	pthread_mutex_unlock(&g_lock);
	return busy;
}

bool pkshutter_wait(int ms)
{
	struct timespec nap = { 0, 5 * 1000000L };

	for (; pkshutter_busy() && ms > 0; ms -= 5) nanosleep(&nap, NULL);
	return !pkshutter_busy();
}
