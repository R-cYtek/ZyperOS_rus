CHECKS += check-pixelgate-langs
#| which languages `tools/pixel-gate.py --targeted` adds to its first look for a change to the
#| strings, in a scratch repository: an existing string's text in a language changed, its
#| translation added or taken away, or a line of C that drew one string drawing another with the
#| same English, counts that language (English with the pseudo-locale); a string new or gone in
#| every language, a note and a string moved to another file count none (main counted every
#| language for a new string, twice the first look)

check-pixelgate-langs:
	@python3 -I tools/pixelgate-langs-check.py
