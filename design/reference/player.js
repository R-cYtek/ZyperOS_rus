// SPDX-License-Identifier: GPL-3.0-only
// One timeline drives the preview grid, cover and frame inspector.
const Player = (() => {
  const clips = library.animations;
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  const cover = {width: 432, height: 120, frames: 240, ms: 80, egg: -1, kind: "clock"};
  const cape = new Image();
  cape.src = (window.designRoot || "") + "fly.png";
  let clock;
  ZyperClock().then(module => { clock = module; });

  function drawClock(canvas, item, frame) {
    if (!clock || !cape.naturalWidth) return false;
    const {width, height, egg, night, day, season, name} = item;
    const south = item.place === "maringa" || (item.place === "both" && item.south);
    const [month, date] = item.calendar || {may23: [5,23], easter: [4,5], october31: [10,31]}[day] ||
      {autumn: [10,8], winter: [1,8]}[season] || [6,8];
    const [hour, minute] = item.calendar ? [item.calendar[2], item.event === 16 ? 13 : 8] : item === cover ? [19, 9] : name === "Wave" ? [12,34] :
      name === "Wish" ? [11,11] : night ? [22, 8] : [10, 8];
    const ptr = clock._picture(egg, frame * item.ms, Number(!!south), month, date, hour, minute,
                               item.calendar && !item.event ? -1 : season === "winter" ? 4 : 0, width, item.event || 0);
    const ctx = canvas.getContext("2d");
    const pixels = new Uint8ClampedArray(clock.HEAPU8.buffer, ptr, width * height * 4);
    ctx.putImageData(new ImageData(pixels, width, height), 0, 0);
    if (item === cover) {
      ctx.imageSmoothingEnabled = false;
      const y = 11 + Math.round(Math.sin(frame * Math.PI / 24) * 2);
      ctx.drawImage(cape, frame % 6 * 39, 0, 39, 34, 291, y, 78, 68);
    }
    return true;
  }

  const napCells = new Map(library.assets.filter(a=>a.path.startsWith("design/pixel/zyper/"))
    .map(a=>[a.path.split("/").pop().split(".")[0],a]));
  function drawNap(canvas, clip, frame) {
    const g = canvas.getContext("2d");
    const layers = window.zyperNap(library.nap, frame*clip.ms, true, name=>ZYPER_TOKENS.motion[name].ms);
    const body = napCells.get(layers[0][0]);
    const x = Math.round((canvas.width-body.width)/2-3);
    const y = Math.round((canvas.height-body.height)/2+1);
    g.clearRect(0,0,canvas.width,canvas.height);
    for (const [key,dx,dy,alpha] of layers) {
      const {drawing,palette} = napCells.get(key);
      g.globalAlpha=alpha;
      drawing.forEach((row,j)=>{
        for(let i=0;i<row.length;i++) if(row[i]!==".") {
          g.fillStyle=palette[row[i]];
          g.fillRect(x+i+dx,y+j+dy,1,1);
        }
      });
    }
    g.globalAlpha=1;
    return true;
  }

  function duration(clip) {
    return clip.times ? clip.times.reduce((a, b) => a + b, 0) : clip.ms * clip.frames;
  }

  function frameAt(clip, ms) {
    if (!clip.times) return Math.min(clip.frames - 1, Math.floor(ms / clip.ms + 1e-9));
    for (let i = 0; i < clip.frames; i++) {
      if (ms < clip.times[i]) return i;
      ms -= clip.times[i];
    }
    return clip.frames - 1;
  }

  function seek(player, frame) {
    const {clip} = player;
    player.ms = clip.times ? clip.times.slice(0, frame).reduce((a,b) => a+b, 0) : frame * clip.ms;
    player.frame = -1;
    schedule();
  }

  const registered = new Map();
  const view = document.querySelector("#viewer");
  const observer = new IntersectionObserver(entries => {
    for (const entry of entries) {
      const p = registered.get(entry.target);
      if (p) p.visible = entry.isIntersecting;
    }
    schedule();
  });
  let running = !reduced.matches, speed = 1, request, last;
  function schedule() {
    if (!request) request = requestAnimationFrame(tick);
  }

  function tick(now) {
    request = null;
    const dt = Math.min(100, now - (last || now));
    last = now;
    let active = false;
    for (const p of registered.values()) {
      if (!p.visible || view.open !== p.modal) continue;
      const {canvas, clip} = p;
      const moving = !clip.still && (p.modal ? p.play : running) && !p.poster;
      if (moving && p.frame !== -1) {
        p.ms += dt * (p.modal ? p.speed : speed);
        const start = clip.loopFrom || 0;
        if (p.ms>=p.duration) p.ms=start+(p.ms-p.duration)%(p.duration-start);
      }
      const index = frameAt(clip, p.ms);
      if (index !== p.frame) {
        const draw = {nap: drawNap, clock: drawClock, motion: drawMotion, installer: drawInstaller}[clip.kind];
        if (draw(canvas, clip, index) === false) {
          active = true;
          continue;
        }
        p.frame = index;
        if (p.onframe) p.onframe(index);
      }
      if (moving) active = true;
    }
    if (active) schedule();
  }

  function refresh() {
    for (const canvas of registered.keys()) {
      if (!canvas.isConnected) {
        registered.delete(canvas);
        observer.unobserve(canvas);
      }
    }
    for (const canvas of document.querySelectorAll("canvas[data-clip]")) {
      if (registered.has(canvas)) continue;
      const clip = canvas.dataset.clip === "cover" ? cover : clips[+canvas.dataset.clip];
      const p = {canvas, clip, duration: duration(clip), modal: view.contains(canvas),
                 speed, play: running, poster: canvas.hasAttribute("data-poster")};
      registered.set(canvas, p);
      observer.observe(canvas);
      seek(p, Number(canvas.dataset.poster ?? (running ? 0 : clip.stillFrame ?? 0)));
    }
    schedule();
  }

  function toggle(play) {
    running = play;
    document.documentElement.classList.toggle("paused", !play);
    document.querySelectorAll('[data-action="toggle"]').forEach(b => {
      const label = window.designText(play ? "Pause animations" : "Play animations");
      b.setAttribute("aria-label", label);
      b.title = label;
      b.innerHTML = icon(play ? "pause" : "play");
      if (!b.classList.contains("icon")) b.append(window.designText(play ? "Pause all" : "Play all"));
    });
    schedule();
  }
  reduced.addEventListener("change", e => toggle(!e.matches));
  return {refresh, duration, seek, toggle, get: canvas => registered.get(canvas),
          get running() { return running; }, get speed() { return speed; },
          set speed(value) { speed = value; }};
})();
