CHECKS += check-n64-texture-list
#| A new texture in ParallelN64's Glide64 costs the same however many there are
#| (`mk/patches/parallel-n64-texture-list.patch`): the build script applies the patch and the core
#| is stamped with it, the patch fits the pin and changes the list of textures only, and
#| `tools/n64-texture-list-check.c`, built with the list as it was and as it is, deletes and finds
#| the same textures in 300000 uploads, and uses no freed entry (address sanitizer, where the
#| compiler has it). With 4000 in the list the old one must be slow and the new one must not. All but the first need the pin's source archive on the computer, and the check
#| says so when it skips them

check-n64-texture-list:
	@sh tools/n64-texture-list-check.sh
