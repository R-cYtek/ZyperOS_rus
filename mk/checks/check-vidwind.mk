CHECKS += check-vidwind
#@ skips: linux
#@ slots: 1
#| a video rewound and run forward (WIND) and shown a picture at a time (STEP), with the daemon's own player thread
#| (src/mp4d/mp4d.c) and picture thread (src/mp4d/vid.c), on a CPU that keeps up and on one that does not: the picture
#| never goes the other way, there is no sound till it is let go, and it goes on from the picture that was out; at the
#| start and the end it stands (skipped with a message without FFmpeg and its headers)

VW := build-native/vidwind
check-vidwind:
	@if ! command -v ffmpeg >/dev/null || ! pkg-config --exists libavformat libavcodec libavutil libswscale libavfilter; then \
		echo "check-vidwind: skipped, no FFmpeg with its headers"; exit 0; fi; \
	mkdir -p $(VW) && \
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      `pkg-config --cflags libavformat libavcodec libavutil libswscale libavfilter` \
	      -o $(VW)/check tools/vidwind-check.c src/mp4d/dec.c src/mp4d/far.c src/subs.c \
	      `pkg-config --libs libavformat libavcodec libavutil libswscale libavfilter` -lm -lpthread && \
	ffmpeg -v fatal -y -f lavfi -i testsrc2=d=60:s=320x180:r=25 -f lavfi -i sine=d=60 -c:v mpeg4 -g 100 -bf 2 -c:a aac $(VW)/film.mp4 && \
	./$(VW)/check $(VW)/film.mp4 0 && ./$(VW)/check $(VW)/film.mp4 15000
