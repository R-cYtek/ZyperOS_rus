# Art and sound

ZyperOS is drawn in pixel art, and your app's icon is on the shelf beside the system's own. This page has the icon's rule and how to draw an icon that reads at a glance, how an app shows the system's art and plays the system's sounds with no copy of either in its pack, and what goes with art and sound that you bring.

## Your icon

Pixel art on a flat plate. ZyperOS rounds the corners itself on the shelf. `zyper check` holds the file to the rule, but for the words: a person checks those.

| | |
|---|---|
| The file | A square PNG, 1024 pixels a side and 256 KB at the most. |
| The grid | 16, 24, 32, 48 or 64 cells a side, at a whole number of pixels a cell. Every cell is one color. |
| The colors | 32 at the most. |
| The plate | The four corners are one color: the plate that the drawing is on. |
| Words | None. The shelf writes the app's name under the icon. |

![Hello Buttons with its own icon in the middle of the screen: a d-pad and two buttons in pixel art on a dark plate](../examples/hello-buttons/shots/1.png "Hello Buttons draws its own icon: a 16 grid, five colors, a dark plate")

What makes an icon read on a small screen:

- **One thing.** The fewest cells that say what the app is: a book, a folder, a lantern.
- **A small grid.** 16 or 24 cells are enough for most icons. A 64 grid is for an icon that needs it.
- **Flat color, a lit edge, a shaded foot.** The thing's own color flat, a lighter cell where light falls, a darker cell at its foot. No dither and no gradient.
- **A plate that is not the screen's color.** The shelf's ground is light in one theme and dark in the other, and the plate must stand on both.
- **No letters and no maker's sign.**

The template's `make-icon.py` draws an icon from rows of letters in a script, with Python alone: a letter a cell, and a color a letter. Change its rows and run it.

```sh title="Terminal"
python3 make-icon.py
zyper check
```

One line of what `zyper check` prints is the icon's:

```text title="It prints"
icon.png: OK (256 x 256, a 16 grid at 16 pixels a cell, 4 colors)
```

Any PNG that a pixel art program writes is read too. Export it at a whole number of pixels a cell, with no smoothing.

## Your pictures for the store

One to five, `shots/1.png` up to `shots/5.png` with none left out, each 640 x 480 or 1024 x 768, taken from the app itself. `zyper run --shot` writes a frame as a BMP, and the store takes PNG: [What the catalog checks](rules.md#the-pictures) has both steps. Choose the screens that a player will be on most of the time.

## The system's art, through the SDK

ZyperOS draws each system and each folder of the card as a small pixel picture: a Game Boy for its games, a cartridge on `Roms`. An app whose lists wear them, such as a file manager's row for `Roms/Game Boy`, draws them through the library.

| | |
|---|---|
| `zy_card_art` | The key of the design that a folder of a card wears: `GB` for `Roms/Game Boy`, `ROMS`, `BIOS`, `MUSIC`. It is for an app with the `card` permission, and it gives NULL to an app without it and for a folder that wears no design. |
| `zy_image_open_art` | A design by its key, as a picture, opened from the system's own files. The key `FOLDER` is the system's plain folder. |

- **Your pack has no copy of it.** The art is ZyperOS's own, under the ZyperOS repository's license and NOTICE, and not under the SDK's MIT license. An app that draws it through these calls needs no notice for it.
- **Draw it sharp.** It is 128 pixels square. Draw it with `ZY_IMAGE_NEAREST`, square, at a size whose pixels are a whole number of times 128, or a half, a quarter or an eighth of it. Then each of its pixels is as large as the next.
- **It is the same picture in both themes.**

## Art that you bring

An app's own pictures are files of its pack: a PNG, a JPEG or a BMP in `data/`, opened with `zy_image_open_file` and drawn smooth or with sharp pixels.

- **Draw pixel art at whole multiples**, with `ZY_IMAGE_NEAREST`. A sprite scaled by 2.5 has pixels of two sizes.
- **Open a large picture no larger than you show it.** Say the most pixels a side when you open it (`most_side_px`), and the library makes the picture smaller as it opens it. A photo of 12 megapixels is then kept as a thumbnail's memory. No picture over 8192 pixels a side or over 64 megapixels is opened.
- **No frame waits for a picture.** Start it with `zy_image_start`, and take it with `zy_image_take` when its event `ZY_EV_IMAGE` comes. [Pictures and typefaces with no slow frame](slow-frames.md) has the whole of it.
- **What is not yours has its license in the pack.** One file in `licenses/` for each part that the app has under a license of its own: a typeface, a sprite set, a song.

## The system's sounds

ZyperOS answers every press with a short sound, in the voice that the player chose in MENU > UI Sounds, and with no sound where the player turned them off. An app that moves a cursor of its own sounds as the system does with `zy_sound`, and has no sound file for it.

| Sound | Play it for |
|---|---|
| `ZY_SOUND_MOVE` | A step that moved: the cursor, a value. |
| `ZY_SOUND_ACCEPT` | **A**: a choice taken, a menu that opens. |
| `ZY_SOUND_BACK` | **B**: out of a screen, a letter deleted. |
| `ZY_SOUND_DENY` | A press that does nothing here. |
| `ZY_SOUND_EDGE` | A step that cannot go on: the end of a list. |
| `ZY_SOUND_REWARD` | Something good: a thing finished, a favorite. |

One sound a press, and none for what moves by itself. The keyboard and the Details menu play their own. On a computer `zy_sound` plays nothing, so you hear these sounds on a handheld.

## Your own sound

A game's music and effects play through SDL's audio on its default device. They go through the player's equalizer and volume boost, as a port's sound does, and the short sounds of `zy_sound` are mixed over them. The volume of the sound card stays the system's: an app cannot set a control of its mixer, and the volume keys are the system's. Play through the default device. An app that opens the card's playback node itself plays past the player's equalizer. There is no microphone in the box.

Music and sounds in the pack are files as any other, with their license in `licenses/` where it is not yours.

**Planned**, in a later piece of API level 1: a call of the library's own for an app's sound. Until then SDL's audio is the way, and an app written for it keeps working.

## The motor

A buzz is part of how a handheld feels. An app that asks for `rumble` runs the motor with `zy_rumble`, for 5 seconds a call at the most. The player's own level is over the app's, and with Rumble Off nothing runs.

- **Call it when the shake changes**, not every frame. The system takes 20 wishes a second at the most, and the last one counts.
- **It is for what happens**, never a background. After 10 seconds in a row the motor runs half of the time.
- **Ask first.** `zy_rumble` gives false where the app is not allowed or the handheld has no motor. `zy_has(app, ZY_HAS_RUMBLE)` says if there is one.
