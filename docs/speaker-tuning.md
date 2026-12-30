# Speaker tuning

A handheld's speakers are a few millimeters across in a plastic shell. They
play no bass, they ring in the low mids, and most roll off early at the top.
A tuning is a fixed correction for one model's speakers: an equalizer that
takes away what the speaker cannot play and evens out what it can, then a
compressor and a limiter that keep the result at a steady level without
clipping.

This page says how the tuning chain works, how ZyperOS runs it (MENU >
Sound > Improved Speaker), and how to make a tuning for a handheld that has
none.

Two handhelds have a tuning so far, the TrimUI Smart Pro and the Anbernic
RG35XX SP. "What is left" below says what is not done.

## Improved Speaker

MENU > Sound > **Improved Speaker**, under Equalizer, is On or Off, and Off
until you turn it on, on a new card and after an update: it changes how loud
the speaker is. The row is there only on a handheld that has a profile,
`res/speaker/<handheld id>.tune`; a handheld without one has no row and
runs nothing.

| part | what it does |
| --- | --- |
| `src/spktune.c` (the launcher) | reads the handheld's profile at start, keeps the row's setting (`speaker.tune` in the card's settings, kept only when On), and writes one shared file, `/run/zyperos/eqtune`: the profile's settings with `on` as the row is, and a hold while the sound is not on the speaker |
| `src/mixbus.c` (the shared output) | adds up the game or port, the song and the menu music, and runs the chain once on the sum |
| `src/eqtune_follow.h` | the output's side of the file: maps it as the device opens, takes the settings when they change, and runs the chain |
| `src/speakerhold.h` | a recording's and Share Screen's word that they are listening |

Nothing is sent over a socket for it: an output that starts late, or again,
finds the settings in the file. Turning the row Off or On is heard at once,
as a 20 ms crossfade.

Not tuned: the interface's own sounds and the shelf's video snaps, which are
added after the chain (neither goes through the player's equalizer either).

## The chain

```
the game or port, the song, the menu music
  -> each: the player's equalizer              (src/eqdsp.h, MENU > Sound > Equalizer)
  -> the mix of them, then the volume boost once (src/mixbus.c)
  -> trim -> 8 bands -> compressor -> limiter  (src/eqtune.h, the speaker's tuning)
  -> the interface's own sounds added          (src/mixbus.c)
  -> the codec -> the speaker
```

| stage | what it does | settings |
| --- | --- | --- |
| trim | a gain before everything: the headroom the bands' boosts need | -24 to +24 dB |
| 8 bands | each a peak, low shelf, high shelf, high-pass, low-pass or notch (RBJ biquads) | 20 Hz to 20 kHz, -18 to +18 dB, Q 0.1 to 20 |
| compressor | feed-forward, soft knee, peak or RMS detector, parallel mix | threshold, ratio 1 to 20, knee, attack, release, make-up, mix |
| limiter | instant attack, 100 ms release: no sample passes the ceiling | ceiling -12 to 0 dB of full scale |

The equalizer is first and the compressor after it, so the compressor
levels the sound the speaker will actually get.

The player's own equalizer (five bands, Bass / Voice / Treble / Custom) is a
taste, and it is kept for the speaker and for headphones separately. The
speaker's tuning is a correction, the same for everyone with that handheld,
and it comes after the player's equalizer so the limiter is the last thing
before the interface's sounds and the codec. The menu music has no boost.

Every setting moves over 20 ms when it changes, and the whole chain turns
on and off as a 20 ms crossfade, so nothing clicks. Turned off, the samples
pass untouched, to the bit. Its cost is small: the check measures a
few milliseconds of a desktop computer's time for a second of stereo sound.
From the compiler's code for the Smart Pro's processor it is about 2 % of one
core. It has not been measured on a handheld.

`src/eqtune.h` is the chain, header-only C with no dependencies.
`tools/eqtune-check.c` holds it to its numbers on test tones, and
`make check-eqtune` runs it with every profile in `res/speaker`:

```sh
make check-eqtune
```

### The speaker only

A speaker's tuning played into headphones is wrong: it would cut their bass
and boost their top. On these handhelds the speaker and the headphone jack
are one ALSA device, so the chain cannot tell by the device it plays into.

The launcher already knows where the sound goes (`src/audioout.h`: the jack's
switch, a USB-C adapter, a Bluetooth headset). Every pass it says whether
that is the speaker (`spktune_route`, from `src/aout_route.c`), and the shared
file carries a hold while it is not. A jack that cannot be read is not the
speaker: headphones may be in it. Held, the sound passes as it came; when
the hold clears, the tuning is back. Both ways are a 20 ms crossfade. While a
port plays, the follower beside it says the same, and `tools/portkeys.c`, which
reads the jack then, holds it while it has no answer.

A recording and Share Screen read the sound at the codec, after the tuning,
and it is played on something else than this speaker. So while either listens
there, the tuning is off and the speaker plays the sound as it came
(`src/speakerhold.h`). It is a lock on the shared file, which the kernel lets
go when the capture ends, however it ends.

The rig (below) has no launcher to ask, so its `zytune watch` sleeps on the
codec's input device for the jack's switch (`SW_HEADPHONE_INSERT`) and
holds the same way.

## A profile

A profile is one handheld's tuning as a text file, a setting a line
(`src/eqtune_profile.h`):

```
# The TrimUI Smart Pro's speakers
profile 1
name TrimUI Smart Pro
trim -11
eq on
band loshelf 91 -18 1
band peak 218 12.5 0.63
band peak 11856 16 0.56
comp on
threshold -27.5
ratio 1.596
knee 24
attack 0.601
release 2000
makeup 5
detector peak
mix 1
limiter on
ceiling -0.5
```

| line | meaning | values |
| --- | --- | --- |
| `profile 1` | the first line that is not a note: the format's number | `1` |
| `name TEXT` | the handheld, as its menu names it | up to 63 letters |
| `trim DB` | gain before the bands | -24 to 24 |
| `eq on\|off` | the bands as a whole | |
| `band KIND HZ DB Q` | one band, up to eight, in the order written | `peak` `loshelf` `hishelf` `hipass` `lopass` `notch`; 20 to 20000; -18 to 18; 0.1 to 20 |
| `comp on\|off` | the compressor | |
| `threshold DB` | where it starts, dB of full scale | -60 to 0 |
| `ratio N` | | 1 to 20 |
| `knee DB` | the knee's width, 0 hard | 0 to 24 |
| `attack MS`, `release MS` | | 0.1 to 200, 5 to 2000 |
| `makeup DB` | gain after it | -12 to 24 |
| `detector peak\|rms` | what it measures | |
| `mix N` | how much of the compressed sound, for parallel compression | 0 to 1 |
| `limiter on\|off` | | |
| `ceiling DB` | the limiter's ceiling, dB of full scale | -12 to 0 |

Anything after a `#` is a note. A setting the file does not name keeps its
default (flat, compressor off, limiter on at -1 dB). A file is taken whole
or not at all: a word that is not a setting, or a number out of range, is an
error that names its line.

Profiles are in `res/speaker/`, one a handheld, named by the handheld's id
in `config/handhelds` (`smartpro.tune`). Every card carries them all (they
are a few hundred bytes each) and the launcher reads the one named for the
handheld it runs on, so a handheld that runs on another's image has its own.

## The tuning rig

The rig (`tools/tune/`, and its `README.md`) is how a tuning is found: a
page on your computer with the equalizer's curve, the compressor's controls
and meters, driving the handheld over Developer Mode's SSH (the cable or
Wi-Fi) while a game plays. Each change is heard within 20 ms.

It writes the same shared file the launcher does, so there are two ways to
hear it:

- **On a ZyperOS with Improved Speaker**: the shared output already
  follows the file. `zytune init` makes it on a handheld with no profile yet,
  and the output follows the page from the next time it opens the speaker. Nothing is mounted.
- **On a ZyperOS without it**: `tune.sh on` puts the chain in as an ALSA
  plugin, with nothing of ZyperOS built again, and `bridge.py install` has
  it start with the handheld from a profile on the card:

```sh
tools/tune/build.sh
python tools/tune/bridge.py install --host ADDRESS --key KEYFILE --profile res/speaker/smartpro.tune
```

`bridge.py uninstall` takes the plugin out again. Use one way or the other:
with both, the sound goes through the chain twice.

## Making a profile for another handheld

You need the handheld on ZyperOS with Developer Mode on, a computer with
Python 3 and an SSH key on the card (`docs/building.md`, "Developer mode"),
and a compiler for aarch64 Linux for the two small programs (`build.sh`
says which).

1. **Start the rig.** `build.sh`, then `bridge.py push`, `on` and `serve`
   with the handheld's address, and open http://127.0.0.1:8765.
2. **Play something you know well**, at the volume you would play at, held
   as you would hold it: your hands are part of how a handheld sounds.
3. **Set the trim first.** Every boost needs headroom, and games are
   mastered to full scale. Start the trim at minus your largest planned
   boost and bring it up at the end.
4. **Take away what the speaker cannot play.** A low shelf or a high-pass
   below the speaker's lowest useful note stops the cone from wasting its
   travel on bass nobody hears, which is where most of the loudness and the
   distortion at high volume come from.
5. **Cut before you boost.** Find the ringing in the low mids and the
   harshness in the upper mids with a narrow peak swept across them, and
   cut. Narrow cuts, wide boosts.
6. **Then the compressor.** A low ratio and a wide knee level a game's
   quiet and loud passages without being heard. Watch the Comp meter: a few
   dB on loud passages, back to 0 on quiet ones.
7. **Leave the limiter on.** It is the guarantee that nothing clips. Its
   meter should rest at 0 on ordinary sound and move only on peaks. A
   limiter that is always working means the trim is too high.
8. **A/B all the time.** The **Chain on** button, or the B key, switches
   between the tuning and the sound as it came.
9. **Save a preset** as you go, and **Export profile** when you are done:
   the page writes `speaker.tune`.

### Before you send it

A profile ships to everyone with that handheld, so it has to hold up
outside the game it was tuned on. Check each of these and say in the pull
request what you found:

- **Full volume**, and full volume with MENU > Sound's volume boost at its
  top: no buzzing, no rattle from the shell, no audible pumping.
- **The player's equalizer at Bass, Voice and Treble**: the limiter still
  holds, and nothing distorts.
- **More than one kind of sound**: an 8-bit system's square waves, a
  PlayStation or PSP game's music, speech, and a song in the music player.
- **Quiet late-night volume**: dialogue is still clear.
- **Headphones in the jack**: the tuning lets go (the page says so), and
  comes back when they are out.
- **The meters over a few minutes of play**: In reaches 0 dB, Out stays
  under the ceiling, Limit rests at 0.
- If you can, **a measurement**: a sweep recorded with a measurement
  microphone 30 cm in front of the handheld, with the tuning off and on.

Put the file in `res/speaker/` under the handheld's id (`config/handhelds`),
with notes at its top saying who tuned it, when, on which ZyperOS, by ear
or measured, and what each band is there for. A tuning nobody can explain
cannot be reviewed. `make check-eqtune` then reads it as the launcher will.
That one file is the whole change: the row appears on that handheld.

## What is left

- **The interface's own sounds** and **the shelf's video snaps** are not
  tuned; they do not go through the player's equalizer either.
- **MP4's own MENU** has an Equalizer row and no Improved Speaker row.
- **Recording and Share Screen** turn the tuning off while they listen, so the
  speaker sounds different for that long. A capture taken before the tuning
  would let it stay on.

## Limits known

- A band's kind changed while it plays, and the equalizer's own switch,
  change at once and can click. A profile never does either.
- The compressor has no look-ahead and no side-chain filter, and the
  limiter no look-ahead.
- The two profiles were tuned by ear and have not been measured.
