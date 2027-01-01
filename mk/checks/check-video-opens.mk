CHECKS += check-video-opens
#@ slots: 1
#| what the player shows from the press until a video's first picture, on the real launcher in desk mode's dummy
#| window against a stand-in daemon that opens a file only when told to: the video's page at once, its title and
#| keys, and past half a second the ring in its empty picture, never a song's page and never the last picture of
#| the video before: with Up, Down, X, A, B and the lock meanwhile, by R1 and by itself, and for a file that does not
#| open; one with sound alone has the song's page once it is open, and Repeat One goes on over a round's last picture

check-video-opens: native
	@python3 tools/video-opens-check.py
