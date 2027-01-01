CHECKS += check-mesa-vulkan
#| the ports' second Mesa (plastron's `package/mesa3d-vulkan`), the parts that need no Mesa build:
#| the picture turned for a panel mounted turned (`rotate.h` of its patch 0003) with every pixel in
#| its place, padded rows and one-line pictures too; the note of a first picture (patch 0006) made
#| once and not by PortMaster's splash; the package's hook stopping a build that took another
#| Mesa's shader compilers; its folder the one that launch.sh and the launcher look in, and under no
#| variable name that Buildroot sets itself

check-mesa-vulkan:
	@python3 tools/mesa-vulkan-check.py
