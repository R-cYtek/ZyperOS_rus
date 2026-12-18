/**
 * The ZyperOS video for r/SBCGaming, made at 1.1.2: most people there do not
 * know ZyperOS yet, so it presents it, feature by feature, biggest first. The
 * TrimUI launch video's pixel room (the Brick and the Smart Pro on the desk,
 * each screen playing the launcher's own frames), and full-frame layers over
 * it (./layer.ts) with the handhelds it runs on in pixel art (./hand.ts):
 * "lineup" (the nine on shelves, the poster and again mid-video), "close"
 * (the R36S large, its screen playing a take of its own: `dev` "r36"),
 * "wifi" (three handhelds and a USB Wi-Fi adapter) and "phone" (the Android
 * installer's own pages). 4:5, the launch videos' long cut of "Interstellar
 * Fleet 1" (./music.ts).
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_R112 } from "./music";

export type CamName = "room" | "desk" | "lap" | "bscreen" | "spscreen" | "bdev" | "spdev";
export type Dev = "brick" | "sp" | "both" | "r36";
export type Layer = "lineup" | "close" | "phone" | "wifi";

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
const fr = (take: string, from: number, to: number): Step => ({ take: `r36-${take}`, from, to, fit: true });
const tb = (take: string, from: number): Step => ({ take: `brick-${take}`, from, to: from + 923, rate: 1 });
const ts = (take: string, from: number): Step => ({ take: `sp-${take}`, from, to: from + 923, rate: 1 });
const HOME_B = fb("poster", 2700, 6390), HOME_S = fs("home", 2700, 6390);

/* On the long cut's sections (bars from 0): intro 0-3, theme 4-7, lower 8-11,
 * the full band 12-23, a break 24-27, the theme 28-35, the full band 36-47,
 * the theme and the lower part again 48-55, the full band 56-67, the finale
 * 68-71, the end 72-76.5. The biggest features first: the systems, the art,
 * adding games, playing with others and Sync on the full band; the
 * handhelds it runs on with the theme's return; the rest after. */
