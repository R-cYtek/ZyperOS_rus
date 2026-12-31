CHECKS += check-files-app
#| Files itself (`apps/files`, a store app on the app SDK), driven by its buttons on a scratch
#| card with no window: the app's own sources built with `apps/files/check/app-check.c` in the
#| place of its `main.c`, its buttons the SDK's own script for them (`ZY_KEYS`: each run of the
#| app a script written from the card and then played, the library's clock counting frames; a
#| job's end waited for by the mark the app sets, `until done`; a name typed with `type`; the
#| system's pause, resume and quit steps of its own), a frame the app's own, and after each run
#| the card read back (every file where it is expected with its bytes, no part left): it opens on the one card and never lists ZyperOS's own folders or a dot file; the card's
#| own folders, a shelf's folder in Roms and in Save States under either of its names, and a song, a film, a save, a BIOS file and a game (its system, by its ending or its folder) wear
#| ZyperOS's system art, each design the system's own file opened from the system (`zy_card_art`,
#| `zy_image_open_art`), and the pictures the pack carries, the microSD cards of its first page, the second with a 2, and the lock of a kept folder, are the design
#| system's own files (`apps/files/make-card.py --check`), the small pictures it draws itself made from
#| the design system's sprites (`design/pixel/files/`, `design/tools/pixelart.py files --check`), the lock and a text file's page on whole cells of the panel's pixels, as the folder of its icon is (`apps/files/make-icon.py --check`); A opens a
#| folder and B goes back onto it; a file moved with X, Move, a walk and START, the cursor on what
#| landed; a name that is there asked first, Keep Both under the cursor and Replace the other
#| answer; two files selected with Y and copied; Rename through the keyboard with the ending
#| kept, New Folder on a name that is free, and a name that is taken refused by the keyboard
#| itself, which says why and stays; Delete with its question, Cancel first; Stop in the
#| middle of a long copy held at one of its pieces (the file in hand as if never started) and
#| Keep Going; a card that stops taking a copy said in a notice that takes the next press as
#| its answer, nothing half left; a size written as the player's language writes it (French's
#| octets and comma); a full card said in the tray before anything starts, the button dead; Hidden
#| Files off and on with the cursor kept; Sort By Size, kept between two starts; Search from the
#| card's top and A showing a result in its folder; X opening Details, the system's own panel
#| (`zy_details`), with only the rows that can be taken, Delete its last, and the reason for a
#| row that is not there in the note under them: Copy and Information alone on a folder ZyperOS
#| keeps, and no Information on a file's Information page, which is the page it is on; Send to a Handheld
#| (`zy_send`; the check has the call's three functions itself, named apart from the library's in its build, to read what was asked and to answer when it wants) after Information where the system can send, and not there
#| where it cannot, inside a zip file or while a send has no answer, the system asked for the whole path of
#| one item and of three selected, one item more than a send takes (`ZY_SEND_MOST`) said in a notice with nothing asked, a refusal and a
#| request not taken said in a notice, the selection cleared once all was sent and kept after any other answer,
#| and an answer with another number changing nothing; the app as its pack is built, `main.c` and every source with no define,
#| linked with the library of this tree, the row in the program; a folder the system keeps from being written (Ports) with the tray's button and New
#| Folder dead and Details without Move, Rename and Delete, each on the line that says how its
#| files are changed, nothing written, and a copy out of it working; names in the ten languages copied byte for
#| byte; a zip file looked into as a folder, a file copied out of it, Extract Here into a folder
#| of its name and beside one that is there, and a path that leaves the folder, a link and a
#| name no card takes never unpacked, and 600 damaged copies of a zip file each an answer and
#| never a file outside its folder; a card that stops while what was unpacked is read said in a
#| notice, with nothing of it under a real name; a part folder the power left removed at the next
#| listing, an entry of it that can be one of the folder's under a second name put aside, never
#| listed and left by a delete of the folder, which says so; a page with no card to list that tells
#| an app that was not allowed it from a card that is not there; the foot naming a key only where
#| it does something, X, Y and START saying no on each page where they do not, START closing each
#| Options it opens; X on a search's result its Details, each row done where the result is; with something carried START putting it
#| down and never opening Options, and X saying no; B going back with nothing started from a
#| question whose two answers both do something (a name that is there, a changed text left, a file another program changed); a job that fails after a name was given never
#| said to have changed nothing; what is refused in a folder copied out of a zip file said with
#| how many; a zip file that lies (an entry that claims 2^63 or 2^64 - 1
#| bytes, claims whose sum is past what a number holds, an entry that unpacks to more than it
#| claims, names that leave the folder by `..`, the root, a drive or a backslash, an empty part,
#| a link, two entries of one name and one that differs in capitals, a card with room for two of
#| three entries, a card that fills from elsewhere while a large entry unpacks) refused, stopped
#| or kept beside, with nothing outside the folder, no part left and the kept room whole, and
#| through the app said in a notice; a
#| pause and a quit from the system while a copy runs
#| stopping and waiting for the job in that frame; with two cards the cards page, a copy to
#| the other card, and B on it, and at the top of the one card, putting back what is selected, searched or carried and then closing
#| the app, the second card taken out while the app is on it and put in again, by
#| the script's own `card2 out` and `card2 in` (the system's event, `ZY_EV_CARD`), also under
#| the text editor with a line changed, whose lines stay open under a notice that says so and are
#| saved once it is back; a card's
#| top, which the system changes for an app (`zy_card_top_make`, `_rename`, `_remove`, done by
#| the SDK's stand-in for the cards on a computer, `ZY_CARDS_DIR`, each answer an event a
#| frame later while the app's frames go on): a new folder, a name of ZyperOS's refused in
#| three spellings and by the keyboard, a name no card holds, the short name a card keeps
#| beside a long one, a name taken in other capitals, a rename that changes capitals only
#| done, a folder of the player's own renamed and deleted with files in it, a folder moved
#| from a system's folder to the top and back and copied beside one of its name, one of the top
#| copied at that top kept beside it with nothing doubled in it, a loose file
#| refused with nothing written, a zip file at the top unpacked into its folder, a folder
#| carried out of a zip to the top (its folder made by the system, then unpacked into) and a
#| file out of a zip refused there; the Bios
#| folder, which takes the BIOS files the system knows (`zy_card_bios_put`, `_remove`,
#| `_known`, `_list`): a known name put there, an unknown one and a folder refused with
#| nothing written, a known name in other capitals taken, one that is there replaced only by
#| the answer with Cancel under the cursor, a BIOS file its system runs without taken as any
#| other (`zy_card_bios_optional`), one of 5 MB copied over many frames and whole at its end, a
#| link named as a BIOS file and a file larger than any BIOS refused, a known one moved out of
#| Bios (copied by the engine, then removed by the system), a move into Bios whose original cannot be
#| removed told as that with both files left, Details with Move and Delete on a known one and without
#| them on another, never Rename, and New Folder dead; a card whose room the system says (`zy_card_room`, `ZY_CARD_ROOM`); and the
#| folders the system keeps, which the SDK's stand-in keeps read only itself while the app is
#| open, with no mode set by the check: never ZyperOS, ZyperOS.old,
#| Apps, Developer or a dot folder shown; the lock on the names the system says are its own;
#| Roms' top, Ports however deep and Emulators each with the tray's button and New Folder dead
#| on its line, Details without Rename and Delete, and every folder in them locked, by asking
#| the system and by no list; the folder of a system whose games are programs (Java games) and
#| such a system's folder in Saves shown with their files and never written, each with the
#| line that says how the player changes them (`zy_card_in_kind`), and a copy out of it; a
#| folder of the player's own at the top and each system's folder written
#| inside; a copy out of Bios; and the text editor: A on the text page and Edit in a text
#| file's Details giving its lines a cursor, B with nothing changed asking nothing, a line
#| changed with the keyboard (`ZY_TYPE_LINE`, the lines around it in sight) and saved from
#| Options with the file's Windows line ends kept and the file as it was beside it as
#| `name.old`, a value with two states turned by A and taken back by Y, B with a change asking
#| with Save under the cursor, Don't Save leaving the card as it was, Restore the Old File
#| swapping the two and dead with its reason while a line is changed, Find going to the first match and Right to the next and round, a file a
#| game reads saying so once in a notice, one that went from under its text page said in a notice too, a line copied, pasted, added (and never there when its keyboard
#| is left) and taken out through a line's Details, a card with no room said in a notice with
#| nothing written and the changes kept, a save and a restore the card does not confirm said in a
#| notice and never as done, with Save there to take again, a file that another program wrote while it was open
#| not written over (Save asks, and Save a Copy under the cursor puts the lines beside it), a file that is not text and one in Ports read and not
#| edited with the reason in Details, and a save that the power stopped said once in a notice,
#| and never where the file has its new text; and changed lines that a pause, a quit or no word at
#| all came before a save of: a copy of them in the app's own folder, asked about as the file is
#| opened again, brought back as lines still to be saved, deleted, or left with B for the next time,
#| gone with a save, with Don't Save and with the change taken back; and what Files says to the
#| system that it moved (`zy_moved`, named `check_moved` in this build, which keeps the word and
#| gives it to the library's own): a rename, a file and a folder moved, one to a card's top and
#| from it, one by a copy, each said once; a copy, an unpack, a rename to its own name and a move
#| that failed not said; a hidden file never said; of a folder that a failing card stopped, the
#| file that went. Under the sanitizers
#| where the compiler has them (on a Mac the undefined-behavior one alone); skipped without SDL2
#| and SDL2_ttf

