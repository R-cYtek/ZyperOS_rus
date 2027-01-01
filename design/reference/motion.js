// SPDX-License-Identifier: GPL-3.0-only
// Only request a sheet when a visible player needs it. A removed canvas
// releases its images. The browser can share the boot sheet across overlays.
(() => {
  const owners = new WeakMap();
  function picture(src) {
    const image = new Image();
    image.src = (window.designRoot || "") + src;
    return image;
  }

  function ready(image) {
    if (!image.complete) return false;
    if (!image.naturalWidth) throw new Error("Cannot load " + image.src);
    return true;
  }

  window.drawMotion = (canvas, item, index) => {
    let view = owners.get(canvas);
    if (!view || view.item !== item) {
      view = {item, sheet: picture(item.atlas)};
      if (item.overlay) {
        view.overlay = picture(item.overlay);
        view.bar = picture(item.bar);
      }
      owners.set(canvas, view);
    }
    if (!ready(view.sheet) || (view.overlay && (!ready(view.overlay) || !ready(view.bar)))) return false;
    const {width: w, height: h, cols, tiles} = item;
    const tile = tiles ? tiles[index] : index;
    const ctx = canvas.getContext("2d");
    ctx.imageSmoothingEnabled = false;
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.drawImage(view.sheet, tile % cols * w, Math.floor(tile / cols) * h, w, h,
      0, 0, canvas.width, canvas.height);
    if (view.overlay) {
      ctx.drawImage(view.overlay, 0, 0, canvas.width, canvas.height);
      const [x, y, width, height] = item.rect;
      const fill = Math.round(width * index / (item.frames - 1));
      if (fill) {
        const sx = canvas.width / w, sy = canvas.height / h;
        ctx.drawImage(view.bar, x, y, fill, height, x * sx, y * sy, fill * sx, height * sy);
      }
    }
    return true;
  };
})();
