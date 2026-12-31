/* SPDX-License-Identifier: MIT */
/* app.c: Files itself: where it is, what is picked up, what runs, and one
 * frame of it.
 *
 * A frame reads the buttons (keys.c), looks at what runs on the other
 * threads, draws (pages.c), and then, over that frame, asks what a press
 * asked for: the system's question (zy_ask) or its keyboard (zy_type). Each
 * of those is the system's own loop, so a press that opens one ends the
 * frame's reading of the buttons: what was pressed after it is the
 * question's.
 *
 * Nothing here touches a file but through the engine (fops.h), on a thread
 * of its own for anything that can take time (job.c). */
#include "files.h"

#include <SDL.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SETTINGS  "settings"
/* A text file is read whole: no larger than this */
#define TEXT_MOST (1024 * 1024)
/* What the box reads of a text file for its first lines and their count */
#define GLANCE_MOST (64 * 1024)
/* The cursor rests this long on an item before the box reads its file: a
 * list that is walked through decodes no picture on the way */
#define GLANCE_REST_MS 200
/* The results a search keeps */
#define FOUND_MOST 500
/* What a question counts in a folder before it says "everything in it" */
#define COUNT_MOST 5000

/* ---- Words ---- */

const char *W(files *f, const char *key)
{
	return zy_tr(f->app, key);
}

void say(char *out, size_t room, const char *form, const char *a, const char *b, const char *c)
{
	const char *arg[3] = { a ? a : "", b ? b : "", c ? c : "" };
	size_t at = 0;

	if (!room) return;
	while (*form && at + 1 < room) {
		if (form[0] == '{' && form[1] >= '1' && form[1] <= '3' && form[2] == '}') {
			at += (size_t)snprintf(out + at, room - at, "%s", arg[form[1] - '1']);
			form += 3;
		} else {
			out[at++] = *form++;
		}
	}
	out[at < room ? at : room - 1] = '\0';
}

void files_sound(files *f, int sound)
{
	if (sound >= 0 && sound < ZY_SOUNDS) zy_sound(f->app, (zy_sound_id)sound);
}

void files_pop(files *f, const char *words)
{
	snprintf(f->said, sizeof f->said, "%s", words);
	zy_popup(f->app, words);
}

/* What is said of a job, each a whole sentence of its kind: no language
 * builds one from a verb and a count the way another does */
enum { SAY_ONE, SAY_MANY, SAY_SOME, SAY_PART, STOP_HEADING, STOP_SOME, STOP_ONE, STOP_NONE, SAYS };

static const char *job_says(files *f, job_kind kind, int what)
{
	static const char *const KEY[][SAYS] = {
		[JOB_COPY] = { "say.copy.one", "say.copy.many", "say.copy.some", "say.copy.part", "ask.stop.copy.heading",
		               "ask.stop.copy.some", "ask.stop.copy.one", "ask.stop.copy.none" },
		[JOB_MOVE] = { "say.move.one", "say.move.many", "say.move.some", "say.move.part", "ask.stop.move.heading",
		               "ask.stop.move.some", "ask.stop.move.one", "ask.stop.move.none" },
		[JOB_DELETE] = { "say.delete.one", "say.delete.many", "say.delete.some", "say.delete.part", "ask.stop.delete.heading",
		                 "ask.stop.delete.some", "ask.stop.delete.one", "ask.stop.delete.none" },
		/* What an unpack did when it is done has its own words (say.extracted) */
		[JOB_EXTRACT] = { "say.extracted", "say.extracted", "say.extract.some", "say.extract.part", "ask.stop.extract.heading",
		                  "ask.stop.extract.some", "ask.stop.extract.one", "ask.stop.extract.none" },
	};

	return W(f, KEY[kind == JOB_UNZIP ? JOB_COPY : kind][what]);
}

/* "Copied “Moss Quest.gba”", "Copied 3 items": one item by its name, more
 * by their count */
static void done_words(files *f, job_kind kind, int n, const char *name, char *out, size_t room)
{
	char shown[64], what[96];

	if (n == 1) {
		short_name(name, 22, shown, sizeof shown);
		say(what, sizeof what, W(f, "quoted"), shown, NULL, NULL);
	} else {
		snprintf(what, sizeof what, "%d", n);
	}
	say(out, room, job_says(f, kind, n == 1 ? SAY_ONE : SAY_MANY), what, NULL, NULL);
}

/* The key of what a job was asked as: its notice's heading */
static const char *job_action(job_kind kind)
{
	static const char *const ACTION[] = {
		[JOB_COPY] = "more.copy", [JOB_MOVE] = "more.move", [JOB_DELETE] = "more.delete",
		[JOB_EXTRACT] = "more.extract", [JOB_UNZIP] = "more.copy",
	};

	return ACTION[kind];
}

/* What the player asked for on the card is over, whatever became of it: a
 * job's thread has ended and its result is taken, a name was given, a BIOS
 * file was put or removed, and the list shows the card as it is now. A
 * script waits for this before it goes on (`until done`); without a script
 * the call does nothing. */
void files_done(files *f)
{
	f->dones++;
	zy_mark(f->app, "done");
}

/* What did not work, and any other line the player must not miss, to be read
 * and answered: the system's notice with one answer, over the next frame. A
 * pop-up line holds two lines and cuts the rest; a notice cuts nothing. `action` is the key of what was asked for,
 * its heading. */
void files_fail(files *f, const char *action, const char *words)
{
	/* Told to leave: nobody is there to read it */
	if (f->leave) return;
	snprintf(f->notice_action, sizeof f->notice_action, "%s", action);
	snprintf(f->notice, sizeof f->notice, "%s", words);
	snprintf(f->said, sizeof f->said, "%s", words);
	f->modal = M_NOTICE;
	files_sound(f, ZY_SOUND_DENY);
}

/* ---- Where it is ---- */

int files_cards(files *f)
{
	return cards_path(f->app, CARD_SECOND) ? 2 : 1;
}

long long files_room(files *f)
{
	long long room;

	if (files_hooks && files_hooks->free_bytes) {
		char dir[PATH_ROOM];

		place_dir(f, &f->at, dir, sizeof dir);
		room = files_hooks->free_bytes(files_hooks->ctx, dir);
	} else if (!cards_room(f->app, f->at.card, NULL, &room)) {
		return -1;
	}
	room -= FOP_ROOM_KEPT;
	return room < 0 ? 0 : room;
}

bool files_in_zip(files *f)
{
	return f->at.zip >= 0;
}

/* Whether a place is a card's top: the system's to change, for an app */
static bool place_top(const place *p)
{
	return p->n == 0 && p->zip < 0;
}

static bool at_top(files *f)
{
	return place_top(&f->at);
}

/* Whether a place is the system card's Bios folder, or a folder in it: the
 * system's, which takes the BIOS files it knows */
static bool place_bios(files *f, const place *p)
{
	return p->zip < 0 && p->n >= 1 && cards_bios_at(f->app, p->card, p->part[0]);
}

/* A file's name as the system's list has one: its path under Bios */
static void bios_name(const place *p, const char *name, char *out, size_t room)
{
	size_t at = 0;

	out[0] = '\0';
	for (int i = 1; i < p->n && at < room; i++) at += (size_t)snprintf(out + at, room - at, "%s/", p->part[i]);
	if (at < room) snprintf(out + at, room - at, "%s", name);
}

bool files_bios(files *f, const place *at, const entry *e, char *system, size_t room)
{
	char name[PATH_ROOM];

	if (room) system[0] = '\0';
	if (e->folder || !place_bios(f, at)) return false;
	bios_name(at, e->name, name, sizeof name);
	return cards_bios_known(f->app, name, system, room);
}

/* Why the system did not do it, in the player's words */
static const char *card_words(files *f, card_err err)
{
	switch (err) {
	case CARD_KEPT: return W(f, "kb.kept");
	case CARD_NAME: return W(f, "say.name");
	case CARD_EXISTS: return W(f, "kb.taken");
	case CARD_FULL: return W(f, "say.full");
	case CARD_GONE: return W(f, "say.gone");
	case CARD_UNKNOWN: return W(f, "why.bios");
	case CARD_SOURCE: return W(f, "text.cannot");
	case CARD_LARGE: return W(f, "say.bios.large");
	default: return W(f, "say.failed");
	}
}

void files_here(files *f, char *out, size_t room)
{
	place_dir(f, &f->at, out, room);
}

const char *place_name(files *f, const place *p)
{
	return p->n ? p->part[p->n - 1] : W(f, cards_name(p->card));
}

void place_words(files *f, const place *p, char *out, size_t room)
{
	size_t at = (size_t)snprintf(out, room, "%s", W(f, cards_name(p->card)));

	for (int i = 0; i < p->n && at < room; i++) at += (size_t)snprintf(out + at, room - at, " / %s", p->part[i]);
}

void files_where(files *f, char *out, size_t room)
{
	char inner[PATH_ROOM];

	if (!place_zip(f, &f->at, out, room)) {
		files_here(f, out, room);
		return;
	}
	place_inner(&f->at, inner, sizeof inner);
	if (*inner) snprintf(out + strlen(out), room - strlen(out), "/%s", inner);
}

const char *files_cursor(files *f)
{
	return f->list.n ? f->list.e[f->scroll.cursor].name : "";
}

bool files_busy(files *f)
{
	return f->job != NULL || f->modal != M_NONE || f->ed.keep.on;
}

int files_count(files *f)
{
	return f->list.n;
}

const char *files_name(files *f, int i)
{
	return i >= 0 && i < f->list.n ? f->list.e[i].name : "";
}

bool files_locked(files *f, int i)
{
	return i >= 0 && i < f->list.n && f->list.e[i].kept != KEPT_NO;
}

const char *files_none(files *f)
{
	if (cards_path(f->app, CARD_SYSTEM)) return W(f, "list.empty");
	/* No card at all: the player did not allow it, or none was mounted as
	 * the app started */
	return W(f, zy_allowed(f->app, "card") ? "list.nocard.out" : "list.nocard");
}

zy_text_role files_none_role(files *f, int w)
{
	static const struct { zy_text_role role; int line; } SIZE[] = { { ZY_TEXT_MENU, ZY_LINE_MENU }, { ZY_TEXT_META, ZY_LINE_META } };
	const zy_color ink = zy_theme_of(f->app)->text_soft;

	/* The largest that says it on two lines */
	for (size_t i = 0; i < sizeof SIZE / sizeof *SIZE; i++)
		if (zy_text_box(f->app, SIZE[i].role, 0, 0, w, ZY_TEXT_CENTER | ZY_TEXT_MEASURE, ink, files_none(f)) <= 2 * SIZE[i].line)
			return SIZE[i].role;
	return ZY_TEXT_SUPPORT;
}

const char *files_art(files *f, int i)
{
	return i >= 0 && i < f->list.n && f->list.e[i].what.art ? f->list.e[i].what.art : "";
}


unsigned files_dones(files *f)
{
	return f->dones;
}

const char *files_said(files *f)
{
	return f->said;
}

const char *files_menu(files *f)
{
	return f->menu_ids;
}

const char *files_note(files *f)
{
	return f->menu_note;
}

const char *files_why(files *f)
{
	static prow rows[8];

	if (f->panel != P_NONE) {
		const int n = panel_rows(f, rows);

		return f->prow < n && rows[f->prow].dead ? rows[f->prow].why : "";
	}
	if (f->carrying) return f->carry_why;
	/* What the keyboard last said of a name it did not take */
	return f->typed_why;
}

void files_save(files *f)
{
	char text[48];
	const int n = snprintf(text, sizeof text, "sort %d\nhidden %d\n", f->sort, f->hidden ? 1 : 0);

	/* A save that fails has said why on stderr; the next start then has
	 * the choices that were there before */
	zy_save(f->app, SETTINGS, text, (size_t)n);
}

static void settings_load(files *f)
{
	char text[64];
	int sort = 0, hidden = 0;
	size_t n;

	if (!zy_load(f->app, SETTINGS, text, sizeof text - 1, &n)) return;
	text[n] = '\0';
	if (sscanf(text, "sort %d hidden %d", &sort, &hidden) != 2) return;
	if (sort >= 0 && sort < SORTS) f->sort = sort;
	f->hidden = hidden != 0;
}

void glance_drop(files *f)
{
	zy_image_close(f->glance.image);
	memset(&f->glance, 0, sizeof f->glance);
	/* Nothing counted yet */
	f->glance.lines = -1;
	f->glance.inside = -1;
}

