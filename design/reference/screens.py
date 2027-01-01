# SPDX-License-Identifier: GPL-3.0-only
"""Render component pairs with the host launcher's headless --shot path."""
from pathlib import Path
import runpy
import subprocess
import tempfile

from PIL import Image


# Each row identifies a README shot or an additional fixture below. The
# section number points at design/DESIGN.md. The first examples use the same
# headings as the browser kit so links to those components keep working.
EXAMPLES = {
    "Home": [
        ("systems", "Home shelf", "11.1", "home",
         "Spotlight puts the system name and action beside the selected console. Keep its original colors in both themes."),
        ("gallery", "Gallery", "11.1", "home",
         "Center the selected system above its name. Use size and lift to show focus."),
        ("home-grid", "Home grid", "11.1", "home",
         "Keep the system labels under the icons. Use the rail to show the current row."),
        ("shelf", "Game shelf", "11.1", "shelf_draw",
         "Give the selected cover the most space. Keep its title and primary action below the row."),
        ("list", "List", "11.39", "gamelist",
         "Keep the rows on the left and the preview on the right. Show the game count for a folder."),
        ("grid", "Cover grid", "11.47", "gamegrid",
         "Use the same cell size for every cover. Keep the name and action below the grid."),
        ("empty", "Empty Home", "11.19", "emptyhome_draw",
         "Show how to add games. Explain what the player needs before an unavailable action can work."),
    ],
    "Menus": [
        ("menu", "Menu panel", "11.3", "menu_panel",
         "Use one accent fill for the current row. Keep the button hints below the panel."),
        ("quick", "Quick Settings", "11.99", "quick_draw",
         "Put the date above the tiles. Keep both level controls visible on the first page."),
        ("quick-more", "Quick actions", "11.99", "quick_layout",
         "Keep actions in fixed positions. Use the page marks and shoulder buttons to show how to change pages."),
        ("display", "Tabs", "11.3", "menu_panel",
         "Center the active tab between the shoulder buttons. Keep the selected row distinct from the active tab."),
        ("system-menu", "System menu", "11.3", "sys_menu",
         "Use the system name as the heading. Keep the heading rule in edge and the focus fill in accent."),
        ("choice", "Option list", "11.3", "menu_pick",
         "Mark the current value with a check. The accent shows which choice the player can select."),
        ("border", "Option preview", "11.59", "ds/preview",
         "Show a preview and a short explanation beside the choices. Keep the check on the current value."),
        ("info", "Game details", "11.69", "gameinfo_screen",
         "Put the game title above the rows. Keep the player’s actions below the game information."),
        ("delete-ask", "Confirmation", "11.31", "ds/confirm",
         "Name what the player will lose. Put focus on Cancel. Use warning for Delete."),
        ("usb-ask", "Action list", "11.18", "usbcable_screen",
         "Give each action an icon and a label. Use a second line to explain the current state."),
    ],
    "Text entry": [
        ("keyboard", "Keyboard", "11.5", "keyboard",
         "Keep digits on every layer. Show the cursor in the field and highlight the active key."),
        ("secret", "Password", "11.5", "keyboard",
         "Hide earlier characters as the player types. Keep the Show control visible below the keys."),
        ("search", "Search results", "11.89", "search_page",
         "Keep the query above the list. Expand the active result to show its system and play history."),
    ],
    "Feedback": [
        ("volume", "Volume", "11.6", "osdbar",
         "Use accent-ink for the speaker and filled segments. Show one segment per step."),
        ("brightness", "Brightness", "11.6", "osdbar",
         "Use light for the sun and filled segments. Keep the bar in the same position as the volume bar."),
        ("recorded", "Recording", "11.12", "recpill",
         "Keep the recording time in the corner. Use the warning color for the recording dot."),
        ("notice", "Progress notice", "11.7", "notice",
         "Keep the notice clear of the status icons. Show the count and a progress bar together."),
        ("cheevo-notice", "Unlock notice", "11.7", "notice",
         "Show the badge, achievement name and points. Keep the game visible behind the notice."),
        ("message", "Result message", "11.8", "message",
         "Start the hold after the panel opens. Use hold-short for one line and hold-long for two lines."),
        ("loading", "Loading", "11.73", "loadstate",
         "Keep the game title under its cover. Use a progress bar and a short line to explain the current step."),
    ],
    "Pages": [
        ("storage", "Storage", "11.32", "storage_screen",
         "Pair each color with a label. Keep the totals above the rows and the selected category details below them."),
        ("downloads", "Downloads", "11.53", "dl_screen",
         "Put the main action first. Show the transfer size and the estimated time before the player starts."),
        ("offline", "Offline", "11.103", "store_screen",
         "Explain what the player needs to connect. Keep Try Again and Back available."),
        ("charging", "Charging", "11.25", "powerscreens",
         "Show the battery level and charging status together. Keep the power button instruction at the bottom."),
        ("albums", "Album shelf", "11.92", "music_screen",
         "Keep the album title and metadata readable over the artwork. Show playback controls below the row."),
        ("player", "Now Playing", "11.64", "nowplaying_looks",
         "Keep the track title next to the record. Show elapsed and remaining time below the progress bar."),
    ],
    "Tutorial": [
        ("welcome", "Tutorial welcome", "11.10", "tourdraw",
         "Introduce Zyper beside the first action. Use A to start. Keep START visible for players who want to skip."),
        ("step", "Tutorial step", "11.10", "tourdraw",
         "Show the button on the handheld beside the result. Use the marks at the top to show progress."),
    ],
}

