// SPDX-License-Identifier: GPL-3.0-only
"use strict";
const $ = (selector, parent = document) => parent.querySelector(selector);
const $$ = (selector, parent = document) => [...parent.querySelectorAll(selector)];
if(location.protocol==="file:") {
  const offline=document.createElement("script");
  offline.src="offline.js";
  document.head.append(offline);
}
const main = $("#content"), viewer = $("#viewer"), finder = $("#finder");
const T = window.ZYPER_TOKENS, {assets, animations, rules, notes, desktop, sounds} = library;
const paths = {
  handhelds: "M4 5h16q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V7q0-2 2-2ZM8 8h8v8H8ZM4 12h2m-1-1v2m13-1h.2m1.5-2h.2",
  overview: "M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z",
  search: "M17 10.5a6.5 6.5 0 1 1-13 0 6.5 6.5 0 1 1 13 0ZM15.5 15.5 21 21",
  rules: "M12 6c-3-2-6-2-10-1v14q5-1.5 10 1 5-2.5 10-1V5q-5-1.5-10 1v14",
  colors: "M12 2a10 10 0 0 0 0 20q3 0 2-3t3-3q5 0 5-5a10 10 0 0 0-10-9ZM6.5 12h.4m1.3-4h.4m3.2-1.3h.4m3.2 1.7h.4m1 3.4h.4",
  typography: "M4 7V4h16v3M12 4v16M8 20h8",
  spacing: "M3 5v14m18-14v14M6 12h12M9 9l-3 3 3 3m6-6 3 3-3 3",
  motion: "M2 8h6m-7 4h4m-2 4h5M9 12a6 6 0 1 0 12 0 6 6 0 1 0-12 0",
  sounds: "M3 9h4l5-4v14l-5-4H3zM16 9q3 3 0 6m3-9q6 6 0 12",
  screens: "M2 4h20v14H2zM7 21h10M12 18v3",
  components: "M12 2l10 5-10 5L2 7zM2 12l10 5 10-5M2 17l10 5 10-5",
  assets: "M5 3h14q2 0 2 2v14q0 2-2 2H5q-2 0-2-2V5q0-2 2-2ZM3 17l5-5 4 4 4-5 5 5M10.5 8a1.5 1.5 0 1 1-3 0 1.5 1.5 0 1 1 3 0",
  animations: "M3 9h18v10q0 2-2 2H5q-2 0-2-2ZM3 9 2 5l18-3 1 4-18 3Zm4-5 3 4m3-5 3 4",
  installer: "M12 2v13m-5-5 5 5 5-5M4 15v4q0 2 2 2h12q2 0 2-2v-4",
  pipeline: "M4 4h6v6H4zM14 14h6v6h-6zM10 7h7v4m-3-3 3 3 3-3M14 17H7v-4m-3 3 3-3 3 3",
  guide: "M8 6l-6 6 6 6m8-12 6 6-6 6M14 4l-4 16",
  checklist: "M9 5h11M9 12h11M9 19h11M2 5l1.5 1.5L6 3.5M2 12l1.5 1.5 2.5-3M2 19l1.5 1.5 2.5-3",
  next: "m9 6 6 6-6 6", prev: "m15 6-6 6 6 6", arrow: "M4 12h16m-6-6 6 6-6 6",
  external: "M6 18 18 6M7 6h11v11", back: "M20 12H4m6-6-6 6 6 6",
  play: "M6 4l13 8-13 8Z", pause: "M7 5h2v14H7zM15 5h2v14h-2z", close: "M5 5l14 14M5 19 19 5",
  replay: "M3 4v6h6M3 10a9 9 0 1 1 2 8", sun: "M7 12a5 5 0 1 0 10 0 5 5 0 1 0-10 0M12 1v2m0 18v2M1 12h2m18 0h2M4 4l1.5 1.5m13 13L20 20M4 20l1.5-1.5m13-13L20 4",
  moon: "M21 13A9 9 0 1 1 11 3a7 7 0 0 0 10 10Z", menu: "M3 6h18M3 12h18M3 18h18",
  copy: "M9 9h12v12H9zM15 6V3H3v12h3", check: "m4 12 5 5L20 6",
  github: "M9 22v-4c-4 1-4.5-2-6-2.5m12 6.5v-4c0-1.3-.5-2-1-2.4 3.4-.4 6.5-1.7 6.5-6a5 5 0 0 0-1.5-3.7 4.9 4.9 0 0 0-.1-3.7c-1.7-.1-3.2.8-4 1.3a15 15 0 0 0-5.8 0C8 2.8 6.8 2.1 5 2.2a5 5 0 0 0 0 3.7A5 5 0 0 0 3.5 10c0 4 3 5.3 6.5 5.6A3.5 3.5 0 0 0 9 18"
};
function icon(id) {
  return `<svg class="ico" aria-hidden="true" viewBox="0 0 24 24"><path d="${paths[id]}"/></svg>`;
}
const esc = str => String(str).replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll(">", "&gt;").replaceAll('"', "&quot;");
// Keep IDs, asset keys and URLs stable. Translate only the words people read.
const mediaRoot = window.designRoot || "";
const embedded = !!mediaRoot;
const statusHost = $("#status").parentElement;
const viewText = window.designText = (key, values = {}) => {
  const labels = window.designLabels;
  const text = labels && Object.hasOwn(labels,key) ? labels[key] : key;
  return String(text).replace(/\{(\w+)\}/g, (whole,k) => Object.hasOwn(values,k) ? values[k] : whole);
};
const viewLabel = (text, values) => esc(viewText(text, values));
// Only the fixed links and code spans supplied by the page can add markup.
function viewRich(text, parts) {
  return viewLabel(text).replace(/\{(\w+)\}/g, (mark, key) => Object.hasOwn(parts, key) ? parts[key] : mark);
}
const titleCase = str => str[0].toUpperCase() + str.slice(1).replaceAll("-", " ");
const pageTitle = (title, text) => `<h1>${viewLabel(title)}</h1><p class="lead">${viewLabel(text)}</p>`;
const source = (path, label = path) => `<a class="source" target="_blank" rel="noopener" href="https://github.com/tarikbc/ZyperOS/blob/main/${esc(path)}">${label === path ? esc(path) : viewLabel(label)} ${icon("external")}</a>`;
const button = (action, symbol, label) => `<button class="icon" data-action="${action}" title="${viewLabel(label)}" aria-label="${viewLabel(label)}">${icon(symbol)}</button>`;
const copy = value => `<button class="copyValue" data-copy="${esc(value)}" title="${viewLabel("Copy {value}",{value})}">${esc(value)} ${icon("copy")}</button>`;
const navGroups = library.sections;
const pages = Object.assign({}, ...navGroups.map(([, group]) => group));
const pageLink = id => `<a href="#${id}">${icon(id)}${viewLabel(pages[id])}</a>`;
if (!embedded) $("#nav").innerHTML = navGroups.map(([title, group]) =>
  `${title ? `<h2>${viewLabel(title)}</h2>` : ""}${Object.keys(group).map(pageLink).join("")}`).join("");
$$("[data-icon]").forEach(el => el.innerHTML = icon(el.dataset.icon));
let theme = document.documentElement.dataset.theme || "dark", page, sub, audio, teardown, messageTimer;
const rule = name => rules.find(r => r.title.startsWith(name + " ") || r.title === name);
const ruleLink = name => {
  const r = rule(name);
  return `<a class="link" href="#rules/${r.id}">${viewLabel(r.title)} ${icon("next")}</a>`;
};
function related(...names) {
  return `<section class="links"><h2>${viewLabel("Related rules")}</h2>${names.map(ruleLink).join("")}</section>`;
}
function canvas(item, poster) {
  return `<canvas aria-hidden="true" data-clip="${animations.indexOf(item)}" width="${item.width}" height="${item.height}"
           ${poster !== undefined ? `data-poster="${poster}"` : ""}></canvas>`;
}