export const SCENES_R: SceneR[] = [
  // Frame 0 is the poster: ZyperOS over the nine handhelds on their shelves
  { id: "open", bars: 2, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S] },
  { id: "systems", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("systems", 3200, 9100)],
    label: "45 systems, in pixel art", sub: "Each one its own console" },
  { id: "gpu", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "chip", screen: [fs("gpu", 2400, 8900)],
    label: "N64, Dreamcast, PSP, Saturn", sub: "On the Smart Pro's own graphics chip" },
  { id: "shelf", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shelf",
    screen: [{ take: "brick-shelf", from: 2600, to: 6000, rate: 2 }, fb("snap", 1800, 5400)],
    label: "Real box art on every shelf", sub: "And video snaps, when you rest on a game" },
  { id: "wifi", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], laptop: "img/portal.png", screen: [fb("wifi", 0, 6200)],
    label: "No more pulling the card", sub: "Add games from a browser, over Wi-Fi" },
  { id: "card2", bars: 2, dev: "r36", pose: "main", layer: "close", cams: [[0, "room"]], screen: [fr("card2", 0, 6700)],
    label: "A second card for games", sub: "Its games join your shelves, as they are" },
  { id: "player2", bars: 4, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("p2", 300, 7600)],
    label: "Player 2 on a friend's phone", sub: "NES games, on your Wi-Fi. No app, no account." },
  // Sync: the Smart Pro finds the Brick, both show the same six digits, paired, up to date
  { id: "sync", bars: 4, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("sync", 0, 7400)],
    other: [fs("sync", 0, 7400)], label: "Sync your saves", sub: "Saves and states follow you, handheld to handheld" },
  { id: "link", bars: 2, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("link", 1160, 6900)],
    other: [{ image: "img/pokemon-red.png" }],
    label: "Link two handhelds", sub: "Trade and battle in Game Boy games" },
  { id: "resume", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("resume", 0, 6000)],
    label: "Off mid-game. On, back in it." },
  { id: "ingame", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "slots", screen: [fb("ingame", 970, 5800)],
    label: "Six save slots, Undo Load", sub: "Fast forward and turbo, too" },
  { id: "cheevos", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "trophy", screen: [fs("cheevos", 0, 6150)],
    label: "RetroAchievements", sub: "They count offline, too" },
  // The handhelds drop onto their shelves one by one, as the theme comes back
  { id: "handhelds", bars: 4, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "Runs on all of these", sub: "And the R36S card runs the R36S Plus, R36H, R46H, R36XX and clones" },
  { id: "tour", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("tour", 2217, 8683)],
    label: "Zyper shows you every button", sub: "Your own handheld, drawn key by key" },
  { id: "android", bars: 2, dev: "both", pose: "main", layer: "phone", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "Install from your phone", sub: "Or from a computer, with ZyperOS Installer" },
  { id: "ports", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "crate", screen: [fb("ports", 0, 5900)],
    label: "PortMaster's ports, one press", sub: "Then they play like any game" },
  { id: "looks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("looks", 5000, 10080)],
    label: "Borders and Screen Colors", sub: "See each one before you pick it" },
  { id: "media", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], icon: "boost", screen: [fs("media", 1500, 8800)],
    label: "Music and videos, in style", sub: "Cassette, vinyl, and a volume boost" },
  { id: "homes", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("homegrid", 2500, 9400)],
    label: "Spotlight, Gallery or Grid", sub: "Pick your home" },
  { id: "collections", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "folders", screen: [fb("collections", 2600, 9000)],
    label: "Collections of your own", sub: "Any game, any system, one list" },
  { id: "downloads", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("downloads", 0, 5150)],
    label: "Every download in one place", sub: "Covers, videos, names, achievements, cheats" },
  { id: "lights", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("lights112", 0, 5500)],
    label: "LED Lights, your colors", sub: "And the FN Switch, for the job you pick" },
  { id: "battery", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("battery", 0, 5700)],
    label: "The charge in the battery", sub: "Percentage, Time Left, or both" },
  { id: "usbwifi", bars: 2, dev: "both", pose: "main", layer: "wifi", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "No Wi-Fi inside? Plug it in", sub: "Nearly every USB Wi-Fi adapter works" },
  { id: "same", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("same", 0, 6100)],
    label: "Same Buttons", sub: "Two players on one handheld, in turns" },
  { id: "langs", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("langs", 0, 5200)],
    label: "In ten languages", sub: "Vietnamese and Korean among them" },
  { id: "twosaves", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("twosaves", 0, 5400)],
    label: "The newest save, every time", sub: "Played on two? Pick which one goes on" },
  { id: "libpop", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("libpop", 0, 6000)],
    label: "New games, no waiting", sub: "Play on while the library updates" },
  { id: "devtools", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("devtools", 0, 6800)],
    label: "Developer Tools", sub: "Look inside your handheld" },
  { id: "storage", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "card", screen: [fb("storage", 0, 5950)],
    label: "See what fills your card", sub: "By part, by system, by game" },
  { id: "update", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shield", screen: [fb("up112", 0, 5900)],
    label: "System Update, over Wi-Fi", sub: "Signed, with Roll Back" },
  { id: "free", bars: 4, dev: "both", pose: "main", cams: [[0, "room"]],
    screen: [tb("poster", 3000), tb("shelf", 9000), tb("snap", 2500), tb("wifi", 3500), tb("link", 4800),
      tb("sync", 4000), tb("ports", 3000), fb("battery", 4800, 5600)],
    other: [ts("home", 3000), ts("gpu", 4000), ts("p2", 6000), ts("media", 1450), ts("homegrid", 6000),
      ts("looks", 7500), ts("lights112", 4000), fs("devtools", 3000, 4200)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  { id: "end", bars: 4.5, dev: "both", pose: "main", cams: [[0, "room"]], screen: [fb("poster", 2700, 9450)], other: [fs("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

export const R112 = layout(SCENES_R, BEAT_R112);
export const R112B = layout(SCENES_R.map((s) => ({ ...s, screen: s.other ?? [] })), BEAT_R112);
/** Which screen a clip of either layout plays on */
export const clipDev = (scene: string, other: boolean): "brick" | "sp" | "r36" => {
  const d = SCENES_R.find((s) => s.id === scene)!.dev;
  if (d === "r36") return "r36";
  return other ? (d === "sp" ? "brick" : "sp") : d === "sp" ? "sp" : "brick";
};
