/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ROWMOTION_H
#define ZYPEROS_ROWMOTION_H
#include <stdbool.h>
#include <stdint.h>
/* The seats a row has: `half` either side of the middle one, which its
 * owner takes from the canvas's width (canvas_row_half): ROW_HALF on a 4:3
 * canvas, more on a wider one, ROW_HALF_MAX at the most, inside the covers
 * a shelf keeps decoded (TEX_KEEP_NEAR). ROW_SLOTS holds a full row and nine
 * items still leaving it, as quick steps leave several fading at once. */
#define ROW_HALF 3
#define ROW_HALF_MAX 7
#define ROW_WINDOW (2 * ROW_HALF_MAX + 1)
#define ROW_SLOTS (ROW_WINDOW + 9)
typedef struct { int item; float offset,alpha; } row_slot;
typedef struct { int item; float from,to,alpha,to_alpha; bool wrap; } row_track;
typedef struct { row_track tracks[ROW_SLOTS]; int n,count,cursor,half; uint32_t moved; bool initialized; } row_motion;
void row_reset(row_motion *r,int cursor,int count,int half,uint32_t now);
/* How far out an item goes as it leaves the row, in seats */
float row_edge(const row_motion *r);
void row_select(row_motion *r,int cursor,int count,uint32_t now);
int row_sample(const row_motion *r,uint32_t now,row_slot out[ROW_SLOTS]);
bool row_moving(const row_motion *r,uint32_t now);
#endif
