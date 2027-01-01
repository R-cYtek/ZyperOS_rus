/* See lastdisc.h. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../include/diatom_save.h"
#include "lastdisc.h"

static struct {
	char     path[1024];    /* <game>.disc, "" for none */
	char     rom[1024];
	unsigned disc;          /* the one the file has, from 0; 0 for no file */
	char     name[1024];    /* its file, from the list's folder where it is in there;
	                         * "" for the game's own, a .pbp with its discs inside */
	bool     first;
	bool     told;          /* the core running the game can be told */
	bool     named;         /* this load was told another disc than the first */
} g;

/* The list's folder with its slash, 0 long for none */
static size_t folder_n(void)
{
	const char *slash = strrchr(g.rom, '/');

	return slash ? (size_t)(slash - g.rom) + 1 : 0;
}

/* The line at *p without its end, *p on the next; NULL past the last */
static char *line_of(char **p)
{
	char *l = *p, *end;

	if (!l || !(end = strchr(l, '\n'))) return NULL;    /* one cut short is none */
	*p = end + 1;
	*end = '\0';
	return l;
}

void diatom_lastdisc_find(const char *dir, const char *rom, bool first)
{
	char buf[1200], *p = buf, *l;
	unsigned n;
	size_t got;
	FILE *f;

	memset(&g, 0, sizeof g);
	g.first = first;
	if (!dir || !*dir || !rom || !*rom || strlen(rom) >= sizeof g.rom) return;
	if (!diatom_save_file(g.path, sizeof g.path, dir, rom, ".disc")) {
		g.path[0] = '\0';
		return;
	}
	snprintf(g.rom, sizeof g.rom, "%s", rom);
	if (!(f = fopen(g.path, "rb"))) return;
	got = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[got] = '\0';
	if (!(l = line_of(&p)) || sscanf(l, "disc=%u", &n) != 1 || n < 1 ||
	    !(l = line_of(&p)) || strncmp(l, "file=", 5) || strlen(l + 5) >= sizeof g.name) return;
	g.disc = n - 1;
	snprintf(g.name, sizeof g.name, "%s", l + 5);
}

void diatom_lastdisc_name(diatom_core *c)
{
	const struct retro_disk_control_ext_callback *d = &c->disc;
	char path[2048];

	/* What a core that is open holds is this core's own (diatom.h); one that
	 * hands its tray over in the load has none here yet */
	g.told = g.path[0] && c->disc_set && d->set_initial_image && d->get_image_path &&
	         d->get_num_images && d->get_image_index;
	g.named = false;
	if (!g.told) return;
	if (g.disc && !g.first) {
		if (g.name[0]) snprintf(path, sizeof path, "%.*s%s", g.name[0] == '/' ? 0 : (int)folder_n(), g.rom, g.name);
		else snprintf(path, sizeof path, "%s", g.rom);
		if (!access(path, R_OK) && d->set_initial_image(g.disc, path)) {
			c->disc_named = g.named = true;
			return;
		}
	}
	/* The first is what a core starts on, so it is said only to one that was
	 * told another before */
	if (c->disc_named && d->set_initial_image(0, g.rom)) c->disc_named = false;
}

bool diatom_lastdisc_refused(bool closing)
{
	if (!g.named) return false;
	g.named = false;
	g.first = true;
	if (closing) unlink(g.path);
	return true;
}

void diatom_lastdisc_seen(diatom_core *c)
{
	const struct retro_disk_control_ext_callback *d = &c->disc;
	char path[1024] = "", out[1100];
	const char *name = path;
	unsigned i;
	int n;

	if (!g.told || !c->game_loaded || d->get_num_images() < 2) return;
	/* Past the last is a tray with no disc in it */
	if ((i = d->get_image_index()) >= d->get_num_images() || i == g.disc) return;
	if (!d->get_image_path(i, path, sizeof path) || !path[0] || strchr(path, '\n')) return;
	if (!strcmp(path, g.rom)) name = "";    /* so a renamed game has it still */
	else if (folder_n() && !strncmp(path, g.rom, folder_n())) name += folder_n();
	n = snprintf(out, sizeof out, "disc=%u\nfile=%s\n", i + 1, name);
	if (n < 0 || n >= (int)sizeof out) return;
	/* The card can refuse it: the next change, or the game's end, tries again */
	if (!diatom_write_atomic(g.path, out, (size_t)n)) return;
	fprintf(stderr, "diatom: disc: %u of %u, kept in %s\n", i + 1, d->get_num_images(), g.path);
	g.disc = i;
	snprintf(g.name, sizeof g.name, "%s", name);
}