void files_list(files *f, const char *name)
{
	char dir[PATH_ROOM], inner[PATH_ROOM], keep[NAME_ROOM] = "";

	if (name) snprintf(keep, sizeof keep, "%s", name);
	entries_free(&f->list);
	f->nsel = 0;
	f->found = f->view == V_SEARCH;
	f->here_kept = false;
	glance_drop(f);
	files_here(f, dir, sizeof dir);
	if (f->view == V_SEARCH) {
		place_dir(f, &f->query_from, dir, sizeof dir);
		dir_search(f, dir, &f->query_from, f->hidden, f->query, FOUND_MOST, &f->list);
	} else if (files_in_zip(f)) {
		place_inner(&f->at, inner, sizeof inner);
		zip_list(f, f->zip, inner, &f->list);
		entries_sort(f, &f->list, f->sort);
	} else {
		f->here_kept = cards_locked(dir);
		/* What a dead job left in this folder goes, while no job writes */
		if (!f->job && !f->here_kept) job_sweep(dir);
		/* Where the card stops in the middle, what it gave is shown */
		dir_read(f, dir, &f->at, f->hidden, &f->list);
		entries_sort(f, &f->list, f->sort);
	}
	f->scroll.count = f->list.n;
	if (*keep) {
		for (int i = 0; i < f->list.n; i++) {
			if (strcmp(f->list.e[i].name, keep)) continue;
			f->scroll.cursor = i;
			/* In the window's middle where the list is longer than it */
			f->scroll.top = i - f->scroll.rows / 2;
			break;
		}
	}
	zy_scroll_hold(f->app, &f->scroll);
	/* Another list: nothing glides into it */
	f->plate_ms = 0;
	f->win_ms = 0;
	f->win_top = -1;
	f->moved_ms = zy_time(f->app);
	f->carry_for[0] = '\0';
}

void files_enter(files *f, const entry *e)
{
	char path[PATH_ROOM];
	const int depth = f->at.n;

	if (depth >= DEPTH) {
		files_fail(f, "do.open", W(f, "say.deep"));
		return;
	}
	f->at.cur[depth] = f->scroll.cursor;
	f->at.top[depth] = f->scroll.top;
	snprintf(f->at.part[depth], sizeof f->at.part[depth], "%s", e->name);
	f->at.n++;
	if (!e->folder) {
		/* A zip file, looked into */
		f->at.zip = depth;
		place_zip(f, &f->at, path, sizeof path);
		if (!(f->zip = zip_open(path))) {
			f->at.n--;
			f->at.zip = -1;
			files_fail(f, "do.look", W(f, "say.zip.damaged"));
			return;
		}
	}
	f->scroll.cursor = f->scroll.top = 0;
	files_list(f, NULL);
	files_sound(f, ZY_SOUND_ACCEPT);
}

/* B with nothing above it: what is carried is put back first, and then the
 * app closes, as Books does on its shelf */
zy_sound_id files_out(files *f)
{
	if (f->carrying) {
		carry_drop(f);
		files_pop(f, W(f, "say.nothing"));
		return ZY_SOUND_BACK;
	}
	files_save(f);
	f->leave = true;
	return ZY_SOUND_BACK;
}

zy_sound_id files_up(files *f)
{
	char was[NAME_ROOM];
	int depth;

	if (!f->at.n) {
		if (files_cards(f) < 2) return files_out(f);
		f->pc = f->at.card;
		f->view = V_PLACES;
		f->nback = 0;
		for (int i = 0; i < f->list.n; i++) f->list.e[i].sel = false;
		f->nsel = 0;
		return ZY_SOUND_BACK;
	}
	depth = --f->at.n;
	snprintf(was, sizeof was, "%s", f->at.part[depth]);
	if (f->at.zip == depth) {
		f->at.zip = -1;
		zip_close(f->zip);
		f->zip = NULL;
	}
	f->scroll.cursor = f->at.cur[depth];
	f->scroll.top = f->at.top[depth];
	files_list(f, NULL);
	/* On the folder it came out of, where the list still has it there */
	if (f->scroll.cursor >= f->list.n || strcmp(f->list.e[f->scroll.cursor].name, was)) files_list(f, was);
	return ZY_SOUND_BACK;
}

void files_go(files *f, view_id v)
{
	if (f->nback < (int)(sizeof f->back / sizeof *f->back)) f->back[f->nback++] = f->view;
	if (f->view == V_SEARCH) {
		f->found_cur = f->scroll.cursor;
		f->found_top = f->scroll.top;
	}
	f->view = v;
}

zy_sound_id files_back(files *f)
{
	f->view = f->nback ? f->back[--f->nback] : V_LIST;
	if (f->view == V_SEARCH && !f->found) {
		/* A save under the page read its folder: the results again */
		f->scroll.cursor = f->found_cur;
		f->scroll.top = f->found_top;
		files_list(f, NULL);
	}
	return ZY_SOUND_BACK;
}

/* Back to the list from whatever page is over it */
static void to_list(files *f)
{
	const bool found = f->found;

	if (f->view == V_LIST) return;
	info_close(f);
	text_close(f);
	pic_close(f);
	f->view = V_LIST;
	f->nback = 0;
	/* The list was the search's: the folder's now, on the item that was
	 * found in it */
	if (found) files_list(f, f->target.n ? f->target.e[0].name : NULL);
}

/* ---- What is picked ---- */

void picked_free(picked *p)
{
	free(p->e);
	memset(p, 0, sizeof *p);
}

static void picked_one(files *f, picked *p, const entry *e)
{
	picked_free(p);
	if (!(p->e = malloc(sizeof *p->e))) return;
	p->e[0] = *e;
	p->e[0].where = NULL;
	p->n = 1;
	p->from = f->at;
}

void picked_set(files *f, picked *p, const entry *one)
{
	picked_free(p);
	if (one) {
		picked_one(f, p, one);
		return;
	}
	if (!f->list.n) return;
	if (!f->nsel) {
		picked_one(f, p, &f->list.e[f->scroll.cursor]);
		return;
	}
	if (!(p->e = calloc((size_t)f->nsel, sizeof *p->e))) return;
	for (int i = 0; i < f->list.n && p->n < f->nsel; i++) {
		if (!f->list.e[i].sel) continue;
		p->e[p->n] = f->list.e[i];
		p->e[p->n++].where = NULL;
	}
	p->from = f->at;
}

void picked_path(files *f, const picked *p, int i, char *out, size_t room)
{
	char dir[PATH_ROOM];

	if (p->from.zip >= 0) {
		place_inner(&p->from, dir, sizeof dir);
		snprintf(out, room, "%s%s%s", dir, *dir ? "/" : "", p->e[i].name);
		return;
	}
	place_dir(f, &p->from, dir, sizeof dir);
	snprintf(out, room, "%s/%s", dir, p->e[i].name);
}

/* The paths of what is picked, for the engine: free each and the array */
static char **picked_paths(files *f, const picked *p)
{
	char **paths = calloc((size_t)p->n + 1, sizeof *paths), path[PATH_ROOM];

	for (int i = 0; paths && i < p->n; i++) {
		picked_path(f, p, i, path, sizeof path);
		if (!(paths[i] = strdup(path))) {
			while (i--) free(paths[i]);
			free(paths);
			return NULL;
		}
	}
	return paths;
}

static void paths_free(char **paths, int n)
{
	for (int i = 0; paths && i < n; i++) free(paths[i]);
	free(paths);
}

/* The bytes a copy of what is picked writes */
static void picked_count(files *f, picked *p)
{
	char path[PATH_ROOM];

	p->bytes = 0;
	p->counted = true;
	for (int i = 0; i < p->n; i++) {
		long long bytes = 0;
		long count = 0;

		picked_path(f, p, i, path, sizeof path);
		if (p->from.zip >= 0) zip_sum(f->zip, path, NULL, &bytes, NULL);
		else dir_count(path, &count, &bytes, NULL, 0);
		/* A sum too large for a number is the largest one: too much */
		p->bytes = bytes > LLONG_MAX - p->bytes ? LLONG_MAX : p->bytes + bytes;
	}
}

/* ---- Words for what a thing is ---- */

const char *files_why_kept(files *f, const place *p, const char *name)
{
	/* The folders from the card's top down to the one asked about */
	const int n = p->n + (name ? 1 : 0);
	const char *top = n > 0 ? (p->n > 0 ? p->part[0] : name) : NULL;
	const char *in = n > 1 ? (p->n > 1 ? p->part[1] : name) : NULL;
	const char *folder = top;
	zy_card_in kind;
	bool games = true;
	int at = 1;

	if (!top) return W(f, "why.kept");
	/* The system says which folders hold games that are programs, and
	 * which is a games root's ports: at the top of a card that is its own
	 * games root, or one folder into a folder of the top. No name of a
	 * system is written here. */
	kind = zy_card_in_kind(f->app, NULL, top);
	if (kind == ZY_IN_PLAIN && in) {
		kind = zy_card_in_kind(f->app, top, in);
		games = zy_card_top_kind(f->app, top) == ZY_TOP_GAMES;
		folder = in;
		at = 2;
	}
	if (kind == ZY_IN_PORTS) return W(f, "why.ports");
	if (kind != ZY_IN_PROGRAMS) return W(f, "why.kept");
	/* That folder as an item in a list, and the folder of its saves, are
	 * "this folder"; in it, the games are named by it */
	if ((name && n == at) || !games) return W(f, "why.programs.folder");
	say(f->why_line, sizeof f->why_line, W(f, "why.programs"), folder, NULL, NULL);
	return f->why_line;
}

const char *a_word(files *f, const entry *e)
{
	if (e->folder) return W(f, "do.open");
	if (e->what.k == K_ZIP && !files_in_zip(f)) return W(f, "do.look");
	if (files_in_zip(f)) return W(f, "do.info");
	if (e->what.k == K_PIC) return W(f, "do.view");
	if (e->what.k == K_TEXT) return W(f, "do.read");
	return W(f, "do.info");
}

/* ---- Carrying ---- */

static bool same_file(const char *a, const char *b)
{
	struct stat x, y;

	return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

static bool same_card(const char *a, const char *b)
{
	struct stat x, y;

	if (files_hooks && files_hooks->other_card) return false;
	return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev;
}

void carry_drop(files *f)
{
	picked_free(&f->carry);
	f->carrying = false;
	f->carry_why[0] = '\0';
	f->carry_for[0] = '\0';
}

void carry_check(files *f)
{
	char dest[PATH_ROOM], from[PATH_ROOM], path[PATH_ROOM], need[32], room[32];
	long long free_room;
	size_t n;

	if (!f->carrying || f->view != V_LIST) return;
	files_where(f, dest, sizeof dest);
	if (!strcmp(dest, f->carry_for)) return;
	snprintf(f->carry_for, sizeof f->carry_for, "%s", dest);
	f->carry_why[0] = '\0';
	f->carry_warn = false;
	if (files_in_zip(f)) {
		snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, "why.zip"));
		return;
	}
	if (at_top(f)) {
		/* A card's top takes folders, made there by the system, and no
		 * loose file */
		bool loose = false;

		for (int i = 0; i < f->carry.n; i++) loose = loose || !f->carry.e[i].folder;
		if (loose) {
			snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, "why.top.file"));
			return;
		}
	} else if (place_bios(f, &f->at)) {
		/* Bios takes the BIOS files the system knows, and nothing else */
		bool other = f->carry.from.zip >= 0;

		for (int i = 0; i < f->carry.n; i++) other = other || !files_bios(f, &f->at, &f->carry.e[i], NULL, 0);
		if (other) {
			snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, "why.bios"));
			return;
		}
	} else if (f->here_kept) {
		snprintf(f->carry_why, sizeof f->carry_why, "%s", files_why_kept(f, &f->at, NULL));
		return;
	}
	if (!f->carry.counted) picked_count(f, &f->carry);
	if (f->carry.from.zip < 0) {
		place_dir(f, &f->carry.from, from, sizeof from);
		if (f->carry_move && same_file(from, dest)) {
			snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, f->carry.n == 1 ? "why.here.one" : "why.here.many"));
			return;
		}
		for (int i = 0; i < f->carry.n; i++) {
			if (!f->carry.e[i].folder) continue;
			picked_path(f, &f->carry, i, path, sizeof path);
			n = strlen(path);
			if (!strncmp(dest, path, n) && (dest[n] == '/' || !dest[n])) {
				snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, "why.inside"));
				return;
			}
		}
		/* A move in one card writes nothing */
		if (f->carry_move && same_card(from, dest)) return;
	}
	free_room = files_room(f);
	if (free_room < 0) {
		/* A card that cannot say its room takes nothing */
		snprintf(f->carry_why, sizeof f->carry_why, "%s", W(f, "say.gone"));
		return;
	}
	if (f->carry.bytes > free_room) {
		zy_size_text(f->app, (unsigned long long)(f->carry.bytes), need, sizeof need);
		zy_size_text(f->app, (unsigned long long)(free_room), room, sizeof room);
		say(f->carry_why, sizeof f->carry_why, W(f, "why.room"), need, room, NULL);
		f->carry_warn = true;
	}
}

