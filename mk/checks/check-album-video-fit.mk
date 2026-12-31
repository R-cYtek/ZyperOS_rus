CHECKS += check-album-video-fit
#@ slots: 1
#| Album's viewer in the headless launcher: wide, tall and square video frames with and without
#| an upright preview. A circle stays round and the preview keeps its own shape.
check-album-video-fit: native
	@'$(PYIMG)' tools/album-video-fit-check.py
