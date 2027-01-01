/* SPDX-License-Identifier: MIT */
/* Exercise the actual WSI pixel copier with padded and partial tiles. */
#include <assert.h>
#include <stdlib.h>
#include "rotate.h"

static void check(unsigned w, unsigned h, unsigned padding, int angle)
{
   unsigned s = w + padding, d = h + padding;
   uint32_t *src = calloc(h * s, sizeof(*src));
   uint32_t *dst = calloc(w * d, sizeof(*dst));

   assert(src && dst);
   for (unsigned y = 0; y < h; ++y)
      for (unsigned x = 0; x < w; ++x)
         src[y * s + x] = y * w + x + 1;
   zy_panel_copy(dst, 4 * d, src, 4 * s, w, h, angle);
   for (unsigned y = 0; y < w; ++y) {
      for (unsigned x = 0; x < h; ++x) {
         unsigned from = angle == 270 ? x * w + w - 1 - y : (h - 1 - x) * w + y;
         assert(dst[y * d + x] == from + 1);
      }
      for (unsigned x = h; x < d; ++x)
         assert(dst[y * d + x] == 0);
   }
   free(src);
   free(dst);
}

int main(void)
{
   for (int angle = 90; angle <= 270; angle += 180) {
      check(640, 480, 0, angle);
      check(640, 480, 32, angle);
      check(17, 13, 5, angle);
      check(1, 1, 2, angle);
      check(19, 1, 7, angle);
      check(61, 31, 1, angle);
   }
   assert(zy_rotation_for_size(480, 640, "270") == 270);
   assert(zy_rotation_for_size(480, 640, "90") == 90);
   assert(!zy_rotation_for_size(640, 480, "270"));
   assert(!zy_rotation_for_size(640, 640, "270"));
   assert(!zy_rotation_for_size(480, 640, "0"));
   assert(!zy_rotation_for_size(480, 640, NULL));
   assert(!zy_rotation_for_size(480, 640, "270degrees"));
   return 0;
}
