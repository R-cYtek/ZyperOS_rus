CHECKS += check-cardsweep
#| launch.sh's sweep of a computer's files (`card_sweep`), lifted out of the script and run by sh
#| on a card in a scratch folder: a card with no mark (ZyperOS Installer's) loses its ._ files,
#| .DS_Store, Thumbs.db and desktop.ini in Roms/ and its .media/, Saves/ and Bios/, and the macOS
#| folders and System Volume Information at its top, while its games, .userdata and each .cheevos
#| stay as they are and the mark is left; with the mark there and no computer's folder nothing is
#| walked; .fseventsd (with a log, or without no_log) or System Volume Information back means a
#| sweep again, .fseventsd with no_log alone never; .metadata_never_index and .fseventsd/no_log made
#| after each sweep and at a start with nothing to sweep, a mark there kept; and Computer
#| Connected > USB Drive takes the mark away before usbdrive
