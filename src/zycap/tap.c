/* SPDX-License-Identifier: GPL-3.0-only */
/* source.h's sound: the ring of the codec that all programs are mixed into
 * (/etc/asound.conf's dmix), by a client of the mix that plays silence. With a
 * USB DAC in it is the DAC's own mix, the same way: every program is on it as
 * long as it is there (aout_resolve, src/audioout.h).
 *
 * A dmix client holds the codec's own file, which is what is read; and as a
 * client that plays, it keeps the codec going while nobody else does, so the
 * clock never stops. It changes nothing in what is heard.
 *
 * A Bluetooth headset is on no mix of the system's: its sound is headset.h's. */
#include "headset.h"
#include "source.h"
#include "../speakerhold.h"
#include "tap.h"
#include "tapmix.h"

#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define MIX  "mixed"
#define FEED 2048
/* The DAC's: its mix behind the volume, which is on card 0 */
#define USB_MIX    "usbmixed"
#define USB_IS     "/proc/asound/card1/usbid"
#define USB_VOLUME "USB Playback Volume"
#define LEVEL_MS   50                  /* the volume is looked at this often */
#define USB_TRIES  5                   /* a DAC is a moment in coming; one that never opens
                                        * is not what the programs play to either */

static struct {
	snd_pcm_t  *pcm;
	int         fd;               /* the codec's, alsa-lib's to close */
	const void *ring;
	unsigned    frames;           /* the ring's */
	tap_fmt     fmt;
	bool        usb;
	snd_ctl_t  *ctl;              /* the DAC's volume */
	tap_level   level;
	int         turns;
} T;
static int g_hold = -1;               /* the speaker's tuning off while the codec is read */

static bool usb_in(void) { return access(USB_IS, F_OK) == 0; }

/* The step the DAC's volume is on; full where there is none */
static long usb_step(void)
{
	snd_ctl_elem_value_t *v;

	snd_ctl_elem_value_alloca(&v);
	snd_ctl_elem_value_set_interface(v, SND_CTL_ELEM_IFACE_MIXER);
	snd_ctl_elem_value_set_name(v, USB_VOLUME);
	return T.ctl && snd_ctl_elem_read(T.ctl, v) == 0 ? snd_ctl_elem_value_get_integer(v, 0) : 255;
}

/* A line of what the codec was opened with, as the kernel tells it */
static bool codec_has(unsigned card, unsigned dev, const char *what, char *to, size_t n)
{
	char p[64], line[96];
	const size_t w = strlen(what);
	bool got = false;
	FILE *f;

	snprintf(p, sizeof p, "/proc/asound/card%u/pcm%up/sub0/hw_params", card, dev);
	if (!(f = fopen(p, "r"))) return false;
	while (!got && fgets(line, sizeof line, f))
		if (!strncmp(line, what, w) && line[w] == ':') {
			line[strcspn(line, "\n")] = '\0';
			snprintf(to, n, "%s", line + w + 2);
			got = true;
		}
	fclose(f);
	return got;
}

/* The codec's file among this program's, alsa-lib having opened it or been
 * sent it by the mix's first client */
static int codec_fd(unsigned *card, unsigned *dev)
{
	for (int i = 3; i < 256; i++) {
		char l[32], t[64], end;
		ssize_t n;

		snprintf(l, sizeof l, "/proc/self/fd/%d", i);
		if ((n = readlink(l, t, sizeof t - 1)) <= 0) continue;
		t[n] = '\0';
		if (sscanf(t, "/dev/snd/pcmC%uD%u%c", card, dev, &end) == 3 && end == 'p') return i;
	}
	return -1;
}

static int64_t at(void *me)
{
	(void)me;
	return tapraw_at(T.fd);
}

static void copy(void *me, int64_t from, int16_t *to, unsigned n)
{
	const uint8_t *r = T.ring;
	const unsigned bytes = tap_bytes(T.fmt);

	(void)me;
	for (unsigned i = 0; i < n;) {
		const unsigned here = (unsigned)((uint64_t)(from + i) % T.frames), run = T.frames - here < n - i ? T.frames - here : n - i;

		tap_frames(T.fmt, r + (size_t)here * bytes, to + 2 * i, run, T.level.is);
		i += run;
	}
}