static const char *err_words(files *f, fop_err err, int sys);

/* A job that takes folders to a card's top, or away from one. The folder
 * itself is the system's to make and to remove there, so each goes by what
 * is in it: its folder made where it goes (kept beside one of its name, or
 * with Replace put into the one that is there), what is in it copied or
 * moved there by the engine, and for a move the emptied one removed after.
 * A loose file that leaves a top is copied, then removed there. False, with
 * why said, where it cannot start: what was made for it is taken away. */
static bool content_steps(files *f, job *j)
{
	const picked *c = &f->carry;
	const bool to_top = at_top(f), from_top = place_top(&c->from), from_bios = place_bios(f, &c->from);
	char dest[PATH_ROOM], src[PATH_ROOM], into[PATH_ROOM], name[NAME_ROOM], (*made)[NAME_ROOM];
	fop_err err = FOP_E_MEMORY;
	card_err cerr = CARD_OK;
	int nmade = 0;

	if (!(made = calloc((size_t)c->n, sizeof *made))) return false;
	files_here(f, dest, sizeof dest);
	for (int i = 0; i < c->n; i++) {
		const entry *e = &c->e[i];
		const char *one = src;
		bool merge = false;
		fop *plan = NULL;
		struct stat st;
		char **kids;
		int nkids;
		bool unread;

		picked_path(f, c, i, src, sizeof src);
		if (!e->folder) {
			/* A loose file that leaves a card's top, or a BIOS file that
			 * leaves Bios: copied by the engine, and the one it came
			 * from removed by the system after */
			char listed[PATH_ROOM];

			if (!(plan = fop_plan(FOP_COPY, &one, 1, dest, files_hooks, &err))) goto no;
			fop_set_clash(plan, j->way);
			err = FOP_E_MEMORY;
			if (from_bios) bios_name(&c->from, e->name, listed, sizeof listed);
			if (!job_add(j, plan, from_bios ? listed : e->name, c->from.card)) goto no;
			j->step[j->nsteps - 1].gone_bios = from_bios;
			/* A BIOS file is the system's own: nothing is kept by its path */
			if (j->move && !from_bios && !job_moves(j, src, "", false)) goto no;
			if (!i) snprintf(j->land, sizeof j->land, "%s", e->name);
			continue;
		}
		snprintf(name, sizeof name, "%s", e->name);
		/* A path cut short would be another folder's */
		err = FOP_E_NAME;
		if (snprintf(into, sizeof into, "%s/%s", dest, name) >= (int)sizeof into) goto no;
		if (!lstat(into, &st)) {
			if (j->way == FOP_CLASH_REPLACE && S_ISDIR(st.st_mode)) merge = true;
			else if (!fop_free_name(dest, e->name, true, name, sizeof name)) goto no;
			if (snprintf(into, sizeof into, "%s/%s", dest, name) >= (int)sizeof into) goto no;
		}
		if (!merge) {
			if (to_top && (cerr = cards_top_make(f, f->at.card, name)) != CARD_OK) goto no;
			if (!to_top && (err = fop_new_folder(dest, name)) != FOP_OK) goto no;
			snprintf(made[nmade++], sizeof *made, "%s", name);
		}
		/* Its leftovers go first, and what can be a file's second name is
		 * put aside: the folder is emptied then, or says that it is not */
		if (j->move) job_sweep(src);
		kids = dir_paths(src, &nkids, &unread);
		if (unread) {
			paths_free(kids, nkids);
			err = FOP_E_IO;
			goto no;
		}
		if (nkids) {
			plan = fop_plan(j->move ? FOP_MOVE : FOP_COPY, (const char *const *)kids, nkids, into, files_hooks, &err);
			if (plan) fop_set_clash(plan, merge ? FOP_CLASH_REPLACE : FOP_CLASH_KEEP_BOTH);
		}
		paths_free(kids, nkids);
		if (nkids && !plan) goto no;
		err = FOP_E_MEMORY;
		if (!job_add(j, plan, !j->move ? NULL : from_top ? e->name : src, j->move && from_top ? c->from.card : -1)) {
			fop_free(plan);
			goto no;
		}
		if (j->move && !job_moves(j, src, into, !merge)) goto no;
		if (!i) snprintf(j->land, sizeof j->land, "%s", name);
	}
	free(made);
	return true;

no:
	/* The folders made for it, each still empty */
	for (int i = 0; i < nmade; i++) {
		if (to_top) cards_top_remove(f, f->at.card, made[i]);
		else if (snprintf(into, sizeof into, "%s/%s", dest, made[i]) < (int)sizeof into) job_remove_empty(into);
	}
	free(made);
	files_fail(f, j->move ? "more.move" : "more.copy", cerr != CARD_OK ? card_words(f, cerr) : err_words(f, err, 0));
	return false;
}

/* Folders carried out of a zip to a card's top: the folder each goes to,
 * made there by the system under a name that is free, or with Replace the
 * one of its name that is there. False, with why said, where one cannot
 * be: what was made for it is taken away. */
static bool unzip_tops(files *f, job *j)
{
	const picked *c = &f->carry;
	char dest[PATH_ROOM], into[PATH_ROOM];
	card_err cerr = CARD_OK;
	struct stat st;
	int n = 0;

	files_here(f, dest, sizeof dest);
	j->top_card = f->at.card;
	j->top = calloc((size_t)c->n, sizeof *j->top);
	j->top_made = calloc((size_t)c->n, sizeof *j->top_made);
	if (!j->top || !j->top_made) cerr = CARD_FAILED;
	for (; cerr == CARD_OK && n < c->n; n++) {
		snprintf(j->top[n], sizeof *j->top, "%s", c->e[n].name);
		if (snprintf(into, sizeof into, "%s/%s", dest, c->e[n].name) < (int)sizeof into && !lstat(into, &st)) {
			if (j->way == FOP_CLASH_REPLACE && S_ISDIR(st.st_mode)) continue;
			if (!fop_free_name(dest, c->e[n].name, true, j->top[n], sizeof *j->top)) cerr = CARD_NAME;
		}
		if (cerr == CARD_OK && (cerr = cards_top_make(f, f->at.card, j->top[n])) == CARD_OK) j->top_made[n] = true;
		if (cerr != CARD_OK) break;
	}
	if (cerr == CARD_OK) {
		snprintf(j->land, sizeof j->land, "%s", j->top[0]);
		return true;
	}
	for (int i = 0; j->top_made && i < n; i++)
		if (j->top_made[i]) cards_top_remove(f, f->at.card, j->top[i]);
	files_fail(f, "more.copy", card_words(f, cerr));
	return false;
}

void files_start(files *f, job *j)
{
	f->job = j;
	if (j->to_top && !j->top && !unzip_tops(f, j)) {
		job_free(j);
		f->job = NULL;
		files_done(f);
		return;
	}
	if (j->content && !j->nsteps && !content_steps(f, j)) {
		job_free(j);
		f->job = NULL;
		files_done(f);
		return;
	}
	/* By the library's clock, as every motion on the screen is */
	j->since = zy_time(f->app);
	if (!job_start(j)) {
		const job_kind kind = j->kind;

		job_free(j);
		f->job = NULL;
		files_fail(f, job_action(kind), W(f, "say.failed"));
		files_done(f);
		return;
	}
	/* The handheld is not to turn itself off under a long copy */
	zy_keep_awake(f->app, true);
}

static const char *err_words(files *f, fop_err err, int sys)
{
	switch (err) {
	case FOP_E_ROOM: return W(f, "say.full");
	case FOP_E_GONE: return W(f, "say.gone");
	case FOP_E_NAME: return W(f, "say.name");
	case FOP_E_KEPT: return W(f, "why.kept");
	case FOP_E_SAME: return W(f, "why.here.many");
	case FOP_E_INSIDE: return W(f, "why.inside");
	default: return W(f, sys == EILSEQ ? "say.zip.damaged" : "say.failed");
	}
}

static job *job_new(files *f, job_kind kind, const picked *p, const char *dest)
{
	job *j = calloc(1, sizeof *j);

	if (!j) return NULL;
	j->kind = kind;
	j->n = p->n;
	j->made_card = -1;
	j->way = FOP_CLASH_ASK;
	snprintf(j->dest, sizeof j->dest, "%s", dest ? dest : "");
	snprintf(j->to_name, sizeof j->to_name, "%s", place_name(f, &f->at));
	snprintf(j->first, sizeof j->first, "%s", p->e[0].name);
	return j;
}

/* How many of the names that are picked are in `dest` already, and the
 * first of them. None where `dest` is the folder they are in: the name there
 * is the item's own, and its copy is kept beside with no question, as the
 * engine does it (fop_plan). */
static int names_there(files *f, const picked *p, const char *dest, char *first, size_t room)
{
	char path[PATH_ROOM];
	struct stat st;
	int there = 0;

	if (p->from.zip < 0) {
		place_dir(f, &p->from, path, sizeof path);
		if (same_file(path, dest)) return 0;
	}
	for (int i = 0; i < p->n; i++) {
		if (snprintf(path, sizeof path, "%s/%s", dest, p->e[i].name) >= (int)sizeof path || lstat(path, &st)) continue;
		if (!there++) snprintf(first, room, "%s", p->e[i].name);
	}
	return there;
}

/* How many of the carried files Bios has already */
static int bios_there(files *f, char *first, size_t room)
{
	char name[PATH_ROOM];
	int there = 0;

	for (int i = 0; i < f->carry.n; i++) {
		bios_name(&f->at, f->carry.e[i].name, name, sizeof name);
		if (!cards_bios_has(f->app, name)) continue;
		if (!there++) snprintf(first, room, "%s", f->carry.e[i].name);
	}
	return there;
}

/* What is carried into Bios, through the system: each file put there, and
 * for a move the one it came from removed after. It is the system's own
 * work, one file after another, and the frames go on while it is done. */
static zy_sound_id bios_put(files *f, bool replace)
{
	const picked *c = &f->carry;
	const bool move = f->carry_move;
	char from[PATH_ROOM], name[PATH_ROOM], first[NAME_ROOM], words[256];
	const char *why = NULL;   /* the engine's word for an original it could not remove */
	card_err err = CARD_OK;
	int done = 0;

	snprintf(first, sizeof first, "%s", c->e[0].name);
	for (int i = 0; i < c->n && err == CARD_OK && !why; i++) {
		const char *one = from;
		fop_result removed = { .state = FOP_FAILED };
		fop *gone;

		picked_path(f, c, i, from, sizeof from);
		bios_name(&f->at, c->e[i].name, name, sizeof name);
		if ((err = cards_bios_put(f, from, name, replace)) != CARD_OK) break;
		done++;
		if (!move) continue;
		/* The one it came from: at a card's top and in Bios the system's
		 * to remove */
		if (place_bios(f, &c->from)) {
			char was[PATH_ROOM];

			bios_name(&c->from, c->e[i].name, was, sizeof was);
			if ((err = cards_bios_remove(f, was)) != CARD_OK) break;
		} else if (place_top(&c->from)) {
			if ((err = cards_top_remove(f, c->from.card, c->e[i].name)) != CARD_OK) break;
		} else {
			if ((gone = fop_plan(FOP_DELETE, &one, 1, NULL, files_hooks, &removed.err))) {
				removed = fop_run(gone);
				fop_free(gone);
			}
			/* The original is still there: a move that did not end, as
			 * the engine's own is then. Both files stay. */
			if (removed.state != FOP_DONE) why = err_words(f, removed.err, removed.sys);
		}
	}
	if (done) done_words(f, move ? JOB_MOVE : JOB_COPY, done, first, words, sizeof words);
	carry_drop(f);
	files_list(f, first);
	if (err != CARD_OK || why) {
		files_fail(f, move ? "more.move" : "more.copy", why ? why : card_words(f, err));
		files_done(f);
		return (zy_sound_id)-1;
	}
	files_pop(f, words);
	files_done(f);
	return ZY_SOUND_REWARD;
}

