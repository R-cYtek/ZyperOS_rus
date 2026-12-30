# Fast forward and shared audio

[Board #126](https://zyperos.com/board/126) covers shared playback and
Bluetooth. [Board #14](https://zyperos.com/board/14) covers fast-forward sound.
Fast forward works independently of the shared output.

## How the two are set

A game is silent under a song until **Game Volume** is turned up. The setting
is in Quick Settings alone, over a game with a song playing, beside Volume:
0 (**Off**) is the music by itself, 20 the game as loud as without music. With
the song paused or over, the game is at its full level whatever the setting
says. **VOL+** and **VOL-** move the output, for both.

Listen for a change on a Bluetooth headset that supports absolute volume and
on one that does not. On USB Bluetooth, ZyperOS uses BlueALSA's software volume
where the headset has no volume of its own. A bar that moves proves no sound.

## Try fast forward

Use **Rewind and Speed > Sound > Follow Speed** (the default). Step
through 1.5×, 2×, 3× and Max, then go back to 1×. The pitch should follow
the speed the game reaches. **Off** silences the game during fast forward
and leaves the player's tempo alone. Cores that stop delivering samples
when they see GET_FASTFORWARDING can still be silent.

The cause of the common silence is proven. In d16a5d58c the Diatom host
discarded core samples and passed zeros to the resampler on every fast
turn. The new test records what drains from the virtual device, including
empty periods. Run it headless from the repository root.

~~~sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy make -C diatom check-fastforward
make check-hotkeys check-audioout check-pcmmix
~~~

On Linux, check-pcmmix runs the actual worker with a simulated output:
simultaneous stereo inputs, cursor wrap, full rings, a player's seek, mute,
peaks, one output across source changes and a headset that reconnects under
the same name. Then the worker's life: ended in the middle of a game it is
started again and the game is heard; a port starts when none lives; a new
launcher takes over the one that runs. An output that fails is tried again at
the next event (a route, a device that comes, a source that starts, a wake)
and at no other time. With nothing to play it is closed. Its priority is the
one Diatom's own sound has. `MIX_SAY=1` prints the boost's levels: a song or a
game alone is what it was before the mix, sample for sample, and both at once
have one boost and one limiter over their sum.

## Try simultaneous music and game sound

Install a complete payload. The packaging script checks the launcher,
Diatom and mp4d for the same shared audio protocol and includes
`ZyperOS/mix-v1` when all three support it. The launcher script exports a
session name to the matching programs. A legacy payload without that
file keeps the individual outputs and has no Game Volume.

1. Start a song and launch a game. The game is silent. In its menu press
   SELECT: Volume and Game Volume share a row, and Game Volume is Off.
2. Turn Game Volume up to the middle and resume. Both are heard. Restart the
   handheld: the setting is kept.
3. Step the speed. Only the game changes pitch. Repeat with **Rewind and
   Speed > Sound** on **Off**.
4. Pause the song with Y in Quick Settings. The row is Volume's alone at once,
   and the game is at its full level. Play it again, and the row is split.
5. Hold VOL+ past the top. The boost moves both sources, and nothing breaks up.
   Do the same with the song alone, the game alone and a headset.

The launcher binds a listener after the first draw on the home path or
alongside a direct launch. The worker opens the selected PCM on demand.
The game, player, menu music, UI and video previews each feed a separate
48 kHz stereo ring.
The worker sums corresponding channels, limits peaks and ramps in on the
new device. The equalizer stays with each source; the boost and its limiter
are the worker's, once, over the sum. A failed output rests until the next
event. Check the log for `mix:` lines. A headset that is gone never moves the
sound to the speaker by itself: the route does.

## Handheld release checks

- Alternate baseline and candidate builds on the same handheld, card,
  game and save. Measure power to home, launch to first displayed frame,
  first audible tone, direct resume and state load. Include premapped and
  cold cores, a relaunch and a core switch. Record median, p95, memory,
  CPU and achieved Max speed with and without music and a headset.
- Play a steady music tone and a different game tone. Listen for each
  across launch, speed changes, pause, seek, resume and exit. Check the
  playhead, gain, mute, UI clicks and speaker and headphone EQ. Capture
  gaps, repeated samples, queued delay and output opens. Diatom tracks
  the game ring separately from the hardware buffer. End-to-end latency
  and continuity still need measurement.
- Switch between speaker, jack, USB DAC and a ready Bluetooth sink. Test
  disconnect, same-peer reconnect, failed open, suspend and launcher
  restart. Require one audible destination. Measure handoff gaps since
  the worker closes the old PCM before opening the next one.
- Qualify built-in and USB radios with a controller connected. Verify
  controller-only pairing leaves the audio route unchanged. Test ports
  and standalone games separately because they can open their own PCMs.
