CHECKS += check-vidstart
#@ skips: linux
#@ slots: 1
#| a video's sound begins with its picture, with the daemon's own player thread (src/mp4d/mp4d.c), its decoders and its
#| picture thread (src/mp4d/vid.c), a CPU that just keeps up, and an output that plays at the film's pace: from the
#| start, from a place in it, held and let go; and what has no picture to wait for (a song, a picture nothing decodes, a
#| screen that is dark or goes dark) is heard all the same (skipped with a message without FFmpeg and its headers)

VS := build-native/vidstart
check-vidstart:
	@if ! command -v ffmpeg >/dev/null || ! pkg-config --exists libavformat libavcodec libavutil libswscale libavfilter; then \
		echo "check-vidstart: skipped, no FFmpeg with its headers"; exit 0; fi; \
	mkdir -p $(VS) && \
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      `pkg-config --cflags libavformat libavcodec libavutil libswscale libavfilter` \
	      -o $(VS)/check tools/vidstart-check.c src/mp4d/dec.c src/mp4d/far.c src/subs.c \
	      `pkg-config --libs libavformat libavcodec libavutil libswscale libavfilter` -lm -lpthread && \
	ffmpeg -v fatal -y -f lavfi -i testsrc2=d=20:s=320x180:r=30 -f lavfi -i sine=d=20 -c:v mpeg4 -g 60 -c:a aac $(VS)/film.mp4 && \
	ffmpeg -v fatal -y -f lavfi -i sine=d=5 -c:a aac $(VS)/song.m4a && \
	python3 -c "import sys; b = open(sys.argv[1], 'rb').read(); n = b.count(b'mp4v'); open(sys.argv[2], 'wb').write(b.replace(b'mp4v', b'zzzz')); sys.exit(not n)" $(VS)/film.mp4 $(VS)/broken.mp4 && \
	./$(VS)/check $(VS)/film.mp4 $(VS)/song.m4a $(VS)/broken.mp4
