CHECKS += check-diatom-rec
DIATOM_APART += check-rec
#@ slots: 1
#| a screen recording in Diatom against the stub core, with an encoder of the check's own (`make -C diatom check-rec`,
#| a fifth of its suite's time, so apart from `check-diatom`): MENU's chord let go, held and held again,
#| every frame and all the sound handed over, each at its place, the game going on with an encoder that is
#| slow, stuck, dead or not there, and each way a recording ends by itself (`diatom/test/rec.py`; its rate is `check-recrate`'s;
#| skips without SDL2)
.PHONY: check-diatom-rec
check-diatom-rec:
	@if pkg-config --exists sdl2 2>/dev/null || command -v sdl2-config > /dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub && \
		$(MAKE) --no-print-directory -C diatom check-rec; \
	else \
		echo "check-diatom-rec: skipped, no SDL2"; \
	fi
