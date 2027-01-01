/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTVK_H
#define ZYPEROS_PORTVK_H
/* Which ports can start with Vulkan through the system's second Mesa
 * (plastron's package/mesa3d-vulkan), read from the port's own files. The
 * Graphics row (src/portgfx.h) offers the choice to these and to FNA games.
 *
 * That Mesa has Vulkan 1.3 for a port that draws with Vulkan by itself, and
 * Zink, OpenGL on top of Vulkan, for one that draws with OpenGL. It is for
 * 64-bit programs alone, and Zink has OpenGL ES 2.0 and OpenGL 2.1: ES 3 asks
 * for transform feedback, which the GPU's Vulkan driver does not have. So no
 * choice where the files already say that a start could not draw:
 *
 *   a 32-bit program (the script's PORT_32BIT, or the program it starts);
 *   a program that asks the system's OpenGL ES library for a function of
 *   ES 3 by its name;
 *   a script that starts a window system of its own (Weston), whose first
 *   picture would be taken for the port's;
 *   one that asks for RetroArch, which ZyperOS does not have;
 *   one longer than any port's (32 KB), which is not read.
 *
 * What no file says is seen at the start: a port that shows no picture with
 * Vulkan starts again with OpenGL (src/portgfx.h).
 *
 * The program is the one the script gives gptokeyb's name for, or the ones it
 * names at all. A few KB of each are read, and the names of what it takes from
 * libraries. A port with none of its own runs in one of PortMaster's runtimes,
 * which are 64-bit.
 *
 * No SDL: tools/portvk-check.c links it, with src/portinfo.c and
 * src/card2io.c. */
#include <stdbool.h>

typedef enum {
	PORTVK_NONE,   /* no choice */
	PORTVK_GL,     /* draws with OpenGL: Zink */
	PORTVK_OWN     /* has Vulkan of its own */
} portvk_kind;

/* This system has the second Mesa ($ZYPEROS_VULKAN, a check's, else
 * /usr/lib/zyperos/vulkan); `gl`: with Zink in it, too */
bool portvk_system(bool gl);
/* What the port `script` at the top of `dir` (Roms/Ports) is */
portvk_kind portvk_port(const char *dir, const char *script);
#endif
