# Core pack support

Beehive packs (`.hive`, https://github.com/moroboshi69/beehive) add a core
to five shelves the same way, each after the stock default, which stays the
default: **snes9x_beehive** on the SNES, **genesis_plus_gx_beehive** on the
Genesis and the Sega CD (which has no stock Genesis Plus GX beside it: the
fork is that core and plays the same discs),
**mednafen_supergrafx_beehive** on the TurboGrafx-16 and
**yabasanshiro_beehive** on the Saturn (contributed by Sean B. Moore, the
forks' author). Each is a fork of the stock core with one thing added,
reading a pack: one file holding an MSU-1 game's ROM, data file and tracks,
an MSU-MD game's ROM and CD audio, or a Sega CD, PC Engine CD or Saturn
disc, its data compressed with seekable zstd and its audio as Ogg Vorbis or
FLAC. Every other game plays as on the stock core; YabaSanshiro Beehive
also changes discs from an .m3u (MENU > Disc), with libretro/yabause
master's disk control code, which the stock core at its pin has not. Built
from a pinned commit of each fork, two builds the same bytes: the first
three in the small cores' image by mk/build-small-cores.sh, and
YabaSanshiro Beehive by mk/build-yabasanshiro-beehive.sh (which --missing
runs too) as mk/build-yabasanshiro.sh builds the stock one, for OpenGL ES 3 with
ZyperOS's same four patches (both claim yabasanshiro- in mk/core-stamp.sh).
Each fork's own tests check its pack reader. A pack starts on the fork by
itself, whichever core the shelf is set to: the stock cores' `takes` lines
leave `.hive` out. A zip whose game has a kind the shelf does not list, a
`.rom` or a `.swc`, stays on the chosen core. The Genesis gains PicoDrive on its Core row too. A resume point is
one core's own: "Snes9x Beehive", "Genesis Plus GX Beehive", "Beetle
SuperGrafx Beehive" and "YabaSanshiro Beehive", apart from the stock cores' names
(src/corestate.c). Their options are the stock cores' own, so Genesis Plus
GX's automatic frameskip reaches its fork too, and the Saturn's rotating
backgrounds stay on the CPU on both (src/coreopts.c). A Sega CD disc's
save is one file on both cores, `Saves/<game>.srm`, so a `.hive` goes on from
its `.chd`'s save and back: Genesis Plus GX kept the unit's 8 KB in files of
its own, one for all the discs of a region, and
mk/patches/genesis_plus_gx_beehive-disc-save.patch gives it to Diatom as
PicoDrive does, and keeps it when an option starts the console again in the
middle of a game. A disc on
Genesis Plus GX Beehive has no backup RAM cartridge, as on PicoDrive: the
core's own default is one of 512 KB shared by every game, whose saves would
be in no game's own file. Its Disabled left RAM in the slot that nothing
saved, so mk/patches/genesis_plus_gx_beehive-no-cart.patch empties it.
mk/genesis_plus_gx_beehive-check.sh holds both on every build, the save by
running it in turn on PicoDrive and on the fork. `beehive`, the
packer, is on the card as ZyperOS/beehive, static, from mk/build-beehive.sh,
which mk/build-small-cores.sh --missing runs; it is used over SSH
(docs/guide.md, "Beehive packs"). It is patched
(mk/patches/beehive-own-file.patch): a pack over one of its own game's files,
by whatever path or link, is refused, where it took the game's place, and a
pack is synced to the card before it takes its name. mk/beehive-check.sh
holds that on every build of it. What is linked into it goes with it, each
part's license and copyright in Licenses/beehive-notices.txt
(mk/beehive-licenses.sh).

## PC Engine

The PC Engine shelf has three cores the same way (Ratbagz and moroboshi69 on
the Discord asked for the SuperGrafx): **mednafen_pce_fast**, Beetle PCE
Fast, the default it always was, **mednafen_supergrafx**, Beetle SuperGrafx
(libretro/beetle-supergrafx-libretro at 9c11dcd, the commit ROCKNIX pins),
Mednafen's same pce_fast module with the SuperGrafx's second video chip,
which Beetle PCE Fast left out, or **mednafen_supergrafx_beehive**, Beetle
SuperGrafx with the PC Engine CD's Beehive packs added
(moroboshi69/beetle-supergrafx-beehive, on the same commit). Both built in
the same image by the same script, the stock one not patched and the fork
with two patches of its own in mk/patches: mednafen_supergrafx_beehive-last-track
(a sector after the last track's end is that track's gap) and -second-game (the
second game in one run of the core, which crashed). Beetle PCE Fast's `takes`
line leaves out `.sgx` and `.hive`, and Beetle SuperGrafx's `.hive`, so a
SuperGrafx game, zipped or not, starts on Beetle SuperGrafx and a pack on
the fork, whichever stock core the shelf is set to; Beetle SuperGrafx plays
the HuCards and the CDs too, for a player who sets the shelf to it. A
resume point is one core's own: "Beetle PCE Fast", "Beetle SuperGrafx" or
"Beetle SuperGrafx Beehive" (src/corestate.c). The pad, the turbo and the
System Card (syscard3.pce) are the same on all three.

## Firmware checks

A Beehive pack (`.hive`) is a disc, but not one
the launcher knows as one (src/library.c). When its core refuses it, its
shelf's disc BIOS is judged as a disc's is, at the first refusal, since no pack
has the console's BIOS in it.