function overview() {
  const systems = ["Game Boy Color", "Game Boy Advance", "Super Nintendo"].map(n => animations.find(a => a.name === n));
  const runner = animations.find(a => a.group === "Zyper" && a.name === "Run");
  const art = `<div class="deviceArt">${systems.map(a => canvas(a, 0)).join("")}</div>`;
  const components = `<div class="buttonsArt"><span><b>A</b> ${viewLabel("Select")}</span><span><b>B</b> ${viewLabel("Back")}</span></div>`;
  const animation = `<div class="runArt">${[1,5,10].map(frame => canvas(runner, frame)).join("")}</div>`;
  const card = (id, art, description) => `<a href="#${id}" class="feature">
    <div class="sample" aria-hidden="true">${art}</div>
    <div class="featureText"><h3>${viewLabel(pages[id])} ${icon("arrow")}</h3><p>${viewLabel(description)}</p></div></a>`;
  const colors = T.look.accents;
  return `<div class="cover">
      <canvas aria-hidden="true" width="432" height="120" data-clip="cover"></canvas>
      <div class="intro"><h1>${viewLabel("Design system")}</h1>
        <p>${viewLabel("Build for ZyperOS with the same colors, components, and pixel art as the launcher and installer.")}</p>
        <div class="controls"><a class="primary" href="#guide">${viewLabel("Get started")} ${icon("arrow")}</a>
        <a class="secondary" href="#animations">${icon("play")} ${viewLabel("Animations")}</a></div>
      </div>${button("toggle", "pause", "Pause animations")}
    </div>
    <section><h2>${viewLabel("Library")}</h2><div class="features">
      ${card("components", components, "Menus, controls, and screen layouts")}
      ${card("assets", art, "Icons, handhelds, and pixel art")}
      ${card("animations", animation, "Scenes, loops, and individual frames")}
    </div></section>
    <section><h2>${viewLabel("Foundations")}</h2><div class="foundations">
      ${[["colors", `<div class="dots">${[0,2,4,5].map(i => `<i style="background:${colors[i].fill}"></i>`).join("")}</div>`],
          ["typography", "<strong>Aa</strong>"], ["spacing", '<div class="ruler"><i></i><i></i><i></i></div>'],
          ["motion",icon("motion")],["sounds",`<div class="wave">${[2,4,7,3,5,8,3,5,2].map(n => `<i style="height:${n*5}px"></i>`).join("")}</div>`]]
        .map(([key, image]) => `<a href="#${key}"><div aria-hidden="true">${image}</div>${viewLabel(pages[key])}</a>`).join("")}
    </div></section>
    <section class="callout"><img width="96" height="86" src="${mediaRoot}${library.devices[0].poster}" alt="">
      <div><h2>${viewLabel("Handhelds")}</h2><p>${viewLabel("Rotate each model and compare its controls, drawings, and screen layouts.")}</p></div>
      <a class="secondary" href="#handhelds">${viewLabel("Explore in 3D")} ${icon("arrow")}</a></section>
    <section class="callout">${canvas(animations.find(a => a.name === "Carry card"), 3)}
      <div><h2>${viewLabel("Installer")}</h2><p>${viewLabel("Compare desktop and Android controls. Play the opening scene and see how Zyper guides each step.")}</p></div>
      <a class="secondary" href="#installer">${viewLabel("Open installer guide")} ${icon("arrow")}</a></section>`;
}

// Each asset has one record. The system pictures are useful in both galleries.
const pictures = [...assets, ...animations.filter(a => ["Systems", "Folders"].includes(a.group))];
// Groups describe the action, regardless of which client supplied the frames.
const shortcuts = ["Shows", "Zyper", "Visits", "Stories", "Step guides", "Startup", "Clock", "Systems"];
const clipGroups = [...new Set([...shortcuts,"Effects","Clock skies and dates", ...Object.keys(installerArt.theater)])];
const clips = [...livePrograms, ...animations.filter(a => !a.still)].sort((a,b) => {
  const order = clipGroups.indexOf(a.group) - clipGroups.indexOf(b.group);
  return order || (a.group === "Zyper" ? a.name.localeCompare(b.name) : 0);
});
const records = [...new Set([...pictures, ...clips])];
const groups = list => [...new Set(list.map(a => a.group))];
// Cross-reference the actual scene layers, authored sprite sequences, and
// procedural drawing functions. An asset can appear in several performances.
const relatedMedia = new Map();
const animationID = a => a.demo ? a.key : a.pose ? "pose/"+a.pose : a.scene ? "scene/"+a.scene :
  a.guide ? "guide/"+a.guide : a.intro ? "sunrise" : null;
