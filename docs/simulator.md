# ZyperOS Simulator

Choose a native profile to test the menus, screen layout and controls.
Each session uses a temporary sample card. Use [desk mode](building.md)
for games and [QEMU](qemu.md) for system tests.

## Building and opening it

Run these commands from the repository root. The native launcher needs
the [desktop build tools](building.md), but no QEMU image.

```sh
simulator/scripts/build-app.sh
open "simulator/build/ZyperOS Simulator.app" --args --device rx6h
```

The default target is the Pixel 2 virtual machine (VM).
Only the VM needs the next two setup commands.

```sh
brew install qemu
tools/qemu-run.sh fetch
open "simulator/build/ZyperOS Simulator.app" --args --device vm
```

It needs QEMU and a QEMU image, as `tools/qemu-run.sh` does: `fetch`
downloads the latest release's (every release from 1.1.0 on has one),
checked against its `SHA256SUMS`, or plastron's `make qemu` builds one
([qemu.md](qemu.md), "Setting it up"). The window starts its VM with it, by
the name `simulator` (`--args --name NAME` for another, `--image DIR` for an image
somewhere else). A VM already running by that name is shown as it is, and
stays running when the window closes; one the window started shuts down with
it. The VM's sound plays on the Mac. It boots the fast way, its kernel on
Apple's hypervisor; the card's U-Boot and its system slots, for System
Update, are `tools/qemu-run.sh start --uboot`, several times slower
([qemu.md](qemu.md), "How it boots").

The images of 1.1.0 to 1.1.2 have a dark launcher in QEMU, and only a game
shows ([qemu.md](qemu.md), "What it covers, and what still needs the
device"). An image that plastron's `make qemu` builds now shows the launcher
too.

## Using it

Choose **Device > Run on** to switch native profiles.
Choose **Device > Run Tutorial** to restart the selected launcher in the tutorial.
Drag a stick to move it. Click a stick that supports L3 or R3 to press it.

**GKD Pixel 2 · QEMU**

- **Buttons.** Click and hold any of them: the d-pad (it rolls between
  directions as the pointer moves), A B X Y, SELECT and START, the shoulder
  keys along the top, the volume rocker on the left side, MENU and POWER on
  the right. The keyboard: arrows, x z s a (A B X Y), q w e r (L1 R1 L2 R2),
  Return (START), Right Shift or Delete (SELECT), Esc or m (MENU), = and -
  (volume), p (power), h (headphones). A key held is a button held. It is
  the one key map of `src/device/keymap.h`, desk mode's too, by the keys'
  places on a US keyboard. The pointer over a button shows its key on a
  small keycap beside it, and holding Option shows every one.
- **Power.** POWER is ZyperOS's power button. When the VM is off (after Turn
  Off, or Auto Off), POWER turns it on again.
- **The panel** (View > Hardware Panel, ⌘I, or the sidebar button under the
  device): the battery level, the charging cable, the headphones; what the
  backlight, the side lights and the motor are doing; the keyboard's keys;
  Power, Shut Down, Save Screenshot.
- **The line under the device**: whether the VM is on, and how many frames a
  second reach the window and which way (`shared memory`, `D-Bus` or `VNC`,
  below); off, what `qemu-run.sh` last said.
- **The Device menu:** Power Button (⇧⌘P), Shut Down, Charging Cable (⇧⌘U),
  Battery levels, Headphones (⇧⌘H), Volume Up and Down (⌘↑, ⌘↓), Save
  Screenshot (⌘S, to the Desktop), Copy Screen (⌃⌘C).
- **Zoom** (View, ⌘1 to ⌘4): at 100% the screen's 640 pixels are the Mac's
  own on a Retina display.

The side lights sit on the right edge under POWER, as on the device: top to
bottom battery4, battery3, battery2, and the bottom light, red (battery0) or
green (battery1). They follow plastron's gauge: all four for a full battery
on the cable, a filling bar while charging, a red flash every five seconds
under 10% on the battery. The backlight dims the screen a little (enough to
see a level change, not so much that a low setting hides the picture) and
blacks it out when ZyperOS turns the panel off. Rumble shakes the device.

<!-- if apps -->
## An app from the SDK

Use the Pixel 2 VM for SDK apps.

An app made with the app SDK (`sdk/`, [docs/apps.md](apps.md)) goes into
the running Simulator with one command, from the app's folder:

```sh
zyper push --simulator
```

It packs the app, installs it on the Simulator's card as on a handheld,
starts it in its box, and shows the app's log in the terminal until the
app ends. It works the same with the window and with a VM started by
`tools/qemu-run.sh start`, on a Mac and on Linux. The Simulator's image
must be one whose system runs apps.
<!-- end -->

## Driving it from a shell

`simulator/simctl` talks to the open window over its control socket
(`~/Library/Caches/zyperos-qemu/NAME/app.sock`), one command and one JSON
answer, for checking ZyperOS and the window itself with no clicks:

```sh
simulator/simctl state                        # target, backend, power and screen
simulator/simctl keys 1                       # show the keyboard shortcuts
simulator/simctl screenshot shot.png          # the screen
simulator/simctl window-shot device.png       # the whole device
```

Use these commands in a native session. Wait for startup after each change.
Stick coordinates range from −1800 to 1800. Zero centers each axis.

