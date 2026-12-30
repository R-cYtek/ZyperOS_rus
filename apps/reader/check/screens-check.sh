#!/bin/sh
# SPDX-License-Identifier: MIT
# check-screens: the reader itself, run with no window, its buttons
# pressed by the SDK's script for them (ZY_KEYS, sdk/docs/script.md; the
# lines of letters here are tools/keys.awk's): the first start (the pack's
# books copied into the Books folder), the shelf in its three views and
# sorted, a book opened, pages turned across its files, a chapter jump and
# the way back, and then what X's Details menu leads to on each screen (the
# system's: zy_details): a bookmark, every row of the Text panel with the
# foot's forms, Contents and Bookmarks, a bookmark deleted after its
# question, Search's keyboard, a book's own page, and Delete answered with
# Cancel; back on the shelf, and out. Then it is
# started again: it must be where it was left, in the same book at the same
# byte with the same type size, and the books must not be copied again.
#
# Then a small book made here (notes-book.py), alone in a folder of its own,
# for what the pack's books do not have: a note read where its mark is and
# gone to, a plain link gone to with the way back, a picture alone and
# large, Search with no regard to accents, and a book's own page: marked as
# finished and as unread, and deleted from the card only after the
# question's Delete. Search's words are typed on the system's keyboard once.
# The file the reader comes out of is kept for the turn back into it.
#
# Last, the reader as the system starts it (its folders named by the
# system, a folder the player picked among them): a book deep in the picked
# folder is on the shelf beside the Books folder's, the shelf's last card is
# Other Folder, A on it leaves the reader with the picker's request written
# and the status the system reads, and where no picker is the card is not
# there.
# A direction held on the shelf stops at its last card.
#
# And what the shelf keeps of its books between starts, with the pack's four
# in a folder of their own: a first start reads each once and none before its
# first frame; a second reads none, with the books' own names and covers; a
# book whose file changed is read alone; a list that is cut or is no list is
# thrown away and made again; covers that are gone come back.
#
#     sh screens-check.sh BOOKS_PROGRAM SDK_DIR [PYTHON]
set -eu
prog=$1
sdk=$2
python=${3:-python3}
here=$(dirname "$prog")
tools=$(dirname "$0")/../tools
keys="$(cd "$here" && pwd)/screens.keys"
# (a computer run keeps the reader's own files in .zyper/ beside the program)
rm -rf "$here/media" "$here/.zyper"
run() { # the handheld, the theme, the buttons
	printf '%s' "$3" | awk -f "$tools/keys.awk" > "$keys"
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software ZY_FONTS="$sdk/build/fonts" \
		ZY_FACTS="$sdk/facts/$1.txt" ZY_THEME=$2 BOOKS_SAY=1 ZY_KEYS="$keys" "$prog" 2>&1
}
# X's menu, a question and the keyboard leave in a motion, and a press in that time only ends the motion:
# the script waits 20 frames after X, after the row taken, after a question's answer and after B leaves the
# keyboard, as the SDK's own example scripts do
o='..................'
fail() { echo "check-screens: FAIL $1"; echo "$out"; exit 1; }

# The first start, every screen, and out by B from the shelf
out=$(run pixel2 light "rrlsssydaarrrr443bx${o}d.a${o}x${o}a${o}rrdrddrdrdrdrrrlubs.dd2a..s2x${o}a${o}r.a${o}bx${o}ddd.a${o}b${o}bb.bx${o}a${o}bx${o}dd.a${o}a....") || fail "the reader stopped"
echo "$out" | grep -q "starts on screen 0, view 0, sort 0, 4 books" || fail "the first start is not the shelf with the four books"
echo "$out" | grep -q "leaves on screen 0" || fail "it did not leave from the shelf"
[ "$(ls "$here/media/Books" | wc -l | tr -d ' ')" = 4 ] || fail "not four books in the Books folder"

# A book's own page: its four facts stand in one row where their words fit one and in two rows of two on a
# square screen, and no name or value is wider than its cell, in English and in German's longer words
facts() { # the handheld, the language, what the page must say
	out=$(export ZY_LANG="$2"; run "$1" light "{until shelf}x${o}a${o}....") || fail "the reader stopped on a book's own page ($1, $2)"
	echo "$out" | grep -q "leaves on screen 5" || fail "X and About This Book did not lead to a book's own page ($1, $2)"
	echo "$out" | grep -q "$3" || fail "a book's page on $1 in $2 has not $3"
}
facts pixel2 en "its facts in 1 rows, 0 of them cut"
facts pixel2 de "its facts in 1 rows, 0 of them cut"
facts r36splus en "its facts in 2 rows, 0 of them cut"
facts r36splus de "its facts in 2 rows, 0 of them cut"

# A book removed does not come back; a reader left on the shelf starts on it
rm "$here/media/Books/don-quijote.epub"
out=$(run smartpro dark "s.d.a.rrrrrr.4.rr.x${o}d.a${o}x${o}a${o}r.r.b....") || fail "the reader stopped"
# (START was pressed three times: the view is Covers again; the sort is By Title)
echo "$out" | grep -q "starts on screen 0, view 0, sort 1, 3 books" || fail "the view, the sort or the removed book did not hold"
left=$(echo "$out" | grep "leaves in ") || fail "it did not leave from a book"

# Left in a book: the next start is that book, that byte, that size, that mark
out=$(run smartpro dark "") || fail "the reader stopped"
start=$(echo "$out" | grep "starts in ") || fail "it did not start in the book it was left in"
[ "${start#books: starts}" = "${left#books: leaves}" ] || fail "it did not start where it was left: $left / $start"
# The same place on another panel, whatever its pages are there
out=$(run pixel2 light "") || fail "the reader stopped"
start=$(echo "$out" | grep "starts in ") || fail "it did not start in the book on another panel"
[ "${start#books: starts}" = "${left#books: leaves}" ] || fail "another panel did not keep the place: $left / $start"

