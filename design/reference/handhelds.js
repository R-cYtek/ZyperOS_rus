// SPDX-License-Identifier: GPL-3.0-only
// Keep WebGL and all large payloads out of the rest of the documentation.
(() => {
  const media = path => (window.designRoot || "") + path;
  const base = media("handhelds/");
  const tr = (key, values = {}) => window.designText ? window.designText(key,values) :
    key.replace(/\{(\w+)\}/g, (whole,k) => values[k] ?? whole);
  const repo = "https://github.com/tarikbc/ZyperOS/blob/main/";
  const html = s => String(s).replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll('"', "&quot;");
  const text = (key, values) => html(tr(key, values));
  // Only the caller supplies HTML. Translators can move the link within a sentence.
  const sentence = (key, anchor) => text(key, {link:"@@link@@"}).replace("@@link@@", () => anchor);
  const locale = document.documentElement.lang || "en";
  const measure = new Intl.NumberFormat(locale, {maximumFractionDigits:2, useGrouping:false});
  const megabytes = new Intl.NumberFormat(locale, {minimumFractionDigits:2, maximumFractionDigits:2});
  const link = (file, label = file) => `<a class="source" target="_blank" rel="noopener" href="${repo}${html(file)}">${html(label)} ↗</a>`;
  const format = bytes => megabytes.format(bytes / 1e6) + " MB";
  const labels = {step:"Tutorial step", systems:"Home shelf", menu:"Menu panel", quick:"Quick Settings", "home-grid":"Home grid", "mp4":"Video", "nowplaying":"Now Playing",
    "nowplaying-cassette":"Cassette", "shelf-n64":"Nintendo 64 shelf", "shelf-snes":"SNES shelf",
    "cheevos-waiting":"Achievements", "gamemenu-shader":"Game menu shader", "controls-tab":"Controls",
    "controls-hotkeys":"Hotkeys", "topbar":"Top bar", "tour-home":"Tutorial", "tour-language":"Language"};
  const shotName = path => {
    const key = path.split("/").pop().replace(/-(dark|light)\.(png|webp)$/, "");
    const title = window.library.components?.find(c=>c.light===path||c.dark===path)?.name;
    return tr(title || labels[key] || (key[0].toUpperCase()+key.slice(1)).replaceAll("-", " ")) +
      " · " + tr(/-dark\.(png|webp)$/.test(path) ? "Dark" : "Light");
  };

  // Both galleries use the launcher's actual per-profile key images. The
  // logical name stays stable when the printed label changes (MENU → FN)
  // or the same control also opens MENU (MENU → R3).
  const glyphName = g => g.id === "DPAD" ? tr("D-pad") :
    g.id === g.label ? g.id : g.id + " → " + g.label;
  const glyphImage = (g, ink, on) => html(media(on ? g.focus : g[ink]));
  function keyGrid(device, ink, selected) {
    return `<div class="hh-keygrid" role="group" aria-label="${text("Button glyphs")}">${device.glyphs.map(g=>{
      const on = g.id === selected;
      const name = html(glyphName(g));
      return `<button type="button" data-cmd="${html(g.id)}" aria-pressed="${on}" aria-label="${name}" title="${name}">
        <img alt="" src="${glyphImage(g, ink, on)}"><span>${html(g.id)}</span></button>`;
    }).join("")}</div>`;
  }
  window.handheldKeys = {grid:keyGrid, name:glyphName, image:glyphImage};

  function load(name) {
    return new Promise((resolve, reject) => {
      const tag = document.createElement("script");
      tag.src = base + name + ".js";
      tag.onload = () => { tag.remove(); resolve(tag.parts); };
      tag.onerror = () => { tag.remove(); reject(new Error(tr("Missing viewer resource {name}",{name}))); };
      document.head.append(tag);
    });
  }

  // The modules ship with the installer. Resolve their imports in dependency
  // order so that opening the local HTML needs no server or CDN.
  let engine;
  async function renderer() {
    const modules = await load("engine"), urls = {};
    try {
      for (const [id, code] of Object.entries(modules)) {
        const source = code.replace(/ from (["'])([^"'\n]+)\1/g,
          (text, quote, path) => urls[path] ? " from " + quote + urls[path] + quote : text);
        urls[id] = URL.createObjectURL(new Blob([source], {type:"text/javascript"}));
      }
      return (await import(urls.studio)).mount;
    } finally {
      for (const url of Object.values(urls)) URL.revokeObjectURL(url);
    }
  }

  let drawingEngine, preferredMode = "model";

  // The launcher projects the actual model at each requested angle. It also
  // supplies a color-ID pass for selecting a key on any face.
  function drawingView(first, device, status) {
    const spec = device.drawing;
    const keys = first(".hh-keybank");
    const buttons = keys.querySelectorAll("button");
    const canvas = first(".hh-drawing"), ctx = canvas.getContext("2d");
    const select = first(".hh-control"), angle = first(".hh-angles");
    const zoom = first(".hh-pose input"), scale = first(".hh-pose output");
    const colors = first(".hh-drawing-colors");
    const modes = colors.querySelectorAll("button");
    const stage = first(".hh-desk");
    let active=false, disposed=false, engine, drag, frame=0;
    let yaw=spec.front, pitch=0, theme=document.documentElement.dataset.theme || "dark";

    function pixels(ids=false) {
      return engine._drawing(spec.index,canvas.width,canvas.height,yaw,pitch,
                             Number(theme==="dark"),Number(select.value),Number(zoom.value)/100,Number(ids));
    }
    function paint() {
      frame=0;
      if (!active || !engine || !canvas.clientWidth || !canvas.clientHeight) return;
      const k = Math.min(2,1024/Math.max(canvas.clientWidth,canvas.clientHeight));
      const w = Math.max(1,Math.round(canvas.clientWidth*k)), h = Math.max(1,Math.round(canvas.clientHeight*k));
      if (canvas.width!==w || canvas.height!==h) { canvas.width=w; canvas.height=h; }
      const ptr = pixels();
      const bytes = new Uint8ClampedArray(engine.HEAPU8.buffer,ptr,w*h*4);
      ctx.putImageData(new ImageData(bytes,w,h),0,0);
      angle.textContent = tr("{turn}° turn · {tilt}° tilt", {turn:Math.round(yaw), tilt:Math.round(pitch)});
      scale.textContent = zoom.value+"%";
    }
    function request() {
      if (active && !frame) frame=requestAnimationFrame(paint);
    }
    function turnTo(x,y) {
      yaw=Math.min(spec.right,Math.max(spec.left,x));
      pitch=Math.min(spec.pitch,Math.max(0,y));
      request();
    }
    let selected;
    function updateKeys() {
      const ink = active ? theme : document.documentElement.dataset.theme || "dark";
      keys.dataset.ink = ink;
      keys.querySelector("output").textContent = active && selected ? glyphName(selected) : "";
      buttons.forEach((button,i)=>{
        const glyph = device.glyphs[i], on = active && glyph === selected;
        const img = button.querySelector("img"), src = media(on ? glyph.focus : glyph[ink]);
        if (img.getAttribute("src") !== src) img.src = src;
        button.setAttribute("aria-pressed", String(on));
      });
    }
    function highlight(code, id, turn=true) {
      const key = spec.controls.find(c=>c.code===code);
      select.value = key ? String(key.code) : "-1";
      selected = key && (device.glyphs.find(g=>g.code===code && g.id===(id || key.label))
                     || device.glyphs.find(g=>g.code===code));
      updateKeys();
      if (turn && key) turnTo(key.yaw,key.pitch);
      else request();
    }
    function setTheme(value) {
      theme=value || "dark";
      stage.dataset.ink=active ? theme : "";
      updateKeys();
      for (const b of modes) b.setAttribute("aria-pressed",String(b.dataset.ink===theme));
      request();
    }
    const themeObserver = new MutationObserver(()=>setTheme(document.documentElement.dataset.theme));
    themeObserver.observe(document.documentElement,{attributes:true,attributeFilter:["data-theme"]});
    const resize = new ResizeObserver(request);
    resize.observe(canvas);
    for (const b of modes) b.onclick=()=>setTheme(b.dataset.ink);
    select.onchange=()=>highlight(Number(select.value));
    zoom.oninput=request;
    for (const b of first(".hh-pose").querySelectorAll("button")) b.onclick=()=>{
      const action=b.dataset.pose;
      if (action==="reset") { highlight(-1); zoom.value="100"; turnTo(spec.front,0); }
      if (action==="front") turnTo(0,0);
      if (action==="left") turnTo(spec.left,0);
      if (action==="right") turnTo(Math.min(52,spec.right),0);
      if (action==="back") turnTo(spec.right,spec.pitch);
      if (action==="top") turnTo(spec.front,spec.pitch);
    };
    canvas.onpointerdown=e=>{
      if (!engine || drag || !e.isPrimary || e.button!==0) return;
      drag={id:e.pointerId,x:e.clientX,y:e.clientY,moved:false};
      canvas.setPointerCapture(e.pointerId);
    };
    canvas.onpointermove=e=>{
      if (drag?.id!==e.pointerId) return;
      const dx=e.clientX-drag.x, dy=e.clientY-drag.y;
      if (!drag.moved && Math.hypot(dx,dy)<3) return;
      drag.moved=true;
      turnTo(yaw-dx*230/canvas.clientWidth,pitch+dy*95/canvas.clientHeight);
      drag.x=e.clientX; drag.y=e.clientY;
    };
    canvas.onpointerup=e=>{
      if (drag?.id!==e.pointerId) return;
      if (!drag.moved) {
        const r=canvas.getBoundingClientRect();
        pixels(true);
        const id=engine._pick((e.clientX-r.left)*canvas.width/r.width,(e.clientY-r.top)*canvas.height/r.height);
        highlight(id===Number(select.value)?-1:id, null, false);
      }
      drag=null;
    };
    canvas.onpointercancel=canvas.onlostpointercapture=e=>{if(drag?.id===e.pointerId) drag=null;};
    canvas.onkeydown=e=>{
      const step={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,1],ArrowDown:[0,-1]}[e.key];
      if (!step) return;
      e.preventDefault();
      turnTo(yaw+step[0]*(e.shiftKey?1:5),pitch+step[1]*(e.shiftKey?1:3));
    };
    async function show(value) {
      active=value;
      canvas.hidden=!active;
      first(".hh-pose").hidden=!active;
      first(".hh-drawing-options").hidden=!active;
      setTheme(theme);
      if (!active) return;
      status.textContent=tr("Loading the drawing…");
      try {
        engine = await (drawingEngine ||= load("drawing").then(factory=>factory()));
        if (!active || disposed) return;
        status.textContent=tr("Drag or use the arrow keys to rotate. Select a control to highlight it.");
        request();
      } catch (error) {
        if (active && !disposed) status.textContent=tr("The drawing could not load. The static drawings are below.");
        console.warn("Handheld drawing",error);
      }
    }
    function close() {
      active=false;
      disposed=true;
      cancelAnimationFrame(frame);
      themeObserver.disconnect();
      resize.disconnect();
    }
    return {show,close,highlight};
  }


  function layout(d, devices) {
    const body = d.size.map(v=>measure.format(v)).join(" × ") + " mm";
    const artwork = [
      [tr("Poster"), d.poster, d.model.replace(".glb", "-poster.webp")],
      [tr("Now Playing"), d.music, d.model.replace(".glb", "-music.png")],
      [tr("Thumbnail"), d.thumb, d.model.replace(".glb", "-thumb.png")],
      ...(d.drawings.desk ? [[tr("Desk mode"), d.drawings.desk, "src/device/deskface.c"]] : []),
    ];
    const menu = d.glyphs.find(g=>g.id==="MENU");
    const tutorial = Object.entries(d.drawings).filter(([key]) => key !== "desk").map(([key, path]) => {
      const [view, theme] = key.split("-");
      return [{front:tr("Front"),menu:glyphName(menu),shoulder:"L1"}[view] + " · " + tr(theme==="dark" ? "Dark" : "Light"), path, "src/tourdevice.c"];
    });
    function cards(set) {
      return set.map(([name, src, file],i) =>
        `<figure><a class="hh-art" href="${html(media(src))}" target="_blank" rel="noopener" aria-label="${text("Open {name}",{name})}"><img loading="lazy" src="${html(media(src))}" alt=""></a>
        <figcaption>${link(file,name)}</figcaption></figure>`).join("");
    }
    return `<div class="hh-title"><h1>${text("Handhelds")}</h1>
      <div class="hh-choose"><a data-hh-prev class="icon" aria-label="${text("Previous handheld")}">‹</a>
        <select aria-label="${text("Handheld")}">${devices.map(x=>`<option ${d.id===x.id?"selected":""} value="${x.id}">${html(x.name)}</option>`).join("")}</select>
        <a data-hh-next class="icon" aria-label="${text("Next handheld")}">›</a></div></div>
      <section class="hh-studio box">
        <div class="hh-left">
          <div class="hh-desk">
            <img class="hh-still" src="${html(media(d.poster))}" alt="${text("{name} poster",{name:d.name})}">
            <canvas class="hh-model" tabindex="0" aria-label="${text("{name}. Use the arrow keys to rotate.",{name:d.name})}"></canvas>
            ${d.drawing?`<canvas class="hh-drawing" hidden tabindex="0" aria-label="${text("Handheld drawing. Rotate with the arrow keys.")}"></canvas>`:""}
            <canvas class="hh-flat" hidden aria-label="${text("Desk drawing")}"></canvas>
          </div>
          <div class="hh-tools" aria-label="${text("3D view controls")}">
            <button type="button" data-hh="turn" aria-pressed="false">${text("Turn")}</button>
            <button type="button" data-hh="front">${text("Front")}</button>
            <button type="button" data-hh="back">${text("Rear view")}</button>
            <button type="button" data-hh="reset">${text("Reset")}</button>
            <label>${text("Zoom")}<input type="range" min="60" max="220" step="5" value="100"><output>100%</output></label>
          </div>
          ${d.drawing?`<div class="hh-tools hh-pose" hidden aria-label="${text("Drawing controls")}">
            <button type="button" data-pose="left">${text("Left")}</button>
            <button type="button" data-pose="front">${text("Front")}</button>
            <button type="button" data-pose="right">${text("Right")}</button>
            ${d.drawing.right>90?`<button type="button" data-pose="back">${text("Rear view")}</button>`:`<button type="button" data-pose="top">${text("Top")}</button>`}
            <button type="button" data-pose="reset">${text("Reset")}</button>
            <label>${text("Zoom")}<input type="range" min="60" max="220" step="5" value="100"><output>100%</output></label>
          </div>`:""}
          ${d.drawing?`<div class="hh-keybank">
            <div><h3>${text("Button glyphs")}</h3><output></output></div>
            ${keyGrid(d, document.documentElement.dataset.theme || "dark")}
            <div class="hh-key-links">${link("src/ds/button.c","ds_key_of()")} ${link("src/ui.c","ui_button()")}
              ${link("src/device/"+d.id+"_profile.c",d.id+"_profile.c")}</div>
          </div>`:""}
        </div>
        <div class="hh-spec">
          <h2>${html(d.name)}</h2>
          <div class="hh-tabs"><button type="button" data-hh-mode="model">3D</button>
            ${d.drawing?`<button type="button" data-hh-mode="drawings">${text("Drawings")}</button>`:""}
            ${d.drawings.desk ? `<button type="button" data-hh-mode="desk">${text("Desk")}</button>` : ""}
            <button type="button" data-hh-mode="poster">${text("Poster")}</button></div>
          <p class="hh-status" role="status">${text("Loading the model…")}</p>
          ${d.drawing?`<div class="hh-drawing-options" hidden>
            <div class="hh-tabs hh-drawing-colors" aria-label="${text("Drawing theme")}">
              <button type="button" data-ink="light">${text("Light")}</button><button type="button" data-ink="dark">${text("Dark")}</button>
            </div>
            <label>${text("Control")}<select class="hh-control"><option value="-1">${text("None")}</option>
              ${d.drawing.controls.map(k=>`<option value="${k.code}">${["Volume up","Volume down","D-pad"].includes(k.label) ? text(k.label) : html(k.label)}</option>`).join("")}
            </select></label>
            <div class="hh-angles"></div>
            <p>${text("Turn from {left}° to {right}°. Tilt up to {pitch}°.",d.drawing)}</p>
            ${link("src/tourdevice.c",tr("Drawing source"))}
          </div>`:""}
          <label class="hh-screen">${text("Screen")}<select class="hh-shots">${d.shots.map((s,i)=>`<option value="${i}">${html(shotName(s))}</option>`).join("")}</select></label>
          <a class="hh-capture" target="_blank" rel="noopener"><img alt=""></a>
          <dl><dt>${text("Body")}</dt><dd>${body}</dd>${d.panel?`<dt>${text("Panel")}</dt><dd>${d.panel.join(" × ")} px</dd>`:""}
            <dt>${text("Model")}</dt><dd>${link(d.model,format(d.bytes))}</dd>
            ${d.packed?`<dt>${text("Installer")}</dt><dd>${link(d.model.replace("/models/","/packed/"),format(d.packed))}</dd>`:""}
          </dl>
        </div>
      </section>
      <section><h2>${text("All handhelds")} <small>${devices.length}</small></h2>
      <div class="hh-devices">${devices.map(x=>`<a href="#handhelds/${x.id}" ${x===d?'aria-current="page"':""}>
        <img width="130" height="104" loading="lazy" src="${html(media(x.thumb))}" alt=""><span>${html(x.name)}</span></a>`).join("")}</div></section>
      <section><h2>${text("Product artwork")}</h2>
        <div class="hh-artwork">${cards(artwork)}</div>
        <p>${text("Use the model for visual reference.")} ${link("design/handhelds/models/README.md",tr("Model notes and dimensions"))}</p>
      </section>
      ${tutorial.length?`<section><h2>${text("Tutorial drawings")}</h2><div class="hh-artwork hh-tour">${cards(tutorial)}</div>
        <p>${sentence("The launcher draws the controls from {link}. The accent shows the active key.",link("src/device/"+d.id+"_model.c",d.id+"_model.c"))}</p></section>`:""}
      <section><h2>${text("3D renderer")}</h2>
        <p>${sentence("The website and installer use {link}.",link("site/pixel2.js",tr("the same camera and lighting")))}
          ${text("The eye sits 3.7 times the longest side from the center. One full turn takes 42 seconds.")}</p>
        <p>${link("installer/ui/vendor/three/LICENSE",tr("Three.js license"))}</p>
      </section>`;
  }

  window.mountHandhelds = (root, selected) => {
    const devices = window.library.devices;
    const d = devices.find(x=>x.id===selected) || devices[0];
    const i = devices.indexOf(d);
    root.innerHTML = '<div class="hh">' + layout(d, devices) + '</div>';
    const first = q => root.querySelector(".hh " + q);
    const canvas = first(".hh-model"), still = first(".hh-still"), flat = first(".hh-flat");
    const shots = first(".hh-shots"), shot = first(".hh-capture img");
    const status = first(".hh-status"), zoom = first("input"), turn = first('[data-hh="turn"]');
    const picker = first(".hh-choose select");
    const screen = document.createElement("canvas");
    const desk = new Image();
    const listeners = new AbortController();
    const on = (el, name, fn) => el.addEventListener(name, fn, {signal:listeners.signal});
    let alive = true, mode = "model", viewer, pending = 0, failed = false;
    const drawing = d.drawing ? drawingView(first,d,status) : null;
    let yaw = -.28, pitch = 0, spin = false, frame, last, visible = false, drag;
    first("[data-hh-prev]").href = "#handhelds/" + devices[(i+devices.length-1)%devices.length].id;
    first("[data-hh-next]").href = "#handhelds/" + devices[(i+1)%devices.length].id;
    picker.onchange = () => { location.hash = "handhelds/" + picker.value; };

    function drawDesk() {
      if (!desk.naturalWidth || !screen.width) return;
      flat.width = desk.naturalWidth;
      flat.height = desk.naturalHeight;
      const g = flat.getContext("2d");
      g.drawImage(desk,0,0);
      g.drawImage(screen,...d.display);
    }
    if (d.drawings.desk) {
      desk.onload = drawDesk;
      desk.src = media(d.drawings.desk);
    }

    async function setScreen() {
      const seq = ++pending;
      const path = d.shots[Number(shots.value)];
      const folder = d.id;
      const src = folder + "/" + path.split("/").pop();
      try {
        const img = new Image();
        img.src = window.designRoot ? media(path) : "data:image/png;base64," + await load(src);
        await img.decode();
        if (!alive || seq !== pending) return;
        shot.src = img.src;
        shot.alt = tr("{name} capture", {name:shotName(path)});
        shot.parentNode.href = media(path);
        shot.parentNode.title = path;
        screen.width = img.naturalWidth;
        screen.height = img.naturalHeight;
        screen.getContext("2d").drawImage(img,0,0);
        viewer?.screen();
        drawDesk();
      } catch (error) {
        if (alive && seq===pending) status.textContent = tr("The screen image could not load.");
      }
    }
    shots.onchange = setScreen;

    function draw() {
      viewer?.pose(yaw,pitch,Number(zoom.value)/100);
      first("output").textContent = zoom.value + "%";
    }
    function tick(now) {
      if (last) yaw += Math.min(50,now-last) * Math.PI / 21000;
      last = now;
      draw();
      frame = requestAnimationFrame(tick);
    }
    function schedule() {
      cancelAnimationFrame(frame);
      last = 0;
      if (spin && visible && !document.hidden && viewer) frame = requestAnimationFrame(tick);
    }
    function setSpin(on) {
      spin = on;
      turn.setAttribute("aria-pressed",String(spin));
      turn.textContent = tr(spin ? "Pause" : "Turn");
      schedule();
    }
    function change(next) {
      mode = next;
      setSpin(false);
      still.hidden = mode === "desk" || mode==="drawings" || (mode === "model" && !!viewer);
      canvas.hidden = mode !== "model";
      flat.hidden = mode !== "desk";
      first(".hh-tools").hidden = mode !== "model";
      first(".hh-tools").querySelectorAll("button,input").forEach(e => e.disabled = !viewer);
      root.querySelectorAll("[data-hh-mode]").forEach(b=>{
        b.setAttribute("aria-pressed",String(b.dataset.hhMode===mode));
        b.disabled = failed && b.dataset.hhMode==="model";
      });
      status.textContent = mode === "model" ? (viewer ? tr("Drag to rotate. Use the arrow keys for small turns.") : tr("Loading the model…")) :
        mode === "desk" ? tr("Desk mode uses the launcher’s flat drawing.") :
        failed ? tr("3D is unavailable. The poster and screen captures remain available.") : tr("The poster keeps its original screen.");
      first(".hh-screen").hidden=shot.parentNode.hidden=mode==="drawings";
      drawing?.show(mode==="drawings");
      if (viewer && mode==="model") { viewer.fit(); draw(); }
      if (!started && mode==="model") {
        started=true;
        openModel().catch(error=>{console.warn("Handheld viewer",error);fallback();});
      }
    }
    for (const b of root.querySelectorAll("[data-hh-mode]")) b.onclick = () => {
      preferredMode=b.dataset.hhMode;
      change(preferredMode);
    };
    if (drawing) first(".hh-keygrid").onclick = event => {
      const button = event.target.closest("button");
      if (!button) return;
      const key = d.glyphs.find(g=>g.id===button.dataset.cmd);
      const clear = button.getAttribute("aria-pressed")==="true";
      if (mode!=="drawings") {
        preferredMode="drawings";
        change(preferredMode);
      }
      drawing.highlight(clear ? -1 : key.code, key.id);
    };
    for (const b of first(".hh-tools").querySelectorAll("button")) b.onclick = () => {
      const action = b.dataset.hh;
      if (action==="turn") return setSpin(!spin);
      setSpin(false);
      yaw = action==="front" ? 0 : action==="back" ? Math.PI : -.28;
      pitch = 0;
      if (action==="reset") zoom.value = 100;
      draw();
    };
    zoom.oninput = draw;
    const clamp = value => Math.max(-1.48,Math.min(1.48,value));
    canvas.onpointerdown = e => {
      if (drag || !e.isPrimary || e.button!==0) return;
      setSpin(false);
      drag = {id:e.pointerId, x:e.clientX, y:e.clientY, yaw, pitch};
      canvas.setPointerCapture(e.pointerId);
    };
    canvas.onpointermove = e => {
      if (drag?.id!==e.pointerId) return;
      yaw = drag.yaw + (e.clientX-drag.x)*.009;
      pitch = clamp(drag.pitch + (e.clientY-drag.y)*.008);
      draw();
    };
    canvas.onpointercancel = canvas.onlostpointercapture = e => {if(drag?.id===e.pointerId) drag=null;};
    canvas.onkeydown = e => {
      const step = {ArrowLeft:[-.12,0],ArrowRight:[.12,0],ArrowUp:[0,-.12],ArrowDown:[0,.12]}[e.key];
      if (!step) return;
      e.preventDefault();
      setSpin(false);
      yaw += step[0]; pitch = clamp(pitch+step[1]);
      draw();
    };
    const observer = new IntersectionObserver(entries => {visible=entries.at(-1).isIntersecting; schedule();});
    const size = new ResizeObserver(()=>{if (viewer && mode==="model") viewer.fit();});
    observer.observe(canvas);
    size.observe(canvas);
    on(document,"visibilitychange",schedule);
    on(matchMedia("(prefers-reduced-motion: reduce)"), "change", () => setSpin(false));
    function fallback() {
      failed = true;
      if (alive) change(mode==="model" ? "poster" : mode);
    }
    let started=false;
    const picture = setScreen();
    async function openModel() {
      if (!window.WebGL2RenderingContext || !canvas.getContext("webgl2",{antialias:true,alpha:true})) return fallback();
      async function modelBytes() {
        if (window.designRoot) {
          const res = await fetch(media("library/handhelds/models/"+d.id+"-poster/asset.glb"));
          if (!res.ok) throw new Error("Model HTTP "+res.status);
          return res.arrayBuffer();
        }
        const payload = await load(d.id + ".glb");
        return (Uint8Array.fromBase64 ? Uint8Array.fromBase64(payload) :
          Uint8Array.from(atob(payload),c=>c.charCodeAt(0))).buffer;
      }
      const [mount, glb] = await Promise.all([engine ||= renderer(),modelBytes(),picture]);
      if (!alive) return;
      const view = await mount(canvas,{glb, studio:d.studio, screenSource:screen, interactive:false, turntable:false});
      if (!alive) return view.dispose();
      viewer = view;
      on(canvas,"webglcontextlost",fallback);
      change(mode);
    }
    change(preferredMode==="drawings" && drawing ? "drawings" : "model");
    return () => {
      alive = false;
      listeners.abort();
      size.disconnect();
      observer.disconnect();
      cancelAnimationFrame(frame);
      drawing?.close();
      viewer?.dispose();
      desk.onload = null;
    };
  };
})();