void source_feed(void)
{
	static const int16_t quiet[2 * FEED];
	const snd_pcm_sframes_t room = snd_pcm_avail_update(T.pcm);

	if (room < 0) snd_pcm_prepare(T.pcm);
	else if (room > 0) snd_pcm_writei(T.pcm, quiet, room < FEED ? (snd_pcm_uframes_t)room : FEED);
	if (snd_pcm_state(T.pcm) == SND_PCM_STATE_PREPARED) snd_pcm_start(T.pcm);
	if (T.ctl && ++T.turns >= LEVEL_MS / SOURCE_TURN_MS) {
		T.turns = 0;
		tap_level_turn(&T.level, tap_gain(usb_step()), LEVEL_MS);
	}
}

const char *source_headset(void) { return HEADSET_PATH; }

bool source_moved(void) { return T.pcm && T.usb != usb_in(); }

void source_mute(void)
{
	if (T.ring) munmap((void *)(uintptr_t)T.ring, (size_t)T.frames * tap_bytes(T.fmt));
	if (T.pcm) snd_pcm_close(T.pcm);
	if (T.ctl) snd_ctl_close(T.ctl);
	memset(&T, 0, sizeof T);
	if (g_hold >= 0) close(g_hold);
	g_hold = -1;
}

bool source_sound(ear_codec *c, unsigned *rate)
{
	char fmt[24], ring[24], hz[24];
	snd_pcm_hw_params_t *hw;
	unsigned card, dev, hz_near = 48000;
	static int no;                      /* times the DAC there is did not open */
	const bool in = usb_in(), usb = in && no < USB_TRIES;
	const char *mix = usb ? USB_MIX : MIX;
	int r;

	if (!in) no = 0;
	T.usb = in;
	if ((r = snd_pcm_open(&T.pcm, mix, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK)) < 0) {
		T.pcm = NULL;
		no += usb;
		return false;
	}
	/* What the DAC plays has no tuning in it */
	if (!usb) g_hold = speakerhold_take();
	snd_pcm_hw_params_alloca(&hw);
	snd_pcm_hw_params_any(T.pcm, hw);
	if ((r = snd_pcm_hw_params_set_access(T.pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 ||
	    (r = snd_pcm_hw_params_set_format(T.pcm, hw, SND_PCM_FORMAT_S16_LE)) < 0 ||
	    (r = snd_pcm_hw_params_set_channels(T.pcm, hw, 2)) < 0 ||
	    (r = snd_pcm_hw_params_set_rate_near(T.pcm, hw, &hz_near, NULL)) < 0 || (r = snd_pcm_hw_params(T.pcm, hw)) < 0) {
		fprintf(stderr, "zycap: %s: %s\n", mix, snd_strerror(r));
		no += usb;
		source_mute();
		return false;
	}
	source_feed();
	if ((T.fd = codec_fd(&card, &dev)) < 0 || !codec_has(card, dev, "format", fmt, sizeof fmt) ||
	    !codec_has(card, dev, "buffer_size", ring, sizeof ring) || !codec_has(card, dev, "rate", hz, sizeof hz)) {
		fprintf(stderr, "zycap: the codec behind %s is not to be found\n", mix);
		source_mute();
		return false;
	}
	T.frames = (unsigned)strtoul(ring, NULL, 10);
	T.fmt = tap_named(fmt);
	*rate = (unsigned)strtoul(hz, NULL, 10);
	if (T.fmt && T.frames >= 512) T.ring = tapraw_ring(T.fd, (unsigned long)T.frames * tap_bytes(T.fmt));
	if (!T.ring) {
		fprintf(stderr, "zycap: the codec's ring (%s, %u) cannot be read\n", fmt, T.frames);
		source_mute();
		return false;
	}
	if (usb && snd_ctl_open(&T.ctl, "hw:0", SND_CTL_READONLY) < 0) T.ctl = NULL;
	tap_level_turn(&T.level, usb ? tap_gain(usb_step()) : TAP_ONE, 0);
	fprintf(stderr, "zycap: the sound of %s, %s, %u frames\n", mix, fmt, T.frames);
	*c = (ear_codec){ at, copy, NULL, T.frames };
	return true;
}
