CHECKS += check-sdk
#@ handhelds
#| the app SDK (`sdk/`, under the MIT license): the header and the library an app is written
#| against, with its example. `sdk/facts/<id>.txt`, each handheld as an app is told it (its screen,
#| its pad, each button's code, printed label and cap, its sticks), is what its profile says (`make
#| sdk-facts`, `tools/sdkfacts.c`), one file a handheld in `config/handhelds` and no other;
#| `sdk/src/looks.h`, every theme, background tone and accent as numbers, is what `src/look.c` works
#| out (`tools/sdklook.c`; each color to one step a channel, the rest exactly), and
#| `sdk/include/zyper/tokens.h` what `design/tools/designdef.py` writes, and `sdk/src/words.h`, its
#| keyboard's words in every language, what `res/strings/keyboard.txt` says (`tools/sdkwords.py`),
#| with its Details menu's Favorite, On, Off and Delete as `controls.txt`, `menu.txt` and `gamemenu.txt`
#| say them for a game's details,
#| and `sdk/src/sizes.h`, a size's units and decimal mark, what `res/strings/sysmenu.txt` and
#| `menu.txt` say; each design of the system's art has its still where the payload takes it from,
#| libzyper looks for it in the image's copy, which the box has read only, and `sdk/` carries no
#| copy of it, only the notice its build copies beside the stills; every name libzyper reads from
#| the environment is in `zyper.h`'s list and in `sdk/README.md`'s table;
#| every source file under `sdk/` says MIT, none includes a file from outside it or says GPL, and no
#| code there names a handheld; what it carries of another project is `stb_image.h` alone
#| (`sdk/src/third_party/`), byte for byte as published, with its license beside it and named in
#| `THIRD-PARTY-LICENSES.md`, built into one file with its PNG, JPEG and BMP readers alone; `libzyper`, `hello-buttons` and the examples beside it build on this computer with `-Werror`, and
#| `zyper.h` and `tokens.h` are read alone as C99 and as C++; `sdk/src/zyper.map` lists the names of
#| `sdk/abi/zyper-1.txt` and `sdk/abi/zyper-2.txt`. Linux keeps `libzyper.so.1`, the original exports
#| and the earlier sheet imports. New sheet calls link under `ZYPER_2`. `SDK_ABI_HISTORY` adds the
#| historical Linux clients. The library itself with no window (`tools/sdk-check.c`): a level it
#| does not have refused in words, the screen in pixels and in units, the buttons as printed and
#| what the handheld has, key presses as button events in their order and the state, the pad's
#| reports by each handheld's own codes with the system's dropped, a d-pad that is a hat, a stick's
#| dead middle and full push, PAUSE, RESUME and QUIT from signals sent to itself, the folders from
#| the environment and beside the program, a save read back, a name that is no plain file name
#| refused, a save that fails half way leaving the file as it was, what the app is allowed, and the
#| signals given back; the look: the theme, its background and its accent from the environment and
#| the first of each as `tokens.h` has them, the language and the app's own words with their
#| fallbacks (the language's file, its first part's, English's, the key), each type role's size the
#| same each time and drawn, no typeface said in words, a box of words that grows a line at a time
#| with its words and is drawn as tall as measured, a round box and a part of a ring where they
#| belong and nowhere else, a glyph for every button of every facts file at rest and pressed in its
#| box and nothing for a button a handheld lacks, each one's legend on its foot, the question's
#| answers by A and by B with the cursor going round and long answers one over the other, a QUIT
#| and a PAUSE that come while it is open cutting it short (`ZY_ANSWER_CUT`) and kept as the app's
#| next event, and the renderer holding the app's frame after it, and `zy_present` keeping 16 ms a frame where SDL's own drawing has no panel
#| to wait for; pictures (`ZY_SHOT`): the open question's frame with the panel and the
#| scrim in it, and the example on a 4:3, a 16:9 and a 1:1 handheld, each the handheld's own size
#| and no flat color; what a file manager and a book reader need: `zy_screen` grown at its end with
#| every older field where it was, and the panel's millimeters from the facts; a typeface of the
#| app's own, the system's or a file's, measured as wide as it is drawn, a style made from a file's
#| outlines, a character a file lacks drawn from the system's faces, each letter of the library's
#| own words in every language the system speaks drawn by a system face (in a role's line and in
#| `zy_font`), a file's name in Cyrillic too with the system in English, a line of a longer text broken
#| at a space, at a new line, at a Japanese character and inside a word too wide, where a line may
#| break between two letters or marks the launcher's own (`src/linebreak.c`), and a page of
#| 640 x 480 with 2,000 glyphs drawn in under 4 ms by SDL's own drawing; a line too long for its
#| place cut with its sign or sliding, never outside the place; pictures: a PNG, a baseline and a
#| progressive JPEG and a BMP opened whole and smaller with their colors, from bytes and from a
#| file, a file's size from its header alone, each cut short at every seventh byte, a header over
#| 8192 pixels a side or 64 megapixels refused before it is decoded, three thousand changed
#| copies of each opened by the decoder alone under the address and undefined-behavior sanitizers,
#| and the decoder's memory held to what a picture's header can need: a PNG of 1 x 1 whose data
#| inflates to 200 MB, and one whose data says it is a gigabyte long, refused in words with a few
#| megabytes held at the most and none after (`tools/sdk-check.fuzz.c`), the decoder's vector code
#| and its plain C both, built with `-fwrapv` as `sdk/Makefile` and `mk/cross.mk` build the library,
#| so a damaged JPEG's sums wrap and are never undefined; the keyboard driven by key events: a word typed, deleted and
#| accepted, the capitals, the symbols and the action row, the place walked, SELECT and B on an
#| empty field leaving with the text as it was, a pause and a quit kept as the app's next event, a
#| name without the signs no card takes, the app's own refused characters, the most characters, the
#| suffix out of the text, and its picture in both themes on a 4:3, a 16:9 and a 1:1 screen, on the
#| last the system's keyboard whole in the system's canvas of 1024 units across; the keyboard on
#| a line of a text file (`ZY_TYPE_LINE`): a line with an accent, a tab, a Chinese letter and an
#| emoji back byte for byte, delete and the place taking each as one, a line of 600 characters
#| whole and typed in at both ends, 512 characters of four bytes and no letter more, a line with
#| more than the room refused whole and never cut, L2 and R2 to the line's start and end, a
#| plain text typed as before (no tab, its first 511 bytes, L2 and R2 doing nothing, the same
#| panel with the new fields zero), and the lines of context: the line over the field and the
#| line under it dim with their numbers, the panel taller for them, and a letter that no face
#| draws shown as the mark in a line's field; the battery
#| from a folder of supplies (the first of the handheld's own, the one the facts name, a charger
#| that is in), none on a computer, the clock in 12 and 24 hours, and the status bar's clock and
#| battery in their corners with its pictures; the motor refused without the permission, without a
#| motor and with the player's level at Off; and the motor run by the system (`ZY_RUMBLE`, a pipe
#| of the check's): false with nobody reading it, then one record of 4 bytes a wish, which the
#| system's own reader (`tools/pkrumble.c`) takes for a run at the level it read itself, a
#| strength over 1 and a length over 5 s held to both, a stop written at a strength of 0, at a
#| pause and at `zy_close`, false and never a wait once the pipe is full, and no SIGPIPE to the
#| app when its reader has gone; a list's cursor going round on a press, stopping at
#| the end when held, and its window; the pop-up line drawn by `zy_present` and gone after its
#| hold; the system's sounds opened on a thread of their own and mixed, and none without
#| `ZY_SOUNDS`; the card as the box gives it (a folder of the check's for /media): its manifest's
#| folder without the card permission and the whole card with it, a card's room, the folders the
#| player picked in `ZY_PICKED`'s order, the second card in and out by its place's filesystem with
#| `ZY_EV_CARD` once each and no more often than twice a second, `zy_pick_folder` doing nothing
#| where no picker is and ending the app with its status and its request where one is, and
#| `zy_keep_awake` moving the system's file only with the wish on and a frame shown, every 10 s at
#| the most; `zy_net_wanted`'s file there while the wish is on and gone with it and with the app, none
#| without the internet permission; on a computer its own folder and its cache under `.zyper/`, where a save never meets
#| a pack's own `data/` file; what a first real app found missing: a script for the buttons
#| (`ZY_KEYS`) read into steps, fourteen with a line that is no step refused with the line's
#| number, read from anywhere on a computer and on a handheld only from a file system that is read
#| only, each step given as its frame is made, `zy_time` counting frames, the keyboard not read, a
#| shot written, more presses in one frame than the queue holds all given, and the same script
#| drawing the same frames byte for byte in a run that took longer; 256 button events between two
#| reads with the oldest dropped past that and said once; a question giving the app the release of
#| a button it saw go down and never the release of one pressed in it, cut short by the second
#| card going out, keeping `ZY_EV_RESUME` for the app, and the keyboard the same; the notice with
#| one answer by A and by B; `zy_legend_measure` drawing nothing and saying the top `zy_legend`
#| draws from, one row on a 4:3 screen and two on a 1:1 one; `zy_glyph_on_accent` in its box on an
#| untouched fill; `zy_lift`'s shadow in the light theme and its light in the dark one, each no
#| further than its tokens say; `zy_line` and `zy_fill_poly` where they belong and nowhere else;
#| `zy_image_draw_round`'s corners cut and its middle the picture's own; `ZY_TEXT_GAME_TITLE` at
#| meta's size in SemiBold; two long lines sliding together with a third on a clock of its own;
#| and the keyboard's `check` asked at each Done, a text it refuses kept with its line in the
#| warning's color inside the keys' width on a 4:3 and a 1:1 screen, gone at the next press, a
#| longer line cut there, and nothing asked of it where the player left; what the system changes on
#| a card: `sdk/src/cardnames.h` what `tools/cardgen.py` writes, `zy_card_own` and the library's
#| rule for a name the system's own answer for each of 80 names, its list of BIOS names the
#| system's; on the stand-in of a computer (`.zyper/card`, `.zyper/card2`, `ZY_CARD2`,
#| `ZY_CARDS_DIR`, `ZY_CARD_ROOM`) each of `zy_card_top_make`, `_rename`, `_remove`,
#| `zy_card_bios_put` and `_remove` returning at once with its number, its result the event
#| `ZY_EV_CARD_DONE` on a later round and never in the one it was asked in, a second call
#| meanwhile 0 and busy, 0 at once with its reason for a name that is ZyperOS's or that no card
#| takes, a name that is no BIOS, a file on none of the app's cards, a card that is out and an app
#| with no card permission, a result held while a question is open, a script's `card2 in` and
#| `card2 out` one `ZY_EV_CARD` each; and on a handheld's two pipes the request the system's own
#| reader takes (`src/cardask.c`), no event before the answer, an answer for another number none,
#| one read in two pieces, a path that does not fit refused whole; a script on a screen that
#| stands still: an app that shows a frame only after an event ends at the frame the script
#| names, a round that shows nothing counted as one frame with `zy_time` moving in it, its shot
#| the picture last shown, the same bytes twice, an app that shows every frame counted as before,
#| a mixed one the same, three events read with four calls one frame, and a question opened in a
#| round in place of its frame with the steps after it at their own frames; what two real apps
#| found: `until NAME [MOST]`, `pause`, `resume` and `type TEXT` read into steps and nine lines
#| that are none refused, `zy_mark` nothing without a script, 300 frames of a scripted run with no
#| window in under half a panel's pace, a mark that came before its `until` taken at once and one
#| that comes twenty rounds later waited for with the frame and `zy_time` standing still, the
#| steps after it at the same frames and its shot the same bytes, a mark that does not come and a
#| text for a keyboard that is not open ending the example with the status 87 and the script's
#| line, `pause` and `resume` as the two events with a held button read up after, `type` putting
#| a text into a field of any length, leaving out what the keyboard refuses, and emptying it; a
#| quit or a pause at each frame an answer presses in and the panel leaves, and at each frame the
#| keyboard leaves after Done, with the answer or the text kept and the event the app's next, and
#| one before the press no answer; `type TEXT`, Done and `until` with no frames between, and the
#| same under a question's answer: the modal leaves by the script's clock, the wait begins once
#| the screen is the app's, and a run that waited 25 rounds has the events at the frames and the
#| shot the bytes of one that did not, its picture moving by `zy_time`; a press written over an
#| `until` let go in the round after the wait began, and a button held on purpose kept down;
#| `zy_lift`'s light just off a card's rim what the system's glow
#| gives there from the tokens, to 2 levels, for its three kinds, and a card's as strong as the
#| launcher's own lifted card is in its picture, to 8; `zy_text_line_count` the lines
#| `zy_text_box` has, `zy_text_lines` two of them with nothing under them, the last cut with the
#| sign, and the box's own picture where every line fits; `zy_sliding` false for a line that fits
#| or is cut and true while a long one slides; 40,000 words of `docs/guide.md` measured a word a
#| call with no glyph drawn and each pair of plain letters asked of the face once, the first 1000
#| measures of a face just opened in under 100 ms, `zy_font_advances` every place of a word and
#| of a run with the same widths and lines, and a glyph drawn into the atlas the first time it
#| is drawn; a page's first draw in a face: with nothing prepared it draws right and makes each
#| letter in its frame, which `ZY_DEBUG` says in one line with the count, and drawn again it makes
#| none and has no line; `zy_font_prepare` 8 new letters a call at the most with one piece of the
#| atlas to the GPU, true while more are left, and the page drawn after it making no glyph and
#| giving the GPU nothing in its frame, the same picture byte for byte, a second call nothing; a
#| picture started: its event on a later round and the picture `zy_image_open`
#| gives, from bytes that are the app's again at once and from a file, a PNG cut in half, bytes
#| that are none and a file that is not there each refused by its event with stderr quiet, a
#| ninth refused at once, one cancelled with no event, the rest in their order, and a quit while
#| four are decoded; `zy_size_text` for 17 sizes in English, French and Portuguese, to terabytes
#| from 1000 GB on, the launcher's own rule (`src/sizetext.h`) number and unit for 29,000 sizes
#| from 0 bytes to 18 EB and round every step of the unit, and no half of one where there is no
#| room; `zy_can_pick` false on a computer and true only where the
#| system shows the picker; eleven refused calls each with its sentence in `zy_error` and not a
#| byte on stderr, each on stderr with `ZY_DEBUG`, and a fault said with no switch;
#| `zy_card_top_kind` the layer the box gives a folder of that name for each of 44 names
#| (`src/zyrun.c`'s own answer) and `zy_card_own` every name that is not open with the system's
#| folders and Windows's names; `zy_card_litter` the table's folder of a computer's own, open to
#| the box and nobody's to take; `zy_card_bios_dir` the Bios folder as the card spells it and as
#| the system makes it where there is none; `zy_card_bios_optional` the nine names a system runs without,
#| each one the system's doer takes; the stand-in with the system's own names as empty folders
#| and read only by its modes at its top, in Bios with what is in it, in Emulators, at a games
#| root's own top and in its ports, a system's folder of games the app's, and every write bit
#| back once the app is closed; `zy_card_top_check` saying of each of those names what
#| `zy_card_top_make` then says with nothing made, `zy_card_top_check_rename` a rename's own
#| rule, and a name taken between the look and the request with the request's result; a BIOS
#| file of 9 MB put on the stand-in with `ZY_EV_CARD_PROGRESS` on the way, each further on and
#| none sooner than 250 ms after the last, and a short one with none; on a handheld's pipe the
#| system's own record of how far a copy is (`src/cardask.c`) as that event and
#| `zy_card_progress`'s bytes, one for another number none, one read in two pieces, and bytes
#| that start no record read past; the system's art: a design opened by its key in any case, 128
#| pixels square, the same picture in both themes, a key that is none refused with stderr quiet
#| and a folder without the picture a fault; `zy_card_art` for a shelf's folder under its own
#| name and under EmulationStation's, in Save States as in the games root and in no other of the
#| card's folders, the card's own folders, NULL for any other folder, one
#| deeper in and a path outside the card, the second card's games root its top or its folder
#| named roms, and the same answers for the paths a box gives; the Details menu (`zy_details`), what X
#| opens for the item under the cursor: A taking the row under the cursor, which starts on the
#| first, the app's own rows by their numbers and under them the system's Favorite and Delete, Up
#| from the first row round to Delete, Down held stopping at the last row, B and X again closing it
#| with nothing chosen, a quit or a pause cutting it short (`ZY_DETAILS_CUT`) and kept as the app's
#| next event, a row taken standing through a quit or a pause at each frame the panel leaves, a
#| menu with no row not shown, a row with no words refused in
#| words, its picture the system's menu panel in the screen's middle over the scrim with the
#| accent's fill on the row under the cursor alone and Delete in the warning's color until the
#| cursor is on it, the renderer holding the app's frame after it, and its words the launcher's
#| own in the player's language; its rows, its window and its note: 1, 6 and 8 rows on a 4:3, a
#| 16:9 and a 1:1 screen, each the menu panel where the panel's rule puts it (`ZY_PANEL_W` or the
#| screen less its insets, never over the header's place, never under the inset), every row in
#| sight to six and past that a window of six with the more triangle over it and one under it
#| (`ZY_MORE_W`, `ZY_MORE_H`), the window still until the cursor is at its last row and then a
#| row a press with the fill at its foot, the list going round in it over a seam, the rows giving
#| with nothing of one outside the window, a held Down stopping at Delete, and 7 rows of the
#| app's own refused (`ZY_DETAILS_ROWS` is 6); a note under the rows' rule in text-dim that takes
#| no cursor, three lines of German on the square screen each drawn and none cut, a note with 8
#| rows over a shorter window with the triangle's room over its rule, a note with no row not
#| shown, and one so long that no row would be in sight refused whole; a value on one row of
#| the app's own on the three shapes, at the row's right end as Favorite's On or Off is, and
#| words too long for the room a value leaves sliding in that room under the cursor and cut
#| off it; the bottom sheet (`zy_sheet_draw`) in pixels on the three shapes: the launcher's
#| measures from both sides with its foot the screen's and the accent's fill on the cursor's row
#| alone, a seventh row bringing the bar at its right side, the thumb six sevenths of it and at the
#| end the cursor is at, with the more mark on the side with more, and six rows neither; its window
#| still until the cursor leaves it, a row's place given for a value the app draws and none for a
#| row out of sight, the rise from `ZY_BOTTOM_RISE` under its place in `ZY_MS_MOVE` with
#| `zy_sliding` true for that long, the frame's one reading of the clock (`now`) held to by both
#| calls, and a sheet with no rows or its cursor on none refused in words; the example told to leave
#| saves its count and leaves; its manifest is one
#| `zypack-check` takes, its icon keeps the icon rule, its English has every key it asks for, its
#| two pictures for the store are there and in its pack (`make-shots.py`, by its `shots.keys`), X
#| is Details in it with Reset Count and Your Name as rows of `zy_details`, its picture's room asked of
#| the glyphs beside it, and
#| where `mksquashfs` is its pack is built twice to the same bytes; the four examples beside it
#| (`sdk/examples/list-and-details`, `saves`, `network`, `video`), each with a manifest the handheld reads,
#| the SDK's license, an icon its `make-icon.py` draws by the icon rule, an English for each key
#| it asks for and no other, its two pictures and its `shots.keys` with the examples' one
#| `make-shots.py`, one `main.c` under 400 lines with no wait of its own, and X as Details alone with
#| no job for Y, START, SELECT or a shoulder; all but the video one, which is check-zyvideo's, driven by scripts for the buttons with no
#| window: the list going round on a press and stopping at the end when held, a long name sliding
#| under the cursor and a short one still, a row of its own with its value turned by A, Delete
#| asking with its cursor on the safe answer, a favorite's heart in the list, a favorite's Details
#| with no Delete row and a note until Favorite is off again, a page opened and left, all of it
#| saved and there at the next start, the empty list said in full with a Details that puts everything back, and its pictures on
#| a square screen; the save written once at a pause for what changed and not again at a second
#| pause or a quit with nothing changed, there at the next start, a damaged save and a newer
#| version's left untouched while their notice is cut short, then kept as `save.unread` with a
#| clean save written once the notice is read and no notice at the start after, and an older
#| format's read and written in this one; and against the example's own `serve.py` on this
#| computer, never the internet: without the permission no request reaching the server, with it
#| the text fetched and marked for the script (`until fetched`), 240 frames shown while a server
#| stays silent with B stopping it and A starting another at once, a server gone to HTTPS, an
#| answer that is no text, an address nothing answers at and an `https://` address each said in
#| its own words, and Change Address in Details typed on the keyboard, kept and fetched from; a fetch
#| holding no handle of its thread and neither side reading it after the exchange that gave it
#| away, and the fetch's two threads alone, with a stand-in `SDL.h` and no SDL in the build, under
#| the thread and the address sanitizers (`tools/sdk-check.leave.c`): 200 fetches left while they
#| wait, 200 left as they end and 20 taken as results, with no race and no use after free; and every device builds
#| `libzyper.so.1` on the system's SDL2 and SDL2_ttf, its image carries it with the facts, and the
#| faces it opens are in the payload where it looks for them (`tools/sdk-check.sh`; the build, the
#| names and the run are skipped without SDL2 and SDL2_ttf). `zy_card_in_kind`: the folder of a
#| system whose games are programs `ZY_IN_PROGRAMS` in a games root and at a card's top where the
#| box keeps it read only, a games root's ports `ZY_IN_PORTS`, `Saves/openbor` the box's own
#| answer, and a system whose games are data plain

check-sdk: build-native/sdkfacts build-native/sdklook
	@sh tools/sdk-check.sh
