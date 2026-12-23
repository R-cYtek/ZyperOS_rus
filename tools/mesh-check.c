/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's parts that need no handheld (src/meshrule.h,
 * src/meshline.h), on this computer:
 *
 *   - when its program runs: no program, signed out, off, a game, no
 *     network, a Wi-Fi with the private network's own addresses, under 5%
 *     off the charger (4% waits, 5% runs), Getting hot, in that order;
 *   - the row's words for each;
 *   - a status line read, and one that is cut, of another shape or too long;
 *   - a token as a copy brings it, and what is none;
 *   - which hosts the private network carries.
 *
 *   build-native/mesh-check */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/i18n.h"
#include "../src/meshline.h"
#include "../src/meshrule.h"

static int fails;

#define OK(c, ...) do { if (!(c)) { fails++; printf("  FAIL %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

#define IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

static const mesh_facts GOOD = { .engine = true, .signed_in = true, .on = true, .network = true,
                                 .battery = 80, .lan_ip = IP(192, 168, 1, 42) };

static void runs(void)
{
	mesh_facts f = GOOD;

	OK(meshrule_run(&f) == MR_RUN, "a signed-in handheld on Wi-Fi does not run");
	/* each in turn on top of the ones after it: the order */
	f.hot = true;            OK(meshrule_run(&f) == MR_WAIT_HEAT, "hot");
	f.battery = 4;           OK(meshrule_run(&f) == MR_WAIT_BATTERY, "4%%");
	f.lan_ip = IP(100, 64, 0, 1); OK(meshrule_run(&f) == MR_CLASH, "clash");
	f.network = false;       OK(meshrule_run(&f) == MR_NO_NETWORK, "no network");
	f.in_game = true;        OK(meshrule_run(&f) == MR_GAME, "game");
	f.on = false;            OK(meshrule_run(&f) == MR_OFF, "off");
	f.signed_in = false;     OK(meshrule_run(&f) == MR_SIGNED_OUT, "signed out");
	f.engine = false;        OK(meshrule_run(&f) == MR_NO_ENGINE, "no engine");

	f = GOOD; f.battery = 5;                     OK(meshrule_run(&f) == MR_RUN, "5%% runs");
	f = GOOD; f.battery = 4; f.charging = true;  OK(meshrule_run(&f) == MR_RUN, "4%% on the charger runs");
	f = GOOD; f.battery = -1;                    OK(meshrule_run(&f) == MR_RUN, "an unknown battery runs");
}

static void clashes(void)
{
	static const struct { uint32_t ip; bool clash; } T[] = {
		{ IP(100, 63, 255, 255), false }, { IP(100, 64, 0, 0), true }, { IP(100, 100, 1, 2), true },
		{ IP(100, 127, 255, 254), true }, { IP(100, 128, 0, 0), false }, { IP(10, 0, 0, 5), false }, { 0, false },
	};
	mesh_facts f = GOOD;

	for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
		f.lan_ip = T[i].ip;
		OK((meshrule_run(&f) == MR_CLASH) == T[i].clash, "%08x", T[i].ip);
	}
}

static void words(void)
{
	static const struct { mesh_run r; mesh_state s; const char *want; } W[] = {
		{ MR_SIGNED_OUT, MS_NEED_TOKEN, "Sign in" },     { MR_OFF, MS_UP, "Off" },
		{ MR_NO_NETWORK, MS_UP, "Needs Wi-Fi" },         { MR_CLASH, MS_UP, "Needs another Wi-Fi" },
		{ MR_WAIT_BATTERY, MS_UP, "Battery low" },       { MR_WAIT_HEAT, MS_UP, "Cooling down" },
		{ MR_RUN, MS_NEED_TOKEN, "Sign in" },            { MR_RUN, MS_JOINING, "Connecting..." },
		{ MR_RUN, MS_UP, "Connected" },                  { MR_RUN, MS_KNOWN_ONLY, "Sign in again" },
		{ MR_RUN, MS_FAILED, "Could not connect" },      { MR_GAME, MS_UP, "Connecting..." },
	};
	mesh_status s = { 0 };
	char got[64];

	for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) {
		s.state = W[i].s;
		meshrule_value(W[i].r, &s, got, sizeof got);
		OK(!strcmp(got, W[i].want), "%d/%d says \"%s\", not \"%s\"", W[i].r, W[i].s, got, W[i].want);
	}
}

