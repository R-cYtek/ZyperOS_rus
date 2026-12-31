# What an app is

A ZyperOS app runs from the Apps shelf on a compatible handheld. You can develop and test apps on your computer.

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

From **ZyperOS 1.1.3-rc.3**, every handheld opens any app, yours too, if the system and app checks pass. In 1.1.3-rc.2, only the R36S image does. The whole system must be that version: with only a newer ZyperOS folder on the card, Files, Books and Limit Test open, and any other app asks for System Update. On the RG35XX SP no app opens before System Update.

| Handheld | Can I try my own app? | Limit Test on a real one | Our other apps seen on a real one |
|---|---|---|---|
| R36S and models that use the R36S image | Yes | Passed on an R36S, 1.1.3-rc.1 | Books and Files |
| TrimUI Brick Pro | Yes | Passed, 1.1.3-rc.2 | Files |
| TrimUI Smart Pro S | Yes | Not run yet | Books and Files |
| BatleXP G350 | Yes | Not run yet | Files |
| GKD Pixel 2 | Yes | Not run yet | Only an early test version |
| TrimUI Brick and Smart Pro | Yes | Not run yet | None yet |
| Anbernic RG35XX SP | Yes | Not run yet | None yet |

Limit Test, Books and Files are our own apps. We have no report yet of an app from another maker on a real handheld. Limit Test starts as many programs as it can, and the system must stop it at 512. Where nobody has run it yet, apps open all the same.

`zyper run --as` uses the handheld's screen and input settings on your computer. It cannot confirm launch support on the handheld.

## What an app is not

- **Not a port.** The Ports shelf and PortMaster stay as they are. A port is a game made for Linux, with its own files and its own rules. An app is made for ZyperOS.
- **Not an emulator.** Games of other systems run in cores, which Diatom loads.
- **Not a part of the system.** An app cannot change a setting of the handheld, read another app's files, or run when the player has left it. [The box and permissions](box.md) says what an app can reach.

## API levels

Set `api` in the manifest to the lowest API level that has every function you use. Give `zy_open` the same number. The system must also support the features in `needs`.

`zyper version` prints the level of your SDK. `zy_sheet_draw` and `zy_sheet_row_box` need API level 2, in the SDK and in the handheld's system. Use `zy_details` for a Details menu that also works on level 1.

## The path of an app

1. [Your first app](start.md): make one and run it on your computer.
2. [On a handheld](handheld.md): put it on your own handheld over a cable.
3. [The pack and the manifest](pack.md): what the file holds.
4. [Prepare for the store](store.md): what the catalog needs, and how an app is reviewed.
