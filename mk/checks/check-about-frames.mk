CHECKS += check-about-frames
#| About makes no text again while it stands still (src/menu_panel.c, src/about_screen.c): desk mode's
#| dummy window as the Pixel 2, on each of its pages and on Thanks walked down, the font measures and
#| renders at most 40 texts in 160 frames (in each eight seconds of them on a slower computer) and
#| none in most of them (`state`'s text_work), and some as each page comes; a page that drew the rows outside its
#| window too made 370 in each (builds the host launcher)
.PHONY: check-about-frames
check-about-frames: native
	@python3 tools/about-frames-check.py
