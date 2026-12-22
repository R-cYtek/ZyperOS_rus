CHECKS += check-cheatsdl
#| The cheats download (src/cheatsdl.h) on a zip the check makes: its end and index are read, only
#| the card's collections kept, a name with a folder in it, a hidden one and one bigger than 4 MB
#| refused; a ROM matches its own name, its name with a code type, then its title and region in
#| libretro's loose rule (`(U)` is `(USA)`), never another game that starts the same; a deflated
#| and a stored entry are inflated, checked against their CRC-32 and written byte for byte where
#| the in-game list reads them, a damaged one is refused; `.none`, files and no folder are told
#| apart; a system is counted from the card, the games a run lists: its system card's, and its
#| second card's only with that card in (src/dlcard2.h), which a run given the card lists after
#| them, their files under the system card's Cheats/<its folder>; the card pulled mid-run, its games
#| are left with nothing written, and the next run given no card lists none; deleting the
#| downloaded ones keeps your own file. No network