FILES_APP_SDL_CFLAGS = $(shell pkg-config --cflags sdl2 SDL2_ttf 2>/dev/null)
FILES_APP_SDL_LIBS = $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null)
FILES_APP_SDK := build-native/files-sdk
# The sanitizers the other checks build with. On a Mac the address one is
# left out: it takes dlopen for its own, and Homebrew's SDL2 (sdl2-compat,
# which loads the SDL3 beside it as it starts) then stops in a dialog before
# main runs. The undefined-behavior one loads nothing, and stays.
FILES_APP_COMMA := ,
FILES_APP_SAN = $(if $(filter Darwin,$(shell uname -s)),$(subst address$(FILES_APP_COMMA),,$(CHECK_SAN)),$(CHECK_SAN))

# GCC's word for text that could be cut (mk/cross.mk builds the store so too).
# A path that is written to is looked at in the code, and one too long is
# refused. The others are a folder the app has listed with a name from its
# list, and the list takes none whose path is too long (src/dir.c), or words
# that are only shown. Clang on a Mac has no such word
FILES_APP_WARN = $(if $(filter Darwin,$(shell uname -s)),,-Wno-format-truncation)

# What the system gives an app on a handheld, as the SDK has it for a
# computer: the app's own folder as its pack, the system's faces and its art
FILES_APP_ENV = ZY_APP_DIR=$(CURDIR)/apps/files ZY_FONTS=$(CURDIR)/$(FILES_APP_SDK)/fonts ZY_ART=$(CURDIR)/$(FILES_APP_SDK)/art

