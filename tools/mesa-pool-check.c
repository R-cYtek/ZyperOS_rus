// SPDX-License-Identifier: GPL-3.0-only
// Panfrost's pools over made-up buffers: tools/mesa-pool-check.py builds this
// with Mesa's pan_mempool.c (MEMPOOL) and says what it shows. A buffer is a
// range of addresses that nothing reads or writes.
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define PAN_TRACE_FUNC(x)
#define PAN_BO_INVISIBLE 2
#define PAN_BO_ACCESS_RW 3
#define unlikely(x) (x)
#define MAX2(a, b) ((a) > (b) ? (a) : (b))
#define ALIGN_POT(x, a) (((x) + (a) - 1) & ~((size_t)(a) - 1))
#define ROUND_DOWN_TO(x, a) ((x) & ~((uint64_t)(a) - 1))
#define util_next_power_of_two(x) (x) // each alignment asked for here is one
#define util_is_power_of_two_nonzero(x) (!((x) & ((x) - 1)))
#define os_get_page_size(p) (*(p) = 4096, true)
#define mesa_loge(...) ((void)0)
#define PAN_POOL_ALLOCATOR(type, function)
typedef pthread_mutex_t simple_mtx_t;
#define simple_mtx_init(m, type) pthread_mutex_init(m, NULL)
#define simple_mtx_destroy pthread_mutex_destroy
#define simple_mtx_lock pthread_mutex_lock
#define simple_mtx_unlock pthread_mutex_unlock
#ifdef PAN_DBG_OVERFLOW // it fills each buffer with 0xbb and closes its last page
static void *fill(void *p, int c, size_t n) { return c == 0xbb ? p : memset(p, c, n); }
#undef memset
#define memset fill
#define mprotect(p, n, prot) 0
#endif

struct pan_ptr {
	char *cpu;
	uint64_t gpu;
};
struct panfrost_device {
	unsigned fault_injection_rate, debug;
};
struct panfrost_bo {
	struct pan_ptr ptr;
	size_t size;
	struct panfrost_device *dev;
	uint32_t gpu_access;
};
struct util_dynarray {
	struct panfrost_bo *bo[1024];
	unsigned n;
};
struct pan_pool {
	size_t slab_size;
};
struct panfrost_pool {
	struct pan_pool base;
	struct panfrost_device *dev;
	unsigned create_flags;
	const char *label;
	struct util_dynarray bos;
	struct panfrost_bo *transient_bo;
	unsigned transient_offset;
	bool owned;
	bool shared;
	simple_mtx_t lock;
};

static struct panfrost_bo bos[60000];
static unsigned nbos;
static size_t total;
static bool dry; // no memory for a new buffer now

static struct panfrost_bo *panfrost_bo_create(struct panfrost_device *dev, size_t size, uint32_t flags, const char *label)
{
	static uint64_t at = 1 << 25;
	if (dry) return NULL;
	if (nbos == sizeof bos / sizeof *bos) abort();
	struct panfrost_bo *bo = &bos[nbos++];
	*bo = (struct panfrost_bo){.ptr = {(char *)(uintptr_t)at, at}, .size = size, .dev = dev};
	at += ALIGN_POT(size, 4096) + (1 << 21); // far from the next one
	total += size;
	return bo;
}
static void panfrost_bo_unreference(struct panfrost_bo *bo) {}
static size_t panfrost_bo_size(struct panfrost_bo *bo) { return bo->size; }
static uint32_t panfrost_bo_handle(struct panfrost_bo *bo) { return (uint32_t)(bo - bos) + 1; }
static void pan_pool_init(struct pan_pool *pool, size_t slab_size) { pool->slab_size = slab_size; }
static unsigned panfrost_pool_num_bos(struct panfrost_pool *pool)
{
	assert(pool->owned);
	return pool->bos.n;
}
#define util_dynarray_init(a, ctx) ((a)->n = 0)
#define util_dynarray_append(a, b) ((a)->n < 1024 ? (void)((a)->bo[(a)->n++] = (b)) : abort())
#define util_dynarray_foreach(a, type, e) for (type *e = (a)->bo; e < (a)->bo + (a)->n; e++)
#define util_dynarray_fini(a)

#include MEMPOOL

static struct panfrost_device dev;
static struct panfrost_pool pool;
static struct {
	uint64_t at, size;
} got[30000];
static unsigned ngot, bad;

static void start(size_t slab, bool prealloc, bool owned)
{
	dry = false;
	if (panfrost_pool_init(&pool, NULL, &dev, 0, slab, "check", prealloc, owned)) abort();
}

static void ask(size_t size, unsigned align)
{
	struct pan_ptr p = panfrost_pool_alloc_aligned(&pool, size, align);
	if (!p.gpu) {
		if (!dry && ++bad < 9) printf("  FAIL no place for %zu bytes, and there was memory\n", size);
		return;
	}
	bool in = false;
	for (unsigned i = nbos; i-- && !in;) in = p.gpu >= bos[i].ptr.gpu && p.gpu + size <= bos[i].ptr.gpu + bos[i].size;
	if (!in && ++bad < 9) printf("  FAIL %zu bytes lie behind the end of their buffer\n", size);
	if ((p.gpu & (align - 1)) && ++bad < 9) printf("  FAIL %zu bytes are not aligned to %u\n", size, align);
	got[ngot].at = p.gpu;
	got[ngot++].size = size;
}

