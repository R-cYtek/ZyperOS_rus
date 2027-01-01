# The commands

`zyper` is one shell script, `sdk/bin/zyper`. Each command prints short
lines, and on a failure one line that starts `zyper:` with the reason, and
returns a number that is not 0 (2 for a command written wrong).

DIR is the app's folder, the one you are in unless you name another.
Everything `zyper` makes goes into `DIR/build`.

| Command | |
|---|---|
| [`zyper new NAME [DIR]`](#new) | A new app from the template. |
| [`zyper build [--device] [DIR]`](#build) | Build it, for this computer or for the handhelds. |
| [`zyper run [--as HANDHELD] [--headless] [--shot FILE.bmp] [--keys FILE] [--card2 in\|out] [DIR]`](#run) | Build it and run it here, as a handheld, by hand or by a script. |
| [`zyper check [--strict] [DIR\|PACK]`](#check) | What the catalog checks. |
| [`zyper pack [--no-build] [DIR]`](#pack) | `<id>-<build>.zyper`. |
| [`zyper push [--host ADDR] [DIR\|PACK]`](#push) | Onto a handheld in Developer Mode. |
| `zyper version` | The command's version, the SDK's API level and where the SDK is. |
| `zyper help [COMMAND]` | The commands, or one of them whole. |

## new

```sh
zyper new "Lantern Run"            # into ./lantern-run
zyper new "Lantern Run" games/lantern   # into another folder, which is empty or not there
```

NAME is the app's name as the shelf shows it, 24 characters at most. The
id is made from it by the manifest's rule: lower case, every other
character a dash, 3 to 32 long, the first a letter. A name no id can be
made from ("2048") is refused: start with a name that has a letter first,
and change the manifest's `name` line after.

The new folder has `main.c`, `zyper.manifest`, `icon.png` with
`make-icon.py`, a `LICENSE`, a `README.md` and a `.gitignore`. The
manifest's `by` and `source` and the `LICENSE` are placeholders, and
`zyper check` warns about each until it is yours.

## build

```sh
zyper build              # for this computer: build/host/<id>
zyper build --device     # for the handhelds: build/device/
```

What is built: every `.c` file in DIR and in `DIR/src`, as C (gnu11) with
`-Wall -Wextra`. Headers are found in DIR, in `DIR/src` and in the SDK.
`ZYPER_CFLAGS` and `ZYPER_LIBS` add to the compiler's line, for a try: they
are read from your shell, nothing in the app's folder carries them to another
computer, and the catalog's build has neither.
An app that includes [`<zyper/video.h>`](video.md) is linked with its library
by itself, and one that includes `<curl/curl.h>` with libcurl; for this computer
the one needs FFmpeg's development files and the other libcurl's.
A library the app carries as source goes in `DIR/parts` with a file that says
how it is compiled ([A library of your own](libraries.md)).
C++ sources are **planned**.

**For this computer** it uses `cc` (or `CC`), SDL2 and SDL2_ttf as
pkg-config finds them, and the SDK's library, which it builds once into
`sdk/build`
(`ZYPER_SDK_BUILD` names another folder, for an SDK you cannot write to).

**For the handhelds** the program is aarch64 Linux, linked to the
handheld's own SDL2 and C library. The build is laid out as the pack is:

```
build/device/bin/aarch64/<program>      the manifest's exec
build/device/lib/aarch64/libzyper.so.1  the SDK's library
```

Until every ZyperOS image carries `libzyper`, the pack carries it, and the
program looks for it in the pack first (`$ORIGIN/../../lib/aarch64`).

It needs a compiler for aarch64 Linux and the handheld's SDL2 and SDL2_ttf.
Say where they are in one of three ways:

| | |
|---|---|
| `ZYPER_CC`, `ZYPER_SYSROOT` | The compiler, and the folder whose `usr/include/SDL2` and `usr/lib` are the handheld's. With no `ZYPER_SYSROOT`, the compiler's own (`-print-sysroot`). |
| `ZYPER_DOCKER` | A Docker image to build in: `zyper` runs itself there, with the SDK at `/zyper/sdk` and the app at `/zyper/app`. `ZYPER_CC` and `ZYPER_SYSROOT` are passed in, and `ZYPER_DOCKER_ARGS` goes to `docker run` (a volume with the compiler). |
| Neither | `aarch64-linux-gnu-gcc` if it is installed, with the SDL2 and SDL2_ttf it finds. |

The compiler and the libraries ZyperOS's own images are built with are one
file plastron writes, `zyperos-sdk-toolchain-<version>-linux-<cpu>.tar.xz`
(`make -C plastron sdk-toolchain`): unpack it, run the `relocate-sdk.sh` in
it once, and give `ZYPER_CC` its `bin/aarch64-buildroot-linux-gnu-gcc`,
`ZYPER_SYSROOT` its `aarch64-buildroot-linux-gnu/sysroot`, and
`ZYPER_MKSQUASHFS` and `ZYPER_UNSQUASHFS` its `bin/mksquashfs` and
`bin/unsquashfs`. Its README has the lines, and
[On a handheld](handheld.md#the-compiler-one-time) shows the setup.
The archive of a release requires a 64-bit ARM Linux build computer.

On a Mac with Apple silicon it runs in Docker:
[the steps](handheld.md#on-a-mac-with-apple-silicon).

Where that file does not run, there are two ways.
One is any aarch64 Linux
toolchain whose C library is no newer than the handhelds', with SDL2 and
SDL2_ttf for it. The other is for a computer where ZyperOS itself is built
from its source ([docs/building.md](../../docs/building.md)), a Mac or
Linux: the image and the volume of that build (plastron's
`plastron-builder` and `plastron-work`) have the compiler and its SDL2.
With the Pixel 2's release build:

```sh
O=/work/release-output-pixel2
ZYPER_DOCKER=plastron-builder \
ZYPER_DOCKER_ARGS="-v plastron-work:/work:ro" \
ZYPER_CC=$O/host/bin/aarch64-buildroot-linux-gnu-gcc \
ZYPER_SYSROOT=$O/host/aarch64-buildroot-linux-gnu/sysroot \
zyper build --device
```

## run

```sh
zyper run                    # a 4:3 window of 1024 x 768 with every button
zyper run --as pixel2        # as one handheld
zyper run --headless         # no window, no sound
zyper run --headless --keys walk.keys --shots shots      # driven by a script
zyper run --headless --press "A, DOWN x3, wait 10, shot list, B"
```

It builds for this computer and runs the program with what the system
gives an app on a handheld:

| | |
|---|---|
| `ZY_FACTS` | With `--as`, that handheld's facts, `sdk/facts/<id>.txt`: its screen's pixels and shape, its buttons as printed, its sticks. A name `zyper` does not know lists the ones it does. |
| `ZY_APP_DIR` | DIR: the app reads its `data/` files there, as it will in its pack. |
| `ZY_DATA_DIR`, `ZY_CACHE_DIR` | `DIR/build/data` and `DIR/build/cache`: its saves and its cache. |
| `ZY_ALLOWED` | Everything the manifest asks for: its `asks` words, and `folder` when it names a card folder. |
| `ZY_FONTS` | The system's typeface, the SDK's own copy (`sdk/build/fonts`, from the repository's `design/fonts`), unless you name a folder. |
| `ZY_ART` | The system's art, the SDK's own copy of its stills (`sdk/build/art`, from the repository's `design/systems/system-icons`), unless you name a folder. Your app carries none of it. |

The app's card folder (`folder` in the manifest) is not made on a computer
yet: with nothing set, `zy_dir(app, ZY_DIR_CARD)` is NULL under `zyper
run`. It is `<ZY_MEDIA_DIR>/<folder>` where you set `ZY_MEDIA_DIR` and
that folder is there. `zyper` making it is **planned**.

`--headless` sets SDL's dummy video and sound drivers and its software
renderer: the app runs as ever and nothing shows. Stop it with Ctrl-C, or a
TERM signal, which the app gets as `ZY_EV_QUIT`.

`--shot FILE.bmp` is a picture of one frame, written by the library as the
app shows it (`ZY_SHOT=FILE.bmp:FRAME`), in the handheld's own pixels:
640 x 480 with `--as pixel2`, 1024 x 768 with no handheld named. `--frame N`
says which frame, 30 unless said; the first is 1. The app goes on after
it, so with `--headless` stop it once `zyper`'s work is done: Ctrl-C or a
TERM, which `zyper` passes on. Then it says `wrote FILE.bmp`, or that the
app left before that frame. An app that draws with an OpenGL context of its
own has no picture. The picture is a BMP; the store's pictures are PNG, so
save it as one with any picture program. `zyper` writing `shots/1.png`
itself is **planned**.

`--keys FILE` gives the app a script for its buttons: a line a step, a
frame's number or `+` and a wait, then a button with `down`, `up` or
`press`, or `shot NAME`, or `quit`, or `pause` and `resume`, or `until
NAME` (it waits until the app has called `zy_mark` with that name), or
`type TEXT` (the open keyboard's field becomes TEXT). The app's time then
counts frames, so the same script draws the same frames on any computer,
and with `--headless` no frame waits for a panel: the run is as fast as
the app is. A line that is no step ends the run before it starts, with the
line's number; an `until` whose mark does not come in its time, or a `type`
with no keyboard open, ends it there, with the line's number and the
status 87. `--shots DIR` is where its shots go, each `NAME.bmp`; unless
said, beside the script. `--press STEPS` is the same from one line: steps
with commas between them, each a button (a press), a button and `xN`,
`wait N`, `shot NAME`, `until NAME`, `pause`, `resume` or `type TEXT`; the
first at frame 20, each next one 4 frames on, and a quit 10 frames after
the last. Its shots go to the folder you are in. With a
script the keyboard is not read. [A script for the buttons](script.md) has
the file whole, and why a handheld takes a script from the system alone.

An app that asks for the whole card (`asks card`) has a stand-in for it in
its build folder, `build/card`, beside `build/data` and `build/cache`: the
same names are kept for the system there as on a handheld, and what the
app asks changed at the card's top and in Bios (`zy_card_top_make`,
`zy_card_bios_put`) is done there. `--card2 in` or `--card2 out` gives the
stand-in a second card, `build/card2`, in its slot or out of it as the app
starts; a script's `card2 in` and `card2 out` move it, and the app gets
`ZY_EV_CARD` each time. While the app runs the stand-in is read only where
a card is: its top, `Bios`, `Emulators`, a games root's own top, its
`Ports`, the folders of the systems whose games are programs (J2ME,
OpenBOR) and `Saves/openbor` have no write bit, and `ZyperOS`, `Apps` and the system's other
own names are there as empty folders, so a write the box would refuse
fails on your computer too (with EACCES where the box says EROFS). The
app's end gives the write bit back; one that was killed leaves the modes
until its next start, and `chmod -R u+w build/card` takes them away.

## check

```sh
zyper check                          # the app in this folder
zyper check build/lantern-run-1.zyper # a pack
zyper check --strict                 # as the catalog: a warning is refused too
```

A line for each thing checked. `refused:` is what the catalog refuses, and
the command fails. `warning:` is what is not ready for the catalog yet (the
template's placeholders, no pictures, a path in the source): it does not
stop a build, a pack or a push, and `--strict` refuses it.
[What the catalog checks](rules.md) has each rule.

It needs Python 3 (the icon and the programs are read with it), and the
manifest's reader, which is the handheld's own: `zyper` builds it from the
repository the SDK is in (`tools/zypack-check.c`), or takes the one
`ZYPER_ZYPACK_CHECK` names.

A pack is read with `unsquashfs`, and it is somebody's file, so it is held
to what can be known of it before any file in it is read. First its size:
over 100 MB it is refused, and `unsquashfs` is not run. Then its own list
of what it holds (`unsquashfs -lln`): a link, a device, a fifo or a socket
in it, a file with the setuid or setgid bit, or files of more than 1 GB
together once laid out, and it is refused without being laid out. Only
then is it laid out, in a scratch folder, and checked as a folder is.

## pack

```sh
zyper pack              # build/<id>-<build>.zyper
zyper pack --no-build   # the same, from the build that is in build/device
```

It builds for the handhelds, checks the app, and makes the pack: one
squashfs image compressed with xz, holding the manifest, the icon,
`LICENSE`, the program and the library, and what is there of `data/`,
`shots/`, `i18n/`, `licenses/`, `about.txt` and `news.txt`. Nothing else of
the folder goes in.

The build is made anew for every pack: `build/device` is removed and built
again from the source, each time. A build folder that is already there says
nothing of what it was built from (a file's time is whatever the one who
put it there gave it), so `zyper pack` never packs one it finds, however
new it looks: a pack holds the program of the source beside it, and the
catalog, which builds your commit and nothing else, gets the same bytes.

`--no-build` packs what is in `build/device` as it is, and says so in its
first lines. It is for a build made another way (in a container of your
own, on another computer). Whether that build is this source's is then
yours to know; with no `build/device` it stops. `zyper push DIR` builds
anew too: to push such a build, pack it with `--no-build` and push the
pack.

The same files make the same bytes, whoever packs them and when: every
file's time is `SOURCE_DATE_EPOCH` (0 unless set), every owner is root, no
extended attribute is kept, and the names are sorted. Its last line has the
pack's size and SHA-256.

It needs `mksquashfs` from squashfs-tools 4.4 or later, and says where it
found it: `brew install squashfs` on a Mac, `sudo apt install
squashfs-tools` on Debian or Ubuntu, or `ZYPER_MKSQUASHFS` for one that is
not on the PATH.

## push

```sh
zyper push                         # pack this app, and put it on the handheld on the cable
zyper push --host 10.42.7.1        # a handheld by its address
zyper push build/lantern-run-1.zyper
zyper push --simulator             # into the Simulator that runs here, and start it there
```

[On a handheld](handheld.md) has the whole way. In short: the handheld is
in Developer Mode and on this computer's USB cable; `zyper` signs in by ssh
as root, copies the pack to the card's `Apps/<id>/app.zyper` (under another
name until it is whole), has the handheld read the manifest and the icon
out of it (`zyapp extract`), writes what the app is allowed
(`Apps/<id>/allowed`), and marks it as from the card (`Apps/<id>/from-card`).
A pack file is held to its size and its own list first, as `zyper check`
holds it, and one that is refused is not pushed.

| | |
|---|---|
| `--host ADDR`, `ZYPER_HOST` | The handheld's address. With neither, the handheld on the USB cable, as the repository's `tools/cable-host` finds it. |
| `ZYPER_KEY` | An ssh key that is not your usual one. |
| `ZYPER_PORT` | A port that is not 22. |
| `--simulator`, `--simulator=NAME` | The ZyperOS Simulator on this computer in place of a handheld (below). |

**With no handheld: the Simulator.** `zyper push --simulator` puts the app
into the Simulator that runs on this computer, the whole system in a
virtual machine (`docs/simulator.md` in the repository: the window on a
Mac, or `tools/qemu-run.sh start` with no window, on a Mac or on Linux).
No cable and no Developer Mode: `zyper` finds the Simulator by itself, at
this computer's own address, with the key the Simulator's tool made. Then
it starts the app there, in its box, as **A** on the Apps shelf starts it,
and shows what the app writes (its `log.txt`) in the terminal until the
app ends. Ctrl-C stops the showing and leaves the app running. With more
than one Simulator running it asks which: `--simulator=NAME`. The
Simulator's system must be one that runs apps; an older image is told
apart before anything is copied.

`zyper push` checks for the pack reader before it copies the file. A release candidate can still limit the packs it starts. See [app support by image](what-an-app-is.md#an-app-never-asks-which-handheld-it-is-on).
