CHECKS += check-vidturn
#@ skips: linux
#@ slots: 1
#| a video turned by its stream or H.264 frame metadata: the file's own turn, read by the
#| daemon's picture thread (src/mp4d/vid.c) and drawn by the launcher (src/mp4video.c, src/platform.h), gives the shape
#| and the corners that FFmpeg makes of the same file, and the part that fills a box is cut on the sides seen
#| (skipped with a message without FFmpeg and its headers, or SDL2)

VT := build-native/vidturn
check-vidturn:
	@if ! command -v ffmpeg >/dev/null || ! pkg-config --exists libavformat libavcodec libavutil libswscale sdl2; then \
		echo "check-vidturn: skipped, no FFmpeg with its headers, or no SDL2"; exit 0; fi; \
	mkdir -p $(VT) && \
	$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -D_GNU_SOURCE -O1 -g -fsanitize=undefined -Isrc \
	      `pkg-config --cflags libavformat libavcodec libavutil libswscale sdl2` \
	      -o $(VT)/check tools/vidturn-check.c src/mp4d/far.c src/subs.c \
	      `pkg-config --libs libavformat libavcodec libavutil libswscale sdl2` -lm -lpthread && \
	ffmpeg -v fatal -y -f lavfi -i "color=red:s=320x180:r=30:d=1[a];color=lime:s=320x180:r=30:d=1[b];color=blue:s=320x180:r=30:d=1[c];color=yellow:s=320x180:r=30:d=1[d];[a][b]hstack[t];[c][d]hstack[u];[t][u]vstack" \
	       -c:v mpeg4 -q:v 3 -pix_fmt yuv420p $(VT)/lies.mp4 && \
	set -- && for t in 0 90 180 270; do \
		ffmpeg -v fatal -y -display_rotation $$t -i $(VT)/lies.mp4 -c copy $(VT)/turned-$$t.mp4 && \
		ffmpeg -v fatal -y -i $(VT)/turned-$$t.mp4 -frames:v 1 -pix_fmt rgb24 -f rawvideo $(VT)/turned-$$t.rgb || exit 1; \
		case $$t in 90|270) w=360 h=640;; *) w=640 h=360;; esac; \
		set -- "$$@" $(VT)/turned-$$t.mp4 $$w $$h $(VT)/turned-$$t.rgb; done && \
	if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q ' libx264 '; then \
		ffmpeg -v fatal -y -i $(VT)/lies.mp4 -c:v libx264 -threads 2 -g 60 -bf 0 \
		       -bsf:v h264_metadata=display_orientation=insert:rotate=90 $(VT)/frame.mp4 && \
		ffmpeg -v fatal -y -display_rotation -90 -i $(VT)/frame.mp4 -c copy $(VT)/both.mp4 || exit 1; \
		set -- "$$@" $(VT)/frame.mp4 360 640 $(VT)/turned-90.rgb \
		       $(VT)/both.mp4 360 640 $(VT)/turned-270.rgb \
		       $(VT)/lies.mp4 640 360 $(VT)/turned-0.rgb; \
	else echo "check-vidturn: no libx264 for the additional frame metadata cases"; fi && \
	SDL_VIDEODRIVER=dummy ./$(VT)/check "$$@"
