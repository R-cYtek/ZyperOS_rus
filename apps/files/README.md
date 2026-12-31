<!-- SPDX-License-Identifier: MIT -->
# Files

The file manager for ZyperOS: a store app on the app SDK (`sdk/`), under
the MIT license. Copy, move, rename and delete on the handheld, with no
computer. [docs/apps.md](../../docs/apps.md) is the contract an app is held
to.

```sh
sdk/bin/zyper run apps/files                  # in a window, the keyboard as the buttons
sdk/bin/zyper run apps/files --headless --press "DOWN x3, A, wait 30, shot list"   # by a script, no window
sdk/bin/zyper check apps/files                # what the catalog checks
make check-files check-files-app              # the engine, and the app by its buttons
```

## What is where

| | |
|---|---|
| `src/fops.c`, `fops.h` | The engine: copy, move, delete, rename, new folder. No screen in it. Its header says what it does: a copy gets its name only when every byte of it is on the card, a move to the other card removes the original only after that, and what a job leaves out is counted and said. |
| `src/cards.c` | Where the cards are, their room, which folders are ZyperOS's. The one file that changes when the SDK gives an app the cards. |
| `src/job.c` | A job on a thread of its own, so the screen never waits for a card. |
| `src/zip.c` | A zip file read as a folder, and unpacked, on miniz. |
| `src/dir.c`, `kinds.c` | A folder as a sorted list, the search, what a file is by its name. |
| `src/edit.c`, `edit.h` | The text editor's engine: a text file as lines, each with the end it had, the quick values, and the save that writes a part first, keeps the old file as `name.old` and never overwrites a file of the player's own. No screen in it. Its header has its promises. |
| `src/editor.c` | The text editor in the app: what the buttons do with the engine, from the text page. |
| `src/app.c`, `keys.c`, `pages.c`, `art.c` | The app: its state and its frame, what each button does, every screen, the small pictures. |
| The pictures the lists wear | ZyperOS's own system art, as the home, the Storage page and the File Transfer page show it. They are the system's files and are in no pack: `art.c` opens a design from the system (`zy_image_open_art`), and the system says which one a folder wears (`zy_card_art`). A game's file wears its system's, by its ending or by the system's folder it is in, and the games root's where neither says. On a computer the SDK has the repository's stills (`ZY_ART`, set by `zyper run`). |
| `icon.png`, `make-icon.py` | The app's icon: the design system's folder (`site/pixel/icons/folder.png`, of one family with the microSD card) on a dark plate, a 24 grid. `make-icon.py` reads the folder's cells from that file and draws none; `--check` holds `icon.png` to it. |
| `data/card.png`, `data/card-2.png`, `data/lock.txt`, `make-card.py` | The microSD cards the two tiles of the first page wear, the second card's with a 2 for its label: the design system's pictures (`site/pixel/icons/sd.png`, `sd-2.png`), which the system's art has no key for yet. And the lock at a kept folder's row: the design system's sprite (`design/pixel/toys/lock.txt`), cells written as text, drawn in the text's color. The pack carries them byte for byte, the pictures of ZyperOS's it has beside its icon's folder; `make-card.py` copies them and `--check` holds them to the design system's files. They are ZyperOS's art under their own license (`licenses/zyperos-art-NOTICE.txt`), not MIT. |
| `src/art_made.h` | The small pictures of the lists that have no design of the system's (a picture, a text file's page and a plain one, a zip, a book) and those that stand in where one does not open: nine sprites of the design system (`design/pixel/files/`), their colors its palette's. Made, never edited: `python3 design/tools/pixelart.py files` writes it, as `make design` does, and with `--check` it fails when the file is another. They are Files' own pictures, under its MIT license. |
| `i18n/en.txt` | Every word the app shows, each a whole sentence: none is built from a verb and a count in the code, since no two languages build one alike. The nine other languages are beside it. A size is written by the system's own call (`zy_size_text`: a kilobyte is 1000 bytes, whole megabytes, gigabytes with one decimal), so Files has no units of its own but the one word a card's whole size needs. |
| `check/` | The checks: `fops-check.c` (the engine on real files), `app-check.c` (the app driven by its buttons, which are the SDK's script for them, `ZY_KEYS`), `shots.sh` (pictures of its screens, the script's own `shot` step). |

