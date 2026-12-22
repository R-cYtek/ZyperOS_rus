CHECKS += check-writer-names
#| other disk image writers (balenaEtcher, Raspberry Pi Imager, Rufus) named only in a TrimUI handheld
#| page's question whose answer is No, in the comparison posts, and in the notes of releases already out

check-writer-names:
	@python3 tools/writer-names-check.py
