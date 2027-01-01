CHECKS += check-portvk
#| which ports can start with Vulkan (`src/portvk.h`), over made-up ports and small ELF files in /tmp:
#| a 64-bit program with OpenGL ES 2 through Zink, one that asks for Vulkan by a function, its library
#| or SDL's surface by itself; no choice for a 32-bit program (by PORT_32BIT, by the program gptokeyb
#| is told of, or by one with no 64-bit twin), for one that asks the ES library for a function of ES 3,
#| for a port that starts Weston, crusty or RetroArch, for PortMaster and for a script with no folder; a program that is cut
#| off, whose tables lie or are larger than any program's says nothing; a script longer than any port's
#| has no choice, and one made to take long, with thousands of files, holds the launcher's thread for
#| no time worth a word; the system has the choice with the second Mesa's files alone

check-portvk: build-native/portvk-check
	@./build-native/portvk-check

build-native/portvk-check: tools/portvk-check.c src/portvk.c src/portvk.h src/portinfo.c src/portinfo.h src/card2io.c src/card2io.h src/pathat.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=bounds \
	      -o $@ tools/portvk-check.c src/portvk.c src/portinfo.c $(CARD2IO_SRC) -lpthread
