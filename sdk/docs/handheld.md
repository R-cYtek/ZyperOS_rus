# On a handheld

`zyper push` builds a pack and copies it over a USB data cable. It checks for the pack reader on the handheld. The launcher checks whether the image permits your pack when you start it.

Check [app support for your image](what-an-app-is.md#an-app-never-asks-which-handheld-it-is-on) before you connect the cable. You can also [test on your computer](test.md) with `zyper run`.

## The compiler, one time

The handheld build needs a compiler for aarch64 Linux and the handheld's SDL2 and SDL2_ttf libraries. Packaging also needs squashfs-tools 4.4 or later.

The [release](https://github.com/tarikbc/ZyperOS/releases) with your SDK's version includes a toolchain for **64-bit ARM Linux** build computers. On a Mac with Apple silicon, [the toolchain runs in Docker](#on-a-mac-with-apple-silicon). See [other computers](#on-other-computers) for the rest.

Download the archive and `SHA256SUMS` into the same folder. Run these commands there. Stop if the checksum check fails.

```sh
archive=zyperos-sdk-toolchain-1.1.3-rc.2-linux-aarch64.tar.xz
grep -F "  $archive" SHA256SUMS | sha256sum -c - &&
tar -xJf "$archive"
T=$PWD/zyperos-sdk-toolchain-1.1.3-rc.2-linux-aarch64
"$T/relocate-sdk.sh"
export ZYPER_CC="$T/bin/aarch64-buildroot-linux-gnu-gcc"
export ZYPER_SYSROOT="$T/aarch64-buildroot-linux-gnu/sysroot"
export ZYPER_MKSQUASHFS="$T/bin/mksquashfs"
export ZYPER_UNSQUASHFS="$T/bin/unsquashfs"
```

`relocate-sdk.sh` runs one time: it writes the folder's place into the
files that name one. Put the four `export` lines in your shell's start
file. The file's own `README.txt` has the same lines, and the C library
that it asks of your computer.

### On a Mac with Apple silicon

The toolchain runs in a small Debian container. `zyper` starts it for each handheld build, and everything else runs on the Mac itself. You need Docker, such as [Docker Desktop](https://docs.docker.com/desktop/setup/install/mac-install/), and squashfs-tools for the pack.

```sh title="Terminal, on a Mac"
brew install squashfs
```

Run these commands one time. They check the archive and unpack it into a Docker volume with the name `zyperos-toolchain`. You can delete the two downloaded files after that.

```sh title="Terminal, on a Mac"
archive=zyperos-sdk-toolchain-1.1.3-rc.2-linux-aarch64.tar.xz
release=https://github.com/tarikbc/ZyperOS/releases/download/v1.1.3-rc.2
curl -fLO "$release/$archive"
curl -fLO "$release/SHA256SUMS"
grep -F "  $archive" SHA256SUMS | shasum -a 256 -c - &&
docker run --rm -v "$PWD:/in:ro" -v zyperos-toolchain:/toolchain debian:12 sh -ec "
  apt-get update; apt-get install -y xz-utils
  tar -xJf /in/$archive -C /toolchain --strip-components=1
  /toolchain/relocate-sdk.sh"
```

Put these four lines in your shell's start file:

```sh title="Terminal, on a Mac"
export ZYPER_DOCKER=debian:12
export ZYPER_DOCKER_ARGS="-v zyperos-toolchain:/toolchain:ro"
export ZYPER_CC=/toolchain/bin/aarch64-buildroot-linux-gnu-gcc
export ZYPER_SYSROOT=/toolchain/aarch64-buildroot-linux-gnu/sysroot
```

A new app from `zyper new` gives the same pack here, byte for byte, as on ARM Linux. Before you unpack the toolchain of a newer SDK, run `docker volume rm zyperos-toolchain`.

### On other computers

- **x86 Linux:** You can write the app and test it on the computer. The toolchain does not run there. Docker can emulate an ARM computer, but this toolchain is not tested that way.
- **A Mac with an Intel processor:** The SDK is not tested there. The toolchain has the same limit as on x86 Linux.
- **Windows:** The SDK is not tested there. `zyper` is a shell script for macOS and Linux.

[The commands](commands.md#build) has the ways for a computer that builds ZyperOS itself.

### The four commands

Then the whole way is four commands, in the app's folder:

```sh
zyper build --device    # the program and the SDK's library, in build/device
zyper check             # the rules, on your source
zyper pack              # one file, <id>-<build>.zyper
zyper push              # onto the handheld on the cable
```

`zyper pack` builds first and `zyper push` packs first, so the last one
alone does all of it.

## 1. Developer Mode

On the handheld, open **MENU > System > About ZyperOS** and hold **L2** and **R2**
together for five seconds on its first page. Developer Mode is now on, and
**MENU > System > Developer Mode**, the tab's last row, opens its page. The
same hold turns it off again. While it is on and the handheld is on a
computer's USB cable, the link stays up and SSH listens on the cable's
address. The plug's question still comes, and none of its answers ends SSH
but Flash Drive.

On the R36S and the handhelds of its family (the R36S Plus, the R36H, the
R46H and the RGB20S), also turn on **SSH over USB** on Developer Mode's
page. It is off as it ships, and without it the port does not wait for a
computer. While it is on, the port powers no adapter. Use a USB-A to USB-C
cable from the computer.

The [user guide](../../docs/guide.md) has the whole of it ("Plugging into
a computer").

## 2. Your key

There are two ways to sign in, and `zyper push` works with both:

- **A key.** Put your public key (`~/.ssh/id_ed25519.pub`, or any `.pub`
  file, or an `authorized_keys`) in the card's `Developer` folder, with
  Flash Drive or a card reader (File Transfer does not show that folder). Then nothing is asked. `ZYPER_KEY` names a key that is not
  your usual one.
- **The password** Developer Mode's page shows, new for each plug. ssh asks
  for it, once a push. It signs in with Wi-Fi off only. While Wi-Fi is on,
  SSH is off, unless the page's **SSH over Wi-Fi** is on, and that takes a
  key alone. Five wrong passwords lock it until the next plug.

The first time, ssh asks whether to trust the handheld's key, as it does
for any new machine.

While an app runs, SSH takes a key only and no password.

## 3. Push

Plug the handheld into the computer with a USB cable, then, in the app's
folder:

```sh
zyper push
```

It packs the app (`zyper pack`: the handhelds' build and `mksquashfs`,
[the commands](commands.md#pack)), finds the handheld, and copies the
pack. With the ZyperOS repository around the SDK, the handheld on the cable
is found by its address (`tools/cable-host`). Otherwise, or with two
handhelds plugged in, say which: the address is on the handheld's File
Transfer page.

```sh
zyper push --host 10.42.7.1
```

What it does on the handheld, by ssh as root:

1. Asks whether the system has `/usr/lib/zyperos/zyapp`, the program that
   reads packs. With none, it stops here and nothing is copied.
2. Makes `Apps/<id>/` on the card, marks it as from the card, and copies
   the pack to `Apps/<id>/app.zyper`, under another name
   (`app.zyper.part`) until every byte is there.
3. Runs `zyapp extract Apps/<id>/app.zyper Apps/<id>`: the handheld mounts
   the pack, reads its manifest as it will when it starts it, and copies
   `zyper.manifest`, `icon.png`, `about.txt` and `news.txt` out beside the
   pack, for the shelf. A pack it refuses ends it with 125 and its reason,
   and `zyper` says so.
4. Writes `Apps/<id>/allowed`: everything the manifest asks for. A pushed
   app is not asked about; you are its maker.

What is on the card then, beside the app's own `data/`:

| File | What is in it |
|---|---|
| `Apps/<id>/app.zyper` | The pack, byte for byte. |
| `Apps/<id>/zyper.manifest`, `icon.png`, `about.txt`, `news.txt` | Copies out of the pack, written by the handheld's `zyapp extract`. |
| `Apps/<id>/allowed` | What the app may use of what it asks for, one word a line: `rumble`, `lights`, `internet`, `card`, `folder` (`folder` for the card folder its manifest names). An app that asks for nothing has an empty file. The handheld gives the app only what is both in its manifest and here. |
| `Apps/<id>/from-card` | An empty file. That it is there says the pack came over the cable and not from the store; nothing is read out of it. The shelf says **From the card** under such an app's name, and its page says **Not checked by ZyperOS**. |

On an image that permits the pack, open **Apps**. Its page says **Not checked by ZyperOS**. The same app permissions apply to packs from the store and packs from the card.

A second push of the same app replaces the pack and keeps
`Apps/<id>/data/`, its saves.

With a compatible ZyperOS Simulator image, `zyper push --simulator` lets you test the pack without a cable.

## When it does not work

| `zyper` says | |
|---|---|
| no handheld on a USB cable here | Developer Mode is off, the cable only charges, or the computer has not made the link yet. On the R36S and its family, **SSH over USB** is off. The handheld's File Transfer page shows its address when the link is up: try `--host` with it. |
| no answer from ... by ssh | The address is wrong, or SSH is off. With Wi-Fi off, SSH is on while a computer is on the cable. With Wi-Fi on, it is on only with Developer Mode's **SSH over Wi-Fi**, and then it takes a key alone. ssh's own words are above the line. |
| has no /usr/lib/zyperos/zyapp | This ZyperOS does not run apps yet. Update it. |
| the pack did not arrive whole | The cable dropped, or the card is full. Nothing was installed. |
| has no card at ... | The handheld answered, and its card is not where `zyper` looks for it. Nothing was copied. |
| the handheld's zyapp failed on the pack | It could not install the pack. What it said is above the line. |
| the handheld's zyapp refused the pack | Its reader refused it (125), and its reason is above the line: a manifest it does not take, an icon over 256 KB. `zyper check` on the pack says the same on the computer. The pack stays on the card and does not start; push a good one over it. |

## Its output

An app's output (what it prints) goes to `Apps/<id>/log.txt` on the card,
held to 256 KB: its start and its newest lines.
