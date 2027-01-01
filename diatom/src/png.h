/* A picture as a PNG, 8-bit RGB: a screenshot's, and a clip's, which has
 * chunks of its own in it (clipfile.h). */
#ifndef DIATOM_PNG_H
#define DIATOM_PNG_H

#include <stddef.h>
#include <stdint.h>

/* A chunk beside the picture's: `early` right after its header, or last */
typedef struct { const char *type; const uint8_t *p; uint32_t n; int early; } png_more;

/* `px` RGB565 (bpp 2) or XRGB8888, w * bpp a row; malloc'd, NULL without memory */
uint8_t *png_encode(const uint8_t *px, int w, int h, int bpp, const png_more *more, int nmore, size_t *len);

#endif
