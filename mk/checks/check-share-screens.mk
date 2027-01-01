CHECKS += check-share-screens
#| Share Games' screens in the real launcher, with no handheld (tools/share-screens-check.py): desk
#| mode's dummy window as the Pixel 2, on loopback (`ZYPEROS_DESK_SHARE`), against the stand-ins of
#| check-share. As the one that sends: a game's details, Send to a Handheld, Send To listing the
#| other one by its name, A, the other one's Take Them, the page to "Sent to Brick 0C11", and the
#| game, its cover and its video on the other card byte for byte. A port the same way: Send To says
#| "A port goes with its saves and any login.", which it does of no game, and they are on the other
#| card. As the one that receives: the
#| offer over the home ("Games from Pixel 2 7F2A", the cursor on Not Now), Take Them, the page to
#| "1 game is in", the files on its card byte for byte, and the game on its shelf. An offer of games of
#| every kind: the way and what would come under the heading, a row for each that comes, the BIOS file
#| by its system's name, the ones already here counted in one line, the free room, how much is in of how
#| much while they move and how many came at the end. The Share Games page: the line for the tile in
#| focus, and Send's pill over the shelf; while picking, X the game's details, a game deleted there no
#| pick, nothing of Album picked, and B on the home asking while something is picked. B on
#| Stopping, after Cancel and Play, back to the shelf with the stop still told. And plain files:
#| a folder and a file of its card sent from the home (`--share-send`) into the other card's
#| Received, and the same received ("Files from Pixel 2 7F2A", "2 items are in") into its own.
#| The same two for an app (`--share-send-app`): Send To says "Sending from Files: Trip, notes.txt" before
#| anything moves, B's Keep Going and MENU leave the page up while they move, and the end is said: `sent`
#| with the same bytes there, `none` after Not Now, `refused` with no page for a path that is not absolute,
#| and for one that may not go, before a folder beside it is read. The size of files and folders is
#| counted while Send To is up, never before it. X there opens Details: a row for each game or item that
#| goes, with its size, and B back on the same handheld with nobody asked. With nobody found for ten seconds it says which
#| version the other handheld needs, and one that refuses the list is said to have another version
#| (builds the host launcher and the two stand-ins)

check-share-screens: native build-native/share-serve build-native/share-send
	@python3 tools/share-screens-check.py
