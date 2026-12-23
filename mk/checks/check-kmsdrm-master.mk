CHECKS += check-kmsdrm-master
#| a port whose window is made while its own splash still holds the display gets the display at the
#| first frame after it: SDL2's KMSDRM (plastron's
#| `board/zyperos/patches/sdl2/0005-kmsdrm-ask-for-the-display-as-the-first-frame-goes-up.patch`)
#| asks to be DRM master as the first frame's mode is set, in the plain swap and in the turned one,
#| and not only as the window is made; `KMSDRM_SetFirstFrame`, cut out of the patch and run over a
#| stand-in for the kernel's rule, is refused while the splash holds the display and works once it
#| is gone, and as SDL had it stays refused for good ("Could not set videomode on CRTC.", Devolver
#| Bootleg and Shovel Knight Pocket Dungeon on the Pixel 2's 1.1.2); a refused first frame's buffer
#| goes back, so the next swap sets the mode; a window that goes fullscreen keeps the frame just
#| drawn (`0006-kmsdrm-keep-the-drawn-frame-when-the-mode-stays.patch`), which new, empty surfaces
#| replaced: FreeCiv draws its menu once, and was black; every image with SDL2's KMSDRM takes both
check-kmsdrm-master:
	@python3 tools/kmsdrm-master-check.py
