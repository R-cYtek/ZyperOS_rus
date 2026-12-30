/* SPDX-License-Identifier: MIT */
/* Mesa excerpt: Copyright © 2023 Collabora, Ltd. */
/* Exercise the range calculation from Mesa 26.2.6, pan_kmod_queue_bo_map_sync.
 * check-portlibs applies the armhf build's patch to this excerpt first. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define ALIGN_POT(x, pot_align) (((x) + (pot_align) - 1) & ~((pot_align) - 1))
static size_t granularity;
static size_t util_cache_granularity(void) { return granularity; }

struct pan_kmod_deferred_bo_sync {
    void *bo;
    uint64_t start, size;
};

/* The patch context includes the limit check for the queue. */
#define MAX_PENDING_SYNC_OPS 4096
static void pan_kmod_flush_bo_map_syncs_locked(void *dev)
{
    (void)dev;
    abort();  /* This test always starts from an empty queue. */
}

static struct pan_kmod_deferred_bo_sync queued(unsigned pending, uint64_t bo_offset, uint64_t range)
{
   void *bo = NULL, *dev = NULL;
   if (pending >=
       MAX_PENDING_SYNC_OPS)
      pan_kmod_flush_bo_map_syncs_locked(dev);

   uint64_t start = bo_offset & ~((uint64_t)util_cache_granularity() - 1);
   uint64_t end = ALIGN_POT(bo_offset + range, util_cache_granularity());

   struct pan_kmod_deferred_bo_sync new_sync = {
      .bo = bo,
      .start = start,
      .size = end - start,
   };
   return new_sync;
}

int main(void)
{
    static const struct {
        size_t line;
        uint64_t offset, size, want_offset, want_size;
    } cases[] = {
        {0, 0, 65536, 0, 65536}, {0, 0, 16384, 0, 16384},
        {0, 128, 64, 128, 64}, {0, 17, 131, 17, 131}, {0, 65535, 1, 65535, 1},
        {64, 0, 65536, 0, 65536}, {64, 128, 64, 128, 64},
        {64, 17, 131, 0, 192}, {64, 65535, 1, 65472, 64}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        granularity = cases[i].line;
        struct pan_kmod_deferred_bo_sync op = queued(0, cases[i].offset, cases[i].size);
        if (op.start != cases[i].want_offset || op.size != cases[i].want_size) {
            fprintf(stderr, "PanVK cache sync range lost or misaligned in case %zu (granularity %zu)\n", i, granularity);
            return 1;
        }
    }
    puts("lib32: PanVK keeps cache sync byte ranges without a cache granularity and aligns known cache lines");
    return 0;
}
