CHECKS += check-appslevel
#@ handhelds
#| no handheld starts apps on a kernel that does not state it may: for each image, the level its
#| kernel states (`zyapps=N` in the version text), worked out by the kernel build's own lines and
#| read by zyrun's own reader (`src/zyrun.c`), is the number in its board's `linux/apps-level` and
#| the one its `device.sh` asks for (`APPS_KERNEL`); the kernel's config, as its sources say it,
#| has every option that level promises (plastron's `board/zyperos/apps-level.needs`, the one
#| list), and every kernel build holds the `.config` it made to the same list before it builds
#| or hands on a kernel: one option left out, off or a module stops it, tried for each option,
#| and so does a file that is no made config; every option the box's program names is on the
#| list; `APPS_OPEN`, whether every app opens there in a release, is 1 or empty, and 1
#| only where the image has the tools for apps; the Simulator's kernel states what the Pixel 2's file
#| asks; and on each handheld that has the tools for apps zyrun refuses a kernel with no word, one
#| a level under the line, and a `device.sh` with no line

check-appslevel:
	@sh tools/appslevel-check.sh
