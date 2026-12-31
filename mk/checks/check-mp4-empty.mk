CHECKS += check-mp4-empty
#@ slots: 1
#| MP4 on Home without media: the system card folders, no playable rows and B back to Home
check-mp4-empty: native
	@python3 tools/mp4-empty-check.py