zy_sound_id carry_put(files *f)
{
	char dest[PATH_ROOM], first[NAME_ROOM] = "";
	fop_err err = FOP_OK;
	bool planned = false;
	char **paths;
	job *j;

	f->carry_for[0] = '\0';
	carry_check(f);
	if (f->carry_why[0]) return ZY_SOUND_DENY;
	files_here(f, dest, sizeof dest);
	if (place_bios(f, &f->at)) {
		/* One name for a BIOS file: one that is there is replaced, or
		 * nothing is done. The question says which. */
		if (!bios_there(f, first, sizeof first)) return bios_put(f, false);
		f->modal = M_BIOS;
		return ZY_SOUND_ACCEPT;
	}
	if (f->carry.from.zip >= 0) {
		if (!(j = job_new(f, JOB_UNZIP, &f->carry, dest))) return ZY_SOUND_DENY;
		snprintf(j->zipfile, sizeof j->zipfile, "%s", f->carry_zipfile);
		j->total = f->carry.bytes;
		if (!(j->inner = picked_paths(f, &f->carry))) {
			job_free(j);
			return ZY_SOUND_DENY;
		}
		/* Folders of it to a card's top: each into a folder the system
		 * makes there as the job starts (unzip_tops), after the question */
		j->to_top = at_top(f);
	} else if (at_top(f) || (f->carry_move && (place_top(&f->carry.from) || place_bios(f, &f->carry.from)))) {
		/* To a card's top, away from one, or a BIOS file out of Bios: by
		 * what is in each folder (content_steps), planned as it starts,
		 * after the question */
		if (!(j = job_new(f, f->carry_move ? JOB_MOVE : JOB_COPY, &f->carry, dest))) return ZY_SOUND_DENY;
		j->content = true;
		j->move = f->carry_move;
	} else {
		fop *plan;

		if (!(paths = picked_paths(f, &f->carry))) return ZY_SOUND_DENY;
		if (!(j = job_new(f, f->carry_move ? JOB_MOVE : JOB_COPY, &f->carry, dest))) {
			paths_free(paths, f->carry.n);
			return ZY_SOUND_DENY;
		}
		plan = fop_plan(f->carry_move ? FOP_MOVE : FOP_COPY, (const char *const *)paths, f->carry.n, dest, files_hooks, &err);
		paths_free(paths, f->carry.n);
		if (!plan || !job_add(j, plan, NULL, -1)) {
			/* What the tray could not know: it is said, and nothing starts */
			if (plan) err = FOP_E_MEMORY;
			fop_free(plan);
			job_free(j);
			files_fail(f, f->carry_move ? "more.move" : "more.copy", err_words(f, err, 0));
			files_done(f);
			return (zy_sound_id)-1;
		}
		planned = true;
	}
	j->from_carry = true;
	f->job = j;
	/* A name that is there: asked before anything starts. A copy into the
	 * folder the items are in is kept beside them with no question. */
	if (planned ? fop_clashes(j->step[0].plan) : names_there(f, &f->carry, dest, first, sizeof first)) {
		f->modal = M_CLASH;
		return ZY_SOUND_ACCEPT;
	}
	j->way = FOP_CLASH_KEEP_BOTH;
	if (planned) fop_set_clash(j->step[0].plan, j->way);
	files_start(f, j);
	return ZY_SOUND_ACCEPT;
}

/* ---- The pages over the list ---- */

void info_close(files *f)
{
	if (f->info.counting) {
		atomic_store(&f->info.stop, true);
		pthread_join(f->info.thread, NULL);
	}
	memset(&f->info, 0, sizeof f->info);
}

static void *info_count(void *arg)
{
	details *d = arg;

	dir_count(d->path, &d->count, &d->bytes, &d->stop, 0);
	atomic_store(&d->over, true);
	return NULL;
}

zy_sound_id files_details(files *f, const entry *e, const place *at)
{
	details *d = &f->info;
	char path[PATH_ROOM], inner[PATH_ROOM];
	entry one = *e;
	place where = *at;

	info_close(f);
	d->e = one;
	d->e.where = NULL;
	d->at = where;
	place_dir(f, &where, path, sizeof path);
	if (where.zip >= 0) {
		/* In a zip file its list has it all */
		place_inner(&where, inner, sizeof inner);
		snprintf(d->path, sizeof d->path, "%s%s%s", inner, *inner ? "/" : "", one.name);
		if (one.folder) {
			long count = 0;

			zip_sum(f->zip, d->path, &count, &d->bytes, NULL);
			d->count = count;
			d->counted = true;
		}
	} else {
		snprintf(d->path, sizeof d->path, "%s/%s", path, one.name);
		if (one.folder) {
			/* A folder's size is counted on a thread of its own, the
			 * wait ring turning meanwhile */
			atomic_store(&d->stop, false);
			atomic_store(&d->over, false);
			d->counting = !pthread_create(&d->thread, NULL, info_count, d);
		} else if (one.what.k == K_PIC) {
			zy_image_probe(f->app, d->path, &d->pw, &d->ph);
		} else if (one.what.k == K_ZIP) {
			zip *z = zip_open(d->path);
			int top = 0;

			if (z) {
				zip_sum(z, "", NULL, &d->zip_bytes, &top);
				d->zip_n = top;
				d->zip_read = true;
				zip_close(z);
			}
		}
	}
	if (f->view != V_INFO) files_go(f, V_INFO);
	return ZY_SOUND_ACCEPT;
}

void text_close(files *f)
{
	free(f->text.bytes);
	free(f->text.off);
	free(f->text.len);
	memset(&f->text, 0, sizeof f->text);
}

/* A text file's bytes as they can be drawn: tabs as spaces, no carriage
 * returns, no control characters, and a byte that is no UTF-8 as "?" */
static char *text_clean(const unsigned char *in, size_t n)
{
	char *out = malloc(n * 4 + 1);
	size_t at = 0;

	if (!out) return NULL;
	for (size_t i = 0; i < n;) {
		const unsigned char c = in[i];
		int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;

		for (int k = 1; more > 0 && k <= more; k++)
			if (i + (size_t)k >= n || (in[i + (size_t)k] & 0xC0) != 0x80) more = -1;
		if (more < 0) {
			out[at++] = '?';
			i++;
		} else if (c == '\t') {
			memcpy(out + at, "    ", 4);
			at += 4;
			i++;
		} else if (c == '\n' || c >= 0x20) {
			memcpy(out + at, in + i, (size_t)more + 1);
			at += (size_t)more + 1;
			i += (size_t)more + 1;
		} else {
			i++;
		}
	}
	out[at] = '\0';
	return out;
}

/* A file's first `most` bytes, for free(); its whole size into *size */
static unsigned char *file_bytes(const char *path, size_t most, size_t *got, long long *size)
{
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	unsigned char *bytes;
	struct stat st;
	size_t n = 0;

	*got = 0;
	if (fd < 0) return NULL;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || !(bytes = malloc(most + 1))) {
		close(fd);
		return NULL;
	}
	*size = st.st_size;
	while (n < most) {
		const ssize_t r = read(fd, bytes + n, most - n);

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) break;
		n += (size_t)r;
	}
	close(fd);
	*got = n;
	return bytes;
}

static void text_open(files *f, const entry *e)
{
	const int width = zy_screen_of(f->app)->units_w - 2 * ZY_MARGIN;
	char path[PATH_ROOM], dir[PATH_ROOM];
	unsigned char *raw;
	long long size = 0;
	int room = 0;
	size_t n, at = 0;

	text_close(f);
	f->text.e = *e;
	f->text.e.where = NULL;
	files_here(f, dir, sizeof dir);
	snprintf(path, sizeof path, "%s/%s", dir, e->name);
	raw = file_bytes(path, TEXT_MOST, &n, &size);
	if (!raw) {
		snprintf(f->text.why, sizeof f->text.why, "%s", W(f, "text.cannot"));
		return;
	}
	if (size > TEXT_MOST) {
		free(raw);
		snprintf(f->text.why, sizeof f->text.why, "%s", W(f, "text.large"));
		snprintf(f->text.no_edit, sizeof f->text.no_edit, "%s", W(f, "why.edit.large"));
		return;
	}
	f->text.bytes = text_clean(raw, n);
	free(raw);
	/* Whether it is one the editor takes: said in its Details where not */
	editor_check(f, path);
	if (!f->text.bytes || !*f->text.bytes) {
		snprintf(f->text.why, sizeof f->text.why, "%s", W(f, f->text.bytes ? "text.empty" : "text.cannot"));
		return;
	}
	/* Each line of the file as the lines of the screen it takes: a long
	 * one wraps, nothing is cut */
	n = strlen(f->text.bytes);
	while (at < n) {
		size_t fit = 0, took;

		if (f->text.n == room) {
			int *off, *len;

			room = room ? room * 2 : 256;
			off = realloc(f->text.off, (size_t)room * sizeof *off);
			if (off) f->text.off = off;
			len = realloc(f->text.len, (size_t)room * sizeof *len);
			if (len) f->text.len = len;
			if (!off || !len) break;
		}
		if (f->text.bytes[at] == '\n') {
			took = 1;
		} else {
			took = zy_font_break(f->page, f->text.bytes + at, n - at, (float)width, &fit, NULL);
			if (!took) break;
		}
		f->text.off[f->text.n] = (int)at;
		f->text.len[f->text.n++] = (int)fit;
		at += took;
	}
}

void files_reread(files *f, const entry *e)
{
	text_open(f, e);
}

void pic_close(files *f)
{
	zy_image_close(f->pic.image);
	entries_free(&f->pic.list);
	memset(&f->pic, 0, sizeof f->pic);
}

void pic_show(files *f)
{
	const zy_screen *s = zy_screen_of(f->app);
	const int most = 2 * (s->w > s->h ? s->w : s->h);
	char path[PATH_ROOM], dir[PATH_ROOM];
	viewing *p = &f->pic;

	zy_image_close(p->image);
	p->image = NULL;
	p->zoom = 1;
	p->x = p->y = 0;
	p->w = p->h = 0;
	files_here(f, dir, sizeof dir);
	snprintf(path, sizeof path, "%s/%s", dir, p->list.e[p->i].name);
	zy_image_probe(f->app, path, &p->w, &p->h);
	/* Twice the screen at the most: what a zoom shows sharp */
	p->image = zy_image_open_file(f->app, path, most > 4096 ? 4096 : most);
	p->failed = p->image == NULL;
	p->touched = zy_time(f->app);
	/* The list's cursor goes with it */
	for (int i = 0; i < f->list.n && !f->found; i++)
		if (!strcmp(f->list.e[i].name, p->list.e[p->i].name)) f->scroll.cursor = i;
	zy_scroll_hold(f->app, &f->scroll);
}

static void pic_open(files *f, const entry *e)
{
	viewing *p = &f->pic;
	int n = 0;

	pic_close(f);
	/* The pictures beside it are its folder's, and results are of many */
	if (f->found) {
		if (!(p->list.e = calloc(1, sizeof *p->list.e))) return;
		p->list.e[0] = *e;
		p->list.e[0].where = NULL;
		p->list.n = 1;
		pic_show(f);
		return;
	}
	for (int i = 0; i < f->list.n; i++) n += !f->list.e[i].folder && f->list.e[i].what.k == K_PIC;
	if (!n || !(p->list.e = calloc((size_t)n, sizeof *p->list.e))) return;
	for (int i = 0; i < f->list.n; i++) {
		if (f->list.e[i].folder || f->list.e[i].what.k != K_PIC) continue;
		if (!strcmp(f->list.e[i].name, e->name)) p->i = p->list.n;
		p->list.e[p->list.n] = f->list.e[i];
		p->list.e[p->list.n++].where = NULL;
	}
	pic_show(f);
}

zy_sound_id files_open_entry(files *f, const entry *e)
{
	entry one = *e;

	one.where = NULL;
	if (one.folder || (one.what.k == K_ZIP && !files_in_zip(f))) {
		to_list(f);
		files_enter(f, &one);
		return (zy_sound_id)-1;
	}
	if (!files_in_zip(f) && (one.what.k == K_PIC || one.what.k == K_TEXT)) {
		if (f->view == V_INFO) {
			info_close(f);
			files_back(f);
		}
		if (one.what.k == K_TEXT) {
			text_open(f, &one);
			files_go(f, V_TEXT);
			return ZY_SOUND_ACCEPT;
		}
		pic_open(f, &one);
		if (!f->pic.list.n) return ZY_SOUND_DENY;
		files_go(f, V_PIC);
		return ZY_SOUND_ACCEPT;
	}
	/* A game, a song, a video and every other file: what Files knows of it */
	return f->view == V_INFO ? ZY_SOUND_DENY : files_details(f, &one, &f->at);
}

/* ---- The search ---- */

void files_search(files *f)
{
	f->query_from = f->at;
	f->query_from.cur[f->at.n] = f->scroll.cursor;
	f->query_from.top[f->at.n] = f->scroll.top;
	f->view = V_SEARCH;
	f->nback = 0;
	f->scroll.cursor = f->scroll.top = 0;
	files_list(f, NULL);
}

