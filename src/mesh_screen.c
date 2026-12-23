/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's screens (src/mesh_screen.h) */
#include "app.h"
#include "link.h"
#include "mesh_screen.h"
#include "meshd.h"
#include "panel.h"
#include "platform.h"
#include "sysmenu_screen.h"
#include "wifi.h"
#include "zyperdraw.h"

/* ---- the start and every pass --------------------------------------------- */

void mesh_start(void)
{
	meshd_init(link_self_name(), plat_system_has);
}

void mesh_tick(app *a, bool home)
{
	mesh_facts f = { 0 };

	static unsigned at;
	static uint32_t lan_ip;
	unsigned now = plat_now_ms();

	(void)a;
	/* On the shelf's own pass no game runs, however the last one ended */
	if (home) meshd_game_end();
	if (!battery_now(&f.battery, &f.charging)) f.battery = -1;
	f.network = net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
	/* The network's address once a second: another Wi-Fi is told by it */
	if (meshd_signed_in() && (!at || now - at >= 1000 || !lan_ip)) {
		lan_ip = meshd_lan_ip();
		at = now ? now : 1;
	}
	f.lan_ip = f.network ? lan_ip : 0;
	f.hot = g_heat.hot;
	if (meshd_tick(&f, now)) redraw_now();
}
