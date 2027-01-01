# Video

H.264 and HEVC pictures for an app: a stream of units in, a texture of your
renderer out. It is a header and a library of their own beside `zyper.h`,
[`zyper/video.h`](../include/zyper/video.h) and `libzyvideo.so.1`, so an app
that shows no video loads no decoder. [`examples/video`](../examples/video)
is a whole app with it.

```c
#include <zyper/video.h>

if (!zy_video_can(app, ZY_CODEC_H264, 640, 480, 60, ZY_VIDEO_LOW_DELAY)) choose_smaller();
zy_video *v = zy_video_open(app, ZY_CODEC_H264, 640, 480, ZY_VIDEO_LOW_DELAY);

if (!zy_video_put(v, unit, bytes, pts)) ask_for_a_key_picture();   // for each unit

const zy_picture *p = zy_video_take(v);                            // each frame
if (p) shown = p;
if (shown) SDL_RenderCopyF(zy_renderer(app), shown->texture, NULL, &where);
```

`zyper build` sees the include and links the library. For a run on your
computer it needs FFmpeg's development files (`brew install ffmpeg`, or
`sudo apt install libavcodec-dev libswscale-dev`). For a handheld it needs
nothing more: the library is the system's, no pack carries it, and
`zyper check` knows its name.

## What a handheld plays

The decoder runs on the CPU, so the size and the rate it keeps up with are
the handheld's. `zy_video_can` answers from what was measured on that
handheld: the `video` lines of its facts file. **A handheld nobody has
measured says no to everything**, so an app needs words for a no, and asks
for a smaller picture where it can choose. To see that screen on your
computer, run as a handheld with no `video` line (`zyper run --as`); as no
handheld, a computer says yes.

An app that is nothing without video says `needs video` in its manifest.
The store then hides it on a handheld with no `video` line. The word says
that there is a line, not which: the app still asks `zy_video_can` for its
own size and rate.

| Handheld | With `ZY_VIDEO_LOW_DELAY` | Not enough time for |
|---|---|---|
| GKD Pixel 2 | H.264, 640 x 480 at 60 a second in four slices, and what is smaller or slower | The same in one slice; 1280 x 720 at 30; HEVC |
| R36S | H.264, 640 x 480 at 60 a second in four slices, and what is smaller or slower | The same in one slice, which holds at 30. Not measured: 1280 x 720 and HEVC |

The R36S's yes is for the R36S's own board. A clone board says no: its memory
runs slower, or nobody has measured it.

No other handheld has been measured yet. A yes is for **four slices a
picture**: `zy_video_can` does not know how many a sender will send, so an
app whose sender gives one asks it for fewer pictures a second.

## Low delay or not

| | `ZY_VIDEO_LOW_DELAY` | Without it |
|---|---|---|
| For | A game or a screen that comes over the network | A file |
| A picture comes out | As soon as its unit is in | A few units later: the decoder works on several pictures at once |
| `zy_video_take` gives | The newest, and skips the ones before it | Every picture, in the order it is shown |
| The CPU's cores share | The slices of one picture | Several pictures |

For low delay ask the sender for **four slices a picture** and **no B
pictures**. A picture in one slice is decoded by one core, and a stream
with B pictures cannot be decoded without holding some back.

## A unit

A unit is everything of one picture, each part behind its start code
(`00 00 01`), as a stream sends it. An MP4 or MKV file keeps lengths in
place of start codes: write the start codes first. The parameter sets go
in front of a key picture, in its unit or in one before it.

`zy_video_put` says false when the unit cannot be decoded, and from then on
until a key picture comes. With a sender, ask for one then.

**A unit that lost a packet is not worth putting.** Leave it out: with low
delay, the next unit says false, and you ask for a key picture. Damage
inside a unit is not always found, and shows in the picture.

**With a file, damage can hold the picture still** until the next key
picture. The video goes on from there.

## Threads

`zy_video_put` decodes, and returns when it is done. A small picture is
decoded in a part of a frame, on the app's own thread. For a larger one, or
for a stream from the network, give `zy_video_put` a thread of its own: the
one that receives the units. It may be any one thread. Everything else,
`zy_video_take` too, is for the thread that called `zy_open`.

| At the same time | |
|---|---|
| `zy_video_put` on your thread, `zy_video_take` on the app's | Yes. A frame never waits for the decoding. |
| Two videos, each with a thread that puts | Yes, and one may be opened or closed while the other decodes. |
| Two `zy_video_put` to one video | No. |
| `zy_video_close` while a put to it runs, or may still come | No. End your thread, wait for its end, then close. |

Close the video before `zy_close`.

```c
SDL_AtomicSet(&stop, 1);          // your thread looks at it between two units
SDL_WaitThread(receiver, NULL);   // no put runs now, and none comes
zy_video_close(v);
```

A thread that waits for the network has to wake up to see `stop`: give its
wait a time, or shut the socket down first.

## What to keep in mind

- What `zy_video_take` returns is the library's, and good until the next
  call that gives a picture. Keep the pointer and draw it again in a frame
  with nothing new.
- MENU stops the whole app while the system's menu is open, every thread at
  the same moment, also inside a `zy_video_put`. That call goes on when the
  app does, and nothing has to be closed. A sender does not wait: its
  connection may be gone. Connect again at `ZY_EV_RESUME`, and begin with a
  key picture.
- Two videos can be open at once.
- `zy_video_error` says why a call said no, in one sentence for a log.
- A larger picture than the size given to `zy_video_open` is refused.
- There is no sound here. An app decodes its own, and plays it through SDL.
