// SPDX-License-Identifier: GPL-3.0-only
// Stills of the exact sandboxed installer fixtures shown by the docs.
"use strict";
const { chromium } = require("playwright");
const fs = require("node:fs");
const path = require("node:path");
const { pathToFileURL } = require("node:url");

// Pause the fixture's clock. Run each successive frame without waiting in
// real time. Nothing here changes the drawings, game rules or scene scripts.
function setupClock() {
  let now = 100, next = 1, seed = 67;
  const frames = new Map(), timers = new Map();
  Math.random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296;
  performance.now = () => now;
  window.requestAnimationFrame = fn => { frames.set(++next, fn); return next; };
  window.cancelAnimationFrame = id => frames.delete(id);
  const timer = repeat => (fn, ms = 0, ...args) => {
    timers.set(++next, {fn,args,repeat,ms,due:now + ms});
    return next;
  };
  window.setTimeout = timer(false);
  window.setInterval = timer(true);
  window.clearTimeout = window.clearInterval = id => timers.delete(id);
  const started = new WeakMap();
  window.advance = async end => {
    await document.fonts.ready;
    await Promise.all([...document.images].map(img => img.decode()));
    const advanceCSS = /flow|extra/.test(location.pathname);
    for (let t=0; t<end; t+=40) {
      now += Math.min(40,end-t);
      for (const [id,timer] of [...timers]) {
        if (timer.due > now) continue;
        if (timer.repeat) timer.due += timer.ms;
        else timers.delete(id);
        timer.fn(...timer.args);
      }
      for (const [id,callback] of [...frames]) {
        if (frames.delete(id)) callback(now);
      }
      if (advanceCSS) for (const a of document.getAnimations()) {
        if (!started.has(a)) { started.set(a,now); a.pause(); }
        a.currentTime = now - started.get(a);
      }
      await Promise.resolve();
    }
  };
}

// Milliseconds into each program including its entrance.
const times = {
  "backhoe": 5640, "mech": 3340, wrecking: 6800, "turn/spin": 500, "turn/eat": 560,
  chef: 8000, sea: 11000, snow: 8200, xray: 10400, bowling: 8200, launch: 8900,
  ferris: 7800, hoops: 9000, train: 7400, hole: 8900, dots: 9700, f_saga: 12400, f_walk: 8800,
  f_rex: 11700, f_jet: 9700, f_fin: 10600, f_liner: 12000, f_synth: 11000, f_muttrix: 12500,
  "visit/abducted":13800, "visit/disco":17500, "visit/astronaut": 13500, "visit/tv":11600,
  "visit/giant":13500, "visit/wizard":14300, "visit/guard":13450, "visit/gnaw":17600,
  "visit/painter":12900, "visit/zoomies":2950, "visit/cannonball":3400, "visit/chase":5400,
  "visit/arcade":5300, "visit/ball":6100, "visit/pirate":6500,
  "visit/snowball":7800, "visit/fishing":9900, "visit/pounce":20800, "visit/spooked":21700,
  "visit/scratch":21700, "visit/balloon":4900, "visit/robo":14900, "visit/peek":14500,
  "visit/peekaboo":1100, "visit/nap":15200, "visit/ninja":2950,
  steal: 2640, hang: 4560, juggle: 5260, boing: 3280, foam: 7500, shake: 4500,
  "extra/wagon":2300, "extra/lock":3300, "extra/reseat":1900, "extra/handheld":3350,
  "visit/trampoline":7500, "extra/size":2490, "extra/doctor":6900, "extra/detective":3750, "extra/wave":1590,
  "extra/drops":2300, "extra/level1":1600, "extra/level2":1500, "extra/level3":4750,
  "extra/leveloff":1650, "extra/return":4700, "extra/eject":5400, "extra/takeaway":5350, "extra/digup":5300,
  "visit/press":16540, "visit/shove":14700, "visit/zap":16900, "visit/bury":16100,
  "visit/ricochet":4700, "visit/airlift":5300, "visit/raincloud":9000,
  "extra/done":380, "extra/failed":2400, "extra/stopped":2400,
  "marquee/scroll": 1300, "marquee/hold": 2650, "marquee/join": 5600, "marquee/fade": 3100
};
const defaults = {
  Shows: 5700, Visits: 10300, Tricks: 3500, Discoveries: 4300, Games: 7000,
  Movies: 6500, TV: 5500, Progress: 3900
};

