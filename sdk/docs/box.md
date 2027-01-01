# The box and permissions

Every app runs in a box that the system makes. The box is the same for an app from the store and for an app that you push over a cable. This page says what your app has in the box, what it must ask the player for, and what no app can do.

## What every app has

With nothing asked, an app has:

- its pack, read only (`ZY_DIR_APP`)
- its own folder for saves, and its cache (`ZY_DIR_DATA`, `ZY_DIR_CACHE`)
- the screen, the sound and the buttons
- the player's theme, language and clock setting

It has no network, and it sees no game, no save of a game, no setting of the handheld and no other app.

## What an app asks for

An app asks in its manifest, with a reason of 60 characters at most. The player reads your reason on the handheld.

```keys title="zyper.manifest"
asks rumble When the lantern goes out
folder Books
```

| The manifest says | The app gets | Ask it only when |
|---|---|---|
| `asks rumble` | The motor (`zy_rumble`). | The shake means something in your app. |
| `asks lights` | The handheld's LEDs. The permission exists. The calls for it are not in the library yet. | |
| `asks internet` | The network. | The app has nothing to show without it. A maintainer decides an app's first use of it. |
| `folder NAME` | One folder at the top of the card that is the player's, such as `Books`. | The app works with the player's own files. |
| `asks card` | The whole card, as a file manager needs it. | One folder will not do. A maintainer decides every version of an app that asks for it. |

`internet` is the handheld's whole network: the internet, every device of the home network, and the handheld's own address. An app without it gets no socket at all. [Use the internet](internet.md) has what works today.

Before it uses what it asked for, an app asks whether the player said yes:

```c title="main.c"
if (zy_allowed(app, "rumble")) zy_rumble(app, 0.6f, 120);
```

An app that asks for nothing installs at once. An app that asks for something shows the list first and waits for the player's Install. An update that asks for more than the version before it waits for a new yes.

An app that you push with `zyper push` is not asked about. You are its maker, so it gets everything that its manifest asks for.

## What no app can do

These hold for every app, with every permission and at every API level.

| An app cannot | Because |
|---|---|
| Read or write another app's folder, or the system's own folders | They are not in the box. |
| Change its own pack | The pack is mounted read only. |
| Press a button for the player, or change what a button sends | It can read the pad and never write to it. |
| Take **MENU**, the volume keys or **POWER** | The system acts on them outside the box. |
| Listen to the microphone | The box has no node for it. |
| Keep running when the player opened the menu over it | The system stops the app, and nothing in the box can start it again. |
| Get more rights than it starts with | It starts with none, and the box lets it take none. |
| Make a link (`symlink`, `link`) | The box refuses both, with or without the whole card. |
| Stop itself (`raise(SIGSTOP)`), use a message queue, or ask for a timer with a `sigevent` | The box refuses these calls. For a timer, use `alarm`, `setitimer` or a `timerfd`. |
| Lock with priority inheritance (`PTHREAD_PRIO_INHERIT`) | The box allows only the calls an app needs. `pthread_mutex_init` says `ENOTSUP`. Use a plain mutex. Every other lock and wait of the C library works, and so do SDL's. |
| Look at what a socket has received and leave it there (`MSG_PEEK`) | The box allows only the calls an app needs. `recv`, `recvfrom`, `recvmsg` and `recvmmsg` fail with `EPERM`. Read the bytes and keep them. |
| Move bytes between two files with no copy in the app (`sendfile`, `splice`, `tee`, `vmsplice`, `copy_file_range`) | The box allows only the calls an app needs. All five fail with `ENOSYS`. Use `read` and `write`. |
| Run the motor with SDL's own rumble | SDL finds no controller in the box. Use `zy_rumble`. |
| Set a control of the sound card's mixer | The volume is the system's. |
| Have more than 512 processes and threads, where the handheld's kernel can count them | The next one fails, and the app goes on with those it has. |

An app also starts no other program. The catalog refuses an app that does, unless a maintainer allows it for that app.

An app does read all of `/sys`, read only. The handheld's addresses on a network, the card's serial number and the battery are there.

## Folders that the player picks

An app with no permission for the card can still ask the player for a folder. `zy_pick_folder` shows the system's list of the folders at the card's top, and the app has the one that the player chose from then on, at every start. A pick needs no permission: the choice is the player's own.

- **Four folders at the most.** A fifth takes the oldest one's place. `zy_picked` gives each folder's path.
- **Call it for a press of the player's**, never by itself. The system shows the list four times in one run at the most.
- **Ask `zy_can_pick` first.** There is no picker on a computer, and `zy_pick_folder` is false there with nothing done.
- **The call ends your app.** The system draws the list, and it cannot while the app has the screen. So on a handheld `zy_pick_folder` does not return: the system ends the app, and starts it again when the player has chosen or pressed **B**. Save where the player is before the call, as at `ZY_EV_QUIT`, and read `zy_picked` as the app opens. Code after the call runs only where there is no picker.
- **Do not ask again after a B.** An app that asks again after the player pressed **B** in the list is ended. Where the card has no folder to choose, the app is not started again.

## With the whole card

`asks card` gives an app the card's top as `ZY_DIR_CARD`. It is still not all the app's to write.

- The top of the card is read only. The app lists it, and asks the system to make, rename or remove a folder there.
- The system's own folders are there, empty.
- The folders that the system runs programs from are read and never written: the emulators, the BIOS files, the ports, and the folders of the systems whose games are programs (`J2ME`, `OpenBOR`).
- `Roms` is read only at its own top. Each system's folder in it is the app's to read and write, but for those above.
- Every other folder is the app's to read and write, but for `Saves/openbor`, which is read and never written.

A write where it is not the app's fails with the error of a read-only place: `EROFS` on a handheld, and `EACCES` under `zyper run`. Treat both the same way, and say so to the player in your own words.

- **A second card** is `ZY_DIR_CARD2`, on a handheld with a second slot, while that card is in and the player uses its games. It comes and goes while the app runs, and `ZY_EV_CARD` says when. A card first put in while the app runs is the app's at its next start.
- **What only the system changes:** at the card's top, a folder or a loose file is renamed or removed, and a BIOS file is put into `Bios`, by the system when the app asks. The call gives a number, and the result comes as `ZY_EV_CARD_DONE`. It gives 0, with nothing asked, where the library knows the answer at once, and `zy_card_refused` says why.

## Try it before a handheld

`zyper check` warns when your source names a path that an app has no right to: one that starts with `/mnt/`, `/sys/`, `/proc/` or `/dev/`. Under `zyper run` on your computer there is no box, so a wrong path works there and fails on a handheld.

[docs/apps.md](../../docs/apps.md#the-box) has the whole of the box: each wall, and what holds it.
