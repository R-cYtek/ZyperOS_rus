#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the image's lib32 recipe with both Mesa builds named after the same CPU."""
import json
import os
import shlex
from pathlib import Path
import subprocess
import tempfile

BR = Path("plastron/buildroot").resolve()
ICDS = Path("usr/share/vulkan/icd.d")
NAME = "panfrost_icd.cortex-a35.json"
LIB = "libvulkan_panfrost.so"
LOADER = "libvulkan.so.1"


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def manifest(arch):
    return json.dumps({"file_format_version": "1.0.1", "ICD": {
        "library_arch": arch, "library_path": "/usr/lib/" + LIB, "api_version": "1.4.354"
    }}).encode()


def install(root, on=True, error=None, gl32=False, opt=True):
    cmd = ["make", "-s", "-f", "-", "BASE_DIR=" + str(root / "o"),
           "TARGET_DIR=" + str(root / "target"), "BR2_EXTERNAL_PX2_PATH=" + str(BR),
           "INSTALL=install", "BR2_PACKAGE_LIB32_GL32=" + ("y" if gl32 else ""),
           "BR2_PACKAGE_LIB32_PANVK=" + ("y" if opt else ""),
           "BR2_PACKAGE_MESA3D_PX2_PANVK=" + ("y" if on else "")]
    recipe = "include package/lib32/lib32.mk\nall:\n\t$(LIB32_INSTALL_TARGET_CMDS)\n"
    result = subprocess.run(cmd, cwd=BR, input=recipe, text=True, capture_output=True)
    if error:
        assert result.returncode and error in result.stderr, (error, result.stderr)
    else:
        assert result.returncode == 0, result.stderr


def check_cache_sync(root, files):
    # Buildroot applies each enabled global patch directory after the package patches.
    config = [BR / "configs" / files["DEFCONFIG"]] + [BR / "board" / f for f in files["FRAGMENTS"].split()]
    paths = [line.split("=", 1)[1].strip('"') for path in config for line in path.read_text().splitlines()
             if line.startswith("BR2_GLOBAL_PATCH_DIR=")][-1]
    dirs = [Path(d.replace("$(BR2_EXTERNAL_PX2_PATH)", str(BR))) for d in paths.split()]
    assert BR / "board/zyperos/patches" in dirs, "armhf Vulkan lost the shared patches"
    source = root / "src/panfrost/lib/kmod/pan_kmod.c"
    source.parent.mkdir(parents=True)
    source.write_bytes(Path("tools/fixtures/panvk/sync-range.c").read_bytes())
    for directory in dirs:
        for patch in sorted((directory / "mesa3d-px2").glob("*.patch")):
            if "+++ b/src/panfrost/lib/kmod/pan_kmod.c" in patch.read_text():
                subprocess.run(["git", "apply", patch], cwd=root, check=True)
    exe = root / "sync-range"
    subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-Wall", "-Wextra",
                    "-Werror", source, "-o", exe], check=True)
    subprocess.run([exe], check=True)


