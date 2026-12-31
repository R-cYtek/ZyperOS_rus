/* SPDX-License-Identifier: MIT */
/* Only the Linux shared library needs these old imports. The public
 * functions have the same signatures and structure layout as in rc.2.
 * The version script keeps the wrapper names private. */
#ifdef __ELF__
#include <zyper/zyper.h>

ZY_PUBLIC int compat_sheet_draw(zy_app *app, const zy_sheet *sheet)
{
	return zy_sheet_draw(app, sheet);
}

ZY_PUBLIC bool compat_sheet_row_box(zy_app *app, const zy_sheet *sheet, int row,
                                    int *x, int *y, int *w, int *h)
{
	return zy_sheet_row_box(app, sheet, row, x, y, w, h);
}

__asm__(".symver compat_sheet_draw,zy_sheet_draw@ZYPER_1");
__asm__(".symver compat_sheet_row_box,zy_sheet_row_box@ZYPER_1");
#endif