# Arguments for --shot only. These supply sample data to the real renderers.
EXTRA = {
    "quick": ["--quick", "0", "net=Home", "headset=Headphones"],
    "quick-more": ["--quick", "1", "--screen-share", "watching"],
    "system-menu": ["--screen", "games", "--menu", "View"],
    "choice": ["--screen", "games", "--menu", "View", "--press", "a"],
    "keyboard": ["--keyboard", "0", "Night", "Search Games"],
    "secret": ["--keyboard", "--kb-secret", "typed"],
    "search": ["--search", "a"],
    "volume": ["--osd", "volume", "13"],
    "brightness": ["--osd", "brightness", "7"],
    "recorded": ["--popup", "rec_pill_closed", "--recording", "83000"],
    "notice": ["--notice-kind", "progress", "--notice", "Treasure Hunter",
               "12 of 20 chests", "--notice-progress", "12", "20"],
    "message": ["--screen", "games", "--gm-said", "8"],
    "loading": ["--screen", "games", "--loadstate", "start",
                "--loadstate-stage", "unpack", "--loadstate-fill", "0.4"],
    "offline": ["--store", "offline", "--store-net", "0"],
    "albums": ["--music", "browse", "0"],
    "player": ["--nowplaying", "0", "0", "83", "--np-look", "vinyl"],
    "welcome": ["--tour", "welcome", "2000"],
    "step": ["--tour", "menu", "2000"],
}


def examples(root, out, language="en"):
    """Write paired PNGs to out/screens. Use the README's offline card fixtures."""
    root, out = root.resolve(), out.resolve()
    launcher = root / "build-native/zyperos"
    if not launcher.is_file():
        raise FileNotFoundError("Run make native before building the component reference.")
    (out / "screens").mkdir(parents=True, exist_ok=True)
    shots = runpy.run_path(str(root / "tools/readme-shots.py"))
    records = []
    with tempfile.TemporaryDirectory(prefix="design-screens-") as directory:
        cards = {key: Path(directory) / key for key in ("demo", "empty", "media")}
        shots["systems_card"](cards["demo"])
        shots["card_dirs"](cards["empty"])
        shots["card_dirs"](cards["media"])
        shots["mp4_demo_media"](cards["media"])
        for group, rows in EXAMPLES.items():
            for key, name, section, module, description in rows:
                record = dict(group=group, name=name, section=section, path=f"src/{module}.c",
                              description=description, width=1024, height=768)
                if not (root / record["path"]).is_file():
                    raise FileNotFoundError(record["path"])
                if key in EXTRA:
                    tag = "MP4" if key in ("albums", "player") else "PS1"
                    flags = EXTRA[key]
                else:
                    _, tag, flags = shots["SHOTS"][key]
                card = cards["empty" if tag == "ADD" else "media" if tag == "MP4" else "demo"]
                focus = shots["SHOT_FOCUS"].get(key, shots["FOCUS"] + ".chd" if tag == "PS1" else "")
                if key == "list":
                    focus = "Rom Hacks"  # A short label stays whole in a single frame.
                args = ["--device", "pixel2", "--lang", language, "--screen", "systems", "--phase", "3200"]
                if group != "Tutorial" and key != "charging":
                    args.extend(["--status", "10:08 24h wifi=3 bt batt=82 date=2026-03-04"])
                args.extend(s.replace("{card}", str(card)) for s in flags)
                # The fixture uses ZYPEROS_HEADLESS, SDL's dummy video driver
                # and software rendering. All launcher state stays on this card.
                env = shots["env_for"](card)
                for theme in ("light", "dark"):
                    (card / "ZyperOS/.last").write_text(f"{tag}\n{focus}\n")
                    record[theme] = f"screens/{key}-{theme}.png"
                    target = out / record[theme]
                    result = subprocess.run([launcher, "--shot", target, "--theme", theme, *args],
                                            cwd=root, env=env, capture_output=True, text=True)
                    if result.returncode:
                        raise RuntimeError(f"{name} ({theme}): {result.stdout}{result.stderr}")
                    with Image.open(target) as image:
                        if image.size != (record["width"], record["height"]):
                            raise ValueError(f"{target}: unexpected launcher dimensions {image.size}")
                if (out / record["light"]).read_bytes() == (out / record["dark"]).read_bytes():
                    raise ValueError(f"{name}: the light and dark examples are identical")
                records.append(record)
    return records
