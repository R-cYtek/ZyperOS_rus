# Test without a handheld

Run your app on your computer with the screen and buttons of a handheld. Test layouts, try different themes and save pictures of each step. Check performance and controls on real hardware.

## Every shape of handheld

Handhelds are different: a 4:3 screen, a 16:9 screen, a square screen, two sticks or none. `--as` runs the app with one handheld's facts: its screen's pixels and shape, its buttons as printed, its sticks.

```sh title="Terminal"
zyper run --as pixel2        # 4:3, 640 x 480
zyper run --as smartpro      # 16:9, 1280 x 720
zyper run --as r36splus      # square, 720 x 720
```

With a name that it does not know, `zyper` lists the names that it does. [Each handheld's facts](handhelds.md) has them all.

![Hello Buttons on a 4:3 screen: the shoulder buttons at the top corners, the d-pad at the left, A B X Y at the right](shots/test-4x3.png "--as pixel2")

![Hello Buttons on a 16:9 screen: the same parts with more room between them, and SELECT and START as a square and a triangle](shots/test-16x9.png "--as smartpro")

![Hello Buttons on a square screen: the same parts nearer together, and SELECT and START as words](shots/test-1x1.png "--as r36splus")

The three pictures are one program. It asks `zy_screen_of` for the canvas, lays out in units, and draws each button with `zy_glyph`. So SELECT is a word on one handheld and a square on another, with no line of code for either.

Try your app as one handheld of each shape before anything else.

## The look that the player set

The theme, the accent and the language are said in the environment, as the system says them on a handheld.

```sh title="Terminal"
ZY_THEME=dark zyper run --as pixel2
ZY_ACCENT=blue ZY_LANG=pt-BR zyper run
```

![Hello Buttons in the dark theme: light text and keys on a ground that is almost black](shots/test-dark.png "ZY_THEME=dark")

![Hello Buttons in Brazilian Portuguese: the title and the legend's words are translated](shots/test-language.png "ZY_LANG=pt-BR: the app's own words, from its i18n folder")

[Events and settings](events.md) lists every name that the library reads.

## With no window

`--headless` runs the app with no window and no sound, for a script or a build machine. The app runs as always and nothing shows. Stop it with Ctrl-C: the app gets that as the system's own word to leave.

`--shot FILE.bmp` writes one frame as a picture, in the handheld's own pixels: 640 x 480 with `--as pixel2`, and 1024 x 768 with no handheld named. `--frame N` says which frame. It is frame 30 unless you say.

```sh title="Terminal"
zyper run --headless --as pixel2 --shot start.bmp
```

A computer has no battery and its clock moves. So the status bar has two stand-ins for a picture: `ZY_BATTERY=82` (or `82+` on a charger) and `ZY_TIME=10:08`.

## A script for the buttons

A script is the buttons. For a quick look, write it in one line.

```sh title="Terminal"
zyper run --headless --press "A, DOWN x3, wait 10, shot list, B"
```

That is a press of **A**, three presses of DOWN, 10 frames more, a picture `list.bmp`, and a press of **B**. The picture goes to the folder that you are in, or to `--shots DIR`. For a button that is held, a step at a frame of your choice, a wait for the app's own work, or a text typed on the keyboard, write a file and give it with `--keys`. Its pictures go beside the file unless `--shots` says where. A script that has no `quit` leaves the app running, so end a script for `--headless` with one. [A script for the buttons](script.md) has every step.

The steps of `--press` are 4 frames apart. A press while the Details menu, a question or the keyboard leaves only ends that motion: the app never gets it. In `--press "X, A, DOWN"` the DOWN is lost. Put `wait 20` after the press that closes one of them.

Two rules keep the same script at the same frames in your app:

- **Time your own motion with `zy_time`**, never with SDL's clock. Under a script it counts frames, 60 to the second.
- **Mark the end of what runs on its own time.** A copy or a download on a thread of the app's takes the time that it takes. Call `zy_mark` where it ends, and let the script wait with `until`.

Run a build with the address sanitizer on Linux. On a Mac, an SDL program built with it can stop at a dialog, and a run with no window then hangs.

## The stand-in card

Under `zyper run`, the app's folders are in its build folder.

| | |
|---|---|
| The pack | The app's folder itself. The app reads its `data/` files there, as it will in its pack. |
| `build/data`, `build/cache` | Its own folder, for saves and settings, and its cache. Delete `build/data` to start as a new install. |
| `build/card` | For an app that asks for the whole card: a stand-in for it. |
| `build/card2` | The stand-in's second card, with `--card2 in` or `--card2 out`. |

The app is allowed everything that its manifest asks for. The stand-in card keeps the same names for the system as a handheld's card does, and holds the same rules while the app is open: its top, `Bios`, `Emulators`, a games root's own top, its `Ports`, the folders of the systems whose games are programs, and `Saves/openbor` have no write bit, and ZyperOS's own folders are there, empty. So a write that the box refuses fails on your computer too. What the app asks the system to change at the card's top and in `Bios` is done there, by the same rules.

The second card is for an app that asks for the whole card: without `asks card` in the manifest, `zyper run` refuses `--card2`. A script's `card2 in` and `card2 out` move the second card while the app runs, and the app gets `ZY_EV_CARD` each time.

```keys title="cards.keys"
30 shot both
+5 card2 out
+10 shot one
+5 quit
```

```sh title="Terminal"
zyper run --headless --card2 in --keys cards.keys
```

The card folder of an app, `folder` in the manifest, is not made for you: with nothing set, `zy_dir(app, ZY_DIR_CARD)` is NULL under `zyper run`. Give it one yourself. `ZY_MEDIA_DIR` names a folder that stands for the card, and the app's folder is the one of the manifest's name in it, where that folder is there:

```sh title="Terminal"
mkdir -p media/Books
ZY_MEDIA_DIR=$PWD/media zyper run
```

That is for a manifest with `folder Books`. `zyper` making the folder itself is **planned**.

The app's end gives the write bits back. An app that was killed leaves them as they were until its next start: `chmod -R u+w build/card` gives them back.

## What only a handheld shows

How the buttons feel, how fast a frame is on the real chip, the sticks, the motor, and sound through the handheld's speaker. No key and no step of a script moves a stick. The system's sounds are silent under `zyper run`, unless `ZY_SOUNDS` names a folder of them and `ZY_SOUND_LEVEL` says how loud. For those, put the app on a handheld: [On a handheld](handheld.md).
