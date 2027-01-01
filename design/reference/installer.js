// SPDX-License-Identifier: GPL-3.0-only
// Documents the desktop installer's art. The demo reads no user files.
(() => {
  const art = window.installerArt;
  let sprites, devices;
  function image(src) {
    const img = new Image();
    img.src = (window.designRoot || "") + "installer/" + src;
    return img;
  }

  // Use the same 60 × 78 box as intro.js for the handhelds' orbit.
  function sunrise(g, width, height, t) {
    devices ??= art.posters.map(id => image("3d/models/" + id + "-poster.webp"));
    if (t >= 4.3 && devices.some(img => !img.naturalWidth)) return false;
    const pads = devices.map(img => {
      const k = Math.min(60 / img.naturalWidth, 78 / img.naturalHeight);
      return {img, w: 60, iw: img.naturalWidth * k, ih: img.naturalHeight * k,
        at: Infinity, land: Infinity};
    });
    art.draw(g, width, height, t, null, {pads});
    return true;
  }

  window.drawInstaller = (canvas, item, index) => {
    const {width: w, height: h} = item;
    if (!item.intro && !item.guide) {
      sprites ??= image("sprites.png");
      if (!sprites.naturalWidth) return false;
    }
    const g = canvas.getContext("2d");
    g.save();
    g.setTransform(canvas.width / w, 0, 0, canvas.height / h, 0, 0);
    g.imageSmoothingEnabled = false;
    const t = index * item.ms / 1000;
    if (item.intro) {
      const ready = sunrise(g, w, h, t);
      g.restore();
      return ready;
    }
    g.clearRect(0, 0, w, h);
    if (item.guide) {
      art.guide[item.guide][1](g, t);
    } else if (item.pose) {
      const [sx, sy, sw, sh] = item.cells[index];
      if (item.skid) {
        // Enter from the left, decelerate in whole cells and stay planted.
        const f = index % 20;
        if (index >= 20) { g.translate(w, 0); g.scale(-1, 1); }
        const left = f < 8 ? Math.round(f * 5.5) : [44, 48, 51, 52][f - 8] ?? 52;
        g.drawImage(sprites, sx, sy, sw, sh, left, h - sh, sw, sh);
        if (f >= 8 && f <= 10) {
          const [u, v, a, b] = item.dust[f - 8];
          g.drawImage(sprites, u, v, a, b, 45 - (f - 8) * 3, 36 - (f - 8) * 2, a, b);
        }
      } else {
        g.drawImage(sprites, sx, sy, sw, sh, Math.floor((w - sw) / 2), h - sh, sw, sh);
      }
    } else {
      for (const [sx, sy, x, y, sw, sh, flip, alpha = 1] of art.layers[item.scene][index]) {
        g.globalAlpha = alpha;
        if (flip) g.scale(-1, 1);
        g.drawImage(sprites, sx, sy, sw, sh, flip ? -x - sw : x, y, sw, sh);
        if (flip) g.scale(-1, 1);
      }
    }
    g.restore();
    return true;
  };

  // Only the selected performance needs an iframe. Each uses a new sandbox
  // with sample controls, embedded artwork and no connection to a device.
  window.livePrograms = Object.entries(art.theater).flatMap(([group, programs]) =>
    programs.map(([key, name]) => {
      const category = key.split("/")[0];
      const extras = {wagon:"hoard", lock:"howto", reseat:"howto", handheld:"howto", size:"sizes"};
      const file = category==="extra" ? (extras[key.slice(6)] || "play") :
        {turn:"turn", marquee:"marquee", visit:"visits"}[category] || "play";
      const demo = category==="extra" ? "extra" : ["turn","marquee"].includes(category) ? "flow" : "stage";
      const height = 620;
      return {group, name, key, demo, width:960, height, path:"installer/ui/" + file + ".js",
              src:"posters/" + key.replaceAll("/", "-") + ".webp"};
    }));

  window.playProgram = (host, item) => {
    const frame = document.createElement("iframe");
    frame.title = window.designText(item.name);
    frame.tabIndex = -1;
    frame.inert = true;
    frame.setAttribute("sandbox", "allow-scripts");
    frame.width = item.width;
    frame.height = item.height;
    frame.src = (window.designRoot || "") + `installer/${item.demo}.html?clip=${encodeURIComponent(item.key)}`;
    host.style.aspectRatio = item.width + "/" + item.height;
    host.replaceChildren(frame);
    const resize = new ResizeObserver(() => {
      frame.style.transform = `scale(${host.clientWidth / item.width})`;
    });
    resize.observe(host);
    return () => {resize.disconnect();frame.remove();};
  };
})();
