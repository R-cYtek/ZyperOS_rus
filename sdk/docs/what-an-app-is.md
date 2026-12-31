# What an app is

An app is a program or a game made for ZyperOS itself. A player finds it in the store on the handheld, installs it with the buttons, and starts it from the Apps shelf. This page says what an app is made of and what the system does for it. Apps come with ZyperOS 1.1.3.

## In short

| | |
|---|---|
| One file | An app is one `.zyper` file, the pack. The handheld mounts it and never unpacks it, so an app cannot change its own files. |
| Written in C | Against one header, `zyper/zyper.h`, and one library, beside the SDL2 that every ZyperOS has. |
| In a box | An app reads and writes its own folder, and what the player allowed. It sees nothing else of the card. Of the system it reads what it cannot change: the system's libraries and `/sys`. |
| Open source | Each app is built from its public source by the catalog, not by its maker. |
| One catalog | Apps are published in one official catalog. There is no money in it. |

## What the system gives an app

An app does not start from an empty screen. The library draws and sounds as the system does, so an app looks like a part of ZyperOS with little work.

- **The screen**, in units: 768 high on every handheld, and 1024, 1365 or 768 wide by the screen's shape. One layout in units fits a 4:3, a 16:9 and a square screen (`zy_screen_of`).
- **The buttons**, by what they are and never by a key code (`zy_poll`, `zy_button`), and each button drawn as the handheld prints it (`zy_glyph`).
- **The player's theme and language** (`zy_theme_of`, `zy_lang`, `zy_tr`), the system's typeface (`zy_text`) and the key legend at the foot of a screen (`zy_legend`).
- **The system's own parts**: the question with two answers (`zy_ask`), the Details menu (`zy_details`), the keyboard (`zy_type`), the status bar (`zy_statusbar`), the short sounds (`zy_sound`).
- **A folder of its own** for saves, written whole or not at all (`zy_save`, `zy_load`).
- **The motor**, for an app that asks for it (`zy_rumble`).

[The reference](../include/zyper/zyper.h) has every function. [Your first app](start.md) uses a dozen of them.

## An app never asks which handheld it is on

There is no name to test. An app asks for the shape of the screen and for what the handheld has (`zy_has`): a second stick, a motor. So the same pack runs on every handheld that starts apps, and on one that does not exist yet.

A handheld starts apps from the ZyperOS release that has been tested with a first app on it. The GKD Pixel 2, the R36S family (the R36S, the R36S Plus, the R36H, the RGB20S and the R46H) and the BatleXP G350 have all that an app needs, and that test is what is left for them. Until then their Apps page says "Apps are not ready on this handheld yet." The TrimUI handhelds and the Anbernic RG35XX SP do not have all of it yet.

`zyper run --as` shows your app as each handheld on your computer.

## What an app is not

- **Not a port.** The Ports shelf and PortMaster stay as they are. A port is a game made for Linux, with its own files and its own rules. An app is made for ZyperOS.
- **Not an emulator.** Games of other systems run in cores, which Diatom loads.
- **Not a part of the system.** An app cannot change a setting of the handheld, read another app's files, or run when the player has left it. [The box and permissions](box.md) says what an app can reach.

## API levels

The SDK has a level, one whole number. A level only adds: a function keeps its meaning for ever. An app says the lowest level it needs, in its manifest (`api`) and when it opens (`zy_open`). A handheld runs every app at or under its own level, and the store hides the rest.

Level 1 is the first, in ZyperOS 1.1.3.

## The path of an app

1. [Your first app](start.md): make one and run it on your computer.
2. [On a handheld](handheld.md): put it on your own handheld over a cable.
3. [The pack and the manifest](pack.md): what the file holds.
4. [Send it to the store](store.md): one pull request to the catalog.
