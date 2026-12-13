CHECKS += check-db-close
#| every Python script in the tree closes each SQLite database it opens itself (`contextlib.closing`
#| or `.close()`), never leaving one to Python's collector, whose close can land in a launcher's
#| start and fail its open (check-homesys-groups' and check-recents-played's flake)

check-db-close:
	@python3 tools/db-close-check.py
