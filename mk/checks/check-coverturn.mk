CHECKS += check-coverturn
#@ skips: linux
#@ slots: 1
#| a film's cover made from its own frame (src/mp4d/cover.c): all four turns have the shape and corners
#| FFmpeg shows, with the 480-pixel height bound on the picture after its turn; large, small and tall
#| frames, and pixels twice as wide or half as wide as high. Carried PNG and JPEG art comes out byte
#| for byte, even when the film is turned (skipped without FFmpeg and its headers, or SDL2_image)

CT := build-native/coverturn
check-coverturn:
	@if ! command -v ffmpeg >/dev/null || ! pkg-config --exists libavformat libavcodec libavutil libswscale SDL2_image; then \
		echo "check-coverturn: skipped, no FFmpeg with its headers, or no SDL2_image"; exit 0; fi; \
	mkdir -p $(CT) && \
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=undefined -fno-sanitize-recover=all -Isrc \
	      `pkg-config --cflags libavformat libavcodec libavutil libswscale SDL2_image` \
	      -o $(CT)/check tools/coverturn-check.c src/mp4d/cover.c \
	      `pkg-config --libs libavformat libavcodec libavutil libswscale SDL2_image` -lm || exit 1; \
	set --; for shape in wide large small tall wide-pixels tall-pixels; do \
		case $$shape in \
			wide)        s=320x180 sar=1   w=640  h=360 tw=270 th=480;; \
			large)       s=640x360 sar=1   w=852  h=480 tw=270 th=480;; \
			small)       s=80x48   sar=1   w=160  h=96  tw=96  th=160;; \
			tall)        s=180x320 sar=1   w=270  h=480 tw=640 th=360;; \
			wide-pixels) s=320x180 sar=2   w=1280 h=360 tw=134 th=480;; \
			tall-pixels) s=320x180 sar=1/2 w=320  h=360 tw=360 th=320;; \
		esac; \
		ffmpeg -v fatal -y -f lavfi -i "color=red:s=$$s:r=1:d=1[a];color=lime:s=$$s:r=1:d=1[b];color=blue:s=$$s:r=1:d=1[c];color=yellow:s=$$s:r=1:d=1[d];[a][b]hstack[t];[c][d]hstack[u];[t][u]vstack,setsar=$$sar" \
		       -c:v mpeg4 -q:v 3 -pix_fmt yuv420p $(CT)/$$shape.mp4 || exit 1; \
		for t in 0 90 180 270; do \
			f=$(CT)/$$shape-$$t; \
			ffmpeg -v fatal -y -display_rotation $$t -i $(CT)/$$shape.mp4 -c copy $$f.mp4 && \
			ffmpeg -v fatal -y -i $$f.mp4 -frames:v 1 $$f.png || exit 1; \
			case $$t in 90|270) set -- "$$@" $$f.mp4 $$tw $$th $$f.png;; \
				*) set -- "$$@" $$f.mp4 $$w $$h $$f.png;; esac; \
		done; \
	done; \
	if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q ' libx264 '; then \
		ffmpeg -v fatal -y -i $(CT)/wide.mp4 -c:v libx264 -threads 2 \
		       -bsf:v h264_metadata=display_orientation=insert:rotate=90 $(CT)/frame.mp4 || exit 1; \
		set -- "$$@" $(CT)/frame.mp4 270 480 $(CT)/wide-90.png; \
	else echo "check-coverturn: no libx264 for the additional frame metadata case"; fi; \
	./$(CT)/check "$$@" || exit 1; \
	ffmpeg -v fatal -y -i $(CT)/wide-0.png -frames:v 1 $(CT)/art.jpg || exit 1; \
	for art in $(CT)/wide-0.png $(CT)/art.jpg; do \
		ffmpeg -v fatal -y -i $(CT)/wide-90.mp4 -i $$art -map 0:v -map 1:v -c copy \
		       -disposition:v:1 attached_pic $(CT)/carried.mp4 && \
		./$(CT)/check carried $(CT)/carried.mp4 $$art || exit 1; \
	done