## The cards

Files asks for the card (`asks card` in its manifest), and the SDK gives an
app that is allowed it both cards: the system card's top, the second card's
while it is in, each card's room, and an event when the second card goes in
or comes out. `src/cards.c` is the one file that speaks to the SDK about
them, and nothing in it knows a handheld from a computer.

When the second card comes out with the app on it, Files goes to the first
card's top and says so; when one goes in, it says so, and B at a card's top
is the cards page. B there, or at the top of the one card, closes Files, once
what was selected, searched or carried is put back. A text file of it with changed lines stays open instead,
under a notice that says so: the lines are nowhere else. Save says that the card is out until it is in
again, and then asks first where the card has another file of that name.

With no card to list the page says why: the player did not allow Files the
card (`zy_allowed`), with where to do it, or no card was there as it started.

On a computer the SDK has a stand-in for the cards (`sdk/include/zyper/zyper.h`):
under `zyper run`, `apps/files/build/card` is the system card and
`build/card2` the second one (`--card2 in`, `--card2 out`; a script's
`card2 in` and `card2 out` move it), and `ZY_CARD_ROOM=total,free` says what
room a card has. The stand-in keeps read only what the card keeps (its top,
`Roms`' own top, `Ports`, `Emulators`, `Bios`) for as long as the app is
open. Files has no stand-in of its own.

**Kept.** Not all of a card is an app's to write: the system keeps its top,
the top of `Roms`, and the folders it runs programs from (`Emulators`,
`Bios`, `Roms/Ports`), and a write there fails with a read-only error.
Files asks the system which folder is kept, each time, and has no list of
them. In a kept folder the tray's button, New Folder, Extract Here, Rename,
Move and Delete are dead, with "ZyperOS needs this folder, so it cannot be changed." in the tray or
the panel, and every folder in it has a lock at its row's end. A copy out
of a kept folder works. At a card's top the folders whose name is ZyperOS's
have the lock, and which names those are is the system's to say too
(`zy_card_own`).

**A card's top.** The top of a card is read only to an app too, and stays
so: a name made there freely could be one the system reads. What a player
does there goes through the system, by the SDK's three calls
(`zy_card_top_make`, `zy_card_top_rename`, `zy_card_top_remove`):

- New Folder and Rename ask the system. A name of ZyperOS's in any
  capitals, a name no card holds and a name that is taken are refused by
  the keyboard itself, which says why and stays: the system says what it
  would answer before anything is asked (`zy_card_top_check`,
  `zy_card_top_check_rename`). A rename that changes capitals only is done.
- Delete of a folder of the player's own empties it with the engine, then
  asks the system to remove it.
- A folder put down at a top is made there by the system, then filled by
  the engine with what was in it; a folder moved away from a top is emptied
  into its new place and then removed. A loose file is never put down at a
  top: "Files go in a folder here. Make one with New Folder."
- Extract Here on a zip that sits at a top unpacks into a folder the system
  makes for it. A folder carried out of a zip to a top goes the same way:
  its folder made by the system, and the zip's folder unpacked into that.

**Bios.** The system card's folder of BIOS files (the system says where it
is, `zy_card_bios_dir`) stays read only as well: some files in it are
programs the system runs. Files adds and removes one thing
there, through the system: a BIOS file a system's own list names, in any
capitals (`zy_card_bios_put`, `zy_card_bios_remove`, `zy_card_bios_known`,
`zy_card_bios_list`). Inside `Bios`:

- A file whose name the list knows is put down through the system, one
  its system runs without too (`zy_card_bios_optional`: the Game Boy
  Advance's). Files shows no row for a BIOS file a card lacks, so such a
  file is never shown as missing. One
  that is there already asks, with Cancel under the cursor and Replace:
  there is no Keep Both, since the system looks for a BIOS file under one
  name.
- Anything else, and every folder, is not put down: "ZyperOS takes only
  BIOS files it knows here."
- Delete works on a known BIOS file, after its question, and so does Move:
  the file is copied where it goes by the engine, and then removed from
  Bios by the system. Rename, New Folder and Extract Here are dead there,
  with the kept line.
- The box beside the list and the Details page say which system a known
  file is for ("BIOS for PlayStation").

Not built: the rows for the BIOS files the card lacks. On a 4:3 screen a
row has 324 units for a name, and "Missing" with the system's name at its
end leaves a file's name no room; a whole list of them is also longer than
what the folder holds.

**Asking the system.** None of those five calls waits for the card: each
returns a number, and what became of the change comes later as the event
`ZY_EV_CARD_DONE`. One change is asked at a time. `cards.c` asks and then
lets the app's frames go on until the answer is there (`files_card_wait` in
`app.c`): the screen is drawn as ever, with a ring over it once the wait is
one a player sees, a button pressed meanwhile is nobody's, and a quit from
the system ends the wait at once. The ring turns for a change that says
only that it is done; a BIOS file's copy says how far it is
(`zy_card_progress`), and the ring has its share and the number. So a job is still one step after another:
the folders made at a top before its thread starts, the emptied ones
removed after it ends. What the system answers is said in the player's
words:

| | |
|---|---|
| the name is ZyperOS's | "ZyperOS uses this name" |
| not a name a card takes | "The card cannot hold this name." |
| the name is taken | "This name is here already" |
| not a BIOS name | "ZyperOS takes only BIOS files it knows here." |
| larger than any BIOS file | "This file is too large to be a BIOS file." |
| the card is full | "The card is full. Make room on it, then try again." |
| the file to copy cannot be read | "Files cannot read this file." |
| nothing there by that name, the card went away | "The card or the file is not there any more. Check the card and try again." |
| a folder that is not empty, a link, a change the card refused | "The card did not take it. Check the card and try again." |

**Never shown:** the folders at a card's top that the system says are its
own (`zy_card_top_kind`: `ZyperOS` and what is beside it under its name,
`Apps`, `Developer`, every dot folder), which an app is given empty, and a
part a job left (below). **Shown only
with Hidden Files on:** dot files anywhere, and at a card's top what a
computer left there, which the system names (`zy_card_litter`: Windows's
`System Volume Information`).

## Marks for a script

A script for the buttons (`sdk/docs/script.md`) cannot count the frames a
card takes. Files says when it is done, and `until NAME` waits for it:

| | |
|---|---|
| `done` | What the player asked for on the card is over, whatever became of it: a copy, a move, a delete or an unpack (its thread ended and its result is taken), a rename or a new folder, a BIOS file put or removed. The list shows the card as it is now. For the picture of what a job left, and for the next press after it. |
| `counted` | The Details page has a folder's size and its count. For the picture of that page. |

## A pop-up line, or a notice

What Files says without a question is one of two things:

- **A pop-up line** (`files_pop`) for what the player sees anyway: a copy
  that is done, a line taken back, a card that is in. It goes by itself,
  holds two lines, and cuts the rest with no sign.
- **A notice** (`files_fail`) for what did not work and for what must not be
  missed. It is read and answered with A or B, and is cut nowhere. Its
  heading is the name of what was asked for. One that MENU closes before its
  answer is said in the pop-up line as Files goes on. These are notices for that
  reason, under Edit: the second card taken out while a file on it has
  changed lines, a file that is not there any more as it is opened for
  editing, a save that did not finish, and a file that a game reads.

## A job, and what stops it

A copy, a move to the other card, a delete and an unpack run on a thread of
their own. The screen shows how far the job is, the handheld is asked to
stay awake (`zy_keep_awake`), and B asks whether to stop.

A file is written under a part's name (`.files-part-...`) and gets its own
name with one rename, once every byte is on the card. An unpack goes into a
part folder of that kind and is moved to its name the same way. So a job
that stops leaves no part of a file under a real name.