static int by_place(const void *a, const void *b)
{
	const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
	return (x > y) - (x < y);
}

// a pool of the screen: two contexts in two threads, and the submits of a third
enum { SHARED = 4000 };
static struct pan_ptr shared_got[2][SHARED];
static void *context(void *mine)
{
	struct pan_ptr *p = mine;
	for (int i = 0; i < SHARED; i++) p[i] = panfrost_pool_alloc_aligned(&pool, 64 * (1 + i % 9), 64);
	return NULL;
}
static void share(void)
{
	pthread_t thread[2];
	uint32_t handles[1024];
	start(4096, false, true);
	panfrost_pool_share(&pool);
	for (int t = 0; t < 2; t++)
		if (pthread_create(&thread[t], NULL, context, shared_got[t])) abort();
	for (int i = 0; i < 2000; i++) {
		const unsigned num = panfrost_pool_num_shared_bos(&pool);
		panfrost_pool_get_shared_bo_handles(&pool, handles, num);
		for (unsigned k = 0; k < num; k++)
			if ((!handles[k] || (k && handles[k] <= handles[k - 1])) && ++bad < 9) printf("  FAIL a submit names a wrong buffer\n");
	}
	for (int t = 0; t < 2; t++) pthread_join(thread[t], NULL);
	const unsigned num = panfrost_pool_num_shared_bos(&pool);
	panfrost_pool_get_shared_bo_handles(&pool, handles, num);
	ngot = 0;
	for (int t = 0; t < 2; t++)
		for (int i = 0; i < SHARED; i++) {
			got[ngot].at = shared_got[t][i].gpu;
			got[ngot].size = 64 * (1 + i % 9);
			bool named = false;
			for (unsigned k = 0; k < num && !named; k++) {
				const struct panfrost_bo *bo = &bos[handles[k] - 1];
				named = bo->gpu_access && got[ngot].at >= bo->ptr.gpu && got[ngot].at + got[ngot].size <= bo->ptr.gpu + bo->size;
			}
			if (!named && ++bad < 9) printf("  FAIL a place that no submit names\n");
			ngot++;
		}
	qsort(got, ngot, sizeof *got, by_place);
	for (unsigned i = 1; i < ngot; i++)
		if (got[i - 1].at + got[i - 1].size > got[i].at && ++bad < 9) printf("  FAIL two contexts share a place\n");
	panfrost_pool_cleanup(&pool);
}

int main(void)
{
	srandom(1);
#ifdef PAN_DBG_OVERFLOW
	unsigned none = 0;
	dev.debug = PAN_DBG_OVERFLOW;
	start(4096, true, false);
	for (int i = 0; i < 600; i++) {
		ask(1 + random() % 9000, 64);
		none += !pool.transient_bo;
	}
	if (none) printf("  FAIL %u of 600 requests left no buffer to name\n", none);
	printf("mesa-pool: debug mode for overflows: %s\n", bad || none ? "FAILED" : "each request has its buffer");
	return bad || none;
#endif
	// the fault itself: a larger buffer can not be made, then a small request
	start(65536, true, true);
	ask(60000, 64);
	dry = true;
	ask(300000, 64);
	dry = false;
	ask(20000, 64);

	for (int round = 0; round < 40; round++) {
		start(round % 4 == 3 ? 4096 : 65536, round & 1, round % 8 != 7);
		for (int i = 0; i < 300; i++) {
			dry = !(random() % 10);
			ask(random() % 20 ? 1 + random() % 6000 : 1 + random() % 1500000, 1u << (random() % 13));
		}
	}
	qsort(got, ngot, sizeof *got, by_place);
	for (unsigned i = 1; i < ngot; i++)
		if (got[i - 1].at + got[i - 1].size > got[i].at && ++bad < 9) printf("  FAIL two requests share a place\n");

	// what the draws of a frame take: at most 1.2 times their own bytes, and the 1 MB buffer in use
	static const size_t draw[][2] = {{40000, 0}, {100000, 0}, {300000, 0}, {524288, 0}, {576000, 144000}, {700000, 400000}, {1049600, 131200}, {1088000, 272000}};
	for (unsigned d = 0; d < sizeof draw / sizeof *draw; d++) {
		start(65536, true, true);
		total = 0;
		for (int i = 0; i < 100; i++) {
			panfrost_pool_alloc_aligned(&pool, draw[d][0], 64);
			if (draw[d][1]) panfrost_pool_alloc_aligned(&pool, draw[d][1], 64);
		}
		const size_t bytes = 100 * (draw[d][0] + draw[d][1]), most = bytes + bytes / 5 + (1 << 20);
		if (total > most && ++bad < 99) printf("  FAIL 100 draws of %zu + %zu bytes take %zu KB\n", draw[d][0], draw[d][1], total >> 10);
		if (draw[d][0] < 200000 && pool.bos.n > 20 && ++bad < 99) printf("  FAIL 100 draws of %zu bytes take %u buffers\n", draw[d][0], pool.bos.n);
	}
	const unsigned asked = ngot;
	unsigned rounds = 0; // one round alone shows a missing lock only half of the time
	for (; rounds < 40 && nbos < 50000; rounds++) share();
	printf("mesa-pool: %u requests, and %u times %u of two contexts at once, %s\n", asked, rounds, ngot, bad ? "FAILED" : "each in its own buffer");
	return bad != 0;
}
