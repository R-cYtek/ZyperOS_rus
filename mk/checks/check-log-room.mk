CHECKS += check-log-room
#| the largest log pack a handheld can make (every log in it as long as `src/logcap.h`,
#| `src/logpack.h`, `launch.sh`'s ten boots and the crash reports let it be) is under what the
#| Board takes, in text and in files, and every log `src/logpack.c` packs is counted; and the
#| packer's own numbers for two packs in one (`LOGPACK_BOARD_*`) are the Board's

check-log-room: src/logcap.h src/logpack.h src/logpack.c sd/zyperos/launch.sh \
		plastron/buildroot/board/px2/rootfs-overlay/usr/sbin/crashlog \
		portal/src/log-secrets.js portal/src/scrub.js portal/src/tickets.js portal/src/media.js
	@python3 tools/log-room-check.py