check-files-app:
	@if [ -z "$(FILES_APP_SDL_CFLAGS)" ]; then echo "check-files-app: skipped: no SDL2 and SDL2_ttf here"; \
	 else python3 -B design/tools/pixelart.py files --check && python3 apps/files/make-card.py --check && python3 apps/files/make-icon.py --check && \
	      $(MAKE) --no-print-directory build-native/files-app-plain build-native/files-app-check && \
	      { red=0; for part in "" cards top bios moves box edit; do $(FILES_APP_ENV) ./build-native/files-app-check $$part || red=1; done; exit $$red; }; fi

# The SDK's library, the system's faces and its art, as an app's maker builds them
# (sdk/Makefile), in a folder of this check's own
$(FILES_APP_SDK)/libzyper.a: FORCE
	@$(MAKE) --no-print-directory -C sdk BUILD=$(CURDIR)/$(FILES_APP_SDK) CC="$(CC)" \
	      $(CURDIR)/$(FILES_APP_SDK)/libzyper.a $(CURDIR)/$(FILES_APP_SDK)/fonts/menu.ttf \
	      $(CURDIR)/$(FILES_APP_SDK)/art/NOTICE.txt > /dev/null

# The app as its pack is built (sdk/bin/zyper): main.c and every source, with
# no define. The linker says that it needs nothing this libzyper has not, and
# the row Send to a Handheld is in the program: zyper.h has its call. With no
# optimizer, so that nothing is left out because it cannot be reached.
build-native/files-app-plain: apps/files/main.c $(wildcard apps/files/src/*.c apps/files/src/*.h) \
                              $(FILES_APP_SDK)/libzyper.a
	@mkdir -p build-native
	@$(CC) -std=gnu11 -Wall -Wextra -Werror $(FILES_APP_WARN) -O0 -pthread -Isdk/include -Iapps/files -Iapps/files/src \
	      $(FILES_APP_SDL_CFLAGS) -o $@ apps/files/main.c $(wildcard apps/files/src/*.c) \
	      $(FILES_APP_SDK)/libzyper.a $(FILES_APP_SDL_LIBS) -lm
	@if ! grep -q -e 'more\.send' $@; then rm -f $@; \
	      echo "FAILED the app as its pack is built has no row Send to a Handheld, and libzyper has its call" >&2; exit 1; fi
	@echo "ok   the app as its pack is built links with this libzyper, and has the row Send to a Handheld"

# Every source of the app but its main.c, with the check in its place. The
# send call's three functions are the check's own in this program, under names
# of their own, so that the library's stay whole beside them (app-check.c)
FILES_APP_MOVED = -Dzy_moved=check_moved
# The program's name, and FILES_APP_SDK above: check-files-moves builds this
# same program in places of its own, so that the two can run at one time
FILES_APP_CHECK := build-native/files-app-check
FILES_APP_SEND = -Dzy_send_can=check_send_can -Dzy_send=check_send -Dzy_send_result_text=check_send_result_text
$(FILES_APP_CHECK): apps/files/check/app-check.c $(wildcard apps/files/src/*.c apps/files/src/*.h) \
                              $(FILES_APP_SDK)/libzyper.a
	@mkdir -p build-native
	@$(CC) -std=gnu11 -Wall -Wextra -Werror $(FILES_APP_WARN) -O1 -g $(FILES_APP_SAN) $(FILES_APP_SEND) $(FILES_APP_MOVED) -pthread -Isdk/include -Iapps/files/src \
	      $(FILES_APP_SDL_CFLAGS) -o $@ apps/files/check/app-check.c $(wildcard apps/files/src/*.c) \
	      $(FILES_APP_SDK)/libzyper.a $(FILES_APP_SDL_LIBS) -lm
