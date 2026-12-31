# Making an app for ZyperOS

| Page | |
|---|---|
| [What an app is](what-an-app-is.md) | What an app is made of, what the system does for it, and which handhelds start apps. |
| [Your first app](start.md) | From nothing to an app that looks like a part of ZyperOS. |
| [The five examples](examples.md) | Five small apps you can copy and change. |
| [The buttons rule](buttons.md) | A, B and X on every screen, the Details menu and the legend. |
| [Saves and folders](saves.md) | Where an app writes, a save that is whole or not there, and when to save. |
| [The box and permissions](box.md) | What an app reaches, what it asks the player for, and what it never gets. |
| [Prepare for the store](store.md) | What to prepare before submissions open. |
| [Pictures and typefaces with no slow frame](slow-frames.md) | A typeface's letters and a picture made ready ahead of the frame that shows them. |
| [The commands](commands.md) | `zyper new`, `build`, `run`, `check`, `pack` and `push`, each whole. |
| [A script for the buttons](script.md) | An app driven from a file, for the same pictures every time: `zyper run --keys`. |
| [Video](video.md) | H.264 and HEVC for an app: what a handheld plays, low delay, units and threads. |
| [A library of your own](libraries.md) | libcurl, and a library the app carries as source: `parts/<name>` and its `.part` file. |
| [Sound](sound.md) | SDL's audio into the system's mix, and how to ask for little delay. |
| [The pack and the manifest](pack.md) | What is in a `.zyper` file and how to write `zyper.manifest`. |
| [What the catalog checks](rules.md) | Each rule, and what `zyper check` says about it. |
| [On a handheld](handheld.md) | Developer Mode, the USB cable and `zyper push`. |
| [Test without a handheld](test.md) | Each handheld's screen, the player's look, no window, and a card that is a folder. |
| [Design rules](design.md) | Units, colors by role, type, the legend, lists, questions, the keyboard and motion, with pictures. |
| [Art and sound](art-and-sound.md) | The icon's grid, the system's art and sounds through the SDK, and what a pack can carry. |
| [Use the internet](internet.md) | What the internet permission is, the pattern for a fetch, and what the SDK does not give yet. |
| [Events and settings](events.md) | The events, the text roles and the environment's names, as three tables. |
| [Design tokens](tokens.md) | Every size, color, time and curve of the system, by name. |
| [Each handheld's facts](handhelds.md) | The screen, the buttons and the sticks of each handheld. |

Five small apps to read and to copy are in [`examples/`](../examples):
`hello-buttons`, `list-and-details`, `saves`, `network` and `video`
([the SDK's README](../README.md#the-examples) says what each shows). They
keep the rule every app keeps: A does the thing under the cursor, B goes
back, and X is Details, a short menu for the item under the cursor, with
Delete and Favorite inside it where the app has them.

The API is one header, [`zyper/zyper.h`](../include/zyper/zyper.h), and it
says what each call does. Video is a second one, for an app that shows any:
[`zyper/video.h`](../include/zyper/video.h). [docs/apps.md](../../docs/apps.md) is the
contract these pages are written from: where the two differ, it is right.

You can build and test apps on your computer now. The store does not yet accept outside submissions.
