# What an app is

A ZyperOS app runs from the Apps shelf on a compatible handheld. You can develop and test apps on your computer. The store does not yet accept outside submissions.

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

Use `zy_screen_of` for the screen layout. Use `zy_has` for features such as a second stick or a motor.

The system image also determines which packs the launcher can start. These limits apply to **ZyperOS 1.1.3-rc.2**.

| Image | Can I try my own app? |
|---|---|
| R36S and models that use the R36S image | The launcher permits other packs if the system and app checks pass. |
| GKD Pixel 2, BatleXP G350, TrimUI Brick and Brick Pro, Smart Pro and Smart Pro S | The launcher accepts only specific builds of Books, Files and Limit Test. |
| Anbernic RG35XX SP | This image does not support apps. |

A different build of an app with the same name does not qualify. Developer Mode does not change these limits.

`zyper run --as` uses the handheld's screen and input settings on your computer. It cannot confirm launch support on the handheld.

## What an app is not

- **Not a port.** The Ports shelf and PortMaster stay as they are. A port is a game made for Linux, with its own files and its own rules. An app is made for ZyperOS.
- **Not an emulator.** Games of other systems run in cores, which Diatom loads.
- **Not a part of the system.** An app cannot change a setting of the handheld, read another app's files, or run when the player has left it. [The box and permissions](box.md) says what an app can reach.

## API levels

Set `api` in the manifest to the lowest API level that has every function you use. Give `zy_open` the same number. The system must also support the features in `needs`.

The 1.1.3-rc.2 SDK reports level 1. It includes `zy_sheet_draw` and `zy_sheet_row_box`, but the original level 1 library lacks both calls. Use `zy_details` for a compatible Details menu.

API level 2 is the planned minimum for the two sheet calls. Wait for an SDK and a system image that support level 2 before you rely on them.

## The path of an app

1. [Your first app](start.md): make one and run it on your computer.
2. [On a handheld](handheld.md): put it on your own handheld over a cable.
3. [The pack and the manifest](pack.md): what the file holds.
4. [Prepare for the store](store.md) explains the submission process that will apply when reviews open.
