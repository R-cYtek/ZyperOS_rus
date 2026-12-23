#ifndef ZYPEROS_WIPE_H
#define ZYPEROS_WIPE_H

#include <string.h>

/* memset through a volatile pointer, which the compiler cannot see through,
 * so a wipe of a buffer nothing reads again (a password, a PIN) is not
 * dropped as a dead store. */
static inline void wipe(void *p, size_t n)
{
	static void *(*const volatile set)(void *, int, size_t) = memset;

	set(p, 0, n);
}

#endif
