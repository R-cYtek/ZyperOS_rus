/**
 * The ZyperOS video for r/SBCGaming, made at 1.1.2: most people there do not
 * know ZyperOS yet, so it presents it, feature by feature, biggest first, in
 * the launch videos' approved order. The TrimUI launch video's pixel room (the
 * Brick and the Smart Pro on the desk, each screen playing the launcher's own
 * frames), and a full-frame layer over it (./layer.ts, "lineup") with the
 * handhelds it runs on in pixel art (./hand.ts), as the poster and again
 * where the theme comes back. 4:5, the launch videos' long cut of
 * "Interstellar Fleet 1" (./music.ts).
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_R112 } from "./music";

export type CamName = "room" | "desk" | "lap" | "lapscreen" | "bscreen" | "spscreen" | "bdev" | "spdev";
export type Dev = "brick" | "sp" | "both";
export type Layer = "lineup";

export type SceneR = Scene & {
  dev: Dev;
  other?: Step[];
  cams: [number, CamName][];
  laptop?: string | [number, string][];
  icon?: "shelf" | "slots" | "trophy" | "crate" | "folders" | "card" | "shield" | "boost" | "battery" | "chip";
  /** a full-frame layer over the room */
  layer?: Layer;
};

export const laptopAt = (sc: SceneR, beat: number): string | undefined => {
  if (typeof sc.laptop !== "object") return sc.laptop;
  let pic = "";
  for (const [b, p] of sc.laptop) if (beat >= b) pic = p;
  return pic || undefined;
};

const fb = (take: string, from: number, to: number): Step => ({ take: `brick-${take}`, from, to, fit: true });
const fs = (take: string, from: number, to: number): Step => ({ take: `sp-${take}`, from, to, fit: true });
const tb = (take: string, from: number): Step => ({ take: `brick-${take}`, from, to: from + 923, rate: 1 });
const ts = (take: string, from: number): Step => ({ take: `sp-${take}`, from, to: from + 923, rate: 1 });
const HOME_B = fb("poster", 2700, 6390), HOME_S = fs("home", 2700, 6390);

/* On the long cut's sections (bars from 0): intro 0-3, theme 4-7, lower 8-11,
 * the full band 12-23, a break 24-27, the theme 28-35, the full band 36-47,
 * the theme and the lower part again 48-55, the full band 56-67, the finale
 * 68-71, the end 72-76.5. The launch videos' approved order of ZyperOS's
 * biggest features, with Sync after Player 2 and the handhelds it runs on
 * dropping onto their shelves where the theme comes back. */
