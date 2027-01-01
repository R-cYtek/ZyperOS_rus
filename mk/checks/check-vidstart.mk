CHECKS += check-vidstart
#@ skips: linux
#@ slots: 1
#| a video's sound begins with its picture, with the daemon's own player thread (src/mp4d/mp4d.c), its decoders and its
#| picture thread (src/mp4d/vid.c), a CPU that just keeps up, and an output that plays at the film's pace: from the
#| start, from a place between keyframes, held and let go, a jump as it opens, pictures that end before the sound, silent and audible edits, subtitles, cancelled reads; and what has no picture to wait for (a song, a picture nothing decodes, a
#| screen that is dark or goes dark) is heard all the same (skipped with a message without FFmpeg and its headers)

VS := build-native/vidstart
check-vidstart:
	@if ! command -v ffmpeg >/dev/null || ! pkg-config --exists libavformat libavcodec libavutil libswscale libavfilter; then \
		echo "check-vidstart: skipped, no FFmpeg with its headers"; exit 0; fi; \
	mkdir -p $(VS) && \
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      `pkg-config --cflags libavformat libavcodec libavutil libswscale libavfilter` \
	      -o $(VS)/check tools/vidstart-check.c -DFAR_PATH="\"$(VS)/window-$$$$\"" src/mp4d/far.c src/subs.c \
	      `pkg-config --libs libavformat libavcodec libavutil libswscale libavfilter` -lm -lpthread && \
	ffmpeg -v fatal -y -f lavfi -i testsrc2=d=20:s=320x180:r=30 -f lavfi -i sine=d=20 -c:v mpeg4 -g 60 -c:a aac $(VS)/film.mp4 && \
	ffmpeg -v fatal -y -i $(VS)/film.mp4 -map 0:v -c copy -output_ts_offset 1 $(VS)/silent.mp4 && \
	ffmpeg -v fatal -y -f lavfi -i sine=d=5 -c:a aac $(VS)/song.m4a && \
	ffmpeg -v fatal -y -i $(VS)/film.mp4 -map 0 -c copy -output_ts_offset 1 $(VS)/offset.mp4 && \
	python3 -c "import sys; b = open(sys.argv[1], 'rb').read(); n = b.count(b'mp4v'); open(sys.argv[2], 'wb').write(b.replace(b'mp4v', b'zzzz')); sys.exit(not n)" $(VS)/film.mp4 $(VS)/broken.mp4 && \
	printf '1\n00:00:00,500 --> 00:00:01,750\nAcross\n\n2\n00:00:02,000 --> 00:00:02,500\nAfter\n' > $(VS)/cues.srt && \
	ffmpeg -v fatal -y -i $(VS)/film.mp4 -map 0:v -c copy $(VS)/zero.mp4 && \
	ffmpeg -v fatal -y -itsoffset 1 -i $(VS)/film.mp4 -i $(VS)/cues.srt -map 0:v -map 1:s -c:v copy -c:s mov_text $(VS)/captions.mp4 && \
	ffmpeg -v fatal -y -itsoffset 1 -i $(VS)/film.mp4 -i $(VS)/film.mp4 -i $(VS)/cues.srt \
	       -map 0:v -map 1:a -map 1:a -map 2:s -c copy -c:s mov_text $(VS)/edit.mp4 && \
	python3 -c "from pathlib import Path; b = Path('$(VS)/offset.mp4').read_bytes(); i = b.rindex(b'mp4a'); j = b.index(b'esds', i); Path('$(VS)/unknown.mp4').write_bytes(b[:i] + b'zzza' + b[i+4:j] + b'zzds' + b[j+4:])" && \
	ffmpeg -v fatal -y -t 8 -i $(VS)/film.mp4 -i $(VS)/film.mp4 -map 0:v -map 1:a -c copy $(VS)/short.mp4 && \
	./$(VS)/check $(VS)/film.mp4 $(VS)/song.m4a $(VS)/broken.mp4 $(VS)/silent.mp4 $(VS)/offset.mp4 \
	              $(VS)/zero.mp4 $(VS)/captions.mp4 $(VS)/edit.mp4 $(VS)/unknown.mp4 $(VS)/short.mp4
