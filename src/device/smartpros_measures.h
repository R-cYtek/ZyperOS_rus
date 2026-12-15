/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPROS_MEASURES_H
#define ZYPEROS_SMARTPROS_MEASURES_H

/* The TrimUI Smart Pro S's own measures, in millimetres from the body's
 * middle (x right), as smartpro_measures.h's: the body and every other key
 * are the Smart Pro's, read from there. The one place its drawing
 * (smartpros_model.c) reads the two keys the S changes on the top edge.
 *
 * Views: TrimUI's six-view product image of the yellow Smart Pro S, 5.54 of
 * its pixels a millimetre, and its key test picture in its firmware 1.0.1
 * (the Smart Pro's drawing with HOME added, 4.24 of its pixels a
 * millimetre). */

/* POWER, reworked: 9.0 long on the six-view, its middle 35.7 left of the
 * body's (the Smart Pro's six-view shows its own 10.6 long) */
#define SMARTPROS_POWER_X  -35.7f
#define SMARTPROS_POWER_R    4.5f
/* HOME, round, between POWER and the USB-C port: both pictures put its
 * middle 20.8 left of the body's; the six-view shows it 4.1 across */
#define SMARTPROS_HOME_X   -20.8f
#define SMARTPROS_HOME_R     2.05f

#endif
