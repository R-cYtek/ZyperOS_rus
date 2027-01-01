CHECKS += check-desk-fonts
#| desk mode's own words (src/device/deskface.c) open their faces through ui_face_open, one thread in
#| SDL_ttf's library at a time, and let go of it as the window goes: the real launcher in desk mode's
#| dummy window, five starts, with tools/fontcalls.c loaded into it. Two threads that open faces at
#| once can crash the library, and the first words come as the cards' workers open theirs (needs SDL2)

check-desk-fonts: native
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then python3 tools/desk-fonts-check.py; \
	else echo "check-desk-fonts: skipped, no SDL2"; fi
