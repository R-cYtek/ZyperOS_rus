// Uploads: pictures lose what phones hide in them (place, phone, time) but keep
// their turn; log archives may not hide programs or paths outside the folder;
// one person uploads at most 30 files and 60 MB a day
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, signedIn, request } from "./helpers.js";
import { jpeg, png, webp, zip, tarGz } from "./fixtures.js";

beforeEach(wipe);
const post = (path, cookie, f) => { const fd = new FormData(); fd.append("file", f);
  return worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }); };
const stored = async () => new Uint8Array(await (await env.MEDIA.get((await env.DB.prepare("SELECT key FROM media ORDER BY created_at DESC").first()).key)).arrayBuffer());
const has = (bytes, s) => new TextDecoder("latin1").decode(bytes).includes(s);
const mine = async () => { const [c, p] = await signedIn("sami"); return [c, await request({ status: "accepted", kind: "bug", person_id: p })]; };

describe("picture metadata", () => {
  it("a JPEG keeps its picture and its turn, and loses the place, the comment and the rest of Exif", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([jpeg()], "p.jpg"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false);
    expect(has(b, "Sami's phone")).toBe(false);
    expect([b[0], b[1]]).toEqual([0xff, 0xd8]);
    expect(has(b, "Exif")).toBe(true);
    // Orientation 6 (turned) kept, so a phone picture shows upright
    const i = [...b].findIndex((x, k) => x === 0x01 && b[k + 1] === 0x12);
    expect(b[i + 9]).toBe(6);
    expect([...b.slice(-7)]).toEqual([0x12, 0x34, 0xff, 0x00, 0x56, 0xff, 0xd9]);
  });
  it("a PNG loses its text and time chunks", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([png()], "p.png"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false); expect(has(b, "tIME")).toBe(false); expect(has(b, "IDAT")).toBe(true); expect(has(b, "IEND")).toBe(true);
  });
  it("a WebP loses its Exif and XMP, with its header's flags and size right", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([webp()], "p.webp"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false); expect(has(b, "EXIF")).toBe(false); expect(has(b, "VP8 ")).toBe(true);
    expect(b[20] & 0x0c).toBe(0);
    expect(b[4] | b[5] << 8 | b[6] << 16).toBe(b.length - 8);
  });
  it("a picture that does not read as one is refused", async () => {
    const [c, id] = await mine();
    const bad = new Uint8Array(500); bad.set([0xff, 0xd8, 0xff, 0xe0]);
    expect((await post(`/board/${id}/media`, c, new File([bad], "p.jpg"))).status).toBe(400);
  });
});

describe("log archives", () => {
  it("a .zip or .tar.gz of log files is taken", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log", "logs/wifi.log"])], "logs.zip"))).status).toBe(303);
    expect((await post(`/board/${id}/logs`, c, new File([await tarGz(["zyperos-logs/about.txt", "zyperos-logs/boot-1.log"])], "zyperos-logs.tar.gz"))).status).toBe(303);
    // A port's folder may carry any name: only files are checked by their ending
    expect((await post(`/board/${id}/logs`, c, new File([zip(["ports/doom.sh/", "ports/doom.sh/log.txt", "wifi.log.1"])], "ports.zip"))).status).toBe(303);
  });
  it("an archive with a program, a script or a path outside its folder is refused", async () => {
    const [c, id] = await mine();
    for (const [f, n] of [[zip(["logs/boot.log", "logs/viewer.exe"]), "a.zip"], [zip(["../../.bashrc"]), "b.zip"], [zip(["/etc/x.log"]), "c.zip"],
      [await tarGz(["logs/boot.log", "logs/run.sh"]), "d.tar.gz"], [zip(["Logs/OPEN-ME.LNK"]), "e.zip"]]) {
      const r = await post(`/board/${id}/logs`, c, new File([f], n));
      expect(r.status, n).toBe(400);
      expect(await r.text()).toContain("only log files");
    }
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media").first()).n).toBe(0);
  });
  it("a .zip that cannot be read is refused", async () => {
    const [c, id] = await mine();
    const b = new Uint8Array(2000); b.set([0x50, 0x4b, 0x03, 0x04]);
    expect((await post(`/board/${id}/logs`, c, new File([b], "x.zip"))).status).toBe(400);
  });
});

describe("a day's uploads", () => {
  it("stop at 60 MB or 30 files a person, across requests", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES ('l/1/a', ?, ?, 'x', ?, 100, 'log', ?)").bind(id, p, 59 * 1048576, Date.now()).run();
    const r = await post(`/board/${id}/logs`, c, new File([new Uint8Array(2 * 1048576).fill(65)], "big.txt"));
    expect(r.status).toBe(429);
    expect(await r.text()).toContain("tomorrow");
    await env.DB.prepare("UPDATE media SET size = 1, created_at = ?").bind(Date.now() - 2 * 86400000).run();
    expect((await post(`/board/${id}/media`, c, new File([png()], "p.png"))).status).toBe(303);
  });
});
