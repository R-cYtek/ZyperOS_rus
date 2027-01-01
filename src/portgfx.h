/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTGFX_H
#define ZYPEROS_PORTGFX_H
/* Graphics on every port's details page: Default or a choice of OpenGL and Vulkan.
 *
 * Two kinds of port have the choice.
 *
 * An FNA game draws through FNA3D, which has an
 * OpenGL renderer and a Vulkan one, and a port brings its own
 * libFNA3D.so.0, whose Vulkan renderer does not start on Mali-G31. A system
 * with ZyperOS's build of it (plastron's package/fna3d, in /usr/lib/fna3d)
 * can start such a port with Vulkan: where the port's own library is goes
 * to launch.sh with the port's request, and launch.sh covers that file
 * with ZyperOS's for as long as the port runs, in the port's own mounts
 * (tools/portroot.c), and tells it to draw with Vulkan. The port's files
 * and its script stay as they are: a port's script sets its own library
 * path and often its own FNA3D_FORCE_DRIVER just before the game, and
 * calls nothing of the system's after that.
 *
 * Any other port that src/portvk.h finds able to: the system's second Mesa
 * (plastron's package/mesa3d-vulkan) has Vulkan 1.3 for a port that draws
 * with Vulkan itself, and OpenGL on top of Vulkan for one that draws with
 * OpenGL. The request says PORTGFX_VULKAN in the library's place, and
 * launch.sh names that Mesa to the port in variables. A port that starts
 * with OpenGL is given none of them, so it meets the system as it was.
 *
 * Without a choice, the row says Default: the launcher leaves the port's
 * renderer alone. It cannot infer a renderer from a missing or incompatible
 * library.
 *
 * Vulkan is the start of a port only on a handheld where it was measured
 * faster with it, same scene, picture checked (the profile's vulkan_ports,
 * src/device/profile.h: Celeste is faster with Vulkan on the Pixel 2 and
 * with OpenGL on the R36S, which has the same GPU); every other port
 * starts with OpenGL, as its script set it, until the player picks Vulkan
 * here. Vulkan takes more memory (Celeste about 100 MB, TMNT: Shredder's
 * Revenge about 170 MB) and is not faster everywhere.
 *
 * Kept per port and per handheld (graphics.<TAG>.<file> in zyperos.db, as a
 * game's own core is): the card can go to a handheld with another GPU. Only
 * a pick that is not the port's start is kept.
 *
 * No SDL: tools/portgfx-check.c links it, with src/portinfo.c and
 * src/card2io.c. */
#include <stdbool.h>
#include <stddef.h>

#define PORTGFX_OPENGL "opengl"
#define PORTGFX_VULKAN "vulkan"

/* A start with Vulkan that draws nothing: the port's next start is with
 * OpenGL. The launcher leaves the port's key in PORTGFX_NOTE as it hands a
 * Vulkan start to launch.sh. ZyperOS's FNA3D makes the file launch.sh names
 * for it (FNA3D_SYSTEM_DRIVER_SHOWN) when its first frame is on the
 * display, as the second Mesa does with its own (ZYPEROS_VULKAN_SHOWN), and where its Vulkan cannot start at all it draws that start
 * with the game's own driver and writes "own" into the file, as launch.sh
 * does where it cannot cover the port's library, and where the port drew
 * with something other than the second Mesa (splash's note, SPLASH_DREW). A port that ended with no
 * such file, or with a word in it, had no frame from Vulkan: launch.sh
 * moves the note to PORTGFX_FAILED, and the launcher's --port-played, which
 * launch.sh runs after every port, keeps "opengl" for that key. The row
 * then says OpenGL, and the player can turn it back. Where the port ended
 * by itself and left no file at all, launch.sh also starts it once
 * more at once, with OpenGL, so the press of A that started it still ends
 * in the game. --port-played leaves the key in PORTGFX_SAID for the
 * launcher that comes next, which says it on the shelf, in Zyper's slab,
 * with the port's name: "Starts with OpenGL now". All in /tmp (plat_flag). */
#define PORTGFX_NOTE   "/tmp/zyperos_port_vulkan"
#define PORTGFX_FAILED "/tmp/zyperos_port_vulkan_failed"
#define PORTGFX_SAID   "/tmp/zyperos_port_opengl_now"

/* This system has ZyperOS's FNA3D ($ZYPEROS_FNA3D, a check's, else
 * /usr/lib/fna3d) */
bool portgfx_system(void);
/* The port `script` at the top of `dir` (Roms/Ports) brings an FNA3D: a
 * libFNA3D.so.0 in one of its folders (src/portinfo.h), or one folder down
 * ("celeste/libs"); its path into `lib`, which may be NULL */
bool portgfx_fna(const char *dir, const char *script, char *lib, size_t n);
/* ZyperOS's FNA3D can stand in for the port's own, `lib` (portgfx_fna's):
 * every FNA3D_ function the port's library has, ZyperOS's has too. A port's
 * FNA.dll calls only what its own library has, so none of its calls is
 * missing; PortMaster's FNA ports bring seven different builds of FNA3D
 * (2026-12, by hash), and one newer than ZyperOS's 22.03 may have a function
 * it lacks, which would stop the game at its start. Both files' dynamic
 * symbols are read (ELF, 64-bit, little-endian); a file that is not one, or
 * has no such function, does not fit. */
bool portgfx_fits(const char *lib);
/* Whether `script` is one of `faster`: the ports measured faster with Vulkan
 * on this handheld (its profile's vulkan_ports), "|" between, NULL for none */
bool portgfx_measured(const char *faster, const char *script);
/* What the port starts with: the kept word if it is one of the two, else
 * Vulkan for a measured port and OpenGL for every other. What was measured is
 * an FNA game with ZyperOS's FNA3D: `fna` false, for a port of the same name
 * that is none, asks nothing of the list */
const char *portgfx_word(const char *kept, const char *faster, const char *script, bool fna);
/* The one Left, Right and A step to */
const char *portgfx_other(const char *word);
/* As the row says it: the two names, the same in every language */
const char *portgfx_name(const char *word);
void portgfx_key(const char *tag, const char *file, char *out, size_t n);
/* The key in the file PORTGFX_FAILED is (`path`: where it is here), into
 * `out`; false for no file, or for a first line that is no Graphics key */
bool portgfx_failed_key(const char *path, char *out, size_t n);
#endif
