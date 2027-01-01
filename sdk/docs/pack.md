# The pack and the manifest

An app is one file, `<id>-<build>.zyper`: a squashfs image compressed with
xz. The handheld mounts it read only and never unpacks it, so the app
cannot change its own files, and it installs at once. `zyper pack` makes
it from the app's folder. [docs/apps.md](../../docs/apps.md) ("The pack")
is the contract; this page is the same thing from where a maker sits.

## From your folder to the pack

| In your folder | In the pack | |
|---|---|---|
| `zyper.manifest` | `zyper.manifest` | What the app is. Below. |
| `icon.png` | `icon.png` | The shelf's icon. [The icon rule](rules.md#the-icon). |
| `LICENSE` | `LICENSE` | The text of the license the manifest names. |
| `main.c`, `src/*.c` | `bin/aarch64/<program>` | Built by `zyper build --device`. The source itself does not go in. |
| | `lib/aarch64/libzyper.so.1` | The SDK's library, until every ZyperOS image has it. |
| `data/` | `data/` | Files the app reads: `zy_dir(app, ZY_DIR_APP)` and `/data/...` under it. Read only. Files and folders alone: a link is refused. |
| `shots/1.png` to `5.png` | `shots/` | Pictures of the app for the store, 640 x 480 or 1024 x 768. |
| `i18n/` | `i18n/` | The app's own words, one file a language. |
| `licenses/` | `licenses/` | One file for each part the app carries that has a license of its own. |
| `about.txt`, `news.txt` | the same | The store's longer text, and what is new in this version. 16 KB each at most. One text each, in one language: no other file is read. |

Nothing else of the folder goes in: not `build/`, not `README.md`, not a
`.git`. A pack is 100 MB at most.

What the app writes never goes in the pack. Its saves are in its own
folder (`zy_save`, `zy_dir(app, ZY_DIR_DATA)`), which is
`Apps/<id>/data/` on the card and `build/data/` under `zyper run`.

`zyper pack --no-build` packs what is in `build/device` as it is, for a build made another way: in a container of your own, or on another computer.

## A C library in your app

An app links the handheld's C library, SDL2 and SDL2_ttf, and does not
carry them. A library that the handhelds do not have, one that opens a ZIP
or reads XML, the app carries as source: a folder in `parts/`, a file beside
it that says how it is compiled, and its license in `licenses/`.
[A library of your own](libraries.md) has each step.

## Large files

A pack is 100 MB at most. The catalog's build has no network and takes no
submodule. So a large file, a set of typefaces or a bank of sounds, is
committed to the app's repository, where it stays in the history for good.

A file that is too large for a repository can come from its own project's
release. The catalog fetches it before the build only when the catalog's own
list names that file. The catalog's
[CONTRIBUTING](https://github.com/tarikbc/ZyperOS-Apps/blob/main/CONTRIBUTING.md)
says how to ask for a line.

## zyper.manifest

Plain text, one key a line, one space, then the value. The first line is
`zyper-pack 1`. No empty line, no tab, no space at a line's end; 255 bytes
a line and 8192 a file at most.

```
zyper-pack 1
id lantern-run
name Lantern Run
by Ana
kind games
what Cave runner
line Run through a cave by the light you carry.
version 1.2.0
build 7
api 1
runtime native
exec bin/aarch64/lantern-run
license MIT
source https://git.example.org/ana/lantern-run
asks rumble When the lantern goes out
control a Jump
control dpad Walk
```

Every manifest has these, each once:

| Key | Write |
|---|---|
| `id` | The app's name for machines: lower case letters, digits and dashes, 3 to 32, the first a letter. It never changes: it is the app's folder on the card and its name in the catalog. |
| `name` | As the shelf shows it, 24 characters at most. |
| `by` | Who made it, 32 characters at most. |
| `kind` | `games`, `apps` or `tools`: its tab in the store. |
| `what` | Two or three words for what it is, 24 characters at most. |
| `line` | One sentence for the store's list, 60 characters at most. |
| `version` | For people: any word of 16 characters at most. |
| `build` | A whole number, higher with every version you publish. The handheld compares builds, never versions. It is in the pack's file name. |
| `api` | The lowest [API level](what-an-app-is.md#api-levels) the app needs. Pass the same number to `zy_open`. |
| `runtime` | `native`. (A shared runtime's name, for a Godot game: **planned**.) |
| `exec` | The program inside the pack: `bin/aarch64/` and a name. `zyper build --device` builds exactly this file. |
| `license` | The license's SPDX name, an open one (`MIT`, `GPL-3.0-or-later`, `Apache-2.0`). The names `zyper check` takes are in [`sdk/licenses.txt`](../licenses.txt). |
| `source` | The public repository it is built from, an `https://` address. |

And these when the app needs them:

| Key | Write |
|---|---|
| `asks` | One line for each thing the app asks the player for: `rumble`, `lights`, `internet` or `card`, then your reason in 60 characters at most, which the handheld shows. The app then asks `zy_allowed(app, "rumble")`. The library has no calls for the LEDs (`lights`) yet: **planned**. [Use the internet](internet.md) has the way for `internet`. `card` is the whole card, as a file manager needs it: `zy_dir(app, ZY_DIR_CARD)` is then the card's top, with the system's own folders empty and the folders the system runs programs from read only. It is the strongest thing an app can ask for, and in the catalog it is always a maintainer's decision. Ask for it only when one `folder` and the folder picker (`zy_pick_folder`) will not do. |
| `folder` | One folder at the top of the card that is the player's and that the app uses (`folder Books`): Title Case words, 32 characters at most, and none of the card's own (Roms, Saves, Music and the like). |
| `memory` | The most memory the app means to use, in MB, 1 to 4096. With no line, the store's start check holds the app to 256 MB. Give your own caches a most: what the app keeps counts. |
| `control` | A button and what it does, 24 characters at most, for the in-game menu's list: `a b x y l1 r1 l2 r2 l3 r3 start select up down left right dpad lstick rstick`. A line a button. |
| `needs` | What the app cannot work without, a line each: `stick`, a stick of either side, or `video`, a handheld that was measured to play video for an app. The store hides the app on a handheld that lacks it. |

A key the reader does not know is refused by `zyper check`, with its line:
on a handheld it would be read past in silence, and a misspelled `asks`
would be a permission the app never gets.

The file's last line ends with a new line. `build` is 1 to 999999999, `version` is 1 to 16 printable characters with no space, `source` is 200 bytes at the most, and `needs` has 8 lines at the most.

## A new version

Raise `build` (and `version`, for people), then `zyper pack`. The same
source always makes the same pack, byte for byte, so the SHA-256
`zyper pack` prints is the one anyone else gets from your source.