# The small book, alone in its own folder beside a copy of the reader
notes="$here/notes"
# (a run that stopped in the case of a folder that takes no change left it so)
[ ! -d "$notes" ] || chmod -R u+w "$notes"
rm -rf "$notes"
mkdir -p "$notes/data" "$notes/media/Books"
cp "$prog" "$here/zyper.manifest" "$notes/"
cp -R "$here/data/faces" "$here/data/hyph" "$notes/data/"
"$python" -I "$(dirname "$0")/notes-book.py" "$notes/media/Books/notes.epub"
# (the folder the reader runs in: this one, until another is named)
at=$notes
# the buttons, what the reader must say, what failed
must() {
	rm -rf "$at/.zyper"
	again "$@"
}
# the same, with what the run before it kept
again() {
	printf '%s' "$1" | awk -f "$tools/keys.awk" > "$keys"
	out=$(SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software ZY_FONTS="$sdk/build/fonts" ZY_FACTS="$sdk/facts/pixel2.txt" \
		BOOKS_SAY=1 BOOKS_QUIET=1 ZY_KEYS="$keys" "$at/books" 2>&1) || fail "the reader stopped ($3)"
	echo "$out" | grep -q "$2" || fail "$3"
}
# and what the same run must have said too, what failed
also() { echo "$out" | grep -q "$1" || fail "$2"; }
# Search for words: its tab, the keyboard, the words put in its field by the script, Done, and the search's end waited for
done_found='s{until found}'
find() { printf 'a.s22a....{type %s}.%s' "$1" "$done_found"; }
must "a.d.a...." "note 1, focus 0" "a note marked as EPUB 3 does was not read at its mark"
must "a.d.a.b.." "note 0, focus 0" "B did not close a note"
must "a.d.a.a...." "file 2, block 1, byte 0" "A in a note did not go to the note"
must "a.d.a.a...." "back 1" "going to a note left no way back"
must "a.dd.a...." "note 1, focus 1" "a note marked as an older book does was not read at its mark"
must "a.ddd.a...." "file 1, block 2, byte 0" "a plain link did not lead to its place"
must "a.ddd.a.b.." "file 0, block 0, byte 0" "B did not lead back from a link"
must "a.dddd.u..." "focus 1" "Down past the page's last link moved the focus"
must "a.r.d.a...." "picture 1 (zoom 0)" "a picture did not open alone"
must "a.r.d.a.a.l." "picture 1 (zoom 1)" "a picture did not get large"
must "a.r.d.a.a.a.b." "picture 0 (zoom 0), note 0, focus 0" "B did not leave a picture"
must "$(find "coracao").." "found 1" "Search did not find a word with accents typed without them"
must "$(find "CAFE").." "found 1" "Search did not find a word typed in capitals"
# ("the" is in the book's words 7 times: 4 in One, 2 in Two, 1 in Notes)
must "$(find "the").." "found 7" "Search did not find every place"
must "$(find "zebra").." "found 0" "Search found what is not there"
must "$(find "coffee").a...." "file 1, block 2, byte 37" "a place Search found was not gone to"
# The same words on the system's keyboard, which opens on q: t, h, e and START for done
must "a.s22a....rrrra.dra.ullla.$done_found.." "found 7" "Search did not look for the words typed on the keyboard"
# A page that stands still makes the next one ready: the next file set, its first page's pictures opened
# (a page stands after 250 ms, 15 frames, with no press; the script then waits for the reader's word that all is ready)
ready='................{until ready}'
must "a$ready" "pictures opened ahead 1, in a turn 0; files set ahead 0, in a turn 1" "the next page's picture was not opened while the page stood"
# (a picture is opened on the SDK's thread and comes as an event: the one of the next page, and it alone)
must "a$ready" "1 pictures came, 0 were refused" "the picture that was started for the next page did not come"
# The second page shows its picture as the turn is made: started in the turn, come by the time all is ready
must "a.r$ready" "pictures opened ahead 0, in a turn 1" "a turn to a page with a picture did not start its picture"
must "a.r$ready" "1 pictures came, 0 were refused" "the picture of the page turned to did not come"
# (the book's first file and the jump to its second are set as they are asked for; the turn out of the second takes the third ready)
must "a.s.d.a${ready}r...." "files set ahead 1, in a turn 2" "the next file was not set while the page stood"
# (the file after the notes is twelve small pictures, each named "dot": seven are on its first page, and
# those seven are opened, and the work comes to rest. While a picture with a short name was taken for a
# paragraph's first letter, only three of them were pictures there)
must "a.s.dd.a$ready" "pictures opened ahead 7, in a turn 0" "the next file's first pictures were not opened while the page stood, or more than its page has"
# The file the reader comes out of is kept: the book's first file is set as it opens, the second
# as the third turn goes into it, and the turn back takes the first as it was, at its last page
# (where two turns lead); the turn forward again takes the second as it was
must "a.r.r...." "file 0, block 4, byte 0" "two turns did not lead to the first file's last page"
must "a.r.r.r.l...." "file 0, block 4, byte 0" "a turn back did not lead to the last page of the file before"
must "a.r.r.r.l...." "files set ahead 1, in a turn 2" "the file the reader came out of was set again for the turn back"
must "a.r.r.r.l.r...." "files set ahead 2, in a turn 2" "the file the reader turned back out of was set again"
# The next page's letters are made ready while a page stands: the turn's frame draws none for the first
# time. The SDK says each frame that did (ZY_DEBUG). The first file's last page, and the turn into the
# second file, whose heading has letters no page before it had: as many such frames with the turn as
# without it; and one more where the turn comes with no time to stand, which is what this case is for.
letters() {
	rm -rf "$notes/.zyper"
	printf '%s' "$1" | awk -f "$tools/keys.awk" > "$keys"
	ZY_DEBUG=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software ZY_FONTS="$sdk/build/fonts" ZY_FACTS="$sdk/facts/pixel2.txt" \
		BOOKS_QUIET=1 ZY_KEYS="$keys" "$notes/books" 2>&1 | grep -c "^libzyper: frame [0-9]*: [1-9][0-9]* glyphs" || true
}
stood=$(letters "a.r.r$ready")
turned=$(letters "a.r.r${ready}r....")
hurried=$(letters "a.r.r.r....")
out="frames that drew letters for the first time: $stood as the page stood, $turned with the turn after it, $hurried with the turn at once"
[ "$hurried" -gt "$stood" ] || fail "the turn into the second file has no letter that is new (the case holds nothing)"
[ "$turned" = "$stood" ] || fail "the turn's frame drew letters that were not made ready while the page stood"
# A page with more pictures than the reader keeps open at a time (the last file's first page: twelve, and
# eight are kept): it shows them and comes to rest, where it would start the same pictures over without end
must "a.r.r.r.r.r.r.r$ready" "leaves in notes.epub, file 4, block 0, byte 0" "a page of twelve pictures did not come to rest"
# X is Details on every screen, the system's menu (zy_details), and what marks a thing or takes it away is a
# row of it. On a page: a bookmark on it (the second row), and off it again
must "a.x${o}d.a${o}" "1 books, 1 marks" "Details on a page did not bookmark it"
must "a.x${o}d.a${o}x${o}d.a${o}" "1 books, 0 marks" "Details on a bookmarked page did not take its bookmark off"
# On the shelf, for the book under the cursor: its page (the first row), finished or unread (the second)
must "x${o}d.a${o}" "1000 of 1000 read" "a book was not marked as finished"
must "x${o}d.a${o}x${o}d.a${o}" "book: 0 of 1000 read" "a finished book was not marked as unread"
# (the book that is open behind the shelf too: the page it stands on is not kept over the mark)
must "a.r.b.x${o}d.a${o}x${o}d.a${o}" "book: 0 of 1000 read" "a book that is open behind the shelf was not marked as unread"
must "a.r.b.x${o}d.a${o}x${o}d.a${o}a...." "leaves in notes.epub, file 0, block 0, byte 0" "a book marked as unread did not open at its start"
must "x${o}a${o}a...." "leaves in notes.epub" "A on a book's page did not open it"
# Delete is the menu's last row, and asks: Right then A deletes
must "x${o}dd.a${o}r.a...." "screen 0, view 0, sort 0, 0 books" "Delete in the shelf's Details did not take the book from the shelf"
[ ! -e "$notes/media/Books/notes.epub" ] || fail "Delete left the book's file on the card"
"$python" -I "$(dirname "$0")/notes-book.py" "$notes/media/Books/notes.epub"
# The question opens on Cancel: A alone keeps the book, Right then A removes it
must "x${o}a${o}x${o}d.a${o}a...." "screen 5, view 0, sort 0, 1 books" "Cancel did not keep the book"
[ -f "$notes/media/Books/notes.epub" ] || fail "Cancel removed the book's file"
must "x${o}a${o}x${o}d.a${o}r.a...." "screen 0, view 0, sort 0, 0 books" "Delete on a book's page did not take the book from the shelf"
[ ! -e "$notes/media/Books/notes.epub" ] || fail "Delete left the book's file on the card"
"$python" -I "$(dirname "$0")/notes-book.py" "$notes/media/Books/notes.epub"
# On a book's own page Details has no row for the page itself: its first row is Finished
must "x${o}a${o}x${o}a${o}" "1000 of 1000 read" "Finished in the Details of a book's own page did not mark the book"
must "x${o}a${o}x${o}a${o}" "screen 5, view 0, sort 0, 1 books" "Finished on a book's own page left the page"
# A row that leads away: the Text panel on its first row, Contents on its tab, Search on its own with the keyboard
must "a.x${o}a${o}" "panel 0, tab -1" "Text in a page's Details did not open the Text panel"
must "a.x${o}dd.a${o}" "panel -1, tab 0" "Contents in a page's Details did not open Contents"
must "a.x${o}ddd.a${o}" "panel -1, tab 2" "Search in a page's Details did not open Search"
# The Text panel's last row is what the foot says: Right takes its next form, and the next start has it
must "a.x${o}a${o}dddddd.r.b...." ", foot 1" "the Text panel's Page Foot row did not change the foot"
printf '....' | awk -f "$tools/keys.awk" > "$keys"
out=$(SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software ZY_FONTS="$sdk/build/fonts" ZY_FACTS="$sdk/facts/pixel2.txt" \
	BOOKS_SAY=1 BOOKS_QUIET=1 ZY_KEYS="$keys" "$notes/books" 2>&1) || fail "the reader stopped (the foot at the next start)"
