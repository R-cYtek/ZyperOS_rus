CHECKS += check-pvrfb
#| the Brick's and the Smart Pro's SDL2 video driver, pvrfb (plastron's
#| `board/brick/patches/sdl2/0001-pvrfb-video-driver.patch`), answers `SDL_GetWindowWMInfo`: its
#| `PVRFB_Create` sets `GetWindowWMInfo`, and that function, cut out of the patch and run against
#| this computer's SDL 2 headers, says yes to SDL 2 programs (2.0.0, 2.0.5, 2.0.15, 2.32.10 and the
#| headers' own) with the subsystem left `SDL_SYSWM_UNKNOWN` and not a byte written into
#| `info->info`, and no, with an error, to a newer major version, as SDL's drivers without a window
#| system answer (raspberry, vita, psp, pandora); the new file's hunk holds the lines its header
#| says; every defconfig with `BR2_PACKAGE_PVR_GE8300` takes `board/brick/patches`; main's driver
#| as on 1.1.1, with no `GetWindowWMInfo`, fails (Mina the Hollower's port drew nothing there)
