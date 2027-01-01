CHECKS += check-diatom-rewind
DIATOM_APART += check-rewind
#@ slots: 1
#| Rewind, Slow Motion and Last Time On... in Diatom (`make -C diatom check-rewind`, a third of its suite's
#| time, so apart from `check-diatom`): every frame of the last ones gone back to and found as it was, bit
#| for bit, under the address and the thread sanitizer, its picture, words and sound, then the key held
#| and let go against the stub core, a game's saves under it, its limits and what is kept (`diatom/test/rewind*.py`),
#| its clips (`diatom/test/clips.py`), and that a clip leaves everything in its game's save folder as it was,
#| whatever the core keeps there and whenever it asks for it (`diatom/test/clipsaves.py`; skips without SDL2)
.PHONY: check-diatom-rewind
check-diatom-rewind:
	@if pkg-config --exists sdl2 2>/dev/null || command -v sdl2-config > /dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub && \
		$(MAKE) --no-print-directory -C diatom check-rewind; \
	else \
		echo "check-diatom-rewind: skipped, no SDL2"; \
	fi