void files_search_end(files *f)
{
	f->view = V_LIST;
	f->nback = 0;
	f->at = f->query_from;
	f->scroll.cursor = f->at.cur[f->at.n];
	f->scroll.top = f->at.top[f->at.n];
	files_list(f, NULL);
}

void files_at_found(files *f, const entry *e)
{
	char where[PATH_ROOM], dir[PATH_ROOM];
	place *p = &f->at;
	char *part, *rest;

	snprintf(where, sizeof where, "%s", e->where ? e->where : "");
	p->n = 0;
	p->zip = -1;
	for (part = where; *part && p->n < DEPTH; part = rest) {
		rest = strchr(part, '/');
		if (rest) *rest++ = '\0';
		else rest = part + strlen(part);
		p->cur[p->n] = p->top[p->n] = 0;
		snprintf(p->part[p->n++], sizeof p->part[0], "%s", part);
	}
	files_here(f, dir, sizeof dir);
	f->here_kept = cards_locked(dir);
}

void files_show_found(files *f)
{
	const entry *e = &f->list.e[f->scroll.cursor];
	char name[NAME_ROOM];

	snprintf(name, sizeof name, "%s", e->name);
	files_at_found(f, e);
	f->view = V_LIST;
	f->scroll.cursor = f->scroll.top = 0;
	files_list(f, name);
}

/* ---- The panels' rows ---- */

static const char *const SORT_KEY[SORTS] = { "sort.name", "sort.size", "sort.date", "sort.kind" };

static prow *row_add(prow *rows, int *n, const char *id, const char *label)
{
	prow *r = &rows[(*n)++];

	memset(r, 0, sizeof *r);
	r->id = id;
	snprintf(r->label, sizeof r->label, "%s", label);
	return r;
}

/* The first reason a row is dead is the one it says */
static void row_dead(prow *r, bool dead, const char *why)
{
	if (!dead || r->dead) return;
	r->dead = true;
	snprintf(r->why, sizeof r->why, "%s", why);
}

int panel_rows(files *f, prow *rows)
{
	const bool in_zip = files_in_zip(f);
	/* A card's top is the system's to change, and New Folder works through
	 * it. Any other folder the system keeps is kept, and Bios is kept
	 * wherever it is. */
	const bool here = (f->here_kept && !at_top(f)) || place_bios(f, &f->at);
	int n = 0;
	prow *r;

	if (f->panel == P_SORT) {
		for (int i = 0; i < SORTS; i++) row_add(rows, &n, SORT_KEY[i], W(f, SORT_KEY[i]))->tick = i == f->sort;
		return n;
	}
	if (f->panel == P_EDIT) {
		/* What to do with the file that is edited */
		r = row_add(rows, &n, "esave", W(f, "edit.save"));
		row_dead(r, !edit_dirty(f->ed.doc), W(f, "why.edit.nosave"));
		r = row_add(rows, &n, "efind", W(f, "edit.find"));
		snprintf(r->value, sizeof r->value, "%.40s", f->ed.find);
		if (editor_has_old(f)) {
			/* It takes the place of the lines, and they are nowhere else */
			r = row_add(rows, &n, "erestore", W(f, "edit.restore"));
			row_dead(r, edit_dirty(f->ed.doc), W(f, "why.edit.unsaved"));
		}
		return n;
	}
	if (f->panel == P_OPTS) {
		r = row_add(rows, &n, "newfolder", W(f, "opts.newfolder"));
		row_dead(r, in_zip, W(f, "why.zip"));
		if (here) row_dead(r, true, files_why_kept(f, &f->at, NULL));
		r = row_add(rows, &n, "search", W(f, "opts.search"));
		row_dead(r, in_zip, W(f, "why.zip.search"));
		r = row_add(rows, &n, "sort", W(f, "opts.sort"));
		snprintf(r->value, sizeof r->value, "%s", W(f, SORT_KEY[f->sort]));
		r = row_add(rows, &n, "hidden", W(f, "opts.hidden"));
		snprintf(r->value, sizeof r->value, "%s", W(f, f->hidden ? "on" : "off"));
		r = row_add(rows, &n, "all", W(f, "opts.all"));
		row_dead(r, !f->list.n, W(f, "why.empty"));
	}
	return n;
}

void panel_title(files *f, char *out, size_t room)
{
	if (f->panel == P_SORT) snprintf(out, room, "%s", W(f, "opts.sort"));
	else if (f->panel == P_EDIT) short_name(f->ed.e.name, 26, out, room);
	else short_name(place_name(f, &f->at), 26, out, room);
}

static zy_sound_id pick_up(files *f, bool move)
{
	carry_drop(f);
	f->carry = f->target;
	memset(&f->target, 0, sizeof f->target);
	f->carrying = true;
	f->carry_move = move;
	if (f->carry.from.zip >= 0) place_zip(f, &f->carry.from, f->carry_zipfile, sizeof f->carry_zipfile);
	picked_count(f, &f->carry);
	/* From a search the player is back where it was asked: the item is
	 * where it was found, and is put down somewhere else. The page can be
	 * one opened from a result, and a save under it have read its folder. */
	if (f->found || (f->nback && f->back[0] == V_SEARCH)) {
		info_close(f);
		text_close(f);
		pic_close(f);
		files_search_end(f);
	}
	to_list(f);
	for (int i = 0; i < f->list.n; i++) f->list.e[i].sel = false;
	f->nsel = 0;
	return ZY_SOUND_ACCEPT;
}

static zy_sound_id extract_here(files *f)
{
	char dest[PATH_ROOM], path[PATH_ROOM], need[32], room[32], words[200];
	const char *dot = name_dot(f->target.e[0].name);
	long long bytes = 0, free_room;
	zip *z;
	job *j;

	files_here(f, dest, sizeof dest);
	picked_path(f, &f->target, 0, path, sizeof path);
	if (!(z = zip_open(path))) {
		files_fail(f, "more.extract", W(f, "say.zip.damaged"));
		files_done(f);
		return (zy_sound_id)-1;
	}
	zip_sum(z, "", NULL, &bytes, NULL);
	zip_close(z);
	/* Room is said before anything starts, by what the zip claims; a card
	 * that cannot say its room takes nothing */
	free_room = files_room(f);
	if (free_room < 0) {
		files_fail(f, "more.extract", W(f, "say.gone"));
		files_done(f);
		return (zy_sound_id)-1;
	}
	if (bytes > free_room) {
		zy_size_text(f->app, (unsigned long long)(bytes), need, sizeof need);
		zy_size_text(f->app, (unsigned long long)(free_room), room, sizeof room);
		say(words, sizeof words, W(f, "why.room"), need, room, NULL);
		files_fail(f, "more.extract", words);
		files_done(f);
		return (zy_sound_id)-1;
	}
	if (!(j = job_new(f, JOB_EXTRACT, &f->target, dest))) return ZY_SOUND_DENY;
	/* Into a folder of the zip's own name, without its ending */
	if (!(j->inner = calloc(2, sizeof *j->inner)) ||
	    !(j->inner[0] = strndup(f->target.e[0].name, strlen(f->target.e[0].name) - strlen(dot)))) {
		job_free(j);
		return ZY_SOUND_DENY;
	}
	if (at_top(f)) {
		/* At a card's top the system makes that folder, under a name
		 * that is free, and the zip is unpacked into it */
		card_err cerr = CARD_NAME;

		if (fop_free_name(dest, j->inner[0], true, j->made, sizeof j->made))
			cerr = cards_top_make(f, f->at.card, j->made);
		if (cerr != CARD_OK) {
			job_free(j);
			files_fail(f, "more.extract", card_words(f, cerr));
			files_done(f);
			return (zy_sound_id)-1;
		}
		j->made_card = f->at.card;
		snprintf(j->land, sizeof j->land, "%s", j->made);
		snprintf(j->dest + strlen(j->dest), sizeof j->dest - strlen(j->dest), "/%s", j->made);
	}
	snprintf(j->zipfile, sizeof j->zipfile, "%s", path);
	j->total = bytes;
	to_list(f);
	files_start(f, j);
	return ZY_SOUND_ACCEPT;
}

zy_sound_id panel_take(files *f, const prow *row)
{
	const char *id = row->id;

	if (f->panel == P_SORT) {
		for (int i = 0; i < SORTS; i++)
			if (!strcmp(id, SORT_KEY[i])) f->sort = i;
		f->scroll.cursor = f->scroll.top = 0;
		files_list(f, NULL);
		files_save(f);
		f->panel = P_OPTS;
		f->prow = 2;
		return ZY_SOUND_ACCEPT;
	}
	if (f->panel == P_EDIT) {
		f->panel = P_NONE;
		return editor_take(f, id);
	}
	f->panel = P_NONE;
	if (!strcmp(id, "newfolder")) {
		char dir[PATH_ROOM];

		/* A name that is free, to type over */
		files_here(f, dir, sizeof dir);
		if (!fop_free_name(dir, W(f, "kb.newfolder"), true, f->typed, sizeof f->typed))
			snprintf(f->typed, sizeof f->typed, "%s", W(f, "kb.newfolder"));
		f->modal = M_NEWFOLDER;
		return ZY_SOUND_ACCEPT;
	}
	if (!strcmp(id, "search")) {
		snprintf(f->typed, sizeof f->typed, "%s", f->query);
		f->modal = M_SEARCH;
		return ZY_SOUND_ACCEPT;
	}
	if (!strcmp(id, "sort")) {
		f->panel = P_SORT;
		f->prow = f->sort;
		return ZY_SOUND_ACCEPT;
	}
	if (!strcmp(id, "all")) {
		for (int i = 0; i < f->list.n; i++) f->list.e[i].sel = true;
		f->nsel = f->list.n;
		return ZY_SOUND_ACCEPT;
	}
	return (zy_sound_id)-1;
}

/* ---- Details, the menu X opens: the system's panel (zy_details) ---- */

/* Its rows for the items X was pressed on, in the panel's order: what can
 * be done with them here, and nothing that cannot. What the player may
 * look for and not find, the note under the rows says why. Delete is the
 * system's own row, the last. */
typedef struct {
	const char *id[ZY_DETAILS_ROWS], *word[ZY_DETAILS_ROWS];
	int         n;
	bool        delete;
	const char *note;
} details_rows;

static void details_add(details_rows *d, const char *id, const char *word)
{
	d->id[d->n] = id;
	d->word[d->n++] = word;
}

static void details_of(files *f, details_rows *d)
{
	const bool in_zip = files_in_zip(f), one = f->target.n == 1;
	/* A card's top is the system's to change, and the rows work through
	 * it. Any other folder the system keeps is kept, and that is that. */
	const bool top = at_top(f);
	/* Bios is kept wherever it is; the system takes from it and gives to
	 * it only the BIOS files it knows */
	const bool in_bios = place_bios(f, &f->at), here = (f->here_kept && !top) || in_bios;
	bool kept = false, known = in_bios, fixed, editable;

	memset(d, 0, sizeof *d);
	for (int i = 0; i < f->target.n; i++) {
		kept = kept || f->target.e[i].kept != KEPT_NO;
		known = known && files_bios(f, &f->at, &f->target.e[i], NULL, 0);
	}
	/* A BIOS file the system knows is taken out of Bios, and removed,
	 * through it */
	fixed = (here || kept) && !known;
	if (one && !f->target.e[0].folder && f->target.e[0].what.k == K_ZIP && !in_zip && !here)
		details_add(d, "extract", W(f, "more.extract"));
	/* A text file is edited: from the list, and from its own page where
	 * the page found that it can be */
	editable = one && !f->target.e[0].folder && f->target.e[0].what.k == K_TEXT && !in_zip && !here && !kept &&
	           !(f->view == V_TEXT && !editor_can(f));
	if (editable) details_add(d, "edit", W(f, "more.edit"));
	details_add(d, "copy", W(f, "more.copy"));
	if (!in_zip && !fixed) details_add(d, "move", W(f, "more.move"));
	if (one && !in_zip && !here && !kept) details_add(d, "rename", W(f, "more.rename"));
	/* Information, but on its own page: the row would open the page the
	 * player is on */
	if (one && f->view != V_INFO) details_add(d, "info", W(f, "more.info"));
#ifdef FILES_SEND
	/* The system's to do, and nothing here changes by it, so what is kept
	 * has it too. One at a time: not while the last has no answer. */
	if (!in_zip && !f->sending && zy_send_can(f->app)) details_add(d, "send", W(f, "more.send"));
#endif
	d->delete = !in_zip && !fixed;
	/* One folder that is kept says its own reason; anything else, the
	 * reason of the folder it is in */
	if (in_zip) d->note = W(f, "why.zip");
	else if (here || kept)
		d->note = files_why_kept(f, &f->at, one && kept && f->target.e[0].folder ? f->target.e[0].name : NULL);
	/* A text file that is read and not edited says why, on its own page */
	else if (f->view == V_TEXT && f->text.no_edit[0]) d->note = f->text.no_edit;
}

