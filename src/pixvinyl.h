/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PIXVINYL_H
#define ZYPEROS_PIXVINYL_H

/* MP4's Vinyl in pixel art (DESIGN.md 11.64, 2026-12-22: every look in the
 * Cassette's hand): src/vinyl.h's turntable, its millimetres and its
 * tonearm's geometry, drawn on the Cassette's grid of cells (src/pixtape.h)
 * by its rules: one dark outline cell round each part, a lighter tone along
 * its top and left and a darker one along its foot and right, flat tones,
 * an ordered dither where the smooth drawing has light, no soft edge.
 *
 * A cell is PV_CELL units, the design's grid, and a unit of vinyl.h's
 * drawing is a unit here, so the record is 53 cells across on its platter
 * of 56.
 *
 * The platter, grooves, track gaps, tonearm base and spindle stay on the
 * grid. The cover or print turns under a circular opening in the record.
 * Both reflections and the scuffs follow the same angle, picked from the
 * grooves one whole cell at a time. The arm turns about its own pivot.
 * Each stage texel fills a cell on screen with nearest sampling. */

#include <SDL.h>
#include <stdbool.h>

#include "design.h"

#define PV_CELL  DS_GRID
/* The stage, in cells, and the record's middle in it: the platter with a
 * cell round it, and the room the tonearm's base and its counterweight
 * take up and right of it */
#define PV_W     66
#define PV_H     62
#define PV_CX    29
#define PV_CY    33

/* On each ring, a cell keeps its angle and the half-width of light
 * visible at its radius and dither threshold, both in degrees. Each
 * mark has two tones, one in shadow and one in either reflection. */
typedef struct {
	short i, j;
	int next;
	float a, half;
	SDL_Color lit, light[2], dark[2];
} pv_cell;

#define PV_RINGS 27              /* the record's rings of cells, from its middle */

typedef struct {
	SDL_Texture *still, *top, *arm, *stage;
	SDL_Texture *print;              /* the label with no cover */
	pv_cell *groove;                 /* the rings' cells, each ring's from ring[k] on */
	int ring[PV_RINGS], count;
	ds_rgb raised, edge, ground;     /* what it was drawn for */
	bool dark;
	unsigned vinyl;
	int tracks;
	bool made;
} pv_tex;

/* The textures for the theme and the record (`vinyl` its color, `tracks`
 * the album's songs), made again only when one of them changes */
bool pv_ready(SDL_Renderer *r, pv_tex *t, const ds_theme *th, bool dark, unsigned vinyl, int tracks);
void pv_free(pv_tex *t);

/* One frame, the record's middle at (cx, cy) units, which are on the grid:
 * `cover` the label (NULL: its own print), turned `ang` degrees
 * clockwise; the tonearm at `arm_deg` (src/vinyl.h's vin_arm_angle) */
void pv_draw(SDL_Renderer *r, pv_tex *t, int cx, int cy, SDL_Texture *cover, float ang, float arm_deg);

/* The still cells, for a check: PV_W x PV_H RGBA bytes */
bool pv_cells(const ds_theme *th, bool dark, unsigned vinyl, int tracks, unsigned char *out);

#endif
