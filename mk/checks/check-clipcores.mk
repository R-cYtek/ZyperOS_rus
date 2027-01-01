CHECKS += check-clipcores
#@ handhelds
#| the cores a clip is made in (diatom/src/clipcores.h): each was measured to play one as its game was
#| played, on the file that ships, and a core whose pin moved is red until `sh mk/clipcores-check.sh`
#| has measured the new one; every core of a system that rewinds from the start is in the list

check-clipcores:
	@python3 tools/clipcores-check.py
