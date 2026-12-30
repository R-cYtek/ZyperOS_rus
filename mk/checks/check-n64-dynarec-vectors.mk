CHECKS += check-n64-dynarec-vectors
#| ParallelN64's translator with its passes asking about all host registers at once
#| (`mk/patches/parallel-n64-dynarec-vectors.patch`) makes the same code: the build script applies
#| the patch and the core is stamped with it, the patch fits the pin, and
#| `tools/n64-dynarec-vectors-check.c`, built with the whole translator as it was and as it is,
#| gives the same bytes and the same tables for at least 24000 random programs (those that end the
#| translator are not counted, and must be the same ones for both). The fit and the comparison
#| need the pin's source archive on the computer, and the comparison a 64-bit ARM one; the check
#| says so when it skips them

check-n64-dynarec-vectors:
	@sh tools/n64-dynarec-vectors-check.sh