// Small characters travel around the controls. Frame their action at
// thumbnail size. Other programs, including the films, use the full stage.
function framing({group,key}) {
  const crop=(x,y,width) => {
    const height=width*31/48;
    return {x:Math.round(Math.max(0,Math.min(960-width,x-width/2))),
            y:Math.round(Math.max(0,Math.min(620-height,y-height/2))),
            width,height,scale:480/width};
  };
  if(key==="mech") return crop(420,490,528);
  if(key==="backhoe") return crop(436,472,672);
  if(key==="marquee/join") return crop(750,510,480);
  if(key==="marquee/fade") return crop(480,540,288);
  if (group === "Marquee") return {x:240,y:310,width:480,height:310,scale:1};
  if (!["Visits","Tricks","Discoveries"].includes(group)) return null;
  const visit = group === "Visits";
  if (visit) {
    const z = window.zVisits.Z;
    if (!z) return null;
    const base = Math.max(...window.zVisits.things.filter(t => t.k === "pic").map(t=>t.bot));
    const wide=["visit/abducted","visit/disco","visit/fishing","visit/giant","visit/arcade"];
    const span=wide.includes(key)?480:240;
    return crop(z.x, base - z.h - 24 * (z.k||1), span);
  }
  const canvases = document.querySelectorAll("canvas.fin-zy");
  let count=0,x=0,y=0;
  for (const c of canvases) {
    const box=c.getBoundingClientRect();
    if (!box.width || !box.height) continue;
    const pixels=c.getContext("2d").getImageData(0,0,c.width,c.height).data;
    for (let p=3;p<pixels.length;p+=4) {
      if (pixels[p]<190) continue;
      const i=(p-3)/4;
      x+=box.left+box.width*(i%c.width)/c.width;
      y+=box.top+box.height*Math.floor(i/c.width)/c.height;
      count++;
    }
  }
  if(!count) return null;
  return crop(x/count,y/count,432);
}

async function main(folder, subset) {
  if (!folder) throw Error("Usage: node posters.cjs DOCS_DIRECTORY [PROGRAM ...]");
  const source = path.resolve(folder,"installer");
  const dest = path.resolve(folder,"posters");
  fs.mkdirSync(dest,{recursive:true});
  const data = fs.readFileSync(path.join(source,"data.js"),"utf8");
  const payload=data.match(/"theater":(\{.*\})\} \};/);
  if (!payload) throw Error("No installer programs in data.js");
  const groups = JSON.parse(payload[1]);
  const jobs = Object.entries(groups).flatMap(([group, acts])=>acts.map(([key])=>({group,key})))
    .filter(job=>!subset.length||subset.includes(job.key));
  const browser = await chromium.launch({headless:true,executablePath:process.env.CHROME});
  const work = [...jobs];
  let done=0;
  const errors = [];
  async function worker() {
    const page = await browser.newPage({viewport:{width:960,height:620}, reducedMotion:"no-preference"});
    const cdp = await page.context().newCDPSession(page);
    await page.addInitScript(setupClock);
    let active;
    page.on("pageerror",e=>errors.push(active+" "+e.message));
    page.on("console",e=>{if(e.type()==="error") errors.push(active+" "+e.text().slice(0,180));});
    while(work.length) {
      const {group,key}=work.shift();
      active=key;
      const flow = /^(turn|marquee)\//.test(key);
      const stage = key.startsWith("extra/")?"extra":flow?"flow":"stage";
      const height = 620;
      const time = times[key] ?? defaults[group];
      if (!time || !/^[\w/-]+$/.test(key)) throw Error("Unknown program: "+key);
      await page.setViewportSize({width:960,height});
      const url=pathToFileURL(path.join(source,stage+".html"));
      url.searchParams.set("clip",key);
      await page.goto(url.href);
      await page.evaluate(ms=>window.advance(ms),time);
      const clip=await page.evaluate(framing,{group,key}) || {x:0,y:0,width:960,height,scale:.5};
      const shot=await cdp.send("Page.captureScreenshot",{format:"webp",quality:92,clip});
      fs.writeFileSync(path.join(dest,key.replaceAll("/","-")+".webp"),Buffer.from(shot.data,"base64"));
      if(++done%20===0 || done===jobs.length) console.log(done+"/"+jobs.length);
    }
    await page.close();
  }
  try {
    await Promise.all(Array.from({length:Math.min(4,jobs.length)},worker));
    if(errors.length) throw Error([...new Set(errors)].join("\n"));
  } finally { await browser.close(); }
}
module.exports={setupClock,times};
if (require.main===module) main(process.argv[2],process.argv.slice(3)).catch(e=>{console.error(e);process.exitCode=1;});