echo "$out" | grep -q "starts in notes.epub, .*, foot 1" || fail "the foot's form was not kept for the next start"
# Contents opens on the chapter that is read: A there leads to where the reader is already
must "a.s.dd.a...." "leaves in notes.epub" "Contents did not lead to its third entry"
there=$(echo "$out" | grep "leaves in ")
must "a.s.dd.a.s.a...." "leaves in notes.epub" "Contents opened a second time did not lead on"
[ "$(echo "$out" | grep "leaves in ")" = "$there" ] || fail "Contents did not open on the chapter that is read: $there / $(echo "$out" | grep "leaves in ")"
# A direction let go while Contents is open is up: back on the page, no page turns by itself (a second
# long: a held direction repeats from 300 ms)
must "a.r...." "leaves in notes.epub" "Right did not turn a page"
there=$(echo "$out" | grep "leaves in ")
long=$(i=0; while [ $i -lt 60 ]; do printf '.'; i=$((i + 1)); done)
must "a.R.s.R.b$long" "leaves in notes.epub" "the reader did not come back from Contents to its page"
[ "$(echo "$out" | grep "leaves in ")" = "$there" ] || fail "a direction let go over Contents went on turning pages: $there / $(echo "$out" | grep "leaves in ")"
# Y and SELECT have no job on a page: no bookmark, and the foot as it was
must "a.y.e...." "1 books, 0 marks, foot 0" "Y or SELECT on a page did something"
# The system's menu comes over Details (the script's pause): the row under the cursor is not taken
must "a.x${o}d.{pause}...{resume}...." "1 books, 0 marks, foot 0" "Details cut by the system's menu took the row under its cursor"
# A bookmark's Details has Delete alone, and it asks: A alone is Cancel, Right then A deletes
must "a.x${o}d.a${o}s.2.x${o}a${o}a...." "1 books, 1 marks" "Cancel did not keep the bookmark"
must "a.x${o}d.a${o}s.2.x${o}a${o}r.a...." "1 books, 0 marks" "Delete in a bookmark's Details did not delete it"
# A damaged file is on the shelf after the book (by name). Its Details has Delete alone: no page of its
# own, nothing to mark as finished. A alone is Cancel. (That it is damaged is known once the shelf has read it)
printf 'this is no book' > "$notes/media/Books/Zz Broken.epub"
must "{until shelf}r.x${o}a${o}a...." "screen 0, view 0, sort 0, 2 books" "Cancel did not keep a damaged book, or its Details has more than Delete"
[ -f "$notes/media/Books/Zz Broken.epub" ] || fail "Cancel deleted a damaged book's file"
must "{until shelf}r.x${o}a${o}r.a...." "screen 0, view 0, sort 0, 1 books" "Delete did not take a damaged book from the shelf"
[ ! -e "$notes/media/Books/Zz Broken.epub" ] || fail "Delete left a damaged book's file on the card"
# A FictionBook in the Books folder is a book: on the shelf by the name it gives itself, opened, read
printf '<FictionBook><description><title-info><book-title>Zz Fiction</book-title></title-info></description><body><section><title><p>One</p></title><p>Words of a FictionBook.</p></section></body></FictionBook>' > "$notes/media/Books/zz.fb2"
must "r.a...." "leaves in zz.fb2, file 0, block 0, byte 0, .*, 2 books" "a FictionBook did not open from the shelf"
rm "$notes/media/Books/zz.fb2"
# A Japanese text (kana in it, no language named) is set in the pack's Japanese face, and a Chinese one in
# its Chinese face: the two draw the same characters in their own country's shapes. A book with neither has none.
printf '<html><head><title>Zz Neko</title></head><body><p>吾輩は猫である。名前はまだ無い。どこで生れたかとんと見当がつかぬ。何でも薄暗いじめじめした所でニャーニャー泣いていた事だけは記憶している。</p></body></html>' > "$notes/media/Books/zz.html"
must "r.a...." "East Asian characters: Noto Sans JP" "a Japanese text is not set in the pack's Japanese face"
printf '<html><head><title>Zz Shitou</title></head><body><p>此開卷第一回也。作者自云：因曾歷過一番夢幻之後，故將真事隱去，而借通靈之說，撰此石頭記一書也。故曰甄士隱云云。</p></body></html>' > "$notes/media/Books/zz.html"
must "r.a...." "East Asian characters: Noto Sans SC" "a Chinese text is not set in the pack's Chinese face"
# A book's own words in the system's lines: its title on the shelf, on its own page, in a page's foot, over
# Contents and in the heading of Details. The system's faces lack 樓 and 漱, and the pack's two whole faces
# stand behind them: no line may lose a character. The system's text says on stderr when a line is drawn with
# a character left out, and the second book, whose title has a sign no face has, proves that it does, on the
# same way through the reader. (The shelf's own line is in a typeface the reader opened, zy_font, which says
# nothing: its title is held by the card's name alone)
printf '<html><head><title>紅樓夢 夏目漱石</title></head><body><p>此開卷第一回也。</p></body></html>' > "$notes/media/Books/zz.html"
must "{until shelf}r....x${o}a${o}....b....x${o}....b${o}a....s....b...." "card [0-9]*: 紅樓夢 夏目漱石, by" "a title in Chinese is not on the shelf as its book has it"
! echo "$out" | grep -q "has every character of" || fail "a line with a book's own words was drawn with characters left out"
printf '<html><head><title>Zz \360\223\200\200 Sign</title></head><body><p>A sign.</p></body></html>' > "$notes/media/Books/zz.html"
must "{until shelf}r....x${o}a${o}...." "has every character of" "a character no face has was not said, so the case before this one proves nothing"
rm "$notes/media/Books/zz.html"
must "a...." "East Asian characters: none met" "a book with no Chinese or Japanese character was told to have some"
# A book in a script from right to left or with letters that join (Hebrew here) is not shown as letters apart
# and in the wrong order:
# A on it says in words why, and it stays on the shelf
printf '<html><head><title>Bereshit</title></head><body><p>בראשית ברא אלהים את השמים ואת הארץ</p></body></html>' > "$notes/media/Books/Zz Hebrew.html"
must "r.a...." "leaves on screen 4, view 0, sort 0, 2 books" "a book in Hebrew was shown, or did not say why it is not"
rm "$notes/media/Books/Zz Hebrew.html"
# A card pulled out under an open book (the check's stand-in: the book's second file, and every one after
# it, gives no bytes). The turn into that file is no end of the book and no file to step over: the reader is
# on the shelf, the book is not finished, and its place is the page that was open
export BOOKS_READ_FAILS=1
must "a.r.r.r...." "leaves on screen 0, view 0, sort 0, 1 books" "a read that failed did not lead to the shelf"
echo "$out" | grep -q "book: 1000 of 1000 read" && fail "a read that failed finished the book"
unset BOOKS_READ_FAILS
again "a...." "leaves in notes.epub, file 0, block 4, byte 0" "the place was not kept over a read that failed"
# A file that cannot be deleted (its folder takes no change) stays on the shelf, and the reader goes on.
# (root deletes it all the same, so the case is for a run that is not root's)
if [ "$(id -u)" != 0 ]; then
	chmod 555 "$notes/media/Books"
	must "x${o}dd.a${o}r.a...." "screen 0, view 0, sort 0, 1 books" "a book that could not be deleted left the shelf"
	chmod 755 "$notes/media/Books"
	[ -f "$notes/media/Books/notes.epub" ] || fail "a folder that takes no change lost its book"
