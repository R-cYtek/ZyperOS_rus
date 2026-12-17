// What a picture or a log archive may carry, checked before it is kept.
// Pictures are public, so they lose what phones hide in them (the place, the
// phone, the time); a JPEG keeps only its turn, so it still shows upright.
// Log archives go to developers' computers, so they may hold log files only.

const be16 = (b, o) => b[o] << 8 | b[o + 1];
const cat = parts => { const out = new Uint8Array(parts.reduce((a, p) => a + p.length, 0)); let o = 0; for (const p of parts) { out.set(p, o); o += p.length; } return out; };

// Exif's Orientation (1-8) from an APP1 body, or 0
function orientation(app1) {
  if (String.fromCharCode(...app1.slice(0, 4)) !== "Exif") return 0;
  const t = app1.subarray(6), le = t[0] === 0x49;
  const r16 = o => le ? t[o] | t[o + 1] << 8 : t[o] << 8 | t[o + 1];
  const r32 = o => le ? (t[o] | t[o + 1] << 8 | t[o + 2] << 16 | t[o + 3] << 24) >>> 0 : (t[o] << 24 | t[o + 1] << 16 | t[o + 2] << 8 | t[o + 3]) >>> 0;
  const ifd = r32(4);
  if (ifd + 2 > t.length) return 0;
  for (let i = 0, n = r16(ifd); i < n; i++) {
    const e = ifd + 2 + i * 12;
    if (e + 12 > t.length) return 0;
    if (r16(e) === 0x0112) { const v = r16(e + 8); return v >= 1 && v <= 8 ? v : 0; }
  }
  return 0;
}
// An APP1 segment that holds only the Orientation
function exifTurn(v) {
  const body = [0x45, 0x78, 0x69, 0x66, 0, 0, 0x4d, 0x4d, 0, 42, 0, 0, 0, 8, 0, 1, 0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, v, 0, 0, 0, 0, 0, 0];
  return new Uint8Array([0xff, 0xe1, 0, body.length + 2, ...body]);
}
export function cleanJpeg(b) {
  if (b[0] !== 0xff || b[1] !== 0xd8) return null;
  const keep = [b.subarray(0, 2)];
  let o = 2, turn = 0;
  while (o + 4 <= b.length) {
    if (b[o] !== 0xff) return null;
    const m = b[o + 1];
    if (m === 0xff) { o++; continue; }
    if (m === 0xd9) { keep.push(b.subarray(o, o + 2)); break; }
    const len = be16(b, o + 2);
    if (len < 2 || o + 2 + len > b.length) return null;
    const body = b.subarray(o + 4, o + 2 + len);
    if (m === 0xda) { if (turn) keep.splice(1, 0, exifTurn(turn)); keep.push(b.subarray(o)); return cat(keep); }
    if (m === 0xe1) { turn = turn || orientation(body); }
    // JFIF (APP0) and the color profile (APP2 "ICC_PROFILE") stay; other APPn and comments go
    else if (m === 0xfe || (m >= 0xe3 && m <= 0xef) || (m === 0xe2 && String.fromCharCode(...body.slice(0, 11)) !== "ICC_PROFILE")) { /* dropped */ }
    else keep.push(b.subarray(o, o + 2 + len));
    o += 2 + len;
  }
  return null;
}
const DROP_PNG = new Set(["tEXt", "zTXt", "iTXt", "eXIf", "tIME"]);
export function cleanPng(b) {
  const keep = [b.subarray(0, 8)];
  let o = 8, end = false;
  while (o + 12 <= b.length) {
    const len = (b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]) >>> 0, type = String.fromCharCode(...b.subarray(o + 4, o + 8));
    if (o + 12 + len > b.length) return null;
    if (!DROP_PNG.has(type)) keep.push(b.subarray(o, o + 12 + len));
    o += 12 + len;
    if (type === "IEND") { end = true; break; }
  }
  return end ? cat(keep) : null;
}
export function cleanWebp(b) {
  const keep = [];
  let o = 12, vp8x = -1, pos = 12;
  while (o + 8 <= b.length) {
    const type = String.fromCharCode(...b.subarray(o, o + 4)), len = (b[o + 4] | b[o + 5] << 8 | b[o + 6] << 16 | b[o + 7] << 24) >>> 0, full = 8 + len + (len & 1);
    if (o + 8 + len > b.length) return null;
    if (type !== "EXIF" && type !== "XMP ") { if (type === "VP8X") vp8x = pos + 8; keep.push(b.subarray(o, Math.min(o + full, b.length))); pos += Math.min(full, b.length - o); }
    o += full;
  }
  if (!keep.length) return null;
  const out = cat([new Uint8Array(12), ...keep]);
  out.set(b.subarray(0, 4), 0); out.set(b.subarray(8, 12), 8);
  const n = out.length - 8; out[4] = n & 255; out[5] = n >> 8 & 255; out[6] = n >> 16 & 255; out[7] = n >>> 24;
  if (vp8x >= 0) out[vp8x] &= ~0x0c;
  return out;
}