const byKey = new Map(clips.map(a=>[animationID(a),a]));
function associate(asset,clip) {
  if(!asset || !clip) return;
  for (const [item,other] of [[asset,clip],[clip,asset]]) {
    if (!relatedMedia.has(item)) relatedMedia.set(item,new Set());
    relatedMedia.get(item).add(other);
  }
}
for (const asset of assets) {
  for (const key of asset.programs || []) associate(asset,byKey.get(key));
  if (asset.path.startsWith("design/pixel/zyper/"))
    associate(asset,animations.find(a=>a.kind==="nap"));
  if (asset.path.startsWith("design/illustrations/zyper-side/"))
    associate(asset,animations.find(a=>a.path===asset.path));
}
function mediaShelf(item) {
  const linked=[...(relatedMedia.get(item)||[])];
  if(!linked.length) return "";
  const drawing=linked[0].src && !linked[0].demo;
  return `<section class="mediaShelf"><h3>${viewLabel(drawing?"Artwork in this animation":"Animations with this artwork")}<small>${linked.length}</small></h3>
    <div>${linked.map(a=>`<button data-associated="${records.indexOf(a)}">
      <span class="stage ${artClass(a)}">${visual(a,a.stillFrame || 0)}</span>${viewLabel(a.name)}</button>`).join("")}</div></section>`;
}
const titleOf = a => `${a.id || ""} ${viewText(a.name)} ${viewText(a.group)} ${viewText(a.description||"")} ${a.name.replaceAll(" ","")} ${a.group} ${a.scene || a.guide || a.key || ""} ${a.path} ${a.description || ""} ${[...(relatedMedia.get(a)||[])].map(x=>x.name).join(" ")}`;
const elapsed = item => (Math.round(Player.duration(item)) / 1000) + " s";
const match = (text, query) => query.toLowerCase().trim().split(/\s+/).every(word => text.toLowerCase().includes(word));
const speeds = value => `<select aria-label="${viewLabel("Playback speed")}" data-speed>${[.25,.5,1,1.5,2].map(s => `<option ${s===value ? "selected":""} value="${s}">${s}×</option>`).join("")}</select>`;
const filter = (placeholder, id = "filter") => `<label class="filter">${icon("search")}<input type="search" id="${id}" placeholder="${viewLabel(placeholder)}" aria-label="${viewLabel(placeholder)}"></label>`;
let shown = [], gallery = [], currentList = [], currentItem, currentPlayer;
function artClass(item) {
  return item.demo ? "livePoster" : item.pose === "scene-puff" ? "dust" : item.kind === "clock" || item.intro || item.group === "Startup" ? "bleed" :
    item.ground === "light" ? "paper" : item.ground === "dark" ? "black" : "";
}
function visual(a, poster) {
  if (a.kind) return canvas(a, poster);
  return `<img alt="" src="${mediaRoot}${esc(a.src)}" loading="lazy" class="${a.mask ? "mask" : ""} ${a.width <= 256 && a.group !== "Launcher glyphs" ? "pixel" : ""}">`;
}
function tile(a, animate) {
  const subtitle = a.demo ? icon("play") : animate ? elapsed(a) : `${a.width} × ${a.height}`;
  return `<button class="tile" data-record="${records.indexOf(a)}">
    <span class="stage ${artClass(a)}">${visual(a, animate ? undefined : 0)}</span>
    <span class="caption"><b>${viewLabel(a.name)}</b><small>${subtitle}</small></span>
  </button>`;
}
const noResults = `<p class="empty">${viewLabel("No matches. Try a shorter name or select another group.")}</p>`;
function galleryPage(animate) {
  gallery = animate ? clips : pictures;
  const title = animate ? "Animations" : "Assets & sprites";
  const desc = animate ? "Select a scene to play it. Use the arrow keys to switch scenes. Open a sprite loop to inspect each frame." :
    "Select a drawing to see its source, download it, and find the animations that use it.";
  const group = groups(gallery).find(g => g === sub);
  return `${pageTitle(title, desc)}
    ${animate ? "" : `<div class="packRow"><a class="primary" href="${mediaRoot}animation-art.zip" download>${icon("installer")} ${viewLabel("Download animation art")}</a><p>${viewLabel("{count} drawings and a source index",{count:assets.filter(a=>a.part).length})}</p><a class="inlineLink" href="#pipeline">${viewLabel("Asset pipeline")} ${icon("arrow")}</a></div>`}
    <div class="toolbar controls">
      ${filter(animate ? "Find an animation" : "Find an asset")}
      <select aria-label="${viewLabel("Group")}" id="group"><option value="">${viewLabel("All groups")} (${gallery.length})</option>
        ${groups(gallery).map(g => `<option value="${g}" ${g===group ? "selected":""}>${viewLabel(g)} (${gallery.filter(a => a.group===g).length})</option>`).join("")}
      </select>
      ${animate ? `<button class="secondary" data-action="toggle"></button>${speeds(Player.speed)}` :
        `<select aria-label="${viewLabel("Available format")}" id="format"><option value="">${viewLabel("All formats")}</option>
         <option value="svg">${viewLabel("SVG available")}</option><option value="raster">${viewLabel("No SVG")}</option>
         <option value="png">PNG</option><option value="webp">WebP</option><option value="glb">GLB</option>
         <option value="txt">${viewLabel("Pixel grid")}</option></select>`}
    </div>
    <div class="controls shortcuts">${animate ?
      `${shortcuts.map(g=>`<a href="#animations/${encodeURIComponent(g)}">${viewLabel(g==="Clock skies and dates"?"Skies and dates":g)}</a>`).join("")}` :
      `${["Machines","Vehicle parts","Props","Costumes","Zyper frames","Scene props","Handhelds","Brand"].map(g=>`<a href="#assets/${encodeURIComponent(g)}">${viewLabel(g)}</a>`).join("")}`}
      <span id="count" aria-live="polite"></span></div>
    <div id="gallery"></div>`;
}
function filterGallery() {
  const group = $("#group").value;
  const format = $("#format")?.value;
  shown = gallery.filter(a => {
    if(group && a.group!==group) return false;
    const files=assetIndex[a.id]?.files;
    if(format && (format==="raster" ? !!files?.svg : !files?.[format])) return false;
    return match([titleOf(a),viewText(a.name),viewText(a.group),a.description && viewText(a.description)].join(" "),$("#filter").value);
  });
  $("#count").textContent = viewText("{count} of {total}",{count:shown.length,total:gallery.length});
  const animate = page === "animations";
  $("#gallery").innerHTML = groups(shown).map(g => {
    const items = shown.filter(a => a.group===g);
    return `<section><h2>${viewLabel(g)}<small>${items.length}</small></h2>
      <div class="grid ${animate ? "clips" : "assets"}">${items.map(a => tile(a, animate)).join("")}</div></section>`;
  }).join("") || noResults;
  Player.refresh();
}
let stopProgram;
function programPlayback(item, start) {
  stopProgram?.();
  const host = $(".programStage",viewer);
  if (start) stopProgram=playProgram(host,{...item,name:viewText(item.name)});
  else host.innerHTML=visual(item);
  $("#livePlay").innerHTML=icon(start?"replay":"play")+viewLabel(start?"Replay":"Play");
  $("#liveStop").disabled=!start;
}
function formats(item) {
  const entry=assetIndex[item.id];
  if(!entry) return "";
  const links=Object.entries(entry.files).map(([key,rel])=>{
    const ext=rel.split(".").pop();
    const path=item.part && item.src.endsWith("."+ext) ? item.src : "library/"+rel;
    return `<a href="${mediaRoot}${esc(path)}" download="${entry.id.split("/").pop()}.${ext}" class="secondary" title="${viewLabel("Download {format}",{format:key.toUpperCase()})}">${icon("installer")} ${key==="atlas"?viewLabel("Atlas"):key.toUpperCase()}</a>`;
  }).join("");
  return `<div class="variants"><span>${viewLabel("Asset ID")}</span>${copy(entry.id)}
    <div class="controls">${links}</div></div>`;
}
function spriteSource(item) {
  if (!item.drawing) return "";
  const palette = Object.entries(item.palette).map(([symbol,value]) => {
    const color = value && value.startsWith("#") ? value : "var(--ink)";
    return `<button title="${viewLabel("Copy {value}",{value:value || symbol})}" data-copy="${esc(value || symbol)}"><i style="background:${color}"></i>
      <code>${esc(symbol)}</code> ${value ? esc(value) : viewLabel("Empty")}</button>`;
  }).join("");
  return `<details class="drawing"><summary>${viewLabel("Pixel source · {width} × {height} cells",{width:item.drawing[0].length,height:item.drawing.length})}</summary>
    <p>${viewLabel("Each character specifies one cell. A dot leaves a cell empty. The generator adds outlines for some drawings.")}</p>
    <div><pre>${esc(item.drawing.join("\n"))}</pre><div>${palette}</div></div>
    <button class="secondary" data-action="copyDrawing">${icon("copy")} ${viewLabel("Copy drawing")}</button></details>`;
}
function showRecord(item, list = shown) {
  stopProgram?.();
  stopProgram=null;
  const focusedAction = viewer.open && document.activeElement.dataset.action;
  viewer.classList.toggle("screenViewer",!!item.screenshot || !!item.demo);
  currentItem = item;
  currentList = list.includes(item) ? list : [item];
  const isClip = item.kind && !item.still;
  const idx = currentList.indexOf(item);
  const controls = `<div class="timeline">
    ${button("play", "play", "Play")} ${button("replay", "replay", "Replay")}
    <input type="range" aria-label="${viewLabel("Frame")}" min="0" max="${item.frames - 1}" value="0">
    <span id="position"></span>${speeds(Player.speed)}
    ${button("stepBack","prev","Previous frame")}${button("step","next","Next frame")}</div>`;
  statusHost.appendChild($("#status"));
  viewer.innerHTML = `<header><div><p>${viewLabel(item.group)}</p><h2 id="viewTitle">${viewLabel(item.name)}</h2></div>
    ${button("close","close","Close")}</header>
    ${item.demo ? `<div class="programStage" style="aspect-ratio:${item.width}/${item.height}"></div>
      <div class="controls liveControls">
      <button id="livePlay" data-action="livePlay" class="primary">${viewLabel("Play")}</button>
      <button id="liveStop" data-action="liveStop" class="secondary">${viewLabel("Stop")}</button>
      <span>${viewLabel("Live scene with sample controls and no sound")}</span></div>` :
      `<div class="large ${artClass(item)}">${visual(item)}</div>`}
    ${isClip ? controls : ""}
    <div class="details"><div class="controls"><b>${item.width} × ${item.height}</b>
      ${item.drawing ? `<span>${viewLabel("Pixel grid")}</span>` :
        item.src && !item.demo ? `<span>${item.src.split(".").pop().toUpperCase()}</span>` : ""}
      ${isClip ? `<span>${viewLabel("{count} frames",{count:item.frames})}</span><span>${elapsed(item)}</span>
        <span>${item.times ? viewLabel("Variable timing") : viewLabel("{time} ms per frame",{time:+item.ms.toFixed(2)})}</span>` : ""}
      ${item.place === "both" ? `<select id="place" aria-label="${viewLabel("Clock location")}"><option value="valley">${viewLabel("Valley")}</option><option value="maringa" ${item.south?"selected":""}>Maringá</option></select>` : ""}

      ${item.atlas && !item.id ? `<a class="secondary" href="${mediaRoot}${esc(item.atlas)}" download>${viewLabel("Sprite sheet")}</a>` : ""}
      ${item.screenshot || item.demo ? "" : `<button class="secondary" data-action="background">${viewLabel("Background")}</button>`}
    </div>
    ${item.intro ? `<p>${viewLabel("This excerpt ends before the controls appear.")}</p>` : ""}
    ${item.description ? `<p>${viewLabel(item.description)}</p>` : ""}
    ${formats(item)}
    <div class="sourceRow">${item.id==="media/microsd"
      ? `<a class="source" target="_blank" href="${mediaRoot}library/${assetIndex[item.id].files.cells}">${assetIndex[item.id].source} ${icon("external")}</a>`
      : source(item.path)} ${button("copyPath", "copy", "Copy path")}</div>
    ${item.model ? `<div class="sourceRow"><a class="primary" href="#handhelds/${item.model.split("/").pop().slice(0,-4)}">${viewLabel("Explore in 3D")} ${icon("arrow")}</a>${source(item.model,"Model source")}</div>` : ""}${spriteSource(item)}</div>
    ${mediaShelf(item)}
    ${currentList.length>1 ? `<footer>${button("prev","prev","Previous item")} ${idx+1} / ${currentList.length} ${button("next","next","Next item")}</footer>` : ""}`;
  if (!viewer.open) viewer.showModal();
  else ($('[data-action="' + focusedAction + '"]',viewer) || $('[data-action="close"]',viewer)).focus();
  viewer.scrollTop = 0;
  if(item.demo) programPlayback(item,!matchMedia("(prefers-reduced-motion: reduce)").matches);
  Player.refresh();
  currentPlayer = isClip && Player.get($("canvas", viewer));
  if (isClip) {
    currentPlayer.onframe = i => {
      $("#position").textContent = `${i + 1} / ${item.frames}`;
      $(".timeline input").value = i;
    };
    currentPlayer.onframe(0);
    play(currentPlayer.play);
  }
}
function play(value) {
  const b = $('[data-action="play"]',viewer);
  currentPlayer.play = value;
  b.title = viewText(value ? "Pause" : "Play");
  b.setAttribute("aria-label",b.title);
  b.innerHTML = icon(value ? "pause" : "play");
  Player.refresh();
}
function move(direction) {
  showRecord(currentList[(currentList.indexOf(currentItem) + direction + currentList.length) % currentList.length], currentList);
}
function frame(n) {
  play(false);
  Player.seek(currentPlayer, (n + currentItem.frames) % currentItem.frames);
}
viewer.onclose = () => {
  // A deep link can reopen the inspector before the previous close event arrives.
  if (viewer.open) return;
  if (/^#(assets|animations)\/(item|stage)\//.test(location.hash) || location.hash==="#assets/microsd")
    history.replaceState(null,"","#"+page);
  stopProgram?.();
  stopProgram=null;
  statusHost.appendChild($("#status"));
  viewer.replaceChildren();
  currentPlayer = null;
  Player.refresh();
};
viewer.oninput = e => {
  if (e.target.type === "range") frame(Number(e.target.value));
};
viewer.onchange = e => {
  if (e.target.matches("[data-speed]")) currentPlayer.speed = Number(e.target.value);
  if (e.target.id === "place") {
    currentItem.south = e.target.value === "maringa";
    currentPlayer.frame = -1;
    Player.refresh();
  }
};
viewer.onkeydown = e => {
  if (e.target.matches("input,select")) return;
  if (["ArrowLeft","ArrowRight"].includes(e.key)) {
    e.preventDefault();
    move(e.key === "ArrowLeft" ? -1 : 1);
  }
};

function colorPage() {
  const roles = {
    ground:"Screen background",surface:"Panels, cards, and bars",raised:"Keys, chips, and pressed buttons",
    edge:"Surface outline",track:"Empty part of a rail or bar",text:"Primary text","text-soft":"Available rows",
    "text-dim":"Secondary details",accent:"Focus and selection fills","on-accent":"Text on a focus fill",
    "accent-ink":"Progress, volume, and success marks",light:"Brightness",favorite:"Favorite heart",
    warning:"Errors, low battery, and data loss",ink:"Shadows and scrims",
    "store-games":"Storage for games","store-saves":"Storage for saves","store-art":"Storage for artwork"
  };
  return `${pageTitle("Color","Use the same role in both themes. Keep the original colors of console sprites and game covers.")}
    <section><h2>${viewLabel("Theme roles")}</h2><p>${viewLabel("The launcher starts in Light. Use the theme switch to compare both themes. Select a value to copy it.")}</p>
    <div class="palette"><div class="paletteRow"><b>${viewLabel("Role")}</b><b>${viewLabel("Light")}</b><b>${viewLabel("Dark")}</b></div>
      ${Object.keys(T.themes.dark.color).map(key => `<div class="paletteRow">
        <div><code>--${key}</code><p>${viewLabel(roles[key]||"")}</p></div>
        ${["light","dark"].map(t => {
          const value = T.themes[t].color[key];
          return `<button data-copy="${value}" title="${viewLabel("Copy {value}",{value})}"><i style="background:${value}"></i>${value}</button>`;
        }).join("")}</div>`).join("")}
    </div></section>
    <section><h2>${viewLabel("Player accents")}</h2><div class="swatches">${T.look.accents.map(a =>
      `<button data-copy="${a.fill}"><i style="background:${a.fill}"></i>${viewLabel(a.name)}<code>${a.fill}</code></button>`).join("")}</div></section>
    <section><h2>${viewLabel("Contrast and overlays")}</h2><p>${viewRich("Keep normal text at 4.5:1 or higher. Keep large text and marks at 3:1 or higher. Use {token} for small marks on the background.",{token:"<code>accent-ink</code>"})}</p>
    <div class="pair">${Object.values(T.themes).map(t=>`<div class="box" style="background:${t.color.ground};color:${t.color.text}">
      <h3>${viewLabel(t.name)}</h3>${viewLabel("Menu scrim {menu}% · Game scrim {game}%",{menu:Math.round(t.scrim.menu*100),game:Math.round(t.scrim.game*100)})}</div>`).join("")}</div></section>
    <section><h2>${viewLabel("Pixel palette")}</h2><p>${viewLabel("Use one character per cell. The Files app has its own palette. Open a sprite to inspect its drawing.")}</p>
      <div class="sourceRow">${source("design/pixel/palette.txt")} ${source("design/pixel/files/palette.txt")}</div>
      <div class="swatches pixelSwatches">${Object.entries(Object.assign({},...assets.filter(a=>a.palette && a.group!=="Files").map(a=>a.palette)))
        .filter(([,color])=>color?.startsWith("#")).map(([symbol,color])=>`<button data-copy="${color}">
          <i style="background:${color}"></i><code>${esc(symbol)}</code><code>${color}</code></button>`).join("")}</div>
      </section>${related("3.2","3.3","3.4","3.5","7.","10.1")}`;
}
function typePage() {
  return `${pageTitle("Typography","Use Lexend Regular for body text and SemiBold for emphasis. Give long labels room to scroll.")}
    <section><h2>${viewLabel("Type samples")}</h2>
    <label class="filter">${icon("typography")}<input id="sampleText" aria-label="${viewLabel("Sample text")}" placeholder="${viewLabel("Type a sample")}" maxlength="120"></label>
    <p class="fine">${viewLabel("Sizes use launcher units. The preview shows the type at one CSS pixel per unit.")}</p>
    ${Object.entries(T.type).map(([k,v])=>`<div class="typeRow">
      <div>${copy(tokenName("type", k))}<p>${v.weight} · ${viewLabel("{value} units",{value:v.px})}</p></div>
      <div class="typeExample" style="font-weight:${v.weight==="Regular"?400:600};font-size:${v.px}px" data-sample="${k.includes("clock") ? "10:08" : "ZyperOS"}">${k.includes("clock") ? "10:08" : "ZyperOS"}</div>
      <p>${esc(notes[k] || "")}</p></div>`).join("")}</section>
    <section class="links"><h2>${viewLabel("Fonts")}</h2>
    ${[["menu.ttf","Lexend Regular"],["title.ttf","Lexend SemiBold"],["hand.ttf","Caveat"],["zh-menu.otf","Noto Sans SC"],["ja-menu.otf","Noto Sans JP"],["ko-menu.ttf","Noto Sans KR"],["ru-menu.ttf","Inter for Russian"]].map(([file,name]) =>
      `<div class="link">${viewLabel(name)} ${source("design/fonts/"+file,file)}</div>`).join("")}</section>
    ${related("4.","11.30","12.")}`;
}
const tokenName = (kind, key) => "DS_" + ({type:"TYPE_",motion:"MS_"}[kind] || "") + key.toUpperCase().replaceAll("-","_");
const dimensions = ["space","shape","layout"];
const tokens = [...dimensions,"motion","type"].flatMap(kind => Object.entries(T[kind]).map(([key,v]) =>
  ({kind,key,v,id:tokenName(kind,key),text:[kind,key,tokenName(kind,key),notes[key]].join(" ")})));
function tokenTable(kind) {
  return `<section class="tokenSection"><h2>${viewLabel(titleCase(kind)+" tokens")}</h2>
    ${tokens.filter(t=>t.kind===kind).map(({key,id,v,text}) =>
      `<div class="tokenRow" data-text="${esc(text.toLowerCase())}">
      <div>${copy(id)}<p>${esc(notes[key] || key)}</p></div>
      ${kind==="motion" ? `<span>${v.ms} ms<br><small>${v.curve==="-"?viewLabel("Hold"):v.curve}</small></span>
          <button class="ease" data-ease="${key}" title="${viewLabel("Preview {key} timing",{key})}" aria-label="${viewLabel("Preview {key} timing",{key})}"><i></i>${icon("play")}</button>` :
          `<span>${viewLabel("{value} units",{value:v})}</span><span data-units="${v}"></span>`}
      </div>`).join("")}</section>`;
}
function layoutPage(){
  return `${pageTitle("Spacing & shape","Start with the 8-unit grid. Use 4 units for fine adjustments. Keep text and marks at least 24 units from each edge.")}
    <section class="measure"><div class="blueprint"><div><span>800</span><i>56</i><b>72</b></div></div>
      <div><h2>${viewLabel("Menu geometry")}</h2>
        <p>${viewLabel("Center an 800-unit panel. Use 56 units of padding and 72 units per row. Keep 72 units between a label and its value.")}</p>
        <p>${viewLabel("Anchor each element to the canvas edges or center. The canvas can change with the display.")}</p>
        ${source("src/ds/layout.h")}</div></section>
    <div class="radii">${Object.entries(T.shape).filter(([key])=>key.startsWith("radius-")).map(([key,value]) =>
      `<span><i style="border-radius:${value}px"></i>${viewLabel(titleCase(key.slice(7)))} · ${value}</span>`).join("")}</div>
    <div class="controls toolbar">${filter("Filter spacing, shape, and layout tokens")}
      <select id="panel" aria-label="${viewLabel("Display conversion")}"><option value="0.625">Pixel 2 · 640 × 480</option><option value="1">Brick · 1024 × 768</option>
      <option value="0.789">Smart Pro · 1280 × 720</option><option value="0.682">R36S Plus · 720 × 720</option></select></div>
    <p class="fine">${viewLabel("The last column shows approximate panel pixels. Select a token to copy its C name.")}</p>
    <div id="tokenEmpty" hidden>${noResults}</div>
    ${dimensions.map(tokenTable).join("")}${related("2.","5.","6.","7.","Layout")}`;
}
function motionPage() {
  return `${pageTitle("Motion","Respond on the next frame. Start each movement at the current position. Let the next press change the destination.")}
    <section><div class="pair">${["out","in","turn","fade","follow"].map((key,i) => {
      const path = Array.from({length:61}, (_,j) => {
        const t=j/60, f=[1-(1-t)**5,t**3,t*t*(3-2*t),t,1-Math.exp(-t)][i];
        return `${j?"L":"M"}${j*2} ${62-f*60}`;
      }).join("");
      return `<div class="curve box"><svg viewBox="-2 0 124 64" aria-hidden="true"><path d="${path}"/></svg>
      <div><h3>${viewLabel(titleCase(key))}</h3><p>${viewLabel(["Arrival and focus","Exit and launch","Turn and reveal","Opacity","Tracking over one time constant"][i])}</p>
      <code>${["1 − (1 − t)⁵","t³","t²(3 − 2t)","t","1 − exp(−dt / τ)"][i]}</code></div></div>`;
    }).join("")}</div></section>
    <div class="controls toolbar">${filter("Find a duration or curve")}<a class="primary" href="#animations">${viewLabel("Animation gallery")} ${icon("arrow")}</a></div>
    <p class="fine">${viewLabel("Press Play to test a duration. The line shows elapsed time for a hold. The gallery shows the actual artwork.")}</p>
    <div id="tokenEmpty" hidden>${noResults}</div>${tokenTable("motion")}${related("8.","8.1","8.2","8.3")}`;
}
function soundPage(){
  const voices = Object.keys(T.sound.voices);
  const names = [...new Set(sounds.map(s=>s.split("/")[1]))];
  return `${pageTitle("Sound","Use one sound for each action. The launcher uses Wood by default. Compare the same cue across all three voices.")}
    <section><h2>${viewLabel("Interface sounds")}</h2>
    <div class="soundRow"><b>${viewLabel("Action")}</b>${voices.map(v=>`<b>${viewLabel(T.sound.voices[v].name)}</b>`).join("")}</div>
    ${names.map(file=>`<div class="soundRow"><span>${viewLabel(titleCase(file.split(".")[0]))}</span>${voices.map(v=>
      `<button class="icon" data-sound="${v}/${file}" aria-label="${viewLabel("Play {voice} {sound}",{voice:viewText(T.sound.voices[v].name),sound:viewText(titleCase(file.split(".")[0]))})}">${icon("play")}</button>`).join("")}</div>`).join("")}</section>
    <section>${source("design/tools/gensounds.py")} · ${source("design/audio-testing.md","Audio test guide")}</section>${related("9.")}`;
}

const components = library.components;
const componentURL = c => "#screens/" + encodeURIComponent(c.name);
const componentShots = components.flatMap(c => ["light","dark"].map(t=>({
  name: viewText(c.name) + " · " + viewText(T.themes[t].name), group: c.group, src: c[t], path: c.path,
  description: c.description, width:c.width, height:c.height, screenshot:true
})));
function screensPage(){
  const selected = components.find(c=>c.name===sub) || components[0];
  const i = components.indexOf(selected);
  const inGroup = components.filter(c=>c.group===selected.group);
  const neighbor = (step, label) => `<a class="icon" href="${componentURL(components[(i+components.length+step)%components.length])}" aria-label="${viewLabel(label)}" title="${viewLabel(label)}">${icon(step===1?"next":"prev")}</a>`;
  return `${pageTitle("Screens","Compare current launcher screens in Light and Dark. Select a screenshot to inspect it at full size.")}
    <div class="componentNav">
      <nav class="tabs" aria-label="${viewLabel("Screen group")}">${groups(components).map(g =>
        `<a href="${componentURL(components.find(c=>c.group===g))}" ${g===selected.group?'aria-current="page"':""}>${viewLabel(g)}</a>`).join("")}</nav>
      <div class="stepper">${neighbor(-1,"Previous screen")}<span>${i+1} / ${components.length}</span>${neighbor(1,"Next screen")}</div>
    </div>
    <div class="thumbs" aria-label="${viewLabel("{group} examples",{group:viewText(selected.group)})}">${inGroup.map(c=>`<a href="${componentURL(c)}" ${c===selected?'aria-current="page"':""}>
      <img src="${mediaRoot}${c[theme]}" alt=""><span>${viewLabel(c.name)}</span></a>`).join("")}</div>
    <section class="screenPair"><div class="sectionHead"><h2>${viewLabel(selected.name)}</h2>${source(selected.path)}</div>
      <p>${viewLabel(selected.description)}</p>
      <div class="pair">${["light","dark"].map((t,n)=> `<figure>
        <button data-screen="${i*2+n}" aria-label="${viewLabel("Enlarge {screen} in {theme}",{screen:viewText(selected.name),theme:viewText(T.themes[t].name)})}">
          <img alt="${viewLabel("{screen} in {theme}",{screen:viewText(selected.name),theme:viewText(T.themes[t].name)})}" width="1024" height="768" src="${mediaRoot}${selected[t]}">
        </button>
        <figcaption><b>${viewLabel(T.themes[t].name)}</b><span>${selected.width} × ${selected.height}</span></figcaption>
      </figure>`).join("")}</div>
      <p class="fine">${viewLabel("The host launcher draws these examples with sample data and the Pixel 2 profile.")}</p>
    </section>${related(selected.section,"13.","15.")}`;
}
function installerPage(){
  const intro = clips.find(a=>a.intro);
  const cards = assets.filter(a=>a.group==="Installer" && a.path.startsWith("installer/icons/"));
  shown = clips.filter(a=>a.kind==="installer");
  return `${pageTitle("Installer","Use the shared theme roles for desktop and Android. Use the installer sizes for controls and text.")}
    <section class="featureIntro">
      <button class="tile" data-record="${records.indexOf(intro)}"><span class="stage bleed">${canvas(intro,129)}</span>
        <span class="caption"><b>${icon("play")} ${viewLabel("Play Sunrise")}</b><small>${elapsed(intro)}</small></span></button>
      <div><h2>${viewLabel("From sunrise to setup")}</h2><p>${viewLabel("The opening preview ends before the controls take over. Open the shows to see Zyper move around sample controls.")}</p>
        <div class="controls"><a class="primary" href="#animations/Shows">${viewLabel("Live shows")} ${icon("arrow")}</a>
        <a class="secondary" href="#animations/Step%20guides">${viewLabel("Step animations")}</a></div></div>
    </section>
    <section><div class="sectionHead"><h2>${viewLabel("Action scenes")}</h2><button class="secondary" data-action="toggle"></button></div><p>${viewLabel("Each action has its own sequence. The layers use a 100 \u00d7 42 grid. Each frame lasts 70 ms.")}</p>
    <div class="grid clips">${clips.filter(a=>a.scene).map(a=>tile(a,true)).join("")}</div>
    <div class="controls shortcuts"><a href="#animations/Zyper">${viewLabel("All poses")}</a><a href="#assets/Scene%20props">${viewLabel("Scene props")}</a>
    ${source("installer/ui/zyper/scenes.json")}</div></section>
    <section><h2>${viewLabel("Installer icons")}</h2><div class="grid assets">${cards.map(a=>tile(a,false)).join("")}</div></section>
    <section><h2>${viewLabel("Controls and feedback")}</h2><div class="pair">${Object.values(T.themes).map(t=>`<div class="installerDemo" style="${Object.entries({...desktop,...t.color}).map(([k,v])=>"--"+k+":"+v).join(";")}">
      <h3>${viewLabel("Choose a card")}</h3><div>${visual(cards.find(a=>a.path.endsWith("sdcard.png")))}<span>microSD <small>64 GB</small></span>${icon("check")}</div>
      <p>${viewLabel(t.name)} · ${viewLabel("Sample selection")}</p></div>`).join("")}</div>
    <div class="prose"><ul>
      <li>${viewLabel("Use the accent for selection. Use warning for errors and actions that erase data.")}</li>
      <li>${viewRich("Move the next Android step up 4 dp in {move}. Use {quick} for the fill and progress bar.",{move:"<code>move</code>",quick:"<code>quick</code>"})}</li>
      <li>${viewRich("Scale a control to 98% in {press}. Use two hops when the card is ready.",{press:"<code>press</code>"})}</li>
    </ul></div></section>
    <section><h2>${viewLabel("Desktop values")}</h2>
    <p>${viewRich("Keep desktop and Android values together in the {table} table. Android uses sp for type and dp for geometry.",{table:"<code>INSTALLER</code>"})}</p>
    <div class="values">${Object.entries(desktop).map(([name,value])=>`<div>${copy("--"+name)}<span>${value}</span></div>`).join("")}</div>
    <div class="sourceRow">${source("installer/ui/style.css")} ${source("android/app/src/main/java/com/zyperos/installer/ui/Design.kt","Android Design.kt")} ${source("design/tools/designdef.py")}</div></section>${related("11.15","8.2")}`;
}
function rulePage(){
  const r = rules.find(r=>r.id===sub);
  if (r) {
    const i = rules.indexOf(r);
    const neighbor = (n,dir) => n ? `<a href="#rules/${n.id}">${icon(dir)} ${viewLabel(n.title)}</a>` : "";
    return `<a href="#rules" class="inlineLink">${icon("back")} ${viewLabel("All design rules")}</a>
      <article class="prose"><h1>${viewLabel(r.title)}</h1>${source("design/DESIGN.md#L"+r.line)}
      ${embedded && document.documentElement.lang!=="en" && !/^(1|13)\. /.test(r.title) ?
        `<p class="fine">${viewLabel("Machine translation")} · <a href="${mediaRoot}#rules/${r.id}" hreflang="en">${viewLabel("English original")}</a></p>` : ""}
      ${r.html}</article><div class="neighbors">${neighbor(rules[i-1],"prev")} ${neighbor(rules[i+1],"next")}</div>`;
  }
  return `${pageTitle("Design rules","Search the full design specification. Open a section for its rules, examples, and source line.")}
    <div class="toolbar controls">${filter("Find text in the design rules")}${source("design/DESIGN.md")}</div>
    <div id="ruleList"></div>`;
}
const searchRule = rules.map(r=>viewText(r.title)+" "+r.title+" "+r.html.replace(/<[^>]*>/g," ").replace(/\s+/g," "));
function filterRules() {
  const query = $("#filter").value.trim();
  const list = rules.filter((r,i)=>match(searchRule[i],query))
    .sort((a,b)=>Number(match(viewText(b.title),query))-Number(match(viewText(a.title),query)) || a.title.localeCompare(b.title,"en",{numeric:true}));
  $("#ruleList").innerHTML = `<p class="fine">${viewLabel("{count} sections",{count:list.length})}</p>` + (list.map(r=>
    `<a class="link" href="#rules/${r.id}">${viewLabel(r.title)} ${icon("next")}</a>`).join("") || noResults);
}
// Pages has a per-file limit. Join the binary parts in the browser only
// when requested. Individual variants never need the full download.
async function downloadLibrary(link) {
  if(link.ariaBusy==="true") return;
  link.ariaBusy="true";
  const original = link.innerHTML;
  try {
    const index = await fetch(link.href);
    if (!index.ok) throw Error(index.status);
    const names = await index.json(), parts=[];
    for (const name of names) {
      if (!/^library-[a-f0-9]{20}\.bin$/.test(name)) throw Error("Invalid file");
      link.textContent=`${viewText("Download library")} · ${parts.length+1}/${names.length}`;
      const response=await fetch(mediaRoot+name);
      if (!response.ok) throw Error(response.status);
      parts.push(await response.blob());
    }
    const a=document.createElement("a");
    a.href=URL.createObjectURL(new Blob(parts,{type:"application/zip"}));
    a.download="asset-library.zip";
    a.click();
    setTimeout(()=>URL.revokeObjectURL(a.href),60000);
  } catch (err) {
    notify(viewText("Download failed"));
  } finally {
    link.innerHTML=original;
    link.removeAttribute("aria-busy");
  }
}

function pipelinePage() {
  return `<h1>${viewLabel("Asset pipeline")}</h1>
    <div class="packRow"><a href="${mediaRoot}${library.chunkedDownload?"download.json":"asset-library.zip"}" data-library download class="primary">${icon("installer")} ${viewLabel("Download library")}</a>
      <a href="${mediaRoot}library/manifest.json" class="secondary" target="_blank">${viewLabel("Manifest")} ${icon("external")}</a>
      <a class="inlineLink" href="#assets/microsd">${viewLabel("microSD example")} ${icon("arrow")}</a>
      <a class="inlineLink" href="#assets/raster">${viewLabel("Assets without SVG")} ${icon("arrow")}</a></div>
    <article class="prose">${library.pipeline}</article>`;
}
function guidePage(){
  return `${pageTitle("Implementation","Start with the component closest to the screen you need. Add a shared part to src/ds/ if you need a new one.")}
    <div class="packRow"><a class="secondary" href="#pipeline">${viewLabel("Asset pipeline")} ${icon("arrow")}</a></div>
    <section><h2>${viewLabel("Choose a source")}</h2><div class="box routes">${[
    ["Colors, type, and motion","design/tools/designdef.py","make design"],
    ["Layout and components","src/ds/layout.h","make check-ds"],
    ["Pixel drawings","design/pixel/README.md","make check-pixelart"],
    ["System artwork","design/systems/original/pixel/README.md","make system-art"],
    ["Installer scenes","tools/installer-zyper-scenes.py","make check-installer-zyper"],
    ["UI sounds","design/tools/gensounds.py","make check-sounds"]
    ].map(([title,path,command])=>`<div><span><b>${viewLabel(title)}</b>${source(path)}</span>${copy(command)}</div>`).join("")}</div>
    </section>
    <section><h2>${viewLabel("Build a new screen")}</h2><div class="prose">
      <ol><li>${viewRich("Find the component in the {examples}. Check its dimensions in the {rules}.",{examples:`<a href="#screens">${viewLabel("launcher examples")}</a>`,rules:`<a href="#rules">${viewLabel("design rules")}</a>`})}</li>
      <li>${viewRich("Use {style} for style and {layout} for positions. Edit the generator to change a token.",{style:"<code>src/design.h</code>",layout:"<code>src/ds/layout.h</code>"})}</li>
      <li>${viewRich("Keep labels in {dir}. Check long text and focus in both themes.",{dir:"<code>res/strings/</code>"})}</li>
      <li>${viewRich("Run the checks for your change. Complete the {checklist}.",{checklist:`<a href="#checklist">${viewLabel("screen checklist")}</a>`})}</li></ol></div>
      <div class="sourceRow">${copy("make check-design check-design-export check-design-files")}</div>
    </section>
    ${related("13.","15.")}<section class="prose"><h2>${viewLabel("Generator reference")}</h2>${library.guide}</section>`;
}
const checks = [...rule("13.").html.matchAll(/<li>\[ \] (.*?)<\/li>/gs)].map(m => m[1]);
const completed = new Set();
function checklistPage() {
  return `${pageTitle("Screen checklist","Check each item before you submit a screen. This list keeps your progress until you reload the page.")}
    <div class="controls toolbar"><progress max="${checks.length}" value="${completed.size}"></progress><span id="progress"></span>
    <button class="secondary" data-action="clear">${viewLabel("Clear checks")}</button></div>
    <div class="checks">${checks.map((check,i)=>`<label><input type="checkbox" value="${i}" ${completed.has(i)?"checked":""}><span>${check}</span></label>`).join("")}</div>
    ${related("13.","14.","15.")}`;
}

function notify(text) {
  const status = $("#status");
  (viewer.open ? viewer : statusHost).appendChild(status);
  status.textContent = text;
  clearTimeout(messageTimer);
  messageTimer = setTimeout(()=>status.textContent="",2000);
}
async function clipboard(value, message) {
  try {
    await navigator.clipboard.writeText(value);
    notify(message || viewText("Copied {value}",{value}));
  } catch {
    window.prompt(viewText("Copy this value"),value);
  }
}
function stopAudio() {
  if (audio) {
    audio.pause();
    audio = null;
  }
  $$("[data-sound]").forEach(el=>el.innerHTML=icon("play"));
}
function previewSound(b) {
  const same = audio && audio.dataset.file === b.dataset.sound;
  stopAudio();
  if (same) return;
  const file = b.dataset.sound;
  audio = new Audio(mediaRoot+"sounds/"+file);
  audio.dataset.file = file;
  b.innerHTML = icon("pause");
  audio.onended = stopAudio;
  audio.play().catch(e => { if (e.name !== "AbortError") { notify(viewText("Cannot play {file}",{file})); stopAudio(); } });
}

const index = embedded ? [] : [
  ...Object.entries(pages).map(([id,name])=>[name,"Page",id]),
  ...library.devices.map(d=>[d.name,"Handheld","handhelds/"+d.id]),
  ...library.controls.map(c=>[c.title,"Component","components/"+c.key,c.symbol+" "+c.hint]),
  ...components.map(({name})=>[name,"Screens","screens/"+encodeURIComponent(name)]),
  ...rules.map((r,i)=>[r.title,"Rule","rules/"+r.id,searchRule[i]]),
  ...tokens.map(t=>[t.id,titleCase(t.kind),dimensions.includes(t.kind)?"spacing":t.kind==="type"?"typography":"motion",t.text]),
  ...Object.keys(T.themes.dark.color).map(key=>[key,"Color","colors"]),
  ...records.map((a,i)=>[a.name,a.group,i,titleOf(a)]),

  ...sounds.map(file=>[file,"Sound","sounds"])
];
function find(){
  const query = $("input", finder).value.trim();
  const list = query ? index.filter(([name,group,id,extra]) => match([name,group,viewText(name),viewText(group),extra].join(" "),query))
    .sort((a,b)=>Number(match(b[0],query))-Number(match(a[0],query))) : index.slice(0,Object.keys(pages).length);
  $("#results").innerHTML = list.map(([title,group,id]) => {
    const content = `<span>${viewLabel(title)}</span><small>${viewLabel(group)}</small>`;
    return typeof id === "number" ? `<button data-record="${id}">${content}</button>` :
      `<a href="${String(id).startsWith('/docs/') ? esc(id) : '#'+esc(id)}" data-term="${title.startsWith("DS_")?title:""}">${content}</a>`;
  }).join("") || noResults;
  $("#results").scrollTop=0;
}
function search() {
  $("input", finder).value="";
  find();
  finder.showModal();
}
if (finder) finder.oninput = find;
if (finder) finder.onkeydown = e => {
  if (e.key==="Enter" && e.target.matches("input")) {
    e.preventDefault();
    $("#results :is(a,button)")?.click();
  }
  if (e.key==="ArrowDown" || e.key==="ArrowUp") {
    e.preventDefault();
    const options = [$("input",finder), ...$$("#results>a,#results>button")];
    options[(options.indexOf(e.target)+(e.key==="ArrowDown"?1:-1)+options.length)%options.length]?.focus();
  }
};
function filterTokens() {
  let any = false;
  for (const s of $$(".tokenSection")) {
    for (const el of $$(".tokenRow",s)) el.hidden = !match(el.dataset.text,$("#filter").value);
    s.hidden = !$(".tokenRow:not([hidden])",s);
    any ||= !s.hidden;
  }
  $("#tokenEmpty").hidden=any;
}
function convert() {
  $$("[data-units]").forEach(el=>el.textContent=+(Number(el.dataset.units)*$("#panel").value).toFixed(2)+" px");
}
function progress(){
  $("progress").value=completed.size;
  $("#progress").textContent=viewText("{count} of {total} complete",{count:completed.size,total:checks.length});
}
function setTheme() {
  theme = theme==="light" ? "dark" : "light";
  document.documentElement.dataset.theme = theme;
  $("#theme").innerHTML = icon(theme==="light"?"moon":"sun");
  $("#theme").setAttribute("aria-label", viewText(theme==="light"?"Use dark theme":"Use light theme"));
  $(".brand img").src = theme==="light" ? "lockup-light.png" : "lockup.png";
  updateThumbnails();
}
function updateThumbnails() {
  $$(".thumbs img").forEach(img=>{
    const c=components.find(c=>componentURL(c)===img.parentElement.hash);
    if(c) img.src=mediaRoot+c[theme];
  });
}
if (embedded) new MutationObserver(() => {
  theme = document.documentElement.dataset.theme;
  updateThumbnails();
}).observe(document.documentElement,{attributes:true,attributeFilter:["data-theme"]});
function menu(open){
  if (embedded) return;
  document.body.classList.toggle("open",open);
  $(".top [data-action=menu]").setAttribute("aria-expanded",String(open));
  if(open) $("#nav [aria-current]").focus();
}
const actions = {
  search, theme:setTheme, menu:()=>menu(!document.body.classList.contains("open")),
  toggle:()=>Player.toggle(!Player.running), close:()=>viewer.close(),
  prev:()=>move(-1),next:()=>move(1), step:()=>frame(+$(".timeline input").value+1),
  stepBack:()=>frame(+$(".timeline input").value-1), play:()=>play(!currentPlayer.play),
  livePlay:()=>programPlayback(currentItem,true), liveStop:()=>programPlayback(currentItem,false),
  copyDrawing:()=>clipboard(currentItem.drawing.join("\n"),viewText("Copied drawing")),
  replay:()=>{frame(0);play(true);}, copyPath:()=>clipboard(assetIndex[currentItem.id]?.source || currentItem.path),
  background:()=>{
    const picture = $(".large",viewer);
    const bg = ["paper","black","pattern"];
    const i = bg.findIndex(name=>picture.classList.contains(name));
    picture.classList.remove(...bg);
    picture.classList.add(bg[(i+1)%bg.length]);
  },
  clear:()=>{completed.clear();$$(".checks input").forEach(c=>c.checked=false);progress();}
};
let term = "";
document.addEventListener("click",e=>{
  const b = e.target.closest("button,a");
  if (!b) {
    if (e.target===viewer || e.target===finder) {
      const box=e.target.getBoundingClientRect();
      if(e.clientX<box.left || e.clientX>box.right || e.clientY<box.top || e.clientY>box.bottom) e.target.close();
    }
    return;
  }
  const data=b.dataset;
  if(b.matches("[data-library]") && library.chunkedDownload) {
    e.preventDefault();
    downloadLibrary(b);
    return;
  }
  if(b.matches("a[download]") && window.localDownloads) {
    const path=b.getAttribute("href");
    if(localDownloads[path]) {
      e.preventDefault();
      const download=document.createElement("a");
      download.href=localDownloads[path];
      download.download=b.download || path.split("/").pop();
      download.click();
      return;
    }
  }
  if (b.matches("#skip, .skip[href='#content']")) {e.preventDefault();main.focus();return;}
  if (b.matches("a[href^='#'], #design-links a, [data-search-results] a") && b.pathname===location.pathname && b.hash!=="#content") {
    menu(false);
    if (finder?.open) { term=data.term||""; finder.close(); }
    if (location.hash===b.hash) render();
  }
  if (data.action) actions[data.action]();
  if (data.screen !== undefined) showRecord(componentShots[+data.screen],componentShots);
  if (data.copy) clipboard(data.copy);
  if (data.sound) previewSound(b);
  if (data.associated !== undefined) {
    showRecord(records[+data.associated],[...relatedMedia.get(currentItem)]);
  }
  if (data.record !== undefined) {
    const a=records[+data.record];
    if(finder?.open) {
      const list=$$("#results [data-record]").map(button=>records[+button.dataset.record]);
      finder.close();showRecord(a,list);
    } else showRecord(a,shown.includes(a)?shown:records.filter(item=>item.group===a.group));
  }
  if (data.ease) {
    const {ms,curve} = T.motion[data.ease];
    const dot=$("i",b);
    dot.getAnimations().forEach(a=>a.cancel());
    const frames=Array.from({length:61},(_,i)=>{
      const t=i/60;
      const f={out:1-(1-t)**5,in:t**3,turn:t*t*(3-2*t),follow:1-Math.exp(-t)}[curve] ?? t;
      return {transform:`translateX(${(b.clientWidth-46)*f}px)`};
    });
    dot.animate(frames,{duration:ms,fill:"forwards"});
  }
  if (b.matches("button.copy")) clipboard($("code",b.closest(".code")).innerText);
});
document.addEventListener("keydown",e=>{
  if (embedded) return;
  if (e.key==="Escape") menu(false);
  if (viewer.open || finder?.open || e.target.matches("input,select,textarea")) return;
  if (e.key==="/" || ((e.metaKey||e.ctrlKey) && e.key==="k")) {e.preventDefault();search();}
});
main.addEventListener("change",e=>{
  const input=e.target;
  if(input.id==="panel") convert();
  if(input.id==="format") {
    const group=$("#group").value;
    const suffix=group ? "/"+encodeURIComponent(group) : input.value==="raster" ? "/raster" : "";
    history.replaceState(null,"","#assets"+suffix);
    filterGallery();
    window.scrollTo(0,0);
  }
  if(input.id==="group") {
    const hash="#"+page+(input.value ? "/"+encodeURIComponent(input.value) : "");
    history.replaceState(null,"",hash);
    filterGallery();
    window.scrollTo(0,0);
  }
  if(input.matches("[data-speed]")) Player.speed=Number(input.value);
  if(input.matches(".checks input")) {
    if (input.checked) completed.add(+input.value); else completed.delete(+input.value);
    progress();
  }
});
main.addEventListener("input",e=>{
  const input=e.target;
  if(input.id==="sampleText") $$("[data-sample]").forEach(el=>el.textContent=input.value||el.dataset.sample);
  if(input.id==="filter") {
    if($("#gallery")) {filterGallery();window.scrollTo(0,0);}
    else if($("#ruleList")) filterRules();
    else filterTokens();
  }
});
function render() {
  teardown?.();
  teardown = null;
  stopAudio();
  if(viewer.open) viewer.close();
  let [key,part="",program=""] = location.hash.slice(1).split("/");
  try { sub = decodeURIComponent(part); } catch { sub = ""; }
  page=Object.hasOwn(pages,key)?key:"overview";
  // Preserve shared links to individual screens from the earlier gallery.
  if(page==="components" && components.some(c=>c.name===sub)) page="screens";
  if (!Object.hasOwn(pages,key) && library.guide.includes('id="'+key+'"') && key) page="guide";
  const nav = embedded ? "#design-links" : "#nav";
  $$(nav+" a[aria-current]").forEach(a=>a.removeAttribute("aria-current"));
  const active = $(nav+' a[href$="#'+page+'"]');
  active.setAttribute("aria-current","page");
  if (embedded) {
    const rail=active.closest(".books");
    if (active.offsetTop < rail.scrollTop || active.offsetTop+active.offsetHeight > rail.scrollTop+rail.clientHeight)
      rail.scrollTop=active.offsetTop-rail.clientHeight/2;
  }
  $("#current").textContent=viewText(pages[page]);
  document.title=viewText(page==="overview" ? "Design system" : pages[page])+" · ZyperOS";
  shown=[];
  const screens={overview, pipeline:pipelinePage, guide:guidePage, checklist:checklistPage, rules:rulePage, colors:colorPage,
    typography:typePage, spacing:layoutPage, motion:motionPage, sounds:soundPage,
    screens:screensPage, assets:()=>galleryPage(false), installer:installerPage,
    animations:()=>galleryPage(true)};
  if(page==="handhelds") teardown=mountHandhelds(main,sub);
  else if(page==="components") teardown=mountComponents(main,sub);
  else main.innerHTML=screens[page]();
  if(page==="screens") {
    const strip=$(".thumbs"), selected=$("[aria-current]",strip);
    strip.scrollLeft=selected.offsetLeft-(strip.clientWidth-selected.offsetWidth)/2;
  }
  if($("#gallery")) {
    if(page==="assets" && sub==="raster") $("#format").value="raster";
    filterGallery();
    if(sub==="item" && program) {
      const selected=page==="assets" ? pictures.find(a=>encodeURIComponent(a.id)===program.replace(/^pixel%2Fpad%2F(?=(down|doze|nap|zee)-)/i,"pixel%2Fzyper%2F")) :
        animations.find((a,i)=>String(i)===program && !a.still);
      if (selected) showRecord(selected,gallery);
    }
    if(page==="assets" && sub==="microsd") {
      const card=pictures.find(a=>a.id==="media/microsd");
      if(card) showRecord(card,[card]);
    }
  }
  if (page==="animations" && sub==="stage" && program) {
    const selected=livePrograms.find(a=>encodeURIComponent(a.key)===program);
    if (selected) showRecord(selected,clips);
  }
  if($("#panel")) convert();
  if($("#progress")) progress();
  if($("#ruleList")) filterRules();
  if (["spacing","motion","typography"].includes(page) && tokens.some(t=>t.id===sub)) term=sub;
  if(term) {
    if($("#filter")) { $("#filter").value=term; filterTokens(); }
    else $("[data-copy='"+term+"']")?.scrollIntoView({block:"center"});
  }
  if((!term || $("#filter")) && !(page==="components" && $(".dc-selected"))) window.scrollTo(0,0);
  term="";
  if (page==="sounds" || page==="colors") {
    const target = page==="sounds" ? $$("[data-sound]").find(b=>b.dataset.sound===sub) :
      $$(".paletteRow code").find(b=>b.textContent==="--"+sub);
    target?.scrollIntoView({block:"center"});
    target?.closest(".soundRow,.paletteRow")?.classList.add("located");
  }
  if (page==="guide" && (sub || key!=="guide")) {
    const heading = document.getElementById(key==="guide" ? sub : key);
    if (heading && main.contains(heading)) heading.scrollIntoView();
  }
  Player.refresh();
  Player.toggle(Player.running);
}
window.addEventListener("hashchange",render);
render();
