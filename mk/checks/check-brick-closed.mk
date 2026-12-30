CHECKS += check-brick-closed
#| the Brick's closed files from their one list (plastron's `board/brick/closed-files.txt`): the
#| list well made (each name on the card its sum's); the start's `closed_check` passing a card
#| with them all by their sizes, failing one missing, cut short, no folder or no list; the whole read
#| after the first frame (`closed_read`) reporting one that cannot be read, stopping nothing until the
#| launcher says that nothing runs, with the picture after the launcher's end, and the next start reading
#| them first where that came too late; and `stat -c` in those
#| images' BusyBox; `closed_report`'s lines for
#| the card's `zyperos-no-start.txt`, with old and new list lines, and ZyperOS's init putting them
#| on the games partition; the packages' check, links and the image's lists; System Update's list
#| naming each file as the list does; `make brick-fetch` getting each from its URL and stopping on
#| a wrong one; the log pack's count of them (`src/device/brick_hw.c`) over the real list's lines
