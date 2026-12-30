CHECKS += check-core-gpu-size
#| a core on OpenGL ES that says in the middle of a game that its pictures grow or shrink
#| (`SET_SYSTEM_AV_INFO`, a PSP game's Rendering Resolution) has an area of that size before the
#| call is answered, on the context it has (diatom/src/env.c, diatom/src/hw.c): not while the game
#| loads or after it, not for `SET_GEOMETRY`, a Vulkan core or one the CPU draws, and the core hears
#| no when the port cannot make it; a recording started after it has room for two such frames
#| (diatom/src/rec.c). `make check-gpu-upright` draws such a picture

# Diatom's own files with a made-up core and a port that only notes what it is
# asked. Plain C, no device.
check-core-gpu-size: build-native/core-gpu-size-check
	@./build-native/core-gpu-size-check

build-native/core-gpu-size-check: tools/core-gpu-size-check.c diatom/src/env.c diatom/src/hw.c diatom/src/rec.c \
                                    diatom/src/diatom.h diatom/include/diatom_port.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -O1 -g -Idiatom/src -Idiatom/include -o $@ \
	      tools/core-gpu-size-check.c diatom/src/env.c diatom/src/hw.c \
	      diatom/src/stick.c diatom/src/player2.c -lm -lpthread
