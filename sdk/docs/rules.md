# What the catalog checks

The [catalog](https://github.com/tarikbc/ZyperOS-Apps) builds apps from source. Outside submissions remain closed. [Prepare for the store](store.md) describes the review process.

You can check most rules now with `zyper check --strict`. The catalog also checks the build and the finished pack. Passing these checks does not approve a release.

| Rule | `zyper check` |
|---|---|
| [The manifest](#the-manifest) | refuses |
| [The files a pack must have](#the-files) | refuses |
| [Files and folders alone](#files-and-folders-alone) | refuses, before it opens anything |
| [The icon](#the-icon) | refuses |
| [The pictures](#the-pictures) | refuses a wrong one; warns when there is none |
| [The system's art](#the-systems-art) | nothing to check: it is drawn through the library, and a pack carries none |
| [The license](#the-license) | refuses; warns about the template's placeholder |
| [The size](#the-size) | refuses a pack over it, before it reads it; warns for a folder over it |
| [Paths](#paths) | warns, with the file and the line |
| [The program](#the-program) | refuses |
| [What only the robot can do](#what-only-the-robot-can-do) | the catalog's own tools: below |

A warning does not stop `zyper pack` or `zyper push`. `zyper check
--strict` refuses each one, as the catalog does.

## The manifest

Read by the handheld's own reader, so what passes here is what a handheld
takes: every key known, each value inside its rule, each needed key there
once. [The manifest](pack.md#zypermanifest) has the keys. The reason
names the line: `zyper.manifest line 14: "ask" is no key of a manifest, and a handheld reads past it: check its spelling`.

Its `api` is at most the SDK's level. Its `by` and `source` are yours, not
the template's (a warning until they are).

## The files

`zyper.manifest`, `icon.png` and `LICENSE`. In a pack, the program the
manifest's `exec` names. `about.txt` and `news.txt`, when they are there,
are 16 KB each at most: the handheld leaves a longer one out.

## Files and folders alone

A pack holds files and folders and nothing else: no link, no device, no
fifo, no socket. For a folder, `zyper check` looks at every entry of what
goes into the pack before it opens any of them, and a link among them is
refused, also one to a file of your own. For a pack it reads the pack's
own list, and one that holds such an entry is refused without being laid
out. Copy the file in where a link was.

## The icon

Pixel art on a flat plate. ZyperOS rounds the corners itself.

- A square PNG.
- A whole-number scale of a 16, 24, 32, 48 or 64 grid: the picture is that
  many cells a side, every cell a square of whole pixels in one color. So
  256 pixels a side is a 16 grid at 16 pixels a cell, or a 64 grid at 4;
  100 pixels a side is no grid, and neither is a photograph of any size.
- At most 32 colors.
- Its four corners one color: the plate.
- No words. (Nothing checks this one but a person.)
- At most 1024 pixels a side (the largest grid, 64, at 16 pixels a cell),
  and a file of 256 KB at most: the handheld copies no larger icon out of
  a pack. Pixel art of 32 colors is a few KB.

Any PNG a pixel art program writes is read. One whose pixel data is not
the length its size gives is refused, and no more of it is read than that. The template's
`make-icon.py` draws one from letters in a script, with Python alone.

## The pictures

One to five, `shots/1.png` up to `shots/5.png` with none left out, each
640 x 480 or 1024 x 768, taken from the app itself: `zyper run --shot
one.bmp` (1024 x 768) or with `--as pixel2` (640 x 480) writes a frame as
the app shows it, and a script for the buttons takes one of any screen
(`shot NAME`, [A script for the buttons](script.md)). It is a BMP: save it
as a PNG with any picture program. The SDK's examples do both steps with
Python alone
([`examples/hello-buttons/make-shots.py`](../examples/hello-buttons/make-shots.py),
the same file beside each): copy it beside your app with a `shots.keys`
that drives the app to each picture and says `shot 1` and `shot 2`.
`zyper` writing the PNG itself is **planned**.

## The system's art

An app whose lists are to wear ZyperOS's pixel art (a system's picture
beside its folder, the cartridge on `Roms`) draws it through the library:
`zy_card_art` says which design a folder of a card wears, and
`zy_image_open_art` opens a design by its key from the system's own files.
Such an app carries no copy of the art and needs no notice file for it:
nothing of the art is in its pack. The art is ZyperOS's own, under the
ZyperOS repository's license and NOTICE, and not under the SDK's MIT
license: a pack that carried a copy would carry a part with a license of
its own, to be named in its `licenses/` ([The pack](pack.md)), and a second
copy of pictures the system already has. Draw them through the library
instead.

It is pixel art, 128 pixels square: draw it with `ZY_IMAGE_NEAREST`, at a
size whose pixels are a whole number of times 128, or a half, a quarter or
an eighth of it, so each of its pixels is as large as the next.

## The license

The app is open source. `license` in the manifest is an SPDX name on the
SDK's list of open licenses ([`sdk/licenses.txt`](../licenses.txt)), and
`LICENSE` is its text, with your name in it. A license that is open and
not on the list is added to the list by a pull request.

## The size

A pack is 100 MB at most (100 000 000 bytes). For a folder, `zyper check`
adds up what would go in before it is compressed and warns over that; the
pack's own size is `zyper pack`'s last line. A pack file over it is
refused by its size alone, with nothing of it read. And a pack whose files
are more than 1 GB together once laid out is refused by its own list: that
is `zyper`'s limit for looking inside one, ten times a pack's own.

## Paths

An app reads and writes only the folders the SDK names (`zy_dir`): its
pack, its own folder, its cache, its card folder, the folders a player
picked for it, and with the whole card a second card. On a handheld it runs in
a box where nothing else of the card or the system is there to open.

`zyper check` looks in every `.c`, `.h`, `.cc`, `.cpp` and `.hpp` file of
the folder for a string that starts with `/mnt/`, `/sys/`, `/proc/` or
`/dev/`, and says the file and the line (not in `parts/`, whose text is its
makers', and not in `build/`):

```
warning: src/save.c:41: it names "/mnt/SDCARD/Saves": an app reads and writes only the folders zy_dir gives
```

It is a search, not a proof, so it is a warning: a line of help text can
trip it. `--strict` refuses it.

## The program

For what `zyper build --device` made, and for a pack:

- Every file under `bin/`, and every program and library under `lib/`, is
  an aarch64 ELF.
- No file has the setuid or the setgid bit. In a pack the bit is read
  from the pack's own list, since a pack laid out by anyone but root has
  lost it.
- A program looks for its libraries inside the pack only: each entry of
  its RUNPATH (or RPATH) starts at `$ORIGIN` and stays inside the pack.
  `zyper build --device` sets `$ORIGIN/../../lib/aarch64`.
- What a program or a library needs of the system is what its API level
  promises, and nothing else: each library it names as needed is in the
  level's list (`sdk/abi/needed-1.txt`: the C library, SDL2, SDL2_ttf,
  libzyper, libzyvideo for video, and libcurl for HTTP and HTTPS), or is a file the pack carries
  in `lib/aarch64/`. The TLS library is not in the list: an app that
  speaks TLS by itself carries its own ([as source](libraries.md)), and gives it `zy_ca_file`'s file. A library
  that only some image happens to have would start on one handheld and not
  on the next, or stop with the next system. The line names the library.
- `source` names the repository the app is built from. An example copied
  out of the SDK still names the SDK's own: `zyper check` warns about it,
  and the catalog refuses an app whose source is not its own repository.
- The same holds for a library a program opens while it runs (`dlopen`,
  or a library that opens another by itself): it opens only what the pack
  carries or its API level promises. No check can read that from the
  file, so it is the maker's to keep. `zyper check` warns about a program
  that names `dlopen`, and does not refuse it.

## What only the robot can do

Not in `zyper check`: the catalog's own tools do these, on every push to a
pull request. Each is a script of the catalog's repository that says what
it does with `--help`, and runs on your computer as it runs there.

| | The catalog's tool |
|---|---|
| The entry: its lines, the `id` free or your repository's already, the commit a full hash, nothing else in the pull request. | `tools/entry-check` |
| The source: the tag points at the commit, and the commit can be fetched. | `tools/build-app` |
| The build in the SDK's container, with no network, twice, to the same bytes. (`zyper pack` already makes the same bytes from the same files, and builds anew each time.) A source that brings a `build` folder is refused. | `tools/build-app` |
| A `build` higher than the last one published. | `tools/build-app` |
| No network call without `internet`, no other program started, a `source` that is the repository it was built from. A path outside the SDK's folders, which `zyper check` warns of, is refused. | `tools/lint-app` |
| The start in the release's QEMU image, in the box: a first picture within 20 s, pause and resume answered, quit within 2 s, memory under the manifest's line (256 MB with none). | `tools/start-test` |
| Pictures of it at 4:3, 16:9 and 1:1, for whoever reviews. The store shows your own `shots/`. | `tools/shots` |

Check the report for skipped steps. A skipped start gives no evidence that the app runs on a handheld.
