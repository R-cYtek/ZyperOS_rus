# SPDX-License-Identifier: GPL-3.0-only
"""Album in the real launcher. A cached thumbnail must not stretch the video."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw
import scratch


def main():
    card = Path(scratch.folder("zyperos-album-video-fit-"))
    cache = card / "userdata/album/immich"
    for folder in (cache, card / "ZyperOS", card / "Roms", card / "shared", card / "web"):
        folder.mkdir(parents=True)
    shutil.copyfile("config/systems.cfg", card / "ZyperOS/systems.cfg")
    shutil.copytree("design/systems/system-icons", card / "ZyperOS/system-icons")
    (card / "ZyperOS/VERSION").write_text("0.1.0\n")
    env = dict(os.environ, ZYPEROS_HEADLESS="1", SDL_VIDEODRIVER="dummy",
               SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
               ZYPEROS_ROOT=str(card / "ZyperOS"), ZYPEROS_CARD=str(card),
               ZYPEROS_ROMS=str(card / "Roms"), ZYPEROS_SHARED=str(card / "shared"),
               ZYPEROS_WEB=str(card / "web"), ZYPEROS_USERDATA=str(card / "userdata"),
               ZYPEROS_FONT=str(Path("design/fonts/menu.ttf").resolve()),
               ZYPEROS_SHOT_VIDEO=str(card / "frame.png"))

    def shot(name, playing):
        dest = card / (name + ".png")
        view = "viewer-video-playing" if playing else "viewer-video"
        subprocess.run(["build-native/zyperos", "--device", "pixel2", "--shot", str(dest),
                        "--screen", "systems", "--theme", "dark", "--immich", "tab-all",
                        "--album", view], env=env, check=True, timeout=30)
        with Image.open(dest) as image:
            return image.convert("RGB")

    # The first video of album_imm_shot. Its preview is upright.
    thumb = cache / "20000000-0000-4000-8000-000000000004.jpg"
    failed = False
    for name, (w, h) in (("wide", (1280, 720)), ("tall", (720, 1280)), ("square", (720, 720))):
        frame = Image.new("RGB", (w, h), "black")
        draw = ImageDraw.Draw(frame)
        draw.ellipse((w // 2 - 120, h // 2 - 120, w // 2 + 119, h // 2 + 119), fill="white")
        frame.save(card / "frame.png")
        for cached in (False, True):
            if cached:
                Image.new("RGB", (180, 320), "magenta").save(thumb)
            elif thumb.exists():
                thumb.unlink()
            image = shot(name + str(cached), True)
            cx, cy = image.width // 2, image.height // 2
            # Measure the white circle through its center, clear of the controls.
            dx = sum(min(image.getpixel((x, cy))) > 240 for x in range(image.width))
            dy = sum(min(image.getpixel((cx, y))) > 240 for y in range(cy - 180, cy + 180))
            want = 240 * min(image.width / w, image.height / h)
            ok = max(abs(dx - want), abs(dy - want), abs(dx - dy)) <= 3
            print("ok" if ok else "FAIL", name, "cached" if cached else "uncached", dx, dy, "expected", want)
            failed |= not ok

    # The paused preview itself keeps its narrow bounding box.
    still = shot("preview", False)
    y = still.height // 2 + 100
    span = sum(r > 220 and g < 40 and b > 220 for r, g, b in
               (still.getpixel((x, y)) for x in range(still.width)))
    ok = abs(span - still.height * 180 / 320) <= 3
    print("ok" if ok else "FAIL", "upright preview width", span)
    return int(failed or not ok)


if __name__ == "__main__":
    sys.exit(main())
