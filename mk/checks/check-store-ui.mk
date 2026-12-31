CHECKS += check-store-ui
#@ slots: 1
#| the store's screens (DESIGN.md 11.103 to 11.105; src/store_screen.c, src/store_page.c). First what
#| they show, without a screen (`tools/store-model-check.c`, src/store_model.h): the status file's
#| lines as `store/store.h` writes them, every state by its word, a later store's lines read past;
#| the kept list read from a scratch card as a stranger's file (a link not followed, a list for a
#| later level said as that, a file that is no list kept as nothing); Games, Apps and Tools with
#| the list's apps this handheld runs (the one that needs a stick only with a stick, the build the
#| catalog stopped nowhere) and Installed with every app on the card; what an app's one button
#| says for each state zystore leaves (the ring's percent, Paused only for a download that waits
#| to go on, no room, refused, needs a newer ZyperOS and failed each said, status 6 known by what
#| it asks for more, another app's or another command's status saying nothing); what an app asks
#| for with what a waiting update adds, the whole card one of five things; the one rule of Install
#| App and Update App (a card folder with no row beside The whole card and a yes granting both, an
#| update that adds one of the two asking for it alone, a status wider than the record's rows
#| making no question; the consent is
#| the bits of the rows shown, the record's build and its card folder; no question from a status
#| that names a thing the record has no row for, or another build; a consent kept with a download
#| that waits dropped by a record of another build or another card folder), and, under the address
#| sanitizer, a question and its consent read whole after the list and the set they were made from
#| are freed; a download cut by the network going on as the network
#| comes and then after 2, 4 ... minutes, and `zystore auto` at the network's coming, once a day
#| and after the store was left with updates, never over a phone's data. Then the real launcher
#| in desk mode in SDL's dummy window, over its control socket (`tools/store-ui-check.py`), with a
#| stand-in for zystore named by `ZYPEROS_ZYSTORE` that writes its calls down and plays a status
#| sequence: A on Get Apps opening the store on the kept list and asking for a new one; L1 and R1
#| turning the four tabs round; each tab's rows; an app that needs a stick on a handheld with
#| sticks alone; a row's page; Get asking Install App on an app that asks for something (Cancel
#| installs nothing, Install passes exactly its words), an app that asks for nothing installing
#| with no question, the page following the status to Open and the app on Installed; Open
#| starting it as the shelf does, the shelf coming back on it; an update that asks for more
#| (status 6) putting Update App, Not Now keeping the version on the card, Update passing the new
#| word alone; no list and no network said and Try Again asking again; a system with no store, a
#| list that needs a newer ZyperOS and a refused one each said; one look for the pictures of the
#| cursor's app and its neighbors, each picture on the screen as its file comes while the look goes
#| on, a look that has nothing of the cursor's app stopped for one that has, and one stopped for an
#| install asked for again after it; the store opening on the first tab with something and staying
#| on the player's; a list no network could bring asked for once more by a new lease or the
#| network's coming back, and never by the clock; a card with no room leaving the
#| button on Get; an install asked for and not begun showing the ring at nothing, never Paused; a
#| download cut by the network Paused and going on when asked, the ring again; a yes passed whole
#| (`--allow`, `--build`, `--folder`), zystore's status naming a thing the record has no row for
#| putting no question and granting nothing, a list that changes while Install App is up putting it
#| again from the new record, and an install that waited for the network dropping its yes when the
#| record is another; an app that asks for the whole card (its page counting it and listing it with
#| the sentence that says what it means, Install App with its row and that sentence and no row for
#| the card folder beside it, Cancel and B granting nothing, Install passing `card folder`; four
#| rows and the sentence in a window, the right answer reading Next while rows are hidden under it,
#| A on Next showing the next row and installing nothing, B Cancel there too, Up from the end making
#| it Next again, and Install answering once the window's end is shown; an update
#| that adds the card asking for it alone, and a status that names more putting no question); in the store's list X
#| opening Details over it on an app that is on the card, and denied with no hint on one that is
#| not; on the shelf, X opening Details, with Store Page in it for an app of the store's and Y
#| marking it a favorite there and from Favorites taking the mark off, A on a
#| stopped app asking Stopped App and its Update leading to the page with the safe version asked
#| for (the shelf read again under that question, and the app still named after it by the id kept
#| before), X on a page opening Details with Remove App in it and Y on the page denied, `zystore state` asked once when state.txt is older than the
#| kept list; and `zystore auto` wired to the launcher's quiet clock, never a game's. No wait of the
#| walk is a time: a press is the button down and up taken by the launcher's loop in order, what it
#| does is waited for by what it changes, what it must not do is looked at after the frames that
#| answer it and in the launcher's own log, and the stand-in leaves state.txt itself before its last
#| word, as zystore does, and holds a state the walk is to see until the walk has seen it; a slow
#| computer makes it slower and changes no row. And the launcher that is up before launch.sh has said
#| whether Apps are open (`tools/store-early-check.py`): no Apps, no app's file read until the answer,
#| then the shelf it names; and File Transfer opened before it has the apps' card folders as it comes,
#| its page still open.
#| `python3 tools/store-ui-check.py --shots DIR` writes the pictures of the front, each tab, an
#| app's page in each of its states and the questions, in both themes, at 4:3, 16:9 and 1:1

check-store-ui: build-native/store-model-check build-native/apphandoff-check build-native/app-preview-check native
	@./build-native/app-preview-check
	@./build-native/store-model-check
	@python3 tools/store-ui-check.py
	@python3 tools/store-early-check.py

# Only home_saved_app and its parser are needed from the drawing code.
build-native/app-preview-check: tools/app-preview-check.c src/shelf_draw.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE -O1 -DZYPEROS_DESK -DZYPEROS_VERSION='"fixture"' \
	      -Isrc -ffunction-sections -fdata-sections $$(pkg-config --cflags sdl2 SDL2_image SDL2_ttf) \
	      -o $@ tools/app-preview-check.c src/shelf_draw.c $$(if [ "$$(uname -s)" = Darwin ]; then echo -Wl,-dead_strip; else echo -Wl,--gc-sections; fi) -lm

build-native/apphandoff-check: tools/apphandoff-check.c src/apphandoff.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(CHECK_SAN) -Isrc -o $@ $<

build-native/store-model-check: tools/store-model-check.c src/store_model.c src/store_model.h src/appcat.c \
                                src/appcat.h src/appfirst.h src/appneeds.h src/zypack.c src/zypack.h src/appshelf.h src/appstate.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(CHECK_SAN) -Isrc \
	      -o $@ tools/store-model-check.c src/store_model.c src/appcat.c src/zypack.c