**MENU, the lock, Quit.** When the system pauses the app or tells it to
leave while a job runs, Files stops the job between two pieces, waits for
its thread, and only then lets the system go on. What the player finds
after: the items that were done are where they went; the file that was in
hand is where it was, with nothing of it at the other place; the rest is
untouched. A folder that was stopped half way is in both places, each with
its files, and the same job again with Replace takes the rest. Coming back
from a pause, Files says what was done ("Stopped. 2 of 5 copied. The rest
is where it was."). The job does not go on by itself.

**The power, a card pulled out.** A part can be left behind. It is never
listed, and Files removes it the next time it lists that folder. After each
rename the item itself, the folder it went to and the folder it left are put
on the card, in that order, before anything is said to be done: the order
that does not leave it under no name.

**One file under two names.** FAT and exFAT keep no journal, so the power lost
between those can leave an item under both its names, over the same bytes on
the card. To delete one of the two, or to write over it, then makes the other
unreadable, and the card read-only. To rename one is safe. So before Files
removes a leftover, deletes or replaces a file, saves over one or moves one to
the other card, it looks at the leftovers in the folders it is in: one that
can be a file's second name (its size, its time and its bytes) is renamed to
`.<the file's name>.zyperos-kept`, beside that file, and never touched again.
The file itself has those bytes still. So where it is deleted, replaced, saved
over or moved to the other card, and a kept name of its own has its size and
its time, the file is renamed to the next kept name, and nothing is removed
(`fop_step_aside`); a folder with a kept name that lists the same goes the same
way, whole. The system's own sweeps use the same names (`fop_spare` in `fops.h`). They are
not listed, whatever Hidden Files says, and a folder with one in it stays when
it is deleted, with a notice that says so. The player need not do anything. A
card check with Repair, on the Storage page, separates the two names.

## Send to a Handheld

Details has this row, after Information, where the system can send
(`zy_send_can`): on a file, a folder or several selected items, in a folder
the system keeps too, and not inside a zip file. Files gives the system the
items' paths (`zy_send`, `ZY_SEND_MOST` of them at most: with more selected
a notice says so and nothing is asked) and draws nothing of the send: the
pages that follow are the system's, and the app is paused under them. While
a send has no answer the row is not there. The answer is an event:

| | |
|---|---|
| all of it was sent | nothing is said, and the selection is cleared |
| some of it, or none | nothing is said, and the selection stays |
| the system took none of it | "The system could not send it." (or "them"), and the selection stays |

The one test for the row is `src/send_form.h`: a `zyper.h` that has the call
defines `ZY_SEND_MOST`, and the app built with it has the row. Built with a
header from before the call, the app has no row and names nothing of it.

libzyper has a stand-in for the call on a computer (the env `ZY_SEND` names
the end that every send gets). It does not say which paths it was asked for,
and its answer comes at the next round. The check reads those paths, holds an
answer back and gives one to another number, so it has the call's three
functions itself, in `check/app-check.c`. Its build names them apart from the
library's (`FILES_APP_SEND` in `mk/checks/check-files-app.mk`), so the app's
calls reach the check's functions and the library keeps its own. A second
build, `build-native/files-app-plain`, is the app as its pack is built: it
holds that the app links with this libzyper and has the row.

## A question B leaves