// ---- Log archives: names inside a .zip or a .tar.gz ----
// Programs and scripts a computer could run on a double-click; a log needs none
const RUNS = /\.(exe|com|scr|pif|bat|cmd|msi|msix|msp|dll|cpl|ps1|psm1|vbs|vbe|js|jse|mjs|wsf|wsh|hta|lnk|url|reg|jar|app|dmg|pkg|apk|deb|rpm|run|sh|bash|zsh|command|desktop|appimage|iso|py|pl|rb|php|html?|svg|xhtml|docm|xlsm|pptm)$/i;
// A folder (its name ends in /) is checked for its path only; a file for its ending too
const badName = n => !n || (!/[\\/]$/.test(n) && RUNS.test(n)) || /(^|[\\/])\.\.([\\/]|$)/.test(n) || /^([\\/]|[A-Za-z]:)/.test(n);

function zipNames(b) {
  // The central directory's end, within the last 64 KB
  let e = -1;
  for (let i = b.length - 22; i >= Math.max(0, b.length - 65557); i--) if (b[i] === 0x50 && b[i + 1] === 0x4b && b[i + 2] === 5 && b[i + 3] === 6) { e = i; break; }
  if (e < 0) return null;
  const r16 = o => b[o] | b[o + 1] << 8, r32 = o => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
  const count = r16(e + 10), names = [];
  let o = r32(e + 16);
  if (count > 5000) return null;
  for (let i = 0; i < count; i++) {
    if (o + 46 > b.length || r32(o) !== 0x02014b50) return null;
    const nl = r16(o + 28), xl = r16(o + 30), cl = r16(o + 32);
    if (o + 46 + nl > b.length) return null;
    names.push(new TextDecoder().decode(b.subarray(o + 46, o + 46 + nl)));
    o += 46 + nl + xl + cl;
  }
  return names;
}
// Names in a .tar.gz, read as it unpacks: at most 200 MB unpacked, 5000 names
async function tarGzNames(b) {
  const names = [], LIMIT = 200 * 1048576;
  let buf = new Uint8Array(0), skip = 0, total = 0, longName = null, zeros = 0;
  const reader = new Blob([b]).stream().pipeThrough(new DecompressionStream("gzip")).getReader();
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      total += value.length;
      if (total > LIMIT || names.length > 5000) return null;
      let chunk = value;
      if (skip) { const s = Math.min(skip, chunk.length); skip -= s; chunk = chunk.subarray(s); }
      buf = buf.length ? cat([buf, chunk]) : chunk;
      while (!skip && buf.length >= 512) {
        const h = buf.subarray(0, 512);
        if (h.every(x => x === 0)) { zeros++; buf = buf.subarray(512); if (zeros >= 2) return names; continue; }
        zeros = 0;
        const str = (s, n) => new TextDecoder().decode(h.subarray(s, s + n)).replace(/\0.*$/s, "");
        const size = parseInt(str(124, 12).trim() || "0", 8);
        if (Number.isNaN(size)) return null;
        const type = String.fromCharCode(h[156]), pad = Math.ceil(size / 512) * 512;
        if (type === "L") {
          // A GNU long name: the next block holds it
          if (buf.length < 512 + pad) break;
          longName = new TextDecoder().decode(buf.subarray(512, 512 + size)).replace(/\0.*$/s, "");
          buf = buf.subarray(512 + pad); continue;
        }
        const prefix = str(345, 155);
        const full = longName || (prefix ? prefix + "/" : "") + str(0, 100);
        names.push(type === "5" && !full.endsWith("/") ? full + "/" : full);
        longName = null;
        if (type === "1" || type === "2") names.push("../link");  // links can point anywhere
        buf = buf.subarray(512);
        const s = Math.min(pad, buf.length); buf = buf.subarray(s); skip = pad - s;
      }
    }
  } catch { return null; }
  return names;
}
// null when the archive holds only log files; else the refusal's words
export async function archiveProblem(b, name) {
  let names = null;
  if (b[0] === 0x50 && b[1] === 0x4b) names = zipNames(b);
  else if (b[0] === 0x1f && b[1] === 0x8b) names = await tarGzNames(b);
  else return null;
  if (!names) return "That archive could not be read. Send the Download logs file as it came, or a .zip of the logs folder.";
  if (names.some(badName)) return "An archive of logs can hold only log files: this one has a program, a script or a path outside its folder.";
  return null;
}