fi
rm -rf "$notes"

# What the shelf keeps of its books: the pack's four, alone in a folder of their own
at="$here/kept"
rm -rf "$at"
mkdir -p "$at/data" "$at/media/Books"
cp "$prog" "$here/zyper.manifest" "$at/"
cp -R "$here/data/faces" "$here/data/hyph" "$at/data/"
cp "$here"/data/books/*.epub "$at/media/Books/"
shelf="$at/.zyper/cache/shelf"
covers="$at/.zyper/cache/covers"
four() { # each of the four under its own name, on the shelf by that name
	also "card 1: Alice's Adventures in Wonderland .*, by Lewis Carroll, cover kept and shown$" "$1: the first card is not Alice with its cover"
	also "card 2: Dom Casmurro, by Machado de Assis, cover kept" "$1: the second card is not Dom Casmurro"
	also "card 3: Don Quijote, by Miguel de Cervantes Saavedra, cover kept" "$1: the third card is not Don Quijote"
	also "card 4: The Adventures of Sherlock Holmes, by Arthur Conan Doyle, cover kept" "$1: the fourth card is not Sherlock Holmes"
}
# One frame and out: the four stand on the shelf by their files' names, and no book was opened for it
must "" "the shelf opened 0 books, 0 of them before its first frame, and 0 covers from books" "books were opened for the shelf's first frame"
also "card 1: alice.epub, by , cover none, not read yet" "a book that is not read yet does not stand under its file's name"
must "{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame, and 0 covers from books" "a first start did not read each book once, after its first frame"
four "a first start"
[ "$(head -n 1 "$shelf")" = "books-shelf 1" ] && [ "$(tail -n 1 "$shelf")" = "end 4" ] || fail "the list of the four books was not written"
[ "$(ls "$covers" | wc -l | tr -d ' ')" = 4 ] || fail "not four covers were kept"
again "...." "the shelf opened 0 books, 0 of them before its first frame, and 0 covers from books" "a second start read a book"
four "a second start"
# A book whose file changed is read, and it alone: by its time, then by its size with the time it had
touch -t 202001020304 "$at/media/Books/dom-casmurro.epub"
again "{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame, and 0 covers from books" "a book with another time was not read again alone"
four "a book with another time"
[ "$(ls "$covers" | wc -l | tr -d ' ')" = 4 ] || fail "the cover of the file that is no more was not removed"
touch -r "$at/media/Books/sherlock-holmes.epub" "$at/time"
cp "$at/media/Books/dom-casmurro.epub" "$at/media/Books/sherlock-holmes.epub"
touch -r "$at/time" "$at/media/Books/sherlock-holmes.epub"
again "{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame, and 0 covers from books" "a book with another size was not read again alone"
also "card 3: Dom Casmurro, by Machado de Assis, cover kept" "a book with another size kept the name of the one before"
cp "$here/data/books/sherlock-holmes.epub" "$at/media/Books/"
again "{until shelf}...." "the shelf opened 1 books, 0 of them" "a book put back was not read again alone"
four "a book put back"
# A list cut to half its bytes, and one of random bytes (the same ones every time): thrown away, and made again
size=$(wc -c < "$shelf" | tr -d ' ')
head -c $((size / 2)) "$shelf" > "$at/half"
mv "$at/half" "$shelf"
again "{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame" "a list cut to half was not thrown away whole"
four "a list cut to half"
"$python" -I -c 'import random, sys
r = random.Random(7)
open(sys.argv[1], "wb").write(bytes(r.randrange(256) for _ in range(3000)))' "$shelf"
again "{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame" "a list of random bytes was not thrown away whole"
four "a list of random bytes"
again "...." "the shelf opened 0 books, 0 of them" "the list was not made again after a damaged one"
# The list is written by a version of Books, the manifest's
[ "$(sed -n 2p "$shelf")" = "by $(sed -n 's/^version //p' "$here/zyper.manifest")" ] || fail "the list does not say which version of Books wrote it"
# A book is read on a thread of its own, and the loop that hears PAUSE, POWER and the buttons goes on. With
# each reading made 300 ms long, no turn of the loop in that time may be as long as the 100 ms an app has at MENU
BOOKS_READ_SLOW=300
export BOOKS_READ_SLOW
must "{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame" "four slow books were not read once each"
unset BOOKS_READ_SLOW
turn=$(echo "$out" | sed -n 's/.*the loop turned \([0-9]*\) times, its longest turn \([0-9]*\)\..*/\1 \2/p')
[ -n "$turn" ] || fail "the loop's turns while books were read were not said"
[ "${turn% *}" -ge 8 ] && [ "${turn#* }" -lt 100 ] || fail "a book's reading held the loop: $turn (turns, the longest in ms), where 1.2 s of reading must be many turns under 100 ms"
four "books read slowly"
# The list is written on leaving too, and as a page opens: a reader left before every book is read does not
# read the same books at every start. Here A opens the first card after half a second; what the list has by
# then and what the next start reads are the four together
must "..............................a...." "leaves in " "A did not open a book while the shelf's books were read"
[ -f "$shelf" ] && [ "$(sed -n 1p "$shelf")" = "books-shelf 1" ] || fail "a reader left before its books were read wrote no list"
had=$(tail -n 1 "$shelf" | sed -n 's/^end \([0-4]\)$/\1/p')
[ -n "$had" ] || fail "the list written on leaving has no end"
[ "$(ls "$covers" 2> /dev/null | wc -l | tr -d ' ')" = "$had" ] || fail "the list written as a page opened has $had books, and not as many covers are in the cache"
# (the reader starts in the book it was left in: B leads to the shelf, which is still 250 ms after a press)
again "b................{until shelf}...." "the shelf opened $((4 - had)) books, 0 of them before its first frame" "the books read before leaving were read again, or one was not read ($had were in the list)"
four "a reader left early"
# A file that is no book has its mark in the list and is not read again by the same version of Books; another
# version asks it again, and it alone
printf 'This is no book.' > "$at/media/Books/zz-bad.epub"
again "{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame" "a file that is no book was not read once"
also "card 5: zz-bad.epub, by , cover none$" "a file that is no book does not stand under its file's name"
awk -F '\t' '$5 == "zz-bad.epub" && $3 != 0 { found = 1 } END { exit !found }' "$shelf" || fail "a file that is no book has no mark in the list"
again "...." "the shelf opened 0 books, 0 of them" "a file that is no book was read again by the same version"
sed 's/^by .*/by 0.0.1-before/' "$shelf" > "$at/other" && mv "$at/other" "$shelf"
again "{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame" "another version of Books did not ask a marked book again, or asked more than it"
four "after another version"
[ "$(sed -n 2p "$shelf")" = "by $(sed -n 's/^version //p' "$here/zyper.manifest")" ] || fail "the list of another version was not written again as this one's"
rm "$at/media/Books/zz-bad.epub"
# The mark goes at once when the book opens. A file that was no book for one start (zeros, with a book's size
# and time) and is the book itself after it: the list says it does not open and the start does not read it,
# A opens it, and with that its line leaves the list and the next start reads it for its name
size=$(wc -c < "$here/data/books/alice.epub" | tr -d ' ')
head -c "$size" /dev/zero > "$at/media/Books/zz-late.epub"
touch -r "$at/media/Books/alice.epub" "$at/media/Books/zz-late.epub"
again "{until shelf}...." "card 5: zz-late.epub, by , cover none$" "a file of zeros was not marked"
cp "$here/data/books/alice.epub" "$at/media/Books/zz-late.epub"
touch -r "$at/media/Books/alice.epub" "$at/media/Books/zz-late.epub"
again "{until shelf}l.a...." "leaves in zz-late.epub, file 0" "A did not open a book that has an old mark"
also "the shelf opened 0 books, 0 of them" "a marked book whose file has the same size and time was read by the shelf"
! grep -q "zz-late.epub" "$shelf" || fail "a book that opened kept its mark in the list"
again "b................{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame" "a book that opened was not read for its name at the next start"
[ "$(echo "$out" | grep -c "card [0-9]*: Alice's Adventures in Wonderland .*, by Lewis Carroll, cover kept")" = 2 ] || fail "a book that opened does not stand under its own name"
rm "$at/media/Books/zz-late.epub"
again "{until shelf}...." "the shelf opened 0 books, 0 of them" "a book taken from the folder cost a reading"
! grep -q "zz-late.epub" "$shelf" && [ "$(ls "$covers" | wc -l | tr -d ' ')" = 4 ] || fail "a book taken from the folder outside Books stayed in the list, or its cover in the cache"
# A kept cover that is no picture any more is thrown away, and its book is read once more for it
for cover in "$covers"/*; do printf 'no picture' > "$cover"; done
again "{until shelf}r................{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame, and 0 covers from books" "covers that are no pictures were not read again from their books"
four "covers that were no pictures"
! grep -rq "no picture" "$covers" || fail "a kept cover that is no picture stayed in the cache"
# (The reader was left in Alice above, so by Recent she is the first card, and a book nobody opened comes
# after her by its title: its card is asked for by its name, whatever its number)
# A book whose own cover is no picture: its cover is kept, found to be none, asked of the book once more, and
# then the book has no cover until its file changes. No later start reads it
"$python" -I - "$at/media/Books/A Bad Cover.epub" << 'EOF'
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1], "w") as z:
    z.writestr("mimetype", "application/epub+zip")
    z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
               '<rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    z.writestr("book.opf", '<?xml version="1.0" encoding="UTF-8"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">'
               '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="id">bad-cover</dc:identifier><dc:title>A Bad Cover</dc:title>'
               '<dc:creator>The Check</dc:creator><dc:language>en</dc:language></metadata><manifest>'
               '<item id="one" href="one.xhtml" media-type="application/xhtml+xml"/>'
               '<item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/></manifest>'
               '<spine><itemref idref="one"/></spine></package>')
    z.writestr("one.xhtml", '<?xml version="1.0" encoding="UTF-8"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>t</title></head><body><p>One.</p></body></html>')
    z.writestr("cover.png", b"This is no picture, whatever its name says.")
EOF
again "{until shelf}...." "the shelf opened 2 books, 0 of them before its first frame, and 0 covers from books" "a book whose cover is no picture was not asked for it once more, and once only"
also "card [0-9]*: A Bad Cover, by The Check, cover none$" "a book whose cover is no picture does not stand with no cover"
again "{until shelf}...." "the shelf opened 0 books, 0 of them" "a book whose cover is no picture is read at every start"
also "card [0-9]*: A Bad Cover, by The Check, cover none$" "a book whose cover is no picture has a cover at the next start"
rm "$at/media/Books/A Bad Cover.epub"
again "{until shelf}...." "the shelf opened 0 books, 0 of them" "a book taken away cost a reading"
# The covers gone from the cache: the books they are of are read again as they are shown, after the first frame,
# and keep them again. (Right brings the fourth card on the screen; the reader waits for 250 ms with no press)
rm -rf "$covers"
again "{until shelf}r................{until shelf}...." "the shelf opened 4 books, 0 of them before its first frame, and 0 covers from books" "a cover that is gone was read from its book as the shelf was drawn"
four "covers that were gone"
[ "$(ls "$covers" | wc -l | tr -d ' ')" = 4 ] || fail "covers that were gone were not kept again"
# A cover of more than 1 MB is not kept: it is read from the book as it is shown, on the shelf's thread and
# after the first frame, and decoded on the library's; the shelf is done when it has come
"$python" -I - "$at/media/Books/A Large Cover.epub" << 'EOF'
import struct
import sys
import zipfile
import zlib


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


W, H = 600, 800
rows = b"".join(b"\x00" + bytes((y % 256, 90, 60)) * W for y in range(H))
cover = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 0)) + chunk(b"IEND", b"")
with zipfile.ZipFile(sys.argv[1], "w") as z:
    z.writestr("mimetype", "application/epub+zip")
    z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
               '<rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    z.writestr("book.opf", '<?xml version="1.0" encoding="UTF-8"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">'
               '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="id">large-cover</dc:identifier><dc:title>A Large Cover</dc:title>'
               '<dc:creator>The Check</dc:creator><dc:language>en</dc:language></metadata><manifest>'
               '<item id="one" href="one.xhtml" media-type="application/xhtml+xml"/>'
               '<item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/></manifest>'
               '<spine><itemref idref="one"/></spine></package>')
    z.writestr("one.xhtml", '<?xml version="1.0" encoding="UTF-8"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>t</title></head><body><p>One.</p></body></html>')
    z.writestr("cover.png", cover)
EOF
again "{until shelf}...." "card [0-9]*: A Large Cover, by The Check, cover in its book and shown" "a large cover was not shown from its book"
[ "$(ls "$covers" | wc -l | tr -d ' ')" = 4 ] || fail "a cover of more than 1 MB was kept"
again "{until shelf}...." "the shelf opened 1 books, 0 of them before its first frame, and 1 covers from books" "a large cover was read before the shelf's first frame, or its book was read for more than it"
also "card [0-9]*: A Large Cover, by The Check, cover in its book and shown" "a large cover was not shown on a second start"
# A cover of more than 1 MB comes back after a page with no press. The thread has it in hand (a slow reading)
# when A opens the book; it gives way, and after B the shelf asks for the cover again and is done with it shown
BOOKS_READ_SLOW=400
export BOOKS_READ_SLOW
again "....a....b................{until shelf}...." "card [0-9]*: A Large Cover, by The Check, cover in its book and shown" "a large cover did not come back after a page was opened while it was read"
unset BOOKS_READ_SLOW
rm "$at/media/Books/A Large Cover.epub"
# Delete reads the shelf again, and no book that is known. The first frame's covers are the cache's
again "x${o}dd.a${o}r.a...." "the shelf opened 0 books, 0 of them before its first frame, and 0 covers from books" "Delete read the other books again"
also "leaves on screen 0, view 0, sort 0, 3 books" "Delete did not take the book from the shelf of known books"
also "card 1: Dom Casmurro, by Machado de Assis" "the books after a Delete are not the ones that were known"
# Memory: one large book at a time. A FictionBook of megabytes takes several times its size while it is made
# into a book. Two of them alone on the shelf: the first is opened with both known (no reading runs), and then
# with none known, while the shelf's thread reads. The thread gives way to the page, so the most memory held
# is one book's and not two: at most four tenths over the run that opened it alone
rm -f "$at/media/Books"/*
"$python" -I - "$at/media/Books" << 'EOF'
import sys

para = "<p>" + "A long book has many lines, and each of them is read and set. " * 8 + "</p>\n"
for name, title in (("big-one", "Big One"), ("big-two", "Big Two")):
    with open("%s/%s.fb2" % (sys.argv[1], name), "w", encoding="utf-8") as f:
        f.write('<?xml version="1.0" encoding="UTF-8"?>\n<FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0">\n'
                "<description><title-info><author><first-name>The</first-name><last-name>Check</last-name></author>"
                "<book-title>%s</book-title><lang>en</lang></title-info></description>\n<body>\n" % title)
        for section in range(60):
            f.write("<section><title><p>Part %d</p></title>\n" % (section + 1))
            f.write(para * 200)
            f.write("</section>\n")
        f.write("</body>\n</FictionBook>\n")
EOF
must "{until shelf}...." "the shelf opened 2 books, 0 of them before its first frame" "two large books were not read once each"
also "card 1: Big One, by The Check" "a large FictionBook does not stand under its name"
again "a...." "leaves in big-one.fb2" "a large book did not open"
alone=$(echo "$out" | sed -n 's/.*the most memory held \([0-9]*\) MB.*/\1/p')
must "..a...." "leaves in big-one.fb2" "a large book did not open while the shelf's thread read one"
both=$(echo "$out" | sed -n 's/.*the most memory held \([0-9]*\) MB.*/\1/p')
[ -n "$alone" ] && [ -n "$both" ] || fail "the most memory held was not said"
[ "$both" -le $((alone * 14 / 10)) ] || fail "two large books were in memory at once: $both MB with the shelf reading, $alone MB for the book alone"
echo "check-screens: a large book alone $alone MB, and opened while the shelf read one $both MB"
rm -rf "$at"

# As the system starts it, with a picked folder
# (whole paths, as the system's are: the reader tells a picked folder's book by its path's first "/")
pick="$(cd "$here" && pwd)/pick"
rm -rf "$pick"
mkdir -p "$pick/data" "$pick/cache" "$pick/media/Books" "$pick/media/My Comics/deep"
"$python" -I "$(dirname "$0")/notes-book.py" "$pick/media/My Comics/deep/notes.epub"
picked() { # the system's list of picked folders, whether it has a picker, the buttons
	printf '%s' "$3" | awk -f "$tools/keys.awk" > "$keys"
	rm -f "$pick/data/state" "$pick/data/.zy-pick"
	status=0
	out=$(ZY_APP_DIR="$(cd "$here" && pwd)" ZY_DATA_DIR="$pick/data" ZY_CACHE_DIR="$pick/cache" ZY_MEDIA_DIR="$pick/media" ZY_ALLOWED=folder ZY_PICKED="$1" ZY_PICKER="$2" ZY_LANG="${lang:-en}" \
		SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software ZY_FONTS="$sdk/build/fonts" ZY_FACTS="$sdk/facts/pixel2.txt" \
		BOOKS_SAY=1 BOOKS_QUIET=1 ZY_KEYS="$keys" "$prog" 2>&1) || status=$?
}
# The first of these starts reads the books, and the ones after it know them. While they are read the shelf is
# by the files' names, with alice.epub first; read, A Book of Notes is before it. Nobody has touched the
# shelf, so its cursor is on the first card and not on the book that moved: A opens A Book of Notes
picked "My Comics" 1 "{until shelf}a...."
echo "$out" | grep -q "starts on screen 0, view 0, sort 0, 5 books" || fail "a picked folder's book is not on the shelf beside the four"
echo "$out" | grep -q "card 1: A Book of Notes, by The Check" || fail "a book that was read did not go to its own name's place on the shelf"
echo "$out" | grep -q "leaves in .*notes\.epub, file 0" || fail "a shelf nobody touched was not on its first card after its books were read"
picked "" 1 "......"
echo "$out" | grep -q "starts on screen 0, view 0, sort 0, 4 books" || fail "with no folder picked the shelf is not the Books folder's four"
# The word by X is the system's own, in the player's language, and the reader's sentence that names X's
# menu takes it: English, and Portuguese as Brazil writes it
echo "$out" | grep -q "by X: Details; with no bookmark: Bookmark a page from its Details menu\.$" || fail "the word by X is not the system's Details"
lang=pt-BR
picked "" 1 "......"
lang=
echo "$out" | grep -q "by X: Detalhes; with no bookmark: Marque uma página pelo menu Detalhes\.$" || fail "in Portuguese the word by X, or the sentence with it, is not the system's Detalhes"
picked "Gone/../My Comics/." 1 "......"
echo "$out" | grep -q "starts on screen 0, view 0, sort 0, 5 books" || fail "a picked folder that is gone, or a name that is no folder's, changed the shelf"
# (recent first, then by name: A Book of Notes is the first card, and Left of it is the last, Other Folder)
picked "My Comics" 1 "a.r...."
echo "$out" | grep -q "leaves in $pick/media/My Comics/deep/notes.epub, file 0" || fail "a picked folder's book did not open"
picked "My Comics" 1 "l.x${o}a${o}"
[ "$status" = 86 ] && [ -f "$pick/data/.zy-pick" ] || fail "A on Other Folder did not leave with the picker's request (status $status)"
# From a book, by the shelf, to the picker: the start after it is on the shelf, where the picked folder's
# books are, and not in the book that was read before
picked "My Comics" 1 "a.b.l.a...."
[ "$status" = 86 ] || fail "A on Other Folder after a book did not leave for the picker (status $status)"
[ -f "$pick/data/state" ] && ! grep -q "^open " "$pick/data/state" || fail "the start after the picker would be in the book read before, not on the shelf"
# Where the system has no picker to ask, the card is not there: Left of the first card is the last book
picked "My Comics" 0 "l.a...."
[ "$status" = 0 ] && echo "$out" | grep -q "leaves in sherlock-holmes.epub" || fail "with no picker, the shelf's last card is not its last book"
# Six cards. Right ten times goes round to the fifth, a book. Right held as
# long (70 frames: the press and nine repeats) stops at the sixth, Other Folder.
picked "My Comics" 1 "rrrrrrrrrr.a...."
[ "$status" = 0 ] && echo "$out" | grep -q "leaves in " || fail "Right ten times did not go round the shelf to a book"
hold=$(i=0; while [ $i -lt 68 ]; do printf '.'; i=$((i + 1)); done)
picked "My Comics" 1 "R${hold}R.a...."
[ "$status" = 86 ] || fail "Right held did not stop at the shelf's last card (status $status)"
# A long file is not set all at once: Don Quijote (the third card) and three chapters on, into its
# file of some 670 pages, and out at once. A few pages were set at each step, never the file.
picked "" 1 "rr.a.4.4.4"
echo "$out" | grep -q "leaves in don-quijote.epub, file 2" || fail "three chapters on in Don Quijote is not its third file"
most=$(echo "$out" | sed -n 's/.* pages set in all, \([0-9]*\) at the most in one go/\1/p')
[ -n "$most" ] && [ "$most" -le 24 ] || fail "a long file's pages were set all at once ($most in one go)"
# A plain text file in the Books folder is a book: on the shelf by its file's name, opened, read
printf 'The first paragraph\nof a plain text.\n\nIts second.\n' > "$pick/media/Books/A Text.txt"
picked "" 1 "a....."
echo "$out" | grep -q "starts on screen 0, view 0, sort 0, 5 books" || fail "a plain text file is not on the shelf"
echo "$out" | grep -q "leaves in A Text.txt, file 0" || fail "a plain text file did not open as a book"
# (it is one page long: the page after it is the book's end)
picked "" 1 "a.r...."
echo "$out" | grep -q "leaves on screen 3" || fail "the page after a short text's last is not the end's"
rm -rf "$pick" "$keys"
echo "check-screens: PASS (4 starts: every screen, a removed book, the place kept, on two panels; a small book: notes, a link, a picture, Search, its own page, Details on each screen, Delete; a picked folder and Other Folder; a direction held; a long file set a few pages at a time; a plain text file; letters made ready ahead; the word by X in two languages; the books known between starts, a changed one, a damaged list, covers gone and large)"