#define UP "{\"state\":\"up\",\"why\":\"\",\"self\":{\"name\":\"pixel-2\",\"addr\":\"100.101.7.42\"},\"devices\":["
#define PC "{\"name\":\"den-pc\",\"addr\":\"100.88.14.3\",\"os\":\"macos\",\"online\":true,\"seen\":1797990000}"

static void lines(void)
{
	mesh_status s, was;
	static char big[MESH_DEVICES * 160 + 4096];
	size_t len;

	memset(&s, 0x5a, sizeof s);
	OK(meshline_read(UP PC "]}", &s), "a status");
	OK(s.state == MS_UP && s.why == MW_NONE && s.ndev == 1, "state %d why %d n %d", s.state, s.why, s.ndev);
	OK(!strcmp(s.name, "pixel-2") && !strcmp(s.addr, "100.101.7.42"), "self %s %s", s.name, s.addr);
	OK(!strcmp(s.dev[0].name, "den-pc") && !strcmp(s.dev[0].addr, "100.88.14.3") && !strcmp(s.dev[0].os, "macos") &&
	   s.dev[0].online && s.dev[0].seen == 1797990000, "the device");

	/* cut anywhere, or of another shape: the last one stays */
	was = s;
	for (len = 0; len < strlen(UP PC "]}"); len++) {
		char *cut = strndup(UP PC "]}", len);

		OK(!meshline_read(cut, &s) && !memcmp(&s, &was, sizeof s), "cut at %zu taken", len);
		free(cut);
	}
	static const char *const BAD[] = { "", "nonsense", "[]", "{}", "{\"state\":\"dancing\",\"why\":\"\"}", "{\"state\":7}",
	                                   "{\"state\":\"up\",\"why\":\"\",\"self\":[],\"devices\":{}}" };
	for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++)
		OK(!meshline_read(BAD[i], &s) && !memcmp(&s, &was, sizeof s), "\"%s\" taken", BAD[i]);

	static const struct { const char *state, *why; mesh_state s; mesh_why w; } WORDS[] = {
		{ "need_token", "token", MS_NEED_TOKEN, MW_TOKEN }, { "need_token", "removed", MS_NEED_TOKEN, MW_REMOVED },
		{ "joining", "offline", MS_JOINING, MW_OFFLINE },   { "known_only", "token", MS_KNOWN_ONLY, MW_TOKEN },
		{ "failed", "service", MS_FAILED, MW_SERVICE },     { "failed", "tunnel", MS_FAILED, MW_TUNNEL },
		{ "failed", "full", MS_FAILED, MW_FULL },           { "failed", "new-word", MS_FAILED, MW_SERVICE },
	};
	for (size_t i = 0; i < sizeof WORDS / sizeof WORDS[0]; i++) {
		snprintf(big, sizeof big, "{\"state\":\"%s\",\"why\":\"%s\",\"self\":{\"name\":\"\",\"addr\":\"\"},\"devices\":[]}",
		         WORDS[i].state, WORDS[i].why);
		OK(meshline_read(big, &s) && s.state == WORDS[i].s && s.why == WORDS[i].w && !s.ndev, "%s/%s", WORDS[i].state, WORDS[i].why);
	}

	/* more devices than the page keeps, and a name cut between letters */
	strcpy(big, UP);
	for (int i = 0; i < MESH_DEVICES + 6; i++) strcat(big, i ? "," PC : PC);
	strcat(big, "]}");
	OK(meshline_read(big, &s) && s.ndev == MESH_DEVICES, "%d devices kept", s.ndev);
	strcpy(big, UP "{\"name\":\"");
	for (int i = 0; i < 100; i++) strcat(big, "\xc3\xa9");
	strcat(big, "\",\"addr\":\"100.88.14.3\",\"os\":\"linux\",\"online\":false,\"seen\":0}]}");
	OK(meshline_read(big, &s), "a long name");
	len = strlen(s.dev[0].name);
	OK(len > 50 && len < sizeof s.dev[0].name && len % 2 == 0, "cut to %zu bytes", len);
	for (size_t i = 0; i < len; i += 2) OK(!memcmp(s.dev[0].name + i, "\xc3\xa9", 2), "a letter cut at %zu", i);
}