#ifdef FILES_SEND
static void send_refused(files *f, int n)
{
	files_fail(f, "more.send", W(f, n == 1 ? "say.send.one" : "say.send.many"));
}

/* Send to a Handheld: the system is asked with the items' paths, and the
 * pages that follow are its own. Its answer comes as an event
 * (files_send_done). */
static zy_sound_id send_items(files *f)
{
	const int n = f->target.n;
	char most[16], words[160];
	char **paths;

	if (n > ZY_SEND_MOST) {
		snprintf(most, sizeof most, "%d", ZY_SEND_MOST);
		say(words, sizeof words, W(f, "say.send.most"), most, NULL, NULL);
		files_fail(f, "more.send", words);
		return (zy_sound_id)-1;
	}
	paths = picked_paths(f, &f->target);
	f->sending = paths ? zy_send(f->app, (const char *const *)paths, n) : 0;
	f->sending_n = n;
	paths_free(paths, n);
	if (f->sending) return ZY_SOUND_ACCEPT;
	send_refused(f, n);
	return (zy_sound_id)-1;
}

void files_send_done(files *f, unsigned id, zy_send_result r)
{
	if (!f->sending || id != f->sending) return;
	f->sending = 0;
	if (r == ZY_SEND_REFUSED) send_refused(f, f->sending_n);
	if (r != ZY_SEND_SENT) return;
	for (int i = 0; i < f->list.n; i++) f->list.e[i].sel = false;
	f->nsel = 0;
}

/* The one place that reads a send's result from its event */
static void send_event(files *f, const zy_event *ev)
{
	files_send_done(f, ev->id, ev->send);
}
#endif

static zy_sound_id details_take(files *f, const char *id)
{
	if (!strcmp(id, "edit")) {
		/* From the list: its text page first, which finds whether it can be edited */
		if (f->view != V_TEXT) files_open_entry(f, &f->target.e[0]);
		if (f->view != V_TEXT) return ZY_SOUND_DENY;
		if (!editor_can(f)) {
			if (f->text.no_edit[0]) files_pop(f, f->text.no_edit);
			return ZY_SOUND_DENY;
		}
		return editor_open(f);
	}
	if (!strcmp(id, "copy")) return pick_up(f, false);
	if (!strcmp(id, "move")) return pick_up(f, true);
	if (!strcmp(id, "extract")) return extract_here(f);
#ifdef FILES_SEND
	if (!strcmp(id, "send")) return send_items(f);
#endif
	if (!strcmp(id, "rename")) {
		const entry *e = &f->target.e[0];

		/* The name without its ending, which the keyboard shows and
		 * does not type */
		snprintf(f->typed, sizeof f->typed, "%.*s",
		         (int)(strlen(e->name) - (e->folder ? 0 : strlen(name_dot(e->name)))), e->name);
		f->modal = M_RENAME;
		return ZY_SOUND_ACCEPT;
	}
	if (!strcmp(id, "delete")) {
		/* Asked first, in the next frame: the question stands over the
		 * list, not over the panel */
		f->modal = M_DELETE;
		return ZY_SOUND_ACCEPT;
	}
	return files_details(f, &f->target.e[0], &f->at);
}

static void ask_details(files *f)
{
	details_rows d;
	char heading[96], count[16];
	size_t at = 0;
	zy_sound_id sound;
	int row;

	details_of(f, &d);
	f->menu_ids[0] = '\0';
	for (int i = 0; i < d.n && at < sizeof f->menu_ids; i++)
		at += (size_t)snprintf(f->menu_ids + at, sizeof f->menu_ids - at, "%s%s", i ? " " : "", d.id[i]);
	if (d.delete && at < sizeof f->menu_ids) snprintf(f->menu_ids + at, sizeof f->menu_ids - at, " delete");
	/* The note is the panel's for as long as it is open: a copy, since
	 * the line that names a folder is written over by the next one */
	snprintf(f->menu_note, sizeof f->menu_note, "%s", d.note ? d.note : "");
	if (f->target.n == 1) {
		short_name(f->target.e[0].name, 26, heading, sizeof heading);
	} else {
		snprintf(count, sizeof count, "%d", f->target.n);
		say(heading, sizeof heading, W(f, "n.items"), count, NULL, NULL);
	}
	{
		const zy_details_menu menu = { .heading = heading, .rows = d.word, .n = d.n,
			                       .flags = d.delete ? ZY_DETAILS_WITH_DELETE : 0,
			                       .note = f->menu_note[0] ? f->menu_note : NULL };

		row = zy_details(f->app, &menu);
	}
	/* Closed, or cut short by the system: nothing was chosen */
	if (row != ZY_DETAILS_DELETE && (row < 0 || row >= d.n)) return;
	sound = details_take(f, row == ZY_DETAILS_DELETE ? "delete" : d.id[row]);
	/* The panel sounded the row taken; what it could not do sounds here */
	if (sound != ZY_SOUND_ACCEPT && sound != (zy_sound_id)-1) files_sound(f, sound);
}

/* ---- What was moved, said to the system ----
 *
 * The system knows a song, a book and a video by its path: a playlist's
 * line, how far it was played. So each thing Files moved or renamed is said
 * to it (zy_moved), once it is done and by this thread, which is the
 * library's. What failed is not said. The system follows them all once Files
 * has ended. */

/* Whether `path` is one the system never shows: a hidden name on its way
 * under its card */
static bool hidden_place(files *f, const char *path)
{
	static const zy_dir_id CARDS[] = { ZY_DIR_CARD, ZY_DIR_CARD2 };

	for (int i = 0; i < 2; i++) {
		const char *top = zy_dir(f->app, CARDS[i]);
		const size_t n = top ? strlen(top) : 0;

		if (n && !strncmp(path, top, n) && path[n] == '/') return strstr(path + n, "/.") != NULL;
	}
	return false;
}

static void say_moved(files *f, const char *from, const char *to)
{
	/* From one hidden place to another (the .DS_Store of a folder that went
	 * into another one): nothing is kept by such a path. The system takes no
	 * hidden name, and one said to it voids what is said of the others. */
	if (hidden_place(f, from) && hidden_place(f, to)) return;
	/* False is no fault to tell the player of: a place whose files the
	 * system keeps nothing by (Bios), or a mark that stays behind */
	(void)zy_moved(f->app, from, to);
}

/* The moves of a step that has ended, well or not. `removed`: the system
 * took away what it left at its place. */
static void say_moves(files *f, const step *s, bool removed)
{
	const fop_moved *all;
	const int n = fop_moves(s->plan, &all);

	/* A folder at a card's top, or into one, that went whole: one move */
	if (s->was && removed && *s->now && s->into_new) {
		size_t a = strlen(s->was), b = strlen(s->now);
		bool same = true;

		for (int i = 0; i < n && same; i++) same = !strcmp(all[i].from + a, all[i].to + b);
		if (same) {
			say_moved(f, s->was, s->now);
			return;
		}
	}
	/* A loose file that was copied away and then removed */
	if (s->was && !*s->now) {
		if (removed && s->landed[0]) say_moved(f, s->was, s->landed);
		return;
	}
	for (int i = 0; i < n; i++) say_moved(f, all[i].from, all[i].to);
}

/* ---- A job's end ---- */


static void job_end(files *f)
{
	job *j = f->job;
	fop_result res, *r = &res;
	const char *landed;
	char words[256], name[64], done[16], all[16], tail[160], keep[NAME_ROOM];
	fop_progress went;
	int whole, said = 0;

	job_join(j);
	job_progress(j, &went);
	res = j->res;
	/* What each step leaves behind once it is done: the folder a move or a
	 * delete emptied, the loose file a move copied away. At a card's top
	 * the system removes it; anywhere else it goes as the engine removes
	 * an emptied folder, only if nothing is left in it. */
	whole = atomic_load(&j->steps_done);
	for (int i = 0; i < whole; i++) {
		const step *s = &j->step[i];
		const card_err gone = !s->gone ? CARD_OK : s->gone_bios ? cards_bios_remove(f, s->gone) :
		                      s->gone_card >= 0 ? cards_top_remove(f, s->gone_card, s->gone) :
		                      job_remove_empty(s->gone) ? CARD_OK : CARD_FAILED;
		struct stat still;

		/* An emptied folder that something is left in answers well too */
		if (j->kind == JOB_MOVE) say_moves(f, s, gone == CARD_OK && s->was && lstat(s->was, &still) != 0);
		said = i + 1;
		if (gone == CARD_OK || gone == CARD_NOT_EMPTY) continue;
		/* Told to leave: what is left is an emptied folder, or a file
		 * that was copied, and nothing is said */
		if (gone == CARD_CUT) break;
		res.state = FOP_FAILED;
		res.err = FOP_E_IO;
		whole = i;
	}
	/* The step that did not end well, and those behind one whose original
	 * could not be removed: what of them is done all the same */
	for (; j->kind == JOB_MOVE && said < j->nsteps; said++) say_moves(f, &j->step[said], false);
	if (j->nsteps && (j->nsteps > 1 || j->step[0].gone || j->content)) res.items_done = whole;
	/* A folder made at a card's top for an unpack that did not get there */
	if (j->made[0] && res.state != FOP_DONE) cards_top_remove(f, j->made_card, j->made);
	/* ...and the ones made for folders out of a zip: each that was left
	 * empty. One with something in it stays, with what it has. */
	for (int i = 0; j->top && res.state != FOP_DONE && i < j->n; i++)
		if (j->top_made[i]) cards_top_remove(f, j->top_card, j->top[i]);

	zy_keep_awake(f->app, false);
	f->job = NULL;
	if (j->from_carry) carry_drop(f);
	to_list(f);
	landed = strrchr(r->first, '/');
	landed = j->land[0] ? j->land : landed ? landed + 1 : NULL;
	snprintf(keep, sizeof keep, "%s", r->state == FOP_DONE && landed && *landed ? landed : files_cursor(f));
	/* The list as the card has it now, the cursor on what landed */
	files_list(f, keep);

	snprintf(done, sizeof done, "%d", r->items_done);
	snprintf(all, sizeof all, "%d", j->n);
	if (r->state == FOP_DONE) {
		if (j->kind == JOB_EXTRACT) {
			short_name(landed ? landed : j->first, 22, name, sizeof name);
			say(words, sizeof words, W(f, "say.extracted"), name, NULL, NULL);
		} else {
			done_words(f, j->kind, j->n, j->first, words, sizeof words);
		}
		if (j->left > 0) {
			/* Not all of it: read and answered, with how many were left
			 * out. They are where they were: a link is never followed or
			 * taken away, and a zip file stays whole. */
			char whole[sizeof words], count[16];

			/* A delete leaves one thing: a name put aside (fop_kept), and
			 * the folders it is in */
			if (j->kind == JOB_DELETE) {
				files_fail(f, job_action(j->kind), W(f, "say.delete.kept"));
				files_done(f);
				job_free(j);
				return;
			}
			snprintf(whole, sizeof whole, "%s", words);
			snprintf(count, sizeof count, "%d", j->left);
			say(words, sizeof words, W(f, j->left == 1 ? "say.left.one" : "say.left.many"), whole, count, NULL);
			files_fail(f, job_action(j->kind), words);
			files_done(f);
			job_free(j);
			return;
		}
		files_sound(f, j->kind == JOB_DELETE ? ZY_SOUND_BACK : ZY_SOUND_REWARD);
	} else {
		/* What went, went: the rest is where it was */
		if (r->items_done) say(tail, sizeof tail, job_says(f, j->kind, SAY_SOME), done, all, NULL);
		/* No item is whole, and the card is not as it was: a name that was
		 * given before the step that failed is among it */
		else if (r->changed || (j->nsteps && went.files_done)) snprintf(tail, sizeof tail, "%s", job_says(f, j->kind, SAY_PART));
		else snprintf(tail, sizeof tail, "%s", W(f, "say.none"));
		if (r->state == FOP_FAILED) {
			/* A failure is read and answered: the notice, with what went */
			say(words, sizeof words, W(f, "say.two"), err_words(f, r->err, r->sys ? r->sys : j->sys), tail, NULL);
			files_fail(f, job_action(j->kind), words);
			files_done(f);
			job_free(j);
			return;
		}
		say(words, sizeof words, W(f, "say.stopped"), tail, NULL, NULL);
		files_sound(f, ZY_SOUND_BACK);
	}
	files_pop(f, words);
	snprintf(f->resume, sizeof f->resume, "%s", words);
	job_free(j);
	files_done(f);
}

