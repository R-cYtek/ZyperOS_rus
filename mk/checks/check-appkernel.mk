CHECKS += check-appkernel
#@ handhelds
#| the kernel of each handheld in config/handhelds on the A133 (its image's flavor says `SOC=a133`:
#| the TrimUI Brick, Brick Pro and Smart Pro) can hold an app in its box and mount its pack: the
#| system call filter (`SECCOMP`, `SECCOMP_FILTER`), loop devices, squashfs with xz and tmpfs, each
#| set in so many words in the config its kernel is built from (`tools/kernelcfg.sh`), whether its
#| system starts apps yet or not; and the same kernels before the filter (the Brick's patches before
#| 0067, the Smart Pro's own before 0014) fail on the filter and squashfs's xz and on nothing else

check-appkernel:
	@sh tools/appkernel-check.sh
