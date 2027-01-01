/* SPDX-License-Identifier: MIT */
/* The driver's own note of a first picture (0006-first-picture-file.patch) */
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include "zy_first_picture.h"

static const char *program = "gta_sa";

const char *util_get_process_name(void) { return program; }

static bool there(const char *path)
{
   struct stat st;

   return stat(path, &st) == 0 && st.st_size == 0;
}

int main(int argc, char **argv)
{
   const char *path = argv[argc - 1];
   bool said = false;

   unsetenv("ZYPEROS_VULKAN_SHOWN");
   zy_first_picture(&said);
   assert(said && !there(path));

   setenv("ZYPEROS_VULKAN_SHOWN", path, 1);
   zy_first_picture(&said);
   assert(!there(path)); /* not the first any more */

   said = false;
   program = "splash.aarch64";
   zy_first_picture(&said);
   assert(!there(path));

   said = false;
   program = "splash";
   zy_first_picture(&said);
   assert(!there(path));

   /* a game's name can begin with the same letters */
   said = false;
   program = "splashdown.aarch64";
   zy_first_picture(&said);
   assert(there(path) && !unlink(path));

   said = false;
   program = "gta_sa";
   zy_first_picture(&said);
   assert(said && there(path));
   assert(!unlink(path));
   zy_first_picture(&said);
   assert(!there(path));

   said = false;
   program = NULL;
   zy_first_picture(&said);
   assert(there(path));
   return unlink(path);
}
