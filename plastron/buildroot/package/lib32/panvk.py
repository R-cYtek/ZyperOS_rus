#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Install the armhf Mesa manifest beside the image's own, after lib32 copies the libraries."""
import json
from pathlib import Path
import sys

world, target = map(Path, sys.argv[1:3])
icds = Path("usr/share/vulkan/icd.d")
# Both builds may name their manifest panfrost_icd.cortex-a35.json.
output = target / icds / "panfrost_icd.armhf.json"
driver = "libvulkan_panfrost.so"
libs = target / "usr/lib32"
if sys.argv[3] == "off":
    # A retained build may still have the former flavor's libraries.
    if any(libs.glob("libvulkan*.so*")):
        sys.exit("lib32: unexpected libvulkan in the 32-bit build without PanVK. Rebuild clean.")
    output.unlink(missing_ok=True)
    sys.exit(0)

for name in ("libvulkan.so.1", driver):
    try:
        with (libs / name).open("rb") as f:
            header = f.read(52)
    except OSError as e:
        sys.exit(f"lib32: {e}")
    # ELF32, little endian, ET_DYN, EM_ARM, EABI5, hard float only.
    flags = int.from_bytes(header[36:40], "little")
    if (len(header) != 52 or header[:7] != b"\x7fELF\x01\x01\x01" or
            header[16:20] != b"\x03\x00\x28\x00" or flags & 0xff000600 != 0x05000400):
        sys.exit(f"lib32: {name} is not an armhf shared library")

sources = list((world / icds).glob("panfrost_icd.*.json"))
if len(sources) != 1:
    sys.exit(f"lib32: expected one panfrost_icd.*.json, found {len(sources)}")
data = json.loads(sources[0].read_text())
icd = data["ICD"]
if icd.get("library_arch") != "32" or icd.get("library_path") != "/usr/lib/" + driver:
    sys.exit(f"lib32: unexpected library_arch or library_path in {sources[0]}")
icd["library_path"] = "/usr/lib32/" + driver
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(json.dumps(data, indent=4) + "\n")