def check_flavors(root):
    # Run the selection that precedes the recursive build, without starting Buildroot.
    select = '. "$1"; flavor_lib32 "$2"'
    def selected(config):
        (root / ".config").write_text(config)
        return subprocess.check_output(["sh", "-eu", "-c", select, "check", BR.parent / "scripts/flavor.sh",
                                        root / ".config"], text=True).strip()

    request = "BR2_PACKAGE_LIB32_PANVK=y\n"
    for mesa in (False, True):
        for bridge in (False, True):
            config = ("BR2_PACKAGE_MESA3D_PX2_PANVK=y\n" if mesa else "") + (
                "BR2_PACKAGE_LIB32_GL32=y\n" if bridge else "")
            assert selected(config) == ("lib32gl" if bridge else "lib32"), config
            want = "lib32gl" if bridge else "lib32vk" if mesa else "lib32"
            assert selected(config + request) == want, (config, want)
    # A release must keep its original selection, including on 64-bit PanVK systems.
    for entry in (BR / "board").glob("*/*.flavor"):
        values = dict(line.split("=", 1) for line in entry.read_text().splitlines()
                      if line and not line.startswith("#"))
        if values.get("RELEASE") != "1":
            continue
        paths = [BR / "configs" / values["DEFCONFIG"]]
        paths.extend(BR / "board" / f for f in values.get("FRAGMENTS", "").split())
        config = "\n".join(path.read_text() for path in paths)
        assert request.strip() not in config.splitlines(), entry
        bridge = "BR2_PACKAGE_LIB32_GL32=y" in config.splitlines()
        assert selected(config) == ("lib32gl" if bridge else "lib32"), entry
    assert (BR / "board/lib32/enable-panvk.config").read_text().splitlines().count(request.strip()) == 1
    flavor = (BR / "board/lib32/lib32vk.flavor").read_text()
    files = dict(line.split("=", 1) for line in flavor.splitlines() if line and not line.startswith("#"))
    assert files["DEFCONFIG"] == "lib32_defconfig"
    check_cache_sync(root, files)
    assert any("BR2_PACKAGE_MESA3D_PX2_PANVK=y" in (BR / "board" / f).read_text().splitlines()
               for f in files["FRAGMENTS"].split())


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    check_flavors(root)
    src, target = root / "o-lib32/target", root / "target"
    (target / "lib").mkdir(parents=True)
    (src / "usr/lib").mkdir(parents=True)
    interpreter = src / "lib/ld-linux-armhf.so.3"
    put(interpreter, b"interpreter")
    interpreter.chmod(0o755)
    put(target / ICDS / NAME, manifest("64"))
    install(root, opt=False)  # PanVK in the parent alone must not install armhf Vulkan.
    install(root, on=False)
    install(root, on=False, gl32=True)
    install(root, on=True, gl32=True)
    assert list((target / ICDS).iterdir()) == [target / ICDS / NAME]

    # Both builds use cortex-a35. The armhf manifest must move and refer to the relocated library.
    put(src / ICDS / NAME, manifest("32"))
    arm = bytearray(52)
    arm[:7] = b"\x7fELF\x01\x01\x01"
    arm[16:20] = b"\x03\x00\x28\x00"  # ET_DYN, EM_ARM
    arm[36:40] = b"\x00\x04\x00\x05"  # EABI5, hard float
    for so in (LIB, LOADER):
        put(src / "usr/lib" / so, arm)
    install(root)
    arm_icd = target / ICDS / "panfrost_icd.armhf.json"
    assert arm_icd.exists(), "missing armhf driver manifest"
    assert (target / ICDS / NAME).read_bytes() == manifest("64")
    expected = json.loads(manifest("32"))
    expected["ICD"]["library_path"] = "/usr/lib32/" + LIB
    assert json.loads(arm_icd.read_bytes()) == expected
    for so in (LIB, LOADER):
        path = src / "usr/lib" / so
        assert (target / "usr/lib32" / so).read_bytes() == arm
        path.unlink()
        install(root, error=so)
        put(path, b"\x7fELF\x02\x01" + bytes(58))
        install(root, error=so)
        for flags in (0x05000200, 0x05000600, 0x04000400):
            bad = bytearray(arm)
            bad[36:40] = flags.to_bytes(4, "little")
            put(path, bad)
            install(root, error=so)
        put(path, arm)
    put(src / ICDS / NAME, manifest("32").replace(b"/usr/lib/", b"/usr/lib64/"))
    install(root, error="library_path")
    put(src / ICDS / NAME, manifest("64"))
    install(root, error="library_arch")
    (src / ICDS / NAME).unlink()
    install(root, error="panfrost_icd")
    install(root, opt=False, error="libvulkan")
    install(root, on=False, error="libvulkan")
    for so in (LIB, LOADER):
        (src / "usr/lib" / so).unlink()
    install(root, opt=False)
    assert not arm_icd.exists() and (target / ICDS / NAME).read_bytes() == manifest("64")
    print("lib32: separate PanVK manifests, only with armhf libraries of the correct ABI")