Where both answers of a question do something, B is neither: it goes back and
starts nothing (`files_ask_back` in `app.c`). There are three. Name Already
Here (Keep Both, Replace): what is carried is still carried. Leaving a changed
text (Save, Don't Save), and File Changed (Save a Copy, Replace): the lines are
open with their changes.

It is libzyper's own: `files_ask_back` sets the question's field `back`, and
B in the panel closes it with `ZY_ANSWER_BACK`.

A `zy_question` is written by its fields' names, everywhere in the app: one
written by position lacks the new field, and the compiler warns.

## The old files a save leaves

The first save of a text file keeps the file as it was beside it, as
`name.old` (`settings.cfg.old`), and Restore the Old File in the editor's
Options puts it back. Where that name is taken by a file the editor did not make, the old
file is `name.2.old`, then `name.3.old`. One more can stay after a save the
card did not confirm: the old file of an earlier opening, under the next of
those names. Each is a whole copy of the text as it was: it can be opened,
kept or deleted like any other file.

## Lines that are not saved

While a file has changed lines, a copy of them is in the app's own folder on
the system card (`unsaved-` and a number, one for a file): the path, the sum
and the size of the file they came from, the cursor's line at the last change,
and the whole text. It is written after each change on a thread, and at a
pause and a quit the last one is waited for: a pause gives about 100 ms, which
a text of 1 MB does not fit on every card. It goes with a save that the card
confirmed, with Don't Save, and when the change is taken back. A file on the
second card has its copy on the system card too, so the lines are kept while
that card is out.

The next time that file is opened in the editor Files asks, once: "Some
changes were not saved last time.", or where the file is another one now "Some
changes were not saved last time. The file has changed since then.", with two
rows. Bring Back opens the lines as ones still to be saved, and the file is
not touched until Save. Delete Changes removes the copy. B is neither: the
file stays closed, and the question comes again. It is the system's Details menu. A copy that is not whole is
removed with no word, and so is one of the text the file has already.

## Zip files

A on a zip file looks inside it as a folder, read only: Copy takes files
out, and the other rows say why they are dead. X on a zip file has Extract
Here, which unpacks it into a folder of its name, beside one that is there
already.

The reading is [miniz](https://github.com/richgel999/miniz) 3.1.2, under
the MIT license: `src/third_party/miniz.c` and `miniz.h`, its one-file form
from the project's own release
(<https://github.com/richgel999/miniz/releases/download/3.1.2/miniz-3.1.2.zip>),
not changed, with its license in `licenses/miniz-LICENSE.txt`. Its build
options are set in `src/zip.c`, which builds it with its reader alone.
Their SHA-256:

```
e2c1aeb66eef9191d8c3feb164db2def2335a61d039bf04ed849f6b042433b30  src/third_party/miniz.c
b53b62ed122e559b8f679e3cb787a0b0035fe87a58f909da0e44931678f4e85f  src/third_party/miniz.h
0115478d567121238cf6cc1c0c361926cf07a49d9e4c9e66da97fac6a01646b3  licenses/miniz-LICENSE.txt
```

A zip file is somebody's file, and every number and name in it is its
maker's, not a fact (`src/zip.c` has each rule):

- **Its names.** A path that would leave the folder (one from the root or a
  drive, one with `..` in it), one with an empty part, a name a card cannot
  hold, a path over 1024 bytes, a link and a file with a password are never
  unpacked; the rest of the zip is. Files makes only folders and plain
  files, each new, in a folder that was empty when it started, and a second
  entry of one name (or of a name that differs in capitals only) is kept
  beside the first.
- **What it claims.** A zip with an entry that claims more than 1 TB, or
  with more than 65536 entries, is not opened: "This zip file is damaged or
  too large." What the entries claim is added up so that a sum too large
  for a number is too much, never little, and room for it is asked for
  before anything starts.
- **What it unpacks to.** The bytes written are counted. An entry that
  passes the size it claims is stopped there and removed, and the job ends
  with that same line. The card's room is looked at before each entry and
  again every 8 MB written, and the job ends with "The card is full. Make room on it, then try again." before
  the card has less than the 32 MB the engine keeps for the system.

7z and RAR are not read.

## The screen's shapes

Everything is laid out in the canvas's units, 768 high on every handheld.

- **4:3** (1024 wide): the list from x 40 to 464, the box 448 wide at its
  right, as the launcher's List view.
- **16:9** (1365 wide): the box is 520 wide with a taller picture, and the
  list takes the rest.
- **1:1** (768 wide): no box fits beside the list, so the list takes the
  width, A's word for the item under the cursor joins the keys at the foot,
  and what is carried is a bar under the rows. The item's kind, size and
  date are on its Details page there.

**Carrying.** After Copy or Move the item is carried until START puts it down
(the tray's button) or Y cancels. X is Details everywhere, so it says no while
something is carried, and Options, which START opens otherwise, waits until
the hands are free.

## Not in this version

Starting a game, a song or a video from Files (A opens its Information page);
Recently Deleted (a delete is for good, after its question); search inside
a zip file; pictures and text files inside a zip file opened without
copying them out; the rows for the BIOS files a card lacks; a list of the
lines that were not saved: they are asked about only as their own file is
opened again, so those of a file that is gone stay in the app's folder until
a file is there under that path.
