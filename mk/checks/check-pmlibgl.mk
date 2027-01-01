CHECKS += check-pmlibgl
#| what a port that draws with desktop OpenGL gets (`res/portmaster/libgl_ZyperOS.txt`), run in bash in a
#| port's folder with each handheld's own facts (`sd/<image>/portmaster.txt`): a port on its list gets
#| the driver's OpenGL where the handheld has it (`PM_DESKTOP_GL`, held to the images on Mesa) and
#| gl4es elsewhere, and gl4es too on a system without `libOpenGL.so.0` (a new folder over a system from
#| before 1.1.2-rc.3), any other port gets gl4es everywhere, and the port's own `libs` folder comes either
#| way; and gl4es is told not to try the GPU (`LIBGL_NOTEST`) on the Smart Pro S alone, whose driver has
#| no default EGL display; the 1.1.2 file, gl4es for every port, fails on the first.
#| Stardew Valley gets the light patch (`res/portmaster/stardew-light`) where it draws with the driver's
#| OpenGL, and its own patch stays everywhere else, when a file is missing and when a player names
#| another; payload.sh puts both files where the hook looks; and `StardewLight.dll` is the one built
#| from the source beside it, so one that changed without the other fails

check-pmlibgl:
	@sh tools/pmlibgl-check.sh