export const SCENES_R: SceneR[] = [
  // Frame 0 is the poster: ZyperOS over the nine handhelds on their shelves
  { id: "open", bars: 2, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S] },
  { id: "systems", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("systems", 3200, 9100)],
    label: "45 systems, in pixel art", sub: "Each one its own console" },
  { id: "gpu", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "chip", screen: [fs("gpu", 2400, 8900)],
    label: "N64, Dreamcast, PSP, Saturn", sub: "On the handhelds with the power for them" },
  { id: "shelf", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shelf",
    screen: [{ take: "brick-shelf", from: 2600, to: 6000, rate: 2 }, fb("snap", 1800, 5400)],
    label: "Real box art on every shelf", sub: "And video snaps, when you rest on a game" },
  // The laptop opens; files fly to the Brick over Wi-Fi
  { id: "wifi", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], laptop: "img/portal.png", screen: [fb("wifi", 0, 6200)],
    label: "No more pulling the card", sub: "Add games from a browser, over Wi-Fi" },
  // The cable goes in; a drive on the laptop; the camera steps back and Zyper wakes
  { id: "drive", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"], [5.5, "room"]], laptop: "img/portal.png",
    screen: [fb("drive", 0, 5450)], label: "Or plug in as a flash drive", sub: "Eject, and you are back where you were" },
  { id: "player2", bars: 4, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("p2", 300, 7600)],
    label: "Multiplayer with a friend's phone", sub: "NES games, on your Wi-Fi. No app, no account." },
  // Sync: the Smart Pro finds the Brick, both show the same six digits, paired, up to date
  { id: "sync", bars: 4, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("sync", 0, 7400)],
    other: [fs("sync", 0, 7400)], label: "Sync your saves", sub: "Handheld to handheld. No server, no account." },
  { id: "link", bars: 2, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("link", 1160, 6900)],
    other: [{ image: "img/pokemon-red.png" }],
    label: "Link two handhelds", sub: "Trade and battle in Game Boy games" },
  { id: "resume", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("resume", 0, 6000)],
    label: "Off mid-game. On, back in it." },
  { id: "ingame", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "slots", screen: [fb("ingame", 970, 5800)],
    label: "Six save slots, Undo Load", sub: "Fast forward and turbo, too" },
  { id: "cheevos", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("cheevos", 0, 6150)],
    label: "RetroAchievements", sub: "They count offline, too" },
  // The handhelds drop onto their shelves one by one, as the theme comes back
  { id: "handhelds", bars: 4, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "Runs on all of these", sub: "And the R36S card runs the R36S Plus, R36H, R46H, R36XX and clones" },
  // ZyperOS starts from its own card: the boot, then the home
  { id: "owncard", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]],
    screen: [{ video: "boot/zyperos-fly.mp4", from: 0, to: 3000 }, fb("poster", 2700, 3600)],
    label: "Runs from its own card", sub: "Your stock system stays as it was" },
  // ZyperOS Installer's own pages (its browser demo at twice the scale), the laptop's screen large
  { id: "installer", bars: 2, dev: "brick", pose: "main", cams: [[0, "lapscreen"]],
    laptop: [[0, "img/installer-action.png"], [4, "img/installer-board.png"]], screen: [HOME_B],
    label: "Install in minutes", sub: "ZyperOS Installer, on a computer or a phone" },
  // A roms folder flies from the laptop into the Brick; its games on their shelves
  { id: "import", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("import", 7000, 12810)],
    label: "Coming from another firmware?", sub: "Copy your roms folder as it is" },
  { id: "tour", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("tour", 2217, 8683)],
    label: "Zyper shows you every button", sub: "Your own handheld, drawn key by key" },
  { id: "ports", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "crate", screen: [fb("ports", 0, 5900)],
    label: "PortMaster's ports, one press", sub: "Then they play like any game" },
  { id: "looks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("looks", 5000, 10080)],
    label: "Borders and Screen Colors", sub: "See each one before you pick it" },
  { id: "look", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("look", 300, 7700)],
    label: "Light, dark, ten accents", sub: "In ten languages" },
  { id: "buttons", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("buttons", 0, 7300)],
    label: "Change any button", sub: "Hotkeys, too, on your handheld drawn" },
  { id: "pico8", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("p8", 2700, 9600)],
    label: "Your own PICO-8", sub: "Splore and your carts" },
  { id: "homes", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("homegrid", 2500, 9400)],
    label: "Spotlight, Gallery or Grid", sub: "Pick your home" },
  { id: "collections", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "folders", screen: [fb("collections", 2600, 9000)],
    label: "Collections of your own", sub: "Any game, any system, one list" },
  { id: "recents", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("recents", 0, 5350)],
    label: "Recents, at your last screen", sub: "See where you stopped in each game" },
  { id: "saver", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("saver", 300, 4033)],
    label: "Video snaps as a screensaver", sub: "After a minute on a shelf" },
  { id: "media", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], icon: "boost", screen: [fs("media", 1500, 8800)],
    label: "Music and videos, in style", sub: "Cassette, vinyl, and a volume boost" },
  // The left stick spun round, then Try It: Zyper walks, runs, jumps
  { id: "sticks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]],
    screen: [{ take: "sp-sticks", from: 700, to: 2900, rate: 1.5 }, fs("sticks", 5100, 9300)],
    label: "Calibrate both sticks", sub: "Then try them with Zyper" },
  { id: "cheats", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("cheats", 0, 3900)],
    label: "Cheats, game by game", sub: "libretro's list, or a file of your own" },
  { id: "downloads", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("downloads", 0, 5150)],
    label: "Every download in one place", sub: "Covers, videos, names, achievements, cheats" },
  { id: "update", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shield", screen: [fb("up112", 0, 5900)],
    label: "System Update, over Wi-Fi", sub: "Signed, with Roll Back" },
  // The finale: the room again, both screens running through the features
  { id: "free", bars: 4, dev: "both", pose: "main", cams: [[0, "room"]],
    screen: [tb("poster", 3000), tb("shelf", 9000), tb("snap", 2500), tb("wifi", 3500), tb("link", 4800),
      tb("sync", 4000), tb("ports", 3000), fb("collections", 5540, 6800)],
    other: [ts("home", 3000), ts("gpu", 4000), ts("p2", 6000), ts("media", 1450), ts("homegrid", 6000),
      ts("looks", 7500), ts("saver", 1500), fs("sticks", 6000, 7300)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  { id: "end", bars: 4.5, dev: "both", pose: "main", cams: [[0, "room"]], screen: [fb("poster", 2700, 9450)], other: [fs("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

export const R112 = layout(SCENES_R, BEAT_R112);
export const R112B = layout(SCENES_R.map((s) => ({ ...s, screen: s.other ?? [] })), BEAT_R112);
/** Which screen a clip of either layout plays on */
export const clipDev = (scene: string, other: boolean): "brick" | "sp" => {
  const d = SCENES_R.find((s) => s.id === scene)!.dev;
  return other ? (d === "sp" ? "brick" : "sp") : d === "sp" ? "sp" : "brick";
};
