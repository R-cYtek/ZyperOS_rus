CHECKS += check-installer
#| ZyperOS Installer's version is ZyperOS's, and its page wears this repository's colors, fonts and
#| Zyper (its Rust tests run in CI, for a change to any file they read); with Node, every text of
#| the page and of its Rust side has its translation in each of the ten files of
#| `installer/ui/lang/`, with the same values in it, no text is shown without one, and the Android
#| app names the buttons and boards the guides send people to as the installer does
#| (`installer/tools/check-lang.mjs`; how to add a text is in [the installer's
#| README](../installer/README.md#a-new-or-changed-text))
