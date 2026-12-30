#@ skips: linux
CHECKS += check-zystream
#| Share Screen's sender (`src/zystream/`). With no socket, under the address and undefined-
#| behavior sanitizers: the one STUN answer, the browser's offer and our answer, RTP for H.264
#| and Opus and the SRTP seal against bytes made another way, and every reader of network bytes
#| against broken, cut and random input; the source and the encoder against the capture's
#| shared memory written as the capture will write it (every picture kind, a new size from one
#| picture to the next, sound in whole pieces, a still screen's picture again), and a capture that
#| is only starting, or was leaving, asked again for some seconds; and with the capture itself, no picture
#| and no sound without the share's sign on the panel: the card at once as a share starts, the last
#| picture for as long as the sign is away or nobody draws, a page over a port that cannot be shown, the pictures again when it is back, and a
#| private page's card with no wait, and silence before a private page is up where the capture hangs.
#| A slow encoder always has another picture ready. The sender must process the sound and return
#| to the main loop after each picture. Then zystream itself over the loopback: the page and nothing outside its folder, no start with a door's
#| file that is not whole, no offer without the key or the PIN, the handheld's name led to its address and nothing else had by it, the UDP port silent to junk, to
#| an unsigned request and to a stranger's handshake, two viewers with a password each, five
#| wrong PINs closing the PIN, a new PIN taken only after its wait, the wait twice as long the
#| second time and no PIN at all after the third, the key opening through all of it, the picture's port never the
#| page's nor one under 1024, which a browser drops, a silent
#| viewer dropped, no encoder with nobody watching, the state's file, and the share ended once
#| the launcher's end of its pipe is closed, or handed over to a port and taken back after it. Last, somebody
#| hostile against the sanitizers' build of zystream (`tools/zystream-hostile.c`): a stranger's
#| datagrams of every size and kind, lengths that lie, a real handshake and RTCP with nobody
#| let in, a site's name as the Host and a site's Origin, a head and a body too long, and a
#| flood while somebody watches; and a guest that was let in: a certificate that is not its
#| offer's, a handshake changed bit by bit, RTCP with no seal, with a broken one and with junk
#| behind a right one, data where a viewer sends none, and a whole new picture asked for
#| without end. Each half skips without its libraries (libcrypto; libx264 and Opus; OpenSSL)