static void tokens(void)
{
	static const char T[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
	char in[256], out[MESH_TOKEN_LEN + 1];

	OK(meshrule_token(T, out, sizeof out) && !strcmp(out, T), "as it is");
	snprintf(in, sizeof in, "  \t%s\r\n", T);
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "spaces and a line end round it");
	snprintf(in, sizeof in, "%.32s\n %s", T, T + 32);
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "broken over two lines");
	snprintf(in, sizeof in, "%s", T);
	for (char *p = in; *p; p++) if (*p >= 'a') *p -= 32;
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "capitals");

	snprintf(in, sizeof in, "%.63s", T);   OK(!meshrule_token(in, out, sizeof out) && !out[0], "63");
	snprintf(in, sizeof in, "%s0", T);     OK(!meshrule_token(in, out, sizeof out) && !out[0], "65");
	snprintf(in, sizeof in, "%.63sg", T);  OK(!meshrule_token(in, out, sizeof out) && !out[0], "a g");
	OK(!meshrule_token("", out, sizeof out) && !out[0], "nothing");
	OK(!meshrule_token("https://my.nordaccount.com/", out, sizeof out) && !out[0], "a link");
	OK(!meshrule_token(T, out, MESH_TOKEN_LEN) && !out[0], "no room");
}

static void carries(void)
{
	mesh_status s;

	OK(meshline_read(UP PC "]}", &s), "a status");
	OK(meshrule_carries(&s, true, "100.88.14.3"), "a device's address");
	OK(meshrule_carries(&s, true, "den-pc") && meshrule_carries(&s, true, "DEN-PC") && meshrule_carries(&s, true, "den-pc.nord"),
	   "a device's name");
	OK(!meshrule_carries(&s, true, "192.168.1.4"), "a home's address");
	OK(!meshrule_carries(&s, true, "100.99.0.1"), "an address of no device");
	OK(!meshrule_carries(&s, true, "100.88.14.30") && !meshrule_carries(&s, true, "den-pc.example.com") &&
	   !meshrule_carries(&s, true, "den"), "one that only begins as a device's");
	OK(!meshrule_carries(&s, true, "") && !meshrule_carries(&s, true, NULL), "nothing");
	OK(!meshrule_carries(&s, false, "100.88.14.3"), "carried while down");
	s.dev[0].name[0] = s.dev[0].addr[0] = '\0';
	OK(!meshrule_carries(&s, true, "") && !meshrule_carries(&s, true, ".nord"), "a device with no name");
	s.state = MS_KNOWN_ONLY;
	snprintf(s.dev[0].addr, sizeof s.dev[0].addr, "100.88.14.3");
	OK(meshrule_carries(&s, true, "100.88.14.3"), "a known device after the sign-in ended");
	s.state = MS_JOINING;
	OK(!meshrule_carries(&s, true, "100.88.14.3"), "carried while joining");
}

int main(void)
{
	runs();
	clashes();
	words();
	lines();
	tokens();
	carries();
	if (fails) {
		printf("mesh-check: %d failed\n", fails);
		return 1;
	}
	puts("ok: when Private Network runs, its words, its status lines, tokens, and what it carries");
	return 0;
}
