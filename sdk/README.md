# The ZyperOS app SDK

What an app or a game for ZyperOS is written against: one C header,
`include/zyper/zyper.h`, and one library, `libzyper`, beside the SDL2 and
the SDL2_ttf every ZyperOS image carries. [docs/apps.md](../docs/apps.md) is the contract: the
pack, the box an app runs in, the catalog.

Everything in this folder is under the MIT license ([LICENSE](LICENSE)), so
an app can have any open license. The rest of the repository is under the
GPL, and nothing here is copied from it or links it. One file is another
project's: `src/third_party/stb_image.h`, Sean Barrett's stb_image 2.30
([nothings/stb](https://github.com/nothings/stb) at d14d46f, unchanged),
which reads the pictures an app opens. It is in the public domain, or under
the MIT license for whoever prefers one; its own text is beside it
(`src/third_party/stb_image-LICENSE.txt`).

**This is not `src/zyper.h`.** That one is Zyper, the mascot the launcher
draws, and its `zy_look` and `zy_frame` are the launcher's own. The SDK's
header is `zyper/zyper.h`, included as `<zyper/zyper.h>`, and the two are
never built into one program.

## What is here

| | |
|---|---|
| `include/zyper/zyper.h` | The API, with what each call does and the plan for the rest of level 1. |
| `include/zyper/tokens.h` | The system's design tokens as constants: each theme's colors, the type roles, the space, the shapes, the motion. Written by `make design` from the tables every other part of ZyperOS is drawn from. |
| `include/zyper/video.h`, `video/` | Video, a header and a library of their own (`libzyvideo.so.1`): H.264 and HEVC units in, a texture out ([docs/video.md](docs/video.md)). One file there knows the decoder, the system's FFmpeg; its names change with its versions, so an app never links it itself. |
| `src/` | `libzyper`: the screen, the buttons and the sticks, pause, resume and quit, an app's folders and saves; the system's look: the theme and the language, text, round shapes, button glyphs, the key legend, the question with two answers; what an app with files and pages needs: a typeface of its own, pictures, the keyboard, the status bar with the clock and the battery, the panel's size in millimeters, the motor, a list's cursor, a long line cut or sliding, the system's sounds, a pop-up line; and the card: the whole card for an app the player allowed it, the second card as it comes and goes, a card's room, the folder picker, and staying awake. |
| `src/zyper.map`, `abi/zyper-1.txt`, `video/zyvideo.map`, `abi/zyvideo-1.txt` | Each library's names under their level. A level only adds; `make check-sdk` and `make check-zyvideo` compare the built libraries with the lists. |
| `abi/needed-1.txt` | The system's libraries an app of the level may need without carrying them. `zyper check` holds every program and library of a pack to it. |
| `facts/<id>.txt` | Each handheld as an app is told it: its screen, its pad, each button's code, what is printed on it and its cap's shape, its sticks. Written by `make sdk-facts` from the launcher's profiles; the library reads the one the system names and links no table of handhelds. |
| `src/looks.h` | Every theme the system can wear, as numbers: each background and each accent. Written by `make sdk-facts` from the launcher's own arithmetic, so an app's colors are the launcher's. |
| `src/words.h`, `src/sizes.h` | The keyboard's own words (OK, Cursor, Cancel) and a size's units and decimal mark (KB, Go, a comma) in every language the system speaks. Written by `make sdk-facts` from the launcher's strings, so a word is translated once. |
| `src/cardnames.h` | The names at a card's top that are the system's, the BIOS file names the systems list, and the design each folder of a card wears. Written by `make sdk-facts` from the system's own tables. |
| `art-notice.txt` | Whose the system's art is. The SDK carries no picture of it: its build copies the stills beside a program on a computer (`build/art`), with this notice, and a handheld's system has its own. |
| `examples/` | Five whole small apps to read and to copy, each one `main.c` with its manifest, its icon, its words and its two pictures for the store ([The examples](#the-examples)). Each passes `zyper check --strict`. |

Level 1 so far is the core, the look, the parts a file manager and a book
reader need, the card, what the first app built on it found missing, and
the Details menu, the part that keeps the buttons' rule.
Sound through a call of its own comes in a
later piece; `zyper.h`'s first comment lists them, and none is a stub.

### The buttons' rule

A player learns a button once, on ZyperOS's own screens and in every app:
**A does the thing under the cursor, B goes back, and X is Details**, a short
menu for the item under the cursor, with Delete and Favorite inside it
where the app has them. MENU and SELECT stay the system's; an app that shows
a game another computer runs sends SELECT on to that game. No app gives X,
A or B another job, and its legend says the system's own word beside X
(`zy_details_word`, "Details" in the player's language).

| | |
|---|---|
| `zy_details` | The system's Details menu for an item, over the app's frame: a menu panel headed with the item's name, the app's own rows (six at the most, in Title Case), then the two rows the system names itself in the player's language: Favorite, with On or Off at its end, and Delete, last and in the warning's color. It returns the row, `ZY_DETAILS_FAVORITE`, `ZY_DETAILS_DELETE`, `ZY_DETAILS_CLOSED` (B, or X again) or `ZY_DETAILS_CUT` (a pause, a quit or the second card going out cut it short, as `zy_ask`). Taking a row only closes the menu: Delete has deleted nothing until the app has asked (`zy_ask`). A menu with no row is not shown and plays the deny sound. |
| `zy_details_word` | The word by X, "Details", as the system says it in the player's language: what an app's legend has beside X, so every app says the same word and none translates it. |
| `zy_details_menu`'s `values` | A value at the right end of a row of the app's own, as Favorite has its On or Off ("Bookmark", "On"): an array beside `rows`, NULL for a menu with none, so a plain menu stays one line. A row's words have the room its value leaves; too long for it they are set smaller, then slide under the cursor and are cut on the other rows. |
| `zy_details_menu`'s `note` | One thing said under the rows, for what a row cannot say: why a row the player looks for is not there ("ZyperOS keeps this folder."). Under a rule, in meta, wrapped to as many lines as it needs and never cut; no row, and no cursor on it. A note with no row is no menu and is not shown. |
| `zy_sheet_draw`, `zy_sheet_row_box` | The bottom sheet, for what the thing on the screen is set to, with that thing still in sight: a panel risen from the screen's foot over the app's own page, with a title, up to three lines, and rows with their values. Six rows are in sight; where there are more, a small triangle and a bar at the panel's side say so. It is a drawing and no loop: the app draws its page and then the sheet, and moves the cursor itself, so a row that changes the page shows at once what it changed. `zy_sheet_row_box` gives a row's place, for a value that is no word (Books' scale of text sizes). |
| More rows than the panel holds | Eight rows with a heading are more than a screen has room for under the header's place. The panel then shows a window of whole rows (six, fewer over a note) and the list goes round in it as the system's long menus do: a seam after the last row, the rows giving a row as the window moves, a small triangle over and under the window. A held direction stops at the list's end. |

### The examples

Each is a folder a maker copies: one `main.c` to read in one sitting, a
`zyper.manifest`, an icon with the script that draws it, `LICENSE`, its
words (`i18n/en.txt`), and its two pictures for the store, taken by a
script for the buttons (`shots.keys`, `make-shots.py`).

| | |
|---|---|
| `examples/hello-buttons/` | Every button drawn as the handheld prints it and lit while held, a count kept in the app's own folder, the status bar, a picture, the motor; X is Details, with Your Name (the keyboard) and Reset Count (a question) in it. |
| `examples/list-and-details/` | A list of plain data: the cursor going round on a press and stopping at the end when held, a long name sliding under the cursor, A for an item's page and B back, X for Details with a row of its own and its value (Tried, On or Off), Favorite and Delete, a heart on a favorite, a favorite's Details with no Delete and a note that says why, Delete asked first with the cursor on the safe answer, and a list with nothing left saying so in full. It saves its favorites, what was tried and what is gone. |
| `examples/saves/` | Settings and progress through a quit, a pause and a start: one small file, written at `ZY_EV_PAUSE` and `ZY_EV_QUIT` and only when something changed, its format's version in it, an older version's save brought up, and a damaged or a newer one never guessed at: the app starts clean, keeps the file's bytes and says so once. |
| `examples/network/` | `asks internet` with a reason, `zy_allowed` before any socket, one small text fetched on a thread of the app's own while every frame is drawn, and each state in words: not allowed, no network, nothing at the address, a slow answer, B to stop. Plain HTTP alone: its README says why HTTPS is not possible yet without a library in the pack, and which calls libzyper still lacks for it. `serve.py` is a server for this computer that makes each state. |
| `examples/video/` | One short clip with `zyper/video.h`: `zy_video_can` asked first and its no said in words, a unit put when its time has come, the last picture kept between two, A to pause and Start Over in Details. `make-clip.py` draws the clip. |

`make check-sdk` builds each with `-Werror`, drives it by scripts with no
window, and holds its saves and its pictures to what the script did; the
network one fetches from `serve.py` on this computer, never the internet.
The video one is `make check-zyvideo`'s to build and to drive, where FFmpeg's
development files are.

### The parts for files and pages

| | |
|---|---|
| `zy_font_open`, `zy_font_metrics`, `zy_font_measure`, `zy_font_break`, `zy_font_draw`, `zy_font_fit`, `zy_font_close` | A typeface of the app's own, from a TrueType or OpenType file of its pack or the system's, at any size up to 400 pixels an em, in bold and italic. Each glyph is drawn once into one texture a face, so a page of 2,000 letters is one draw; what the face lacks comes from the system's faces. |
| `zy_image_open`, `zy_image_open_file`, `zy_image_probe`, `zy_image_probe_bytes`, `zy_image_size`, `zy_image_draw`, `zy_image_close` | A PNG, a JPEG or a BMP as a texture, made no larger than asked as it is opened, drawn smooth or with sharp pixels. A picture's size is read from its header alone, in a file or in memory. |
| `zy_type` | The system's keyboard over the app's frame: a heading, a text, a name's rules, a suffix that is not typed, characters to refuse, a longest length, and a check that refuses a text with a line. |
| `zy_battery`, `zy_clock`, `zy_statusbar` | The battery's charge and the charger, the time of day as the player writes it, and both drawn where the system has them. |
| `zy_screen`'s `mm_w` and `mm_h`, `zy_mm` | The panel's lit area in millimeters, so a page's letters are the size the eye wants on every handheld. |
| `zy_rumble` | The motor, for an app that asks for it, at the player's own level. On a handheld the system runs it for the app, which only says what it wishes: a strength and a length, 5 s at the most. The system takes 20 wishes a second at the most, lets the motor run 10 s in a row and then half of the time, and stops it when the app is paused or ends. |
| `zy_scroll_press`, `zy_scroll_hold` | A list's cursor and window, moved as the system's lists move: round on a press, to the end when held. |
| `zy_text_fit` | A line in a place too narrow for it: cut with its sign, or sliding as a long name does under the cursor. |
| `zy_sound` | The system's own short sounds, in the player's voice. |
| `zy_popup` | A few words at the top that come and go by themselves. |
| `zy_keep_awake` | The handheld kept on through a timer or a long copy: Auto Off does not count while it is on and the app shows frames. |

### What a first real app found missing

| | |
|---|---|
| `ZY_KEYS`, `zy_time` | A script for the buttons in a run with no window: a line a step, a frame's number, a button down or up, a shot, a quit. With one, the library's clock counts frames and the keyboard is not read, so the same script draws the same frames. A frame is one round of the app's loop, shown or not, so an app that draws only when something changes is driven the same, needs no code for a script and has no call that says one runs. `zy_time` is that clock for an app's own motion. [docs/script.md](docs/script.md). |
| `ZY_ANSWER_CUT`, a notice | `zy_ask` says when a pause, a quit or the second card going out cut it short, which is no answer; with no `other` answer it is a notice with one answer ("OK"): one slab as wide as the two, with A's glyph before its word, and A and B both close it. |
| `zy_poll`'s queue | 256 button events wait between two reads, more than a pad keeps for a reader; past that the oldest go, said once on stderr. A question and the keyboard take every press made while they are open, give the app the release of a button it saw go down, and keep the system's other events for it. |
| `zy_legend_measure` | The legend's top for a set of hints before it is drawn: two rows on a square screen. Every other part that lays itself out has its measure (`zy_text_size`, `ZY_TEXT_MEASURE`, `zy_glyph_size`, `zy_font_measure`) or a fixed place the header gives (the status bar, the pop-up line). |
| `zy_glyph_on_accent` | A button's key on the accent's fill: the list's lit A. |
| `zy_lift` | What lifts a part off the ground, by the theme: a soft shadow of ink in the light one, light added in the dark one, in the system's three kinds. |
| `zy_line`, `zy_fill_poly` | A line with round ends, and a filled shape with no dent, with the smooth edges the round boxes have. |
| `zy_image_draw_round` | A picture with round corners: a cover, a thumbnail. |
| `ZY_TEXT_GAME_TITLE` | SemiBold at meta's size, the design's game-title: a name that stands out among lines in meta. |
| `ZY_FIT_SLIDE` | Every long line drawn with it slides, each by its own clock; the lines of one focus start together. |
| `zy_type` on a square screen | The system's keyboard whole, in the system's canvas of 1024 units across, never keys squeezed to the screen. |
| `ZY_TYPE_LINE`, `ZY_TYPE_LINE_ROOM` | The keyboard on a line of a text file: every character of the line stays, a tab and a control character too, each one step for the place and one press of delete, shown as a mark, as is a letter no face draws (an emoji). Up to 512 characters of four bytes; the field draws the part the place is in. A line with no room is refused whole (`zy_error`) and never cut. A plain text is typed as before, in the same panel. |
| `zy_typing`'s `above`, `below`, `number` | The line over the text and the line under it, dim, over and under the field, and the text's number before it: a line of a file stays among its neighbours while it is typed. The panel is taller by the two rows. Off unless set. |
| L2 and R2 with `ZY_TYPE_LINE` | On a line of a file, which may be 512 characters long, the place goes to the line's start and to its end, and the line under the keys names the two beside L1 and R1. In every other keyboard they do nothing, as in the system's own. |
| `zy_typing`'s `check` | The app's word on a text at Done: a text it refuses keeps the keyboard open with what was typed, and the one line that says why ("That name is taken.") stands under the keys in the warning's color, with the deny sound and no pop of the Done key, until the next press. A line wider than the keys is cut at their width, so give one short line. |

### What two apps found, once they were built on it

| | |
|---|---|
| `zy_card_top_kind` | What a name at a card's top is to an app, by the system's own table: open, a games root, kept (there, read, never written) or hidden (the system's own: not listed). A file manager lists a card's top by it and keeps no names of its own. `zy_card_own` is every name that is not open, with the system's folders of the player's files and the names Windows keeps. |
| `zy_card_top_check`, `zy_card_top_check_rename` | What `zy_card_top_make` or `zy_card_top_rename` would say of a name, with nothing asked and nothing changed: the same rule from the same table, and a look at the card. For a keyboard's `check`. It is a look, not a promise: the request's own result counts. |
| `zy_card_bios_optional` | Whether a listed BIOS name is a file its system runs without (`gba_bios.bin`, `bios.min`, `5200.rom`, `7800 BIOS (U).rom`, `bios_CD_E.bin`, `bios_CD_J.bin`, the DS's three): put and removed as any, and never shown as missing. |
| `ZY_EV_CARD_PROGRESS`, `zy_card_progress` | How far a BIOS file's copy is, in bytes, a few times a second while it runs. The 64 MB a file may have stay: they are what one request can take of the card. |
| `zy_image_open_art`, `zy_card_art` | The system's own pixel art, a design by its key (`GB`, `ROMS`, `BIOS`), opened from the system's files and never from a pack; and the key of the design a folder of a card wears (`Roms/Game Boy`, `Roms/gb` and `Save States/Game Boy` are `GB`), from the table the system's own screens draw from. |
| `zy_image_start`, `zy_image_start_file`, `zy_image_take`, `zy_image_cancel`, `ZY_EV_IMAGE` | A picture opened without a frame waiting for it: decoded on a thread of the library's own, given by an event, its texture made on the app's thread when it is taken. One at a time, the same refusals as `zy_image_open`. Eight may be started and not yet taken; a ninth `zy_image_start` says 0. An app that shows more pictures on a page than it keeps open keeps the ones the frame it draws shows, and starts the rest as those are taken: one that closes a picture the frame still shows to make room starts its pictures over without end. |
| `zy_send_can`, `zy_send`, `ZY_EV_SEND_DONE`, `zy_send_result_text` | Files and folders of the card sent to another handheld: the app names them, the system stops it, shows its own pages (which handheld, which app asks and what goes) and continues it, and one event says what came of it. 48 at the most, one send at a time. |
| `zy_moved` | "This is there now": an app says each file or folder it moved or renamed on a card, right after the move, and what the system keeps by a path follows it (a song's line in a playlist or in the favorites, its plays, an album's picture, how far a book or a video was played; a game's saves do not). True means taken, not true: the system proves the whole list once, after the app has ended, and leaves out a pair that is not so. No event, no wait; 4096 moves a run. Say every move: a run's list that lacks one (a move not said, more than 4096, a move through a hidden folder, the power gone while the app ran) is followed in none of its moves. |
| `zy_ca_file` | The file of the certificates the system trusts, for an app with `internet`: libcurl takes it as `CURLOPT_CAINFO`, and a TLS library the app carries takes it as its trusted authorities. On a computer the env `ZY_CA_FILE` names it, or the computer's own is found. |
| `zy_clock_set` | Whether the handheld's date is one somebody set. While it is not, every certificate fails its check, the right servers' too: an app says that the date and time are not set, and never turns the check off. |
| `zy_light`, `zy_light_has`, `ZY_LIGHT_DONE`, `ZY_LIGHT_CHEER` | The LEDs, for an app with `asks lights`: the app says what happened (a thing done, a thing to cheer) and the system shows it by the player's own LED settings, one sign a second at the most. An app drives no LED and picks no color. |
| `zy_lookup_start`, `zy_lookup_take`, `zy_lookup_cancel`, `ZY_EV_LOOKUP`, `zy_address` | A host name looked up without a frame waiting for it: on a thread of the library's own, answered by an event, as addresses that `connect` and `sendto` take. A lookup can be left at any time; four at once at the most. |
| `zy_net`, `ZY_EV_NET` | The network's state for what an app tells the player: not allowed, Wi-Fi off, on with no network, or up. An event when it changes. An app turns Wi-Fi neither on nor off. |
| `zy_net_wanted` | The app wants a network it has not got: the menu MENU opens over it has Turn On Wi-Fi under Continue while there is none. The press is the player's. False where there is no such menu, as on a computer: the app's words then name no button. |
| `zy_font_advances`, and `zy_font_measure` again | Every place in a run of text in one call. And a measure draws nothing now: a width is the face's own numbers, a glyph is drawn the first time it is drawn, and the plain letters of a face are kept in a table, so an app keeps no widths of its own. |
| `zy_font_prepare` | A run's letters made ready in a face before the page that shows them: drawn into the face's texture and given to the GPU, 8 new letters a call, true while more are left. For an app that sets pages ahead; below. |
| `zy_text_behind` | A whole Chinese or Japanese face of the pack behind the system's, so that a book's title or a song's name keeps the characters the system's own faces lack. |
| `zy_text_lines`, `zy_text_line_count` | A text wrapped to a few lines, its last line cut with the sign where the text goes on, and how many lines a text takes. |
| `zy_sliding` | Whether a line drawn with `ZY_FIT_SLIDE` slides, for an app that draws only when something changes. |
| `zy_can_pick` | Whether a folder picker is there, before a row offers one. |
| `zy_size_text` | A size as the system writes one, in the player's language: `212 KB`, `1,4 Go`, `2.0 TB`. |
| `zy_card_in_kind` | Why a folder one level into a card is read only where it is: a games root's ports, or the folder of a system whose games are programs the system runs with its own rights (`ZY_IN_PROGRAMS`: Java games, OpenBOR's games and its folder in Saves), which no app writes. The box refuses the write itself (`EROFS`); this is the reason, from the system's own table, so a file manager says "add these games with File Transfer or a card reader" and keeps no list of systems. |
| `zy_card_litter`, `zy_card_bios_dir` | Whether a name at a card's top is a computer's own (`System Volume Information`), shown only with hidden files; and the Bios folder's path as the card spells it, so no app writes its name. |
| `zy_mark`, and the script's `until`, `pause`, `resume` and `type` | A script that waits for what the app does on its own time, gives the two events of MENU's menu, and types a text into the keyboard whatever was in it. With no window, a scripted run waits for no panel. |
| `zy_ask` and `zy_type`, a given answer | An answer is the player's from the press: a quit or a pause while the panel leaves is the app's next event, and the answer stands. |
| `zy_error`, `ZY_DEBUG` | A refusal an app handles (a name the card does not take, a file that is no picture) is in `zy_error` alone; a fault is on stderr too. `ZY_DEBUG` puts every refusal there. |
| The stand-in card | Read only where a card is while the app is open, by its folders' modes, with the system's own names as empty folders: an app's check sees a kept folder without a `chmod` of its own. |

### The card

| | |
|---|---|
| `zy_dir(app, ZY_DIR_CARD)` | The whole card, for an app whose manifest says `asks card` and whose player said yes; for any other, its manifest's one folder. Of the whole card the top is read only, the system's own folders are empty, the folders the system runs programs from are read and never written, and every other folder is the app's ([docs/apps.md](../docs/apps.md), "The whole card"). |
| `zy_dir(app, ZY_DIR_CARD2)`, `ZY_EV_CARD` | The second card, on a handheld with a second slot, while it is in: a path, or NULL. The event says when it went in or came out. |
| `zy_card_room` | A card's size and its free room, in bytes. |
| `zy_card_top_make`, `zy_card_top_rename`, `zy_card_top_remove` | What an app may not do at a card's top by its own hand, asked of the system: a folder made, a folder or a loose file renamed, an empty folder or a loose file removed. Never under a name that is ZyperOS's, never a link, never over something. A folder made or renamed is the app's to write at once. |
| `zy_card_bios_put`, `zy_card_bios_remove` | A file copied into the system card's Bios under a name a system lists as its BIOS, and one removed. Never a program, 64 MB at the most, whole or not there. |
| `ZY_EV_CARD_DONE`, `zy_card_result` | None of those five waits for the card: each returns the request's number, or 0 for what the library knows at once (`zy_card_refused` says which), and the result comes as this event on a later round of the loop, one request at a time. `zy_card_result_text` is a result's words for a log. |
| `zy_card_own`, `zy_card_bios_known`, `zy_card_bios_list` | Whether a name at a card's top is ZyperOS's, whether a name is a BIOS a system lists, and the list itself with the system each is for and whether the card has it: answered by the library, so an app keeps no list of either. |
| `zy_pick_folder`, `zy_picked` | The system's folder picker, for files kept somewhere else: the app ends, the player chooses, the app starts again with the folder among its picked ones, four at most. |

## Build it and run the example on a computer

It needs a C compiler, pkg-config, SDL2 and SDL2_ttf (`brew install
pkg-config sdl2 sdl2_ttf`, or `sudo apt install pkg-config libsdl2-dev
libsdl2-ttf-dev`).

```sh
make -C sdk                  # or `make sdk` from the repository's top
sdk/build/hello-buttons
```

The other examples are run from their own folders, as an app of yours is:
`cd sdk/examples/list-and-details && zyper run` (`zyper` is in `sdk/bin`).

The keyboard is the buttons, as in ZyperOS's desk mode: the arrows are the
d-pad, X and Z are A and B, S and A are X and Y, Q W E R are L1 R1 L2 R2,
Return is START, Right Shift or Backspace is SELECT. The app's own folder
and its cache are beside the program, under a name no pack's file has
(`sdk/build/.zyper/data`, `sdk/build/.zyper/cache`): a pack's own read-only
files are often in a `data/` folder there, and a save never meets one. Its
card is `media/<Folder>`. An app that asks for the whole card has a
stand-in for it, `.zyper/card`, and for the second card `.zyper/card2`
where that folder is there or `ZY_CARD2` says `in` or `out` (under `zyper
run`: `build/card`, `build/card2`, `--card2 in|out`); the same names are
the system's there, and what the app asks changed at its top and in Bios
is done there by the same rules. While the app is open the stand-in is read
only where a card is (its top, Bios, Emulators, a games root's own top, its
Ports and the folders of the systems whose games are programs, as
`zy_card_in_kind` names them, with `Saves/openbor`), by its folders' modes, and the system's own names are there as
empty folders; closing the app gives every write bit back. The system's faces are beside it too (`sdk/build/fonts`, copied
from `design/fonts`), its art (`sdk/build/art`, the stills of
`design/systems/system-icons` with the notice that says whose they are),
and the example's words (`sdk/build/i18n`).

To see it as one handheld, give it that handheld's facts: its screen's
pixels and shape, and its buttons as printed. The look is said the same
way.

```sh
ZY_FACTS=sdk/facts/r36s.txt sdk/build/hello-buttons
ZY_THEME=dark ZY_ACCENT=blue ZY_LANG=pt-BR sdk/build/hello-buttons
```

For a run with nobody at the buttons, a script is the buttons
([docs/script.md](docs/script.md)):

```sh
printf '20 A press\n+10 shot counted\n+1 quit\n' > count.keys
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
    ZY_KEYS=count.keys ZY_SHOTS=. sdk/build/hello-buttons
```

For a picture with no window, on a machine with no screen:

```sh
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
    ZY_FACTS=sdk/facts/pixel2.txt ZY_SHOT=hello.bmp:1 sdk/build/hello-buttons
```

`ZY_SHOT=FILE.bmp:N` writes the Nth frame the app shows as it shows it, and
the app goes on. The picture is the handheld's own pixels. A computer has no
battery and its clock moves, so a picture has two stand-ins for the status
bar: `ZY_BATTERY=82` (or `82+` on a charger) and `ZY_TIME=10:08`.

## What an app is given when it starts

On a handheld the system starts every app in its box (`tools/zyrun.c`) and
says what it has through the environment. `libzyper` reads it; an app asks
`zy_dir`, `zy_allowed` and the rest.

| Variable | What it is |
|---|---|
| `ZY_FACTS` | The facts file of the handheld it runs on. Not set: `/usr/share/zyperos/sdk/facts/default.txt`, the image's own handheld; on a computer, a 4:3 screen of 1024 x 768 with every button. |
| `ZY_APP_DIR` | The pack, read only (`/app`). Its `zyper.manifest` is there, and its `folder` line names the card folder, `/media/<Folder>`. |
| `ZY_DATA_DIR` | The app's own folder (`/data`): `zy_save` and `zy_load`. |
| `ZY_CACHE_DIR` | Its cache (`/cache`). |
| `ZY_ALLOWED` | What the player allowed it: `rumble`, `lights`, `internet`, `card`, `folder`, with spaces between them. |
| `ZY_SEND` | On a computer: `sent`, `part`, `none` or `refused`, the end every `zy_send` gets. Unset, `zy_send_can` says no. |
| `ZY_CA_FILE` | The certificates file `zy_ca_file` gives. On a handheld the system sets it for an app with `internet`. |
| `ZY_LIGHTS` | The pipe `zy_light` writes its signs into. On a handheld the system sets it for an app with `lights`. |
| `ZY_NET_WANTED` | The file `zy_net_wanted` makes and takes away. On a handheld the system sets it for an app with `internet`. |
| `ZY_NET_STATE` | `off`, `down` or `up`: the state `zy_net` says, to try each of an app's screens on a computer. |
| `ZY_PICKED` | The folders the player picked for it, by their names under `/media`, the newest last, a `/` between them. |
| `ZY_PICKER` | `1` where whoever started the app shows the system's folder picker when it asks (`zy_pick_folder`). Not set: there is none to ask for. |
| `ZY_AWAKE` | The file an app says it is to be kept awake by (`zy_keep_awake`): the library moves its time while the wish is on and frames are shown. Not set: nobody listens. |
| `ZY_RUMBLE` | The pipe an app that was allowed the motor writes its wishes into (`zy_rumble`); the system reads it and runs the motor. Not set: no system runs it, and the library runs a pad's motor itself where it can write the pad, as on a computer. |
| `ZY_MEDIA_DIR` | For a check: another folder than `/media` for the card's folders. |
| `ZY_THEME` | The theme that is on: `light` or `dark`. Not set: `light`. |
| `ZY_TONE` | That theme's background, MENU > Display > Theme's: `warm`, `neutral` or `cool` for light, `black`, `deepblue` or `darkgrey` for dark. Not set: the first. |
| `ZY_ACCENT` | The player's accent: `lime`, `green`, `teal`, `blue`, `purple`, `pink`, `red`, `orange`, `yellow` or `silver`. Not set: `lime`. |
| `ZY_LANG` | The player's language as the system names it: `en`, `zh-Hans`, `es`, `pt-BR`, `fr`, `de`, `ja`, `it`, `vi`, `ko`. Not set: `en`. |
| `ZY_CLOCK` | How the player writes the time: `12` or `24`. Not set: `24`. |
| `TZ` | The player's time zone, `America/Sao_Paulo`: the C library's own variable, so `localtime_r` is the player's time with nothing asked for. Not set: UTC on a handheld. |
| `ZY_SOUNDS` | The folder of the player's voice of the system's sounds, one WAV a sound (`move.wav`, `accept.wav`, `back.wav`, `deny.wav`, `edge.wav`, `reward.wav`). Not set: no sounds. |
| `ZY_SOUND_LEVEL` | How loud they are, 0 to 100. Not set, or 0: no sounds. |
| `ZY_RUMBLE_LEVEL` | The player's level for the motor as the app started, 0 to 100 percent of what an app asks: what an app may show. On a handheld the system reads the level itself at each run. Not set: 100. |
| `ZY_PAUSED` | The same pipe as `ZY_RUMBLE`'s, for every app: where the library says that the app has taken a pause, so the system need not wait for it. Not set: nothing is said, and the system stops the app after its 100 ms. |
| `ZY_BATTERY_ICON` | The player's battery icon: `bars` draws the battery with no number in it. Not set: its charge in it. |
| `ZY_FONTS` | The folder of the system's faces (`menu.ttf`, `title.ttf`, and the Chinese, Japanese and Korean ones beside them). Not set: `/usr/share/zyperos/card/ZyperOS`, the image's own copy, which the box has read only; on a computer, `fonts/` beside the program. |
| `ZY_ART` | The folder of the system's art, a design a file (`GB-still.png`): what `zy_image_open_art` opens. Not set: `/usr/share/zyperos/card/ZyperOS/system-icons`, the image's own copy, read only in the box; on a computer, `art/` beside the program. |
| `ZY_DEBUG` | Any value but `0`: every refusal's sentence on stderr, as a fault's always is, and a line for each frame that drew letters for the first time or gave the GPU a texture, with their number and their time. Not set: a refusal is in `zy_error` alone. |
| `ZY_SHOT` | `FILE.bmp:N`: a picture of the Nth frame, for a check or a catalog. |
| `ZY_KEYS`, `ZY_SHOTS` | A script for the buttons, and the folder its shots go to ([docs/script.md](docs/script.md)). On a handheld it is read only from a file system the app has read only, outside its pack: the system gives it, never an app. |
| `ZY_CARD_ASK`, `ZY_CARD_SAID` | On a handheld, for an app with the card permission: the two pipes it asks the system for a change at a card's top or in Bios by, and is answered by. The library writes the one and reads the other; an app calls `zy_card_top_make` and its like. |
| `ZY_CARD2`, `ZY_CARDS_DIR`, `ZY_CARD_ROOM` | On a computer: `in` or `out`, how the stand-in's second card starts; the folder the stand-in's `card` and `card2` are in, where whoever starts the app says its folders (`zyper run`); and `TOTAL,FREE` in bytes, what `zy_card_room` says, for a check. |
| `ZY_BATTERY`, `ZY_TIME` | For that picture on a computer: the battery (`82`, `82+` on a charger) and the time of day (`10:08`) the status bar shows. |

And three signals, which `zy_poll` gives as events: `SIGUSR1` is
`ZY_EV_PAUSE` (the system stops the app once it has shown its next frame, 100 ms later at the most), `SIGCONT` is
`ZY_EV_RESUME`, `SIGTERM` is `ZY_EV_QUIT` (2 s to save and leave).

An app keeps its own progress. The system has no save state for an app: the
menu that MENU opens over one has Continue and Quit, and no Save State. What
the player must find again after a quit goes into the app's data folder with
`zy_save`, at `ZY_EV_PAUSE` and at `ZY_EV_QUIT` and whenever it changes
(`examples/saves/`). The folder stays through an update, and goes when the
player removes the app.

## Drawing

`zy_renderer` is SDL2's renderer on OpenGL ES 2, in step with the panel.
The picture is landscape on every handheld. Lay out in the canvas's units
(`zy_screen_of`: 768 high, as wide as the panel's shape makes it, 24 units
of safe room at each edge) and multiply by `scale` for pixels, or call
`zy_px`.

### A page's first draw

A letter is drawn into its face's texture the first time it is drawn, and
not when it is measured. That first draw is its outline made into pixels,
about a third of a millisecond on a handheld, and a page that shows a face
for the first time has sixty of them in the one frame of its turn: a
frame of 25 ms more than the others. An app that reads ahead, setting the
next pages while a page stands, has the time for it before: in its rounds
that show nothing it calls `zy_font_prepare(font, text, n)` with the next
page's text, for each face the page uses, until it says false. Each call
makes 8 new letters at the most (two or three milliseconds on a handheld)
and gives them to the GPU in one piece; a call for letters that are ready
does nothing. The page then draws with nothing made in its frame, the
same picture. An app that does not prepare draws right all the same: its
first page in a face is the long frame. `ZY_DEBUG=1` says which frame paid
for what: a line a frame that drew letters for the first time or gave the
GPU a texture, with their number and their time, and a line of its own for
a round that showed no frame.

## The system's look

An app that looks like the system is drawn from the same parts, and each
takes its places in units:

| | |
|---|---|
| `zy_theme_of` | The theme that is on, a color a role (`ground`, `surface`, `text`, `accent` ...), with the player's own accent and background. Draw by role and the app follows the theme. |
| `<zyper/tokens.h>` | The numbers: `ZY_TYPE_*` and `ZY_LINE_*`, the space scale `ZY_SPACE_1` to `7` and its roles (`ZY_MARGIN`, `ZY_INSET`, `ZY_FOOT_GAP`), the radii, `ZY_MS_*` and the curve each moves on (`zy_ease`). |
| `zy_text`, `zy_text_size`, `zy_text_box` | Lexend in the system's sizes, on whole pixels; a box of words wraps and says its height. Chinese, Japanese and Korean are drawn in the system's faces for them. |
| `zy_lang`, `zy_tr` | The player's language, and the app's own words in it: `i18n/<language>.txt` in the pack, `key = text` a line, falling back to `en.txt` and then to the key. |
| `zy_fill_round`, `zy_ring`, `zy_line`, `zy_fill_poly` | A box with round corners (a pill, a disc), a part of a ring (a wait ring), a line and a filled shape, with smooth edges. |
| `zy_lift` | The system's lift under a card, a thumbnail or a panel: a shadow in the light theme, light in the dark one. |
| `zy_glyph`, `zy_glyph_size`, `zy_glyph_on_accent` | A button as this handheld prints it: a round key with its letter or its mark, a pill with its word, the d-pad with an arm marked; and a key on the accent's fill. |
| `zy_legend`, `zy_legend_measure` | The keys at the screen's foot: a glyph and a word each, where the system puts them, and how high they stand before they are drawn. |
| `zy_ask` | The question with two answers, or the notice with one answer, over the app's frame: the safe answer under the cursor and on B; a notice's one slab under the cursor, closed by A and by B. A pause, a quit or the second card going out while it is open cuts it short (`ZY_ANSWER_CUT`) and is the app's next event. |

These draw with `zy_renderer`. An app with a context of its own
(`ZY_OWN_GL`) has the theme, the language and the sizes, and draws its own.

For OpenGL ES 2 of your own, open with `.flags = ZY_OWN_GL`: `zy_open`
makes the window for an ES 2.0 context and no renderer, you make the
context with `SDL_GL_CreateContext(zy_window(app))`, and `zy_present` swaps.

## A pack

`examples/hello-buttons/pack.sh PROGRAM [LIBZYPER]` makes
`hello-buttons-1.zyper` from a program built for the handheld, with its
words (`i18n/`), where `mksquashfs` is installed. `build-native/zypack-check FILE` (`make
check-zypack` builds it) reads a `zyper.manifest` as the handheld does and
says what is wrong with it.

## zyper, the maker's command

`bin/zyper` is what a maker types: a new app from `template/`, its build
for this computer and for the handhelds, a run here as any handheld, what
the catalog checks, the pack, and a push to a handheld in Developer Mode.
It is a shell script, with no Makefile to write for an app.

```sh
export PATH="$PWD/sdk/bin:$PATH"
zyper new "Lantern Run"
cd lantern-run
zyper run --as pixel2
zyper check
```

[docs/](docs/README.md) starts from nothing: ten minutes to an app in a
window, each command whole, the pack and the manifest in a maker's words,
what the catalog checks, and how to try an app on a handheld.

| | |
|---|---|
| `bin/zyper`, `bin/zyper-read.py`, `bin/zyper-parts.py` | The command, the reader it checks an icon and a program with, and the one that reads what `parts/` says of the libraries an app carries as source ([docs/libraries.md](docs/libraries.md)). |
| `template/` | What `zyper new` copies: a small app that opens, draws, pauses, quits and saves. |
| `licenses.txt` | The open licenses a manifest may name, by their SPDX names. |
| `docs/` | The maker's pages. |

`make check-sdk-zyper` holds the command to all of it, with stand-ins for
the handhelds' compiler, `mksquashfs`, `ssh` and the handheld.