/* The job a question was asked for does not start after all */
static void job_drop(files *f)
{
	job_free(f->job);
	f->job = NULL;
}

/* ---- The questions and the keyboard, over the frame ---- */

int files_ask_back(files *f, zy_question *q)
{
	int answer;

	q->back = true;
	answer = zy_ask(f->app, q);
	if (answer == ZY_ANSWER_BACK) files_sound(f, ZY_SOUND_BACK);
	return answer;
}

static void ask_delete(files *f)
{
	const picked *t = &f->target;
	char heading[96], words[400], name[64], quoted[80], count[96], n[16], path[PATH_ROOM];
	zy_question q = { .safe = W(f, "cancel"), .other = W(f, "more.delete"), .loses = true };
	fop_err err = FOP_OK;
	char **paths;
	int answer;
	job *j;

	if (t->n == 1) {
		long inside = 0;
		long long bytes = 0;
		bool all = true;

		short_name(t->e[0].name, 30, name, sizeof name);
		say(quoted, sizeof quoted, W(f, "quoted"), name, NULL, NULL);
		snprintf(heading, sizeof heading, "%s", W(f, t->e[0].folder ? "ask.delete.folder" : "ask.delete.file"));
		if (t->e[0].folder) {
			picked_path(f, t, 0, path, sizeof path);
			all = dir_count(path, &inside, &bytes, NULL, COUNT_MOST);
		}
		if (!t->e[0].folder || !inside) {
			say(words, sizeof words, W(f, "ask.delete.one"), quoted, NULL, NULL);
		} else if (all) {
			items_words(f, inside, count, sizeof count);
			say(words, sizeof words, W(f, "ask.delete.with"), quoted, count, NULL);
		} else {
			say(words, sizeof words, W(f, "ask.delete.all"), quoted, NULL, NULL);
		}
	} else {
		snprintf(n, sizeof n, "%d", t->n);
		say(heading, sizeof heading, W(f, "ask.delete.items"), n, NULL, NULL);
		say(words, sizeof words, W(f, "ask.delete.many"), n, NULL, NULL);
	}
	q.heading = heading;
	q.words = words;
	answer = zy_ask(f->app, &q);
	/* Cut by the system: nothing, not what Cancel does either */
	if (answer == ZY_ANSWER_CUT) return;
	if (answer != ZY_ANSWER_OTHER) {
		files_sound(f, ZY_SOUND_BACK);
		return;
	}
	if (place_bios(f, &f->at)) {
		/* BIOS files, removed through the system, one after another */
		card_err gone = CARD_OK;
		int done = 0;

		for (int i = 0; i < t->n && gone == CARD_OK; i++) {
			bios_name(&f->at, t->e[i].name, path, sizeof path);
			if ((gone = cards_bios_remove(f, path)) == CARD_OK) done++;
		}
		to_list(f);
		files_list(f, files_cursor(f));
		files_done(f);
		if (gone != CARD_OK) {
			files_fail(f, "more.delete", card_words(f, gone));
			return;
		}
		done_words(f, JOB_DELETE, t->n == 1 ? 1 : done, t->e[0].name, words, sizeof words);
		files_pop(f, words);
		files_sound(f, ZY_SOUND_BACK);
		return;
	}
	if (!(paths = picked_paths(f, t))) return;
	if ((j = job_new(f, JOB_DELETE, t, NULL))) {
		bool ok = true;

		if (at_top(f)) {
			/* At a card's top: what is in each folder goes by the engine,
			 * and the emptied folder, or a loose file, by the system */
			for (int i = 0; i < t->n && ok; i++) {
				fop *plan = NULL;
				char **kids;
				int nkids;

				bool unread = false;

				if (t->e[i].folder) job_sweep(paths[i]);
				kids = t->e[i].folder ? dir_paths(paths[i], &nkids, &unread) : NULL;
				if (unread) err = FOP_E_IO;
				if (kids && !unread) plan = fop_plan(FOP_DELETE, (const char *const *)kids, nkids, NULL, files_hooks, &err);
				ok = !unread && (!kids || plan) && job_add(j, plan, t->e[i].name, f->at.card);
				if (kids) paths_free(kids, nkids);
			}
		} else {
			fop *plan = fop_plan(FOP_DELETE, (const char *const *)paths, t->n, NULL, files_hooks, &err);

			ok = plan && job_add(j, plan, NULL, -1);
		}
		if (ok) {
			to_list(f);
			files_start(f, j);
		} else {
			job_free(j);
			files_fail(f, "more.delete", err_words(f, err, 0));
			files_done(f);
		}
	}
	paths_free(paths, t->n);
}

static void ask_clash(files *f)
{
	job *j = f->job;
	char words[400], first[NAME_ROOM] = "", name[64], quoted[80], c[16], n[16], dest[PATH_ROOM];
	zy_question q = { .safe = W(f, "ask.clash.keep"), .other = W(f, "ask.clash.replace"), .loses = true };
	const char *place = place_name(f, &f->at);
	int there, answer;

	files_here(f, dest, sizeof dest);
	there = names_there(f, &f->carry, dest, first, sizeof first);
	if (there <= 1) {
		short_name(*first ? first : j->first, 30, name, sizeof name);
		say(quoted, sizeof quoted, W(f, "quoted"), name, NULL, NULL);
		say(words, sizeof words, W(f, "ask.clash.one"), place, quoted, NULL);
	} else {
		snprintf(c, sizeof c, "%d", there);
		snprintf(n, sizeof n, "%d", f->carry.n);
		say(words, sizeof words, W(f, there == f->carry.n ? "ask.clash.all" : "ask.clash.some"), c, n, place);
	}
	q.heading = W(f, there <= 1 ? "ask.clash.heading" : "ask.clash.headings");
	q.words = words;
	answer = files_ask_back(f, &q);
	/* Left with B, or cut by the system before the player chose: nothing
	 * starts, and what is carried is still carried */
	if (answer != ZY_ANSWER_SAFE && answer != ZY_ANSWER_OTHER) {
		job_drop(f);
		return;
	}
	/* The cursor's first place keeps both: nothing is replaced without
	 * the other answer */
	j->way = answer == ZY_ANSWER_OTHER ? FOP_CLASH_REPLACE : FOP_CLASH_KEEP_BOTH;
	if (!j->content && j->nsteps) fop_set_clash(j->step[0].plan, j->way);
	files_start(f, j);
}

/* A BIOS file that Bios has already: replaced, or nothing done. There is
 * no keeping both, since the system looks for it under one name. */
static void ask_bios(files *f)
{
	char words[400], first[NAME_ROOM] = "", name[64], quoted[80], c[16], n[16];
	zy_question q = { .safe = W(f, "cancel"), .other = W(f, "ask.clash.replace"), .loses = true };
	const int there = bios_there(f, first, sizeof first);
	int answer;

	if (there <= 1) {
		short_name(first, 30, name, sizeof name);
		say(quoted, sizeof quoted, W(f, "quoted"), name, NULL, NULL);
		say(words, sizeof words, W(f, "ask.bios.one"), place_name(f, &f->at), quoted, NULL);
	} else {
		snprintf(c, sizeof c, "%d", there);
		snprintf(n, sizeof n, "%d", f->carry.n);
		say(words, sizeof words, W(f, "ask.bios.many"), c, n, place_name(f, &f->at));
	}
	q.heading = W(f, there <= 1 ? "ask.clash.heading" : "ask.clash.headings");
	q.words = words;
	answer = zy_ask(f->app, &q);
	if (answer == ZY_ANSWER_OTHER) files_sound(f, bios_put(f, true));
	else if (answer == ZY_ANSWER_SAFE) files_sound(f, ZY_SOUND_BACK);
}

static void ask_stop(files *f)
{
	job *j = f->job;
	char words[300], done[16], all[16];
	zy_question q = { .safe = W(f, "ask.stop.go"), .other = W(f, "ask.stop.stop") };
	fop_progress at;
	int answer;

	job_progress(j, &at);
	snprintf(done, sizeof done, "%d", at.items_done);
	snprintf(all, sizeof all, "%d", j->n);
	if (at.items_done) say(words, sizeof words, job_says(f, j->kind, STOP_SOME), done, all, NULL);
	else say(words, sizeof words, job_says(f, j->kind, j->n == 1 ? STOP_ONE : STOP_NONE), all, NULL, NULL);
	q.heading = job_says(f, j->kind, STOP_HEADING);
	q.words = words;
	answer = zy_ask(f->app, &q);
	if (answer == ZY_ANSWER_OTHER) job_ask_stop(j);
	else if (answer == ZY_ANSWER_SAFE) files_sound(f, ZY_SOUND_BACK);
}

/* The text as a name: no space at its ends */
static void trim(char *s)
{
	size_t n = strlen(s), lead = 0;

	while (n && s[n - 1] == ' ') s[--n] = '\0';
	while (s[lead] == ' ') lead++;
	if (lead) memmove(s, s + lead, n - lead + 1);
}

/* What the keyboard is typing for, for its check at Done */
struct typed {
	files      *f;
	modal_id    what;
	const char *dot;   /* a file's ending, which is not typed */
	const char *old;   /* the name that is renamed, or "" */
};

/* The name typed, as it would be given: no space at its ends, its ending on */
static void typed_name(const struct typed *t, const char *text, char *out, size_t room)
{
	char own[NAME_ROOM];

	snprintf(own, sizeof own, "%s", text);
	trim(own);
	snprintf(out, room, "%s%s", own, *own ? t->dot : "");
}

/* The keyboard's question at Done: NULL for a name that can be, or why it
 * cannot, which the keyboard says under its keys and stays open on. It
 * looks and answers, and changes nothing. */
static const char *typed_check(const char *text, void *with)
{
	const struct typed *t = with;
	files *f = t->f;
	char name[NAME_ROOM + 16], dir[PATH_ROOM], path[PATH_ROOM], old[PATH_ROOM];
	const char *why = NULL;
	struct stat st, was;

	typed_name(t, text, name, sizeof name);
	if (!*name) {
		why = W(f, "kb.empty");
	} else if (t->what == M_SEARCH || !strcmp(name, t->old)) {
		why = NULL;
	} else if (at_top(f)) {
		/* At a card's top the system has the say, and says it before
		 * anything is asked: a name that is ZyperOS's, one no card holds,
		 * one that is taken. A rename to the same name in other capitals
		 * is none of them. */
		const card_err err = cards_top_check(f->app, f->at.card, name, *t->old ? t->old : NULL);

		if (err != CARD_OK) why = card_words(f, err);
	} else if (!fop_name_ok(name)) {
		why = W(f, "say.name");
	} else {
		/* Taken: another entry has it. The entry's own name in other
		 * capitals is no other entry, on a card that takes the two as one. */
		files_here(f, dir, sizeof dir);
		snprintf(path, sizeof path, "%s/%s", dir, name);
		snprintf(old, sizeof old, "%s/%s", dir, t->old);
		if (!lstat(path, &st) && (!*t->old || lstat(old, &was) || st.st_dev != was.st_dev || st.st_ino != was.st_ino))
			why = W(f, "kb.taken");
	}
	snprintf(f->typed_why, sizeof f->typed_why, "%s", why ? why : "");
	return why;
}

/* The keyboard for a name or for the search's words. A name that cannot be
 * is refused by the keyboard itself, which stays open (typed_check). */