```sh
simulator/simctl device rx6h
simulator/simctl wait-frames 10
simulator/simctl tutorial
simulator/simctl wait-frames 10
simulator/simctl tap r3                       # MENU on the RX6H
simulator/simctl stick l 1200 0
simulator/simctl stick l 0 0
```

**GKD Pixel 2 · QEMU**

```sh
simulator/simctl tap start                    # 80 ms; tap a+right 500 for a chord
simulator/simctl press menu; simulator/simctl release menu
simulator/simctl battery 8; simulator/simctl cable 0
simulator/simctl wait-frames 10               # until ten more frames came
simulator/simctl fps                          # frames the window got in the last second
simulator/simctl latency down                 # a tap, and ms to the first frame it changed
simulator/simctl latency a 80 223 40 34       # ...in a part of the screen (a game's)
simulator/simctl kind computer
simulator/simctl headphones 1
simulator/simctl shutdown
```

`-n NAME` picks another window. With no window open, `tools/qemu-run.sh
sim -n NAME battery 8` and the rest reach the same parts over SSH.

## How it works

**GKD Pixel 2 · QEMU**

The window is a SwiftUI app (`simulator/`, a Swift package: `SimCore` for the
parts with no window, `ZyperSimulator` for the app). It runs
`tools/qemu-run.sh start -n NAME --sound` and connects to two of the VM's
sockets:

- the screen, every frame the VM draws, from QEMU's D-Bus display
  (`-display dbus,p2p=yes`, which `tools/qemu-run.sh` starts headless VMs
  with), through memory shared with QEMU (SimCore's `DBusDisplayClient`).
  The window hands QEMU one end of a socket pair over `qmp.sock` (QMP's
  `getfd` and `add_client`), logs in on it as D-Bus's EXTERNAL, and gives
  `Console_0` a second pair's end as its display listener, one that says it
  takes `org.qemu.Display1.Listener.Unix.Map`. QEMU then sends `ScanoutMap`
  whenever the guest flips to another buffer, with the file descriptor of
  the memory it keeps that buffer in, which the window maps, and `UpdateMap`
  whenever the guest draws into it: a rectangle and no pixels. QEMU on a Mac
  has no ivshmem device (it needs Linux's eventfd), so this is the shared
  memory it offers. A QEMU that cannot share sends the pixels over the
  socket (`Scanout`, `Update`), which the window takes too.
- `vnc.sock`, QEMU's VNC server, where the VM has no D-Bus display (an older
  QEMU, `--window`) or it fails (the status line says why), or with
  `ZYPEROS_SIM_SCREEN=vnc`: raw frames (SimCore's `RFBClient`). QEMU's VNC
  server looks for changes on a timer of its own (30 ms) and backs off when
  one look sends nothing.

What the two give the window (2026-11-19, one VM, the same card, the Mac
busy with other builds; `simctl fps` and `simctl latency`, a press timed to
the first frame it changed as it reached the window, before the window
draws it):

| | VNC | D-Bus, shared memory |
|---|---|---|
| NES game (`ZyperOS Test.nes`) | 15 frames a second, a press shown in 11-45 ms | 60 frames a second, 4-11 ms |
| The home, a key held | 32 frames a second | 75 frames a second |
| The home, a press | 16-29 ms | 5-12 ms |
| MENU's menu, a key held | 31 frames a second | 75 frames a second |
| MENU's menu, a press | 4-36 ms | 9-12 ms |

The window takes about a tenth of one of the Mac's cores for 60 frames a
second. `ZYPEROS_SIM_DEBUG=1` prints each step of the D-Bus way in, and
each of QEMU's calls. `state` says which way the frames come
(`screen_path`: `shared memory`, `D-Bus` or `VNC`).
- `sim.sock`, QEMU's end of a virtio-serial port, whose other end is
  plastron's px2sim in the VM: lines both ways. The window sends `press a`,
  `release a`, `battery 15`, `cable 0`, `headphones 1`; px2sim sends `state
  leds=... backlight=... bl_power=... battery=... cable=... headphones=...`
  on every change, and `rumble STRONG WEAK MS` when the motor runs.

The device is drawn from the device files (`src/device/<id>_model.c`), the
same data desk mode draws from: `make handhelds` writes them into
`simulator/Sources/SimCore/Handhelds.swift`, and the window draws whatever
handheld it is given. The Pixel 2's are the measurements of the website's
3D model (`design/tools/build-pixel2-model.py`, the dimensioned drawing's
millimetres).

## Another handheld

`--device ID` overrides `ZYPEROS_SIM_DEVICE`.
Use `vm` for QEMU or `pixel2` for the native Pixel 2.
The native profiles use these IDs from `config/handhelds`.

```text
pixel2 brick smartpro r36s rg35xxsp
g350 smartpros r36splus r36h rgb20s
brickpro r46h r36hpromax r36ultrax r36ultra
r36pro rx6h k36 r36xx
```

Shut down the current target before switching to or from QEMU.
Wait for `state` to show `off`. Select `device vm`, then send `power`.
Only QEMU accepts `battery`, `cable`, `kind` and `headphones`.

Its keys, their keyboard keys, the panel's lights and its keyboard list
follow the handheld: the Brick has F1 and F2 (`[` and `]`, `brightdown` and
`brightup` over the socket) and no side lights; a button it has not is
refused (`simctl press` says so). [Building](building.md), "A handheld drawn
on the computer", says how a new handheld gets there: its model file, then
`make handhelds`.

`swift test` in `simulator/` checks the line protocol and the control
commands.
