#!/bin/sh
# SPDX-License-Identifier: MIT
# res/portmaster/stardew-light/build.sh MONO PORT: StardewLight.dll from
# StardewLight.cs, with the C# compiler of Mono 6.12.0.122, the runtime that
# PortMaster gives the port.
#   MONO  that runtime, unpacked (bin/mono, lib/mono/4.5/mcs.exe)
#   PORT  the port's folder (dlls/MonoGame.Framework.dll, dlls/0Harmony.dll):
#         only its names are read, nothing of it goes into the file
# The compiler writes the time and a new id into each file, so two builds
# differ in those bytes alone. StardewLight.sums then has the sums of the
# source and of the file, for make check-pmlibgl.
set -eu
[ -x "$1/bin/mono" ] && [ -f "$2/dlls/0Harmony.dll" ] || { sed -n '3,11p' "$0"; exit 64; }
cd "$(dirname "$0")"
# The source's own sum goes into the file, so that the check sees a source that
# changed and was not built
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
SUM=$(sha256sum < StardewLight.cs)
echo "[assembly: System.Reflection.AssemblyInformationalVersion(\"source ${SUM%% *}\")]" > "$T/source.cs"
LD_LIBRARY_PATH=$1/lib "$1/bin/mono" "$1/lib/mono/4.5/mcs.exe" -optimize+ -target:library -out:StardewLight.dll \
	-r:"$2/dlls/0Harmony.dll" -r:"$2/dlls/MonoGame.Framework.dll" StardewLight.cs "$T/source.cs"
sha256sum StardewLight.cs StardewLight.dll > StardewLight.sums