static void ask_typed(files *f)
{
	const modal_id what = f->modal;
	const entry *e = what == M_RENAME ? &f->target.e[0] : NULL;
	const char *dot = e && !e->folder ? name_dot(e->name) : "";
	const char *action = what == M_RENAME ? "more.rename" : "opts.newfolder";
	char text[NAME_ROOM], name[NAME_ROOM + 16], old[NAME_ROOM] = "", heading[96], dir[PATH_ROOM], place[64];
	struct typed with = { f, what, dot, old };
	zy_typing t = { .text = text, .room = sizeof text - strlen(dot), .start = f->typed, .suffix = *dot ? dot : NULL,
		        .check = typed_check, .with = &with };
	fop_err err = FOP_OK;
	card_err cerr = CARD_OK;

	if (e) snprintf(old, sizeof old, "%s", e->name);
	if (what == M_SEARCH) {
		short_name(place_name(f, &f->at), 18, place, sizeof place);
		say(heading, sizeof heading, W(f, "kb.search"), place, NULL, NULL);
		t.room = sizeof f->query;
	} else {
		snprintf(heading, sizeof heading, "%s", W(f, action));
		t.flags = ZY_TYPE_NAME;
	}
	t.heading = heading;
	f->modal = M_NONE;
	f->typed_why[0] = '\0';
	if (!zy_type(f->app, &t)) return;
	if (what == M_SEARCH) {
		trim(text);
		snprintf(f->query, sizeof f->query, "%s", text);
		files_search(f);
		return;
	}
	typed_name(&with, text, name, sizeof name);
	files_here(f, dir, sizeof dir);
	if (what == M_RENAME && !strcmp(name, old)) {
		/* Its own name: nothing to do */
	} else if (at_top(f)) {
		/* At a card's top the system makes it and renames it */
		cerr = what == M_RENAME ? cards_top_rename(f, f->at.card, old, name) : cards_top_make(f, f->at.card, name);
	} else {
		err = what == M_RENAME ? fop_rename(dir, old, name, files_hooks) : fop_new_folder(dir, name);
	}
	/* The name is given, or was not: the card is as it is now */
	files_done(f);
	if (err != FOP_OK || cerr != CARD_OK) {
		/* What the look at Done could not know */
		files_fail(f, action, cerr != CARD_OK ? card_words(f, cerr) : err_words(f, err, 0));
		return;
	}
	if (what == M_RENAME && strcmp(name, old)) {
		char from[PATH_ROOM], to[PATH_ROOM];

		if (snprintf(from, sizeof from, "%s/%s", dir, old) < (int)sizeof from &&
		    snprintf(to, sizeof to, "%s/%s", dir, name) < (int)sizeof to)
			say_moved(f, from, to);
	}
	to_list(f);
	files_list(f, name);
}

/* What did not work, as the system's notice: one answer, and it is read */
static void ask_notice(files *f)
{
	const zy_question q = { .heading = W(f, f->notice_action), .words = f->notice, .safe = W(f, "ok") };

	/* Cut by the system before it was answered: it was not read, and is
	 * said again as the app runs again */
	if (zy_ask(f->app, &q) == ZY_ANSWER_CUT) snprintf(f->resume, sizeof f->resume, "%s", f->notice);
}

static void modal_run(files *f)
{
	const modal_id what = f->modal;

	switch (what) {
	case M_DETAILS:
		f->modal = M_NONE;
		ask_details(f);
		break;
	case M_DELETE:
		f->modal = M_NONE;
		ask_delete(f);
		break;
	case M_CLASH:
		f->modal = M_NONE;
		ask_clash(f);
		break;
	case M_STOP:
		f->modal = M_NONE;
		ask_stop(f);
		break;
	case M_BIOS:
		f->modal = M_NONE;
		ask_bios(f);
		break;
	case M_NOTICE:
		f->modal = M_NONE;
		ask_notice(f);
		break;
	case M_RENAME:
	case M_NEWFOLDER:
	case M_SEARCH:
		ask_typed(f);
		break;
	case M_EDIT_LINE:
	case M_EDIT_FIND:
	case M_EDIT_DETAILS:
	case M_EDIT_LEAVE:
	case M_EDIT_RESTORE:
	case M_EDIT_STALE:
	case M_EDIT_LAST:
		f->modal = M_NONE;
		editor_modal(f, what);
		break;
	default:
		break;
	}
}

/* ---- The box's look at the item under the cursor ---- */

static void glance_read(files *f)
{
	glance *g = &f->glance;
	const entry *e;
	char dir[PATH_ROOM], path[PATH_ROOM];

	if (f->view != V_LIST && f->view != V_SEARCH) return;
	if (!f->list.n || f->job || files_in_zip(f)) return;
	e = &f->list.e[f->scroll.cursor];
	if (f->view == V_SEARCH) {
		const char *card = cards_path(f->app, f->at.card);

		snprintf(dir, sizeof dir, "%s%s%s", card ? card : "", *e->where ? "/" : "", e->where);
	} else {
		files_here(f, dir, sizeof dir);
	}
	snprintf(path, sizeof path, "%s/%s", dir, e->name);
	if (strcmp(path, g->path)) {
		glance_drop(f);
		snprintf(g->path, sizeof g->path, "%s", path);
		g->moved = f->moved_ms;
		g->lines = -1;
		g->inside = -1;
	}
	if (g->read || zy_time(f->app) - g->moved < GLANCE_REST_MS) return;
	g->read = true;
	if (e->folder) {
		/* What it holds, as its own list would show it */
		place in = f->at;
		entries held;

		if (f->view == V_SEARCH || in.n >= DEPTH) return;
		snprintf(in.part[in.n++], sizeof in.part[0], "%s", e->name);
		if (dir_read(f, path, &in, f->hidden, &held)) g->inside = held.n;
		entries_free(&held);
	} else if (e->what.k == K_PIC) {
		const zy_screen *s = zy_screen_of(f->app);

		zy_image_probe(f->app, path, &g->pw, &g->ph);
		/* As large as the box draws it, and no larger */
		g->image = zy_image_open_file(f->app, path, zy_px(f->app, s->units_w >= 1300 ? 520 : 448));
	} else if (e->what.k == K_TEXT) {
		long long size = 0;
		size_t n, at = 0;
		unsigned char *raw = file_bytes(path, GLANCE_MOST, &n, &size);
		char *text = raw ? text_clean(raw, n) : NULL;
		int line = 0;

		free(raw);
		if (!text) return;
		/* Its lines are counted where all of it was read */
		if (size <= GLANCE_MOST) {
			g->lines = *text ? 1 : 0;
			for (const char *c = text; *c; c++) g->lines += *c == '\n' && c[1];
		}
		while (text[at] && line < 7) {
			const size_t len = strcspn(text + at, "\n");

			snprintf(g->text[line++], sizeof g->text[0], "%.*s", (int)len, text + at);
			at += len + (text[at + len] == '\n');
		}
		free(text);
	} else if (e->what.k == K_ZIP) {
		zip *z = zip_open(path);
		int top = 0;

		if (!z) return;
		zip_sum(z, "", NULL, NULL, &top);
		g->inside = top;
		zip_close(z);
	}
}

/* ---- The cards ---- */

void files_off_card(files *f)
{
	f->panel = P_NONE;
	info_close(f);
	text_close(f);
	editor_close(f);
	pic_close(f);
	zip_close(f->zip);
	f->zip = NULL;
	memset(&f->at, 0, sizeof f->at);
	f->at.zip = -1;
	f->view = V_LIST;
	f->nback = 0;
	f->scroll.cursor = f->scroll.top = 0;
	files_list(f, NULL);
}

/* The second card went in or came out. Out, with the app on it or on the
 * cards page: the first card's top, and a line that says why. But the
 * editor's changed lines stay, under a notice that says so: a save of them
 * waits for the card. */
static void cards_now(files *f)
{
	const bool second = cards_path(f->app, CARD_SECOND) != NULL;

	if (second) {
		/* The list under the lines is the card's of now */
		if (f->view == V_EDIT && f->at.card == CARD_SECOND) files_list(f, f->ed.e.name);
		files_pop(f, W(f, "say.card.in"));
		return;
	}
	if (f->carrying && f->carry.from.card == CARD_SECOND) carry_drop(f);
	if (editor_holds(f)) {
		f->panel = P_NONE;
		files_fail(f, "more.edit", W(f, "say.edit.cardout"));
		return;
	}
	if (f->at.card == CARD_SECOND || f->view == V_PLACES || (f->view == V_SEARCH && f->query_from.card == CARD_SECOND)) files_off_card(f);
	files_pop(f, W(f, "say.card.out"));
}

/* ---- The app ---- */

files *files_open(void)
{
	const zy_config config = { .api = 2, .title = "Files" };
	files *f = calloc(1, sizeof *f);

	if (!f) return NULL;
	if (!(f->app = zy_open(&config))) {
		free(f);
		return NULL;
	}
	f->page = zy_font_open(f->app, NULL, ZY_TYPE_META, ZY_FONT_REGULAR);
	cards_open(f->app);
	settings_load(f);
	f->at.zip = -1;
	f->scroll.rows = ROWS;
	/* With two cards it opens on them; with one, on it */
	f->view = files_cards(f) > 1 ? V_PLACES : V_LIST;
	files_list(f, NULL);
	return f;
}

void files_close(files *f)
{
	if (!f) return;
	if (f->job) {
		job_ask_stop(f->job);
		job_free(f->job);
	}
	info_close(f);
	text_close(f);
	editor_close(f);
	pic_close(f);
	glance_drop(f);
	entries_free(&f->list);
	picked_free(&f->target);
	picked_free(&f->carry);
	zip_close(f->zip);
	art_close(f);
	zy_font_close(f->page);
	zy_close(f->app);
	free(f);
}

/* The system is about to stop the app, or tells it to leave: a job that
 * runs is stopped between two pieces and waited for, so the card is left
 * with whole files only, unsaved lines are kept, and the choices are saved */
static void settle(files *f)
{
	/* The lines first: a pause gives about 100 ms */
	editor_keep(f, true);
	if (f->job && f->job->started) {
		job_ask_stop(f->job);
		job_end(f);
	} else if (f->job) {
		job_drop(f);
	}
	files_save(f);
}

zy_card_result files_card_wait(files *f, unsigned id, bool *cut)
{
	zy_event ev;

	*cut = false;
	f->asking = zy_time(f->app);
	if (!f->asking) f->asking = 1;
	f->asking_id = id;
	for (;;) {
		while (zy_poll(f->app, &ev)) {
			switch ((int)ev.type) {   /* an int until zyper.h's own list has ZY_EV_SEND_DONE */
			case ZY_EV_CARD_DONE:
				if (ev.id != id) break;
				f->asking = 0;
				return ev.result;
			case ZY_EV_QUIT:
				/* The system does what it was asked, or does not: the
				 * app leaves now, and learns of neither */
				f->leave = true;
				f->asking = 0;
				*cut = true;
				return ZY_CARD_FAILED;
			case ZY_EV_PAUSE:
				files_save(f);
				break;
			case ZY_EV_CARD:
				f->cards_event = true;
				break;
#ifdef FILES_SEND
			case ZY_EV_SEND_DONE:
				/* It comes once, so it is taken here too; a notice of it
				 * is asked in a frame after this wait */
				send_event(f, &ev);
				break;
#endif
			case ZY_EV_CARD_PROGRESS:
				/* A BIOS file's copy is further on: the ring asks how
				 * far as it is drawn */
				break;
			case ZY_EV_UP:
				/* A button held from before comes up for the app; a
				 * press made meanwhile is nobody's */
				keys_event(f, &ev);
				break;
			default:
				break;
			}
		}
		pages_draw(f);
		zy_present(f->app);
	}
}

bool files_frame(files *f)
{
	zy_event ev;

	/* A press that opens a question ends the reading: the next presses
	 * are the question's */
	while (f->modal == M_NONE && zy_poll(f->app, &ev)) {
		switch ((int)ev.type) {   /* an int until zyper.h's own list has ZY_EV_SEND_DONE */
		case ZY_EV_PAUSE:
			settle(f);
			break;
		case ZY_EV_RESUME:
			/* What a stopped job said is said again, now that someone looks */
			if (f->resume[0]) files_pop(f, f->resume);
			f->resume[0] = '\0';
			break;
		case ZY_EV_QUIT:
			/* Leaving: what the system would be asked for now is not asked */
			f->leave = true;
			settle(f);
			break;
		case ZY_EV_CARD:
			f->cards_event = true;
			break;
#ifdef FILES_SEND
		case ZY_EV_SEND_DONE:
			send_event(f, &ev);
			break;
#endif
		case ZY_EV_DOWN:
		case ZY_EV_UP:
			f->resume[0] = '\0';
			keys_event(f, &ev);
			break;
		default:
			break;
		}
		if (f->leave) return false;
	}
	keys_tick(f);
	if (f->job && f->job->started && atomic_load(&f->job->over)) job_end(f);
	/* The second card went in or came out: once no job runs, which ends
	 * by itself on a card that is gone, as the engine ends it */
	if (f->cards_event && !f->job && f->modal == M_NONE) {
		f->cards_event = false;
		if (cards_changed(f->app)) cards_now(f);
	}
	if (f->modal == M_NONE) editor_keep(f, false);
	if (f->info.counting && atomic_load(&f->info.over)) {
		pthread_join(f->info.thread, NULL);
		f->info.counting = false;
		f->info.counted = true;
		/* The Details page has a folder's size and count now: what a
		 * script's picture of it waits for */
		zy_mark(f->app, "counted");
	}
	carry_check(f);
	glance_read(f);
	pages_draw(f);
	if (f->modal != M_NONE) modal_run(f);
	zy_present(f->app);
	return !f->leave;
}
