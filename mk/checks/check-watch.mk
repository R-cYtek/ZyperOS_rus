CHECKS += check-watch
#| Share Screen's page (`res/web/watch`) in a headless Chrome driven over its debugging port, with
#| zystream's test picture on the loopback: an address typed by hand meets the PIN's boxes, a
#| wrong PIN says so with the tries left, the right one shows the picture with the handheld's
#| name, the sound starts off, a code's address shows the picture at once, the sender gone makes
#| the page say the share ended under its bar, the sender back brings the picture again by
#| itself, and a key that is not this share's shows none. In an iPhone's sign-in
#| sheet the way to Safari stands at the top, with the handheld's name and no other site's, with the PIN's boxes and
#| the picture whole under it, and a finger's tap reaches each box. Skips without Chrome, without
#| zystream's libraries, or without the play page's frame
