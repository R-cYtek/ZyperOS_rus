CHECKS += check-screenshare
#| the launcher's side of Share Screen (`src/screenshare.c`), on a pretend handheld (a few files, a
#| zystream that is a flag, a list of what was asked): no start with no address or no random
#| bytes; the capture asked for before zystream starts, no share where it does not start, and
#| asked for again as somebody comes to watch, as it ends by itself with no reader; the door's file written before zystream starts, the key and the PIN in it and never in
#| the arguments; the code's address with the key and the typed one without; viewers told as
#| they come and go, looked at four times a second at most; the smaller picture told once when
#| zystream took it by itself and not when a heavy game asked for it; five wrong PINs giving a
#| new PIN in the door, SIGHUP and the news, the key unchanged; the PIN off for the share after
#| zystream's third time, told once, with no PIN to show; the pipe by which zystream knows that
#| the launcher lives, one end given to it and the other held for as long as the share is on; a
#| launcher that starts and finds a share that nobody handed over ending it, its files gone; a share
#| handed over before a port taken back after it with its code, its PIN and who watches, ended and said
#| where its sender does not listen, and only looked at and stopped by the menu over the port; who holds
#| a share told on real pipes (`src/sharetie.h`), with every way that ends it;
#| zystream gone by itself or
#| the address changed ending the share with nothing left behind, and one with no picture to
#| give told as that; a taken port giving the next
#| one, and none free giving no share; Immich's backup held while somebody watches and let go by every end
#| of that (the last one leaving, one counted out with no goodbye, a sender that died, a launcher that starts
#| again); a heavy game starting at half size and 20 a second; the
#| stop (SIGTERM, SIGKILL if it stays), also of a share this process never looked at, and with no wait, the one that stays ended later.
#| With a recording that runs, a press that would start a share only says so, and the same one
#| within eight seconds ends the recording and goes on. Then a share to a TV
#| (`src/sharetv.c`) the same way: nothing at all where it was never set up; the capture before zycast and again once the TV answered, zycast's arguments, the TV taking the picture told once,
#| slow and well again, each end with its reason (cannot, taken, gone) kept until it was shown,
#| the screen going off as no failure, the Wi-Fi gone ending it at once, one found at
#| a start ended, never two at once, and a TV's name that is one line. Last, the TVs found (`src/tvfind.c`), from packets built here: one is
#| listed once, with what it says last; none from another subnet, none that names an address
#| outside the handheld's own, the handheld's, the network's or the broadcast one, no speaker,
#| nothing that is no answer, eight at most; and two with one name are known as such. And a share
#| left alone (`src/shareidle.h`), on Auto Off's own clock: an hour with no button ends it, the
#| pop-up first and once, with Auto Off at Never and on the charger too; a button, or a song or a
#| film, starts the hour again; a time when nobody read the buttons is not counted; and only a
#| program that is the share's own is ever told to end. And a share to a TV beside one to browsers
#| (`tools/sharebeside-check.c`): no TV answers, a TV refuses, goes away, freezes or is taken over, zycast
#| crashes or hangs, the player stops it, and the browsers' share keeps its code, PIN, viewer and sender.
#| And its address (`src/sharefront.c`, on the loopback): zyperos.local and port 80 leading to the page by the
#| number and zystream's port; port 80 free at the moment File Transfer or Player 2 asks for it and
#| the share's again after them, a name that another part has never stopped by the share, and one the share
#| started gone with it; the QR code the same through all of it; and a TV's answer that came to the name's
#| socket listed by the search. And the hotspot that the browsers' screens share (`tools/sharehot-check.c`):
#| who has it, whose DNS it answers with, its end with the last of them, and a browser's way over it
#| (`src/webway.c`), up, stopped, never up and refused
