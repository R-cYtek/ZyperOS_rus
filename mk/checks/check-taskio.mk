CHECKS += check-taskio
#@ handhelds
#| the kernel of every handheld in config/handhelds whose image has Flash Drive (plastron's
#| usbdrive, by its image's Buildroot config) has task I/O accounting (CONFIG_TASKSTATS,
#| CONFIG_TASK_XACCT, CONFIG_TASK_IO_ACCOUNTING), so usbdrive counts what the computer writes from
#| the gadget's file-storage thread's `/proc/PID/io` as it is served, not from the partition's
#| `/sys` stat up to 30 s late; read from the config its kernel is built from, as check-sysrq reads
#| it (`tools/kernelcfg.sh`); a handheld with Flash Drive whose kernel config is not found that way
#| fails; the Brick's kernel before its patch 0065 fails; and usbdrive still reads that file

check-taskio:
	@sh tools/taskio-check.sh
