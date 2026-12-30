CHECKS += check-channel-power
#| POWER pressed while the update program writes the boot partition for a change of the update channel
#| (`up_channel_slot`, `src/main.c`), on the start's own thread for one that a power cut stopped and on the
#| main thread for one made in MENU, or for Roll Back (`up_go_back`): the program is not ended by it, the press is the launcher's
#| after it, once, no power-off is asked for by the wait, and the main thread waits under the
#| watchdog's hold, so a slow card never has the handheld restarted in the middle; and the program's
#| yes, no and absence. The launcher's own functions, cut from their files, with the power key's
#| queue a pipe

# From the line that starts with $(2) to the end of the function whose first
# line starts with $(3), as check-shotvideo cuts its parts. plat_run waits as on
# a handheld, on a Mac too: its loop is the one that looks at the button
CP_DIR := build-native/channel-power
CP_CUT = awk -v s='$(2)' -v e='$(3)' '!on && index($$0, s) == 1 { on = 1 } on { print } \
         on && index($$0, e) == 1 { fn = 1 } fn && /^}/ { exit }' $(1)

check-channel-power: $(CP_DIR)/check
	@./$(CP_DIR)/check

$(CP_DIR)/check: tools/channel-power-check.c src/main.c src/platform.c src/device/pixel2.c src/spawn.c src/spawn.h src/powerhold.c src/powerhold.h
	@mkdir -p $(CP_DIR)
	@$(call CP_CUT,src/platform.c,extern char **environ;,int plat_run) | sed 's/^#ifdef __linux__$$/#if 1/' > $(CP_DIR)/platform_run.c
	@$(call CP_CUT,src/device/pixel2.c,bool device_power_pressed(void),bool device_power_pressed(void)) > $(CP_DIR)/device_power.c
	@$(call CP_CUT,src/main.c,static bool up_channel_slot,static bool up_channel_slot) > $(CP_DIR)/main_slot.c
	@$(call CP_CUT,src/main.c,static void up_channel_copy(void),static void up_channel_copy(void)) > $(CP_DIR)/main_copy.c
	@$(call CP_CUT,src/main.c,bool up_channel_save(bool test),bool up_channel_save(bool test)) > $(CP_DIR)/main_save.c
	@$(call CP_CUT,src/main.c,void up_go_back(void),void up_go_back(void)) > $(CP_DIR)/main_back.c
	@for f in platform_run device_power main_slot main_copy main_save main_back; do \
		[ -s $(CP_DIR)/$$f.c ] || { echo "  FAIL check-channel-power: nothing cut for $$f.c (its first line moved)"; exit 1; }; \
	done
	$(CC) -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-function -O1 -g -Isrc -I$(CP_DIR) -o $@ \
		tools/channel-power-check.c src/spawn.c src/powerhold.c -lpthread
