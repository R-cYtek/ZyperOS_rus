// SPDX-License-Identifier: GPL-3.0-only
// Generate the installer's individual illustrations from the same local
// fixture as the animation stage. Only the in-memory copy exposes its art.
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const {chromium} = require("playwright");

// A few scenes declare local sprites inside their generators. Read the
// initializers from the stage without playing a randomly chosen routine.
function localArt(source) {
  function span(start, end) {
    const a = source.indexOf(start), b = source.indexOf(end, a + start.length);
    if (a < 0 || b < 0) throw Error("Missing drawing in play.js: " + start);
    return source.slice(a,b);
  }
  return [
    "const m = {beat:0, on:true, t:0, v:0};",
    "const P=()=>[0,0], " + span('C = ["#e8503a", "#f6b40f", "#5fc06a", "#7fb0ea", "#c08cf0"]', ", P = ") + ";",
    span("const gond = (g, i, back)", "\n"),
    span('const CAR = ["#c8402f"', "\n"),
    span("const skel = (q)", "\n"),
    span("const dial = (g, cx, cy", "\n"),
    span("const hat0 = (g, x, y", "\n"),
    span("const awn = (g, x, y", "\n"),
    "const sail" + span("ship = (g, x, y, a, k)", ", storm = (M, u)") + ";",
    span("const loco = mk(56,", ", track = [];") + ";",
    span("const duck = art(", ", o = add(") + ";",
    "const " + span("gold = mk(11,", ", hash = ") + ";",
    span("const BL = art(BALL), BB =", "\n") + ";",
    "const " + span("HRT = [art(", ", l = stuff()") + ";",
    span("const ship = (g, x, y, k, r)", "\n") + ";",
    span("const amp = (g, x, y)", "\n").trimEnd().replace(/,$/, ";"),
    "const " + span('CC = ["#ff5a4a",', ", cats = ") + ";",
    "const " + span('pal = ["#f08ab0",', ", N = Math.round") + ";",
  ].join("\n");
}

function extract() {
  // This function runs inside play.js's closure. Every function passed to
  // paint() is an existing layer. Anchor at the center, then trim only the
  // transparent margin. Keep the source canvas resolution for pixel drawings.
  const results = [], seen = new Map();
  function save(name, group, canvas, programs) {
    const w = canvas.width, h = canvas.height, g = canvas.getContext("2d");
    const pixels = g.getImageData(0,0,w,h).data;
    let left = w, top = h, right = -1, bottom = -1;
    for (let y=0; y<h; y++) for (let x=0; x<w; x++) {
      if (!pixels[(y*w+x)*4+3]) continue;
      left=Math.min(left,x); right=Math.max(right,x);
      top=Math.min(top,y); bottom=Math.max(bottom,y);
    }
    if (right<0) throw Error("Empty artwork: " + name);
    const c = document.createElement("canvas");
    c.width=right-left+1;
    c.height=bottom-top+1;
    c.getContext("2d").drawImage(canvas,-left,-top);
    const png = c.toDataURL().split(",")[1];
    if (!seen.has(png)) {
      const row = {name, group, width:c.width, height:c.height, path:"installer/ui/play.js", programs:[], png};
      results.push(row);
      seen.set(png, row);
    }
    const row = seen.get(png);
    row.programs = [...new Set(row.programs.concat(programs))].sort();
  }
  function paint(name, group, programs, draw, scale=2) {
    const c = document.createElement("canvas");
    c.width = c.height = 768;
    const g = c.getContext("2d", {willReadFrequently:true});
    g.imageSmoothingEnabled = false;
    g.translate(c.width/2,c.height/2);
    g.scale(scale,scale);
    draw(g);
    save(name,group,c,programs);
  }

  // Inspect the source generators, not their dispatch wrappers. One TV
  // program can refer to several drawings in different segments.
  const index = new Map();
  function addBody(key,fn) {
    const body = fn.toString().replace(/\/\/[^\n]*|\/\*[\s\S]*?\*\/|"(?:\\.|[^"\\])*"/g, " ");
    index.set(key, (index.get(key)||"") + "\n" + body);
  }
  for (const bank of [ACT,SHOW,GAMES,FIND,LIFE,MORE2,MORE3]) {
    for (const [key,fn] of Object.entries(bank)) if (ACT[key] && key!=="bees") addBody(key,fn);
  }
  for (const bank of [FILMS,FILMS2]) for (const [key,fn] of Object.entries(bank)) addBody("f_"+key,fn);
  for (const [key,,segments] of TVS) for (const part of segments) addBody("tv_"+key,TVC[part][1]);
  for (const [key,fn] of Object.entries(LIVE)) addBody("work/"+key,fn);
  addBody("extra/drops", drops);
  addBody("extra/doctor", doctor);
  addBody("extra/detective", detective);
  function uses(...names) {
    const re = new RegExp("\\b(?:" + names.join("|") + ")\\b");
    return [...index.keys()].filter(key => re.test(index.get(key)));
  }

  const props="Props", vehicle="Vehicle parts", people="Characters", kitchen="Kitchen";
  const music="Instruments", setting="Scenery", effects="Effects", transport="Vehicles";
  const diggers=["backhoe","extra/level3"], machines=["wrecking",...diggers];
  const mech=["mech"], chef=["chef"];
  const names = {
    track:["Crawler track",vehicle,machines], cab:["Cab",vehicle,machines],
    boom:["Boom",vehicle,diggers], wball:["Wrecking ball",vehicle,["wrecking"]],
    steel:["Mech arm",vehicle,mech], shin:["Mech shin",vehicle,mech],
    joint:["Arm joint",vehicle,[...machines,"mech"]], bucket:["Bucket",vehicle,diggers],
    torso:["Mech torso",vehicle,mech], pauldron:["Shoulder plate",vehicle,mech],
    fist:["Mech fist",vehicle,mech], foot:["Mech foot",vehicle,mech], dome:["Cockpit dome",vehicle,mech],
    stove:["Stove",kitchen,chef], counter:["Kitchen counter",kitchen,chef], pan:["Frying pan",kitchen,chef],
    cake:["Pancake",kitchen,chef], pepper:["Pepper mill",kitchen,chef],
    shark:["Shark",people,["sea"]], switch1:["Light switch",props,["lights"]],
    chest1:["Treasure chest",props,[]],
  };
  for (const [key,make] of Object.entries(ART)) {
    if (!names[key]) throw Error("Add a label and uses for ART." + key);
    const [name,group,programs] = names[key];
    let last;
    let step = 0;
    for (const c of [make()].flat()) {
      // The tracks hold every drawing for two frames.
      const stamp = c.toDataURL();
      if (stamp===last) continue;
      last=stamp;
      const suffix = key==="track" ? " " + (++step) : key==="stove" ? (++step===1?" off":" on") : "";
      save(name+suffix,group,c,programs);
    }
  }

  const hidden=["extra/done","extra/failed","extra/stopped"];
  // These drawings can also appear under a result tile.
  for (const [name,rows,...more] of [
    ["Bone",BONE,"dots","magic","work/bone"], ["Ball",BALL,"bricks","magic","f_visitor","f_silent"],
    ["Bug",BUG], ["Coin",COIN,"chest","platform","rage","boss"], ["Sock",SOCK,"magic"], ["Crumbs",CRUMB]
  ]) save(name,rows===BUG?people:props,art(rows),hidden.concat(more));
  for (const [key,name,picture] of [
    ["HEART","Heart",HEART],["MARK","Exclamation",MARK],["HUH","Question",HUH],["GOOD","Check",GOOD],
  ]) save(name,effects,picture,key==="GOOD"?["extra/level3"]:uses(key));
  save("Level one check",effects,plain1(CHECK8,9,1,"#14170f"),["extra/level1"]);
  for (const [name,c,group,programs] of [
    ["Firework",ROCK,props,["rocket"]],["Magnet",MAG,props,["magnet"]],
    ["Sponge",SPONGE,props,["wash"]],["Crab",CRAB,people,["sea"]],["Small pancake",CAKE,kitchen,[]],
    ["Small pepper shaker",PEP,kitchen,[]],["Duck",DUCK,people,["ducks"]],["Mole",MOLE,people,["mole"]],
    ["Small treasure chest",CHEST,props,["chest"]],["Small switch",SWI,props,[]],
    ["Clipboard",CLIP,props,["extra/doctor"]],["Magnifying glass",LENS,props,["extra/detective"]],
    ["Parachute icon",CHUTE,props,[]],["Boss bug",bugArt()[0],people,["boss"]],
    ["Boss bug hit",bugArt()[1],people,["boss"]],["Empty heart",HRT[1],effects,["boss"]],
    ["Bone paddle",BB,props,["bricks"]],["Bubble bath duck",duck,people,["foam"]],
    ["Gold bone",gold,props,["dash"]],["Steam locomotive",loco,transport,["train"]]
  ]) save(name,group,c,programs);
  const laundry = {paper:"Newspaper",bone:"Bone",hydrant:"Fire hydrant",sock:"Striped sock",shirt:"Shirt",
    pants:"Trousers",disk:"Disk",num:"Binary digits",bone2:"Counter bone",sock2:"Counter sock"};
  for (const [key,c] of Object.entries(A1)) {
    const program = ["paper","bone","hydrant"].includes(key) ? key : "sock";
    save(laundry[key],props,c,key==="num"?[]:["work/"+program]);
  }
  CART.forEach((c,i)=>save(["Blue","Lime","Coral","Purple","Gold"][i]+" cartridge",props,c,["extra/drops"]));
  FISH.forEach((c,i)=>save(["Coral","Yellow","Purple","Lime","Pink","Blue"][i]+" fish icon",people,c,uses("FISH")));

  const object = (name,fn,args=[],group=props,programs=uses(fn.name)) =>
    paint(name,group,programs,g=>fn(g,0,0,...args));
  object("Convertible",carF,[0,.25],transport);
  object("Jet",jetF,[0,.25],transport);
  object("Missile",missF,[0,.25],props);
  object("Off-road vehicle",jeepF,[1,.25],transport);
  object("Biplane",biF,[0,.25],transport);
  object("Ocean liner",linerF,[1,.25],transport);
  object("Fishing boat",boatF,[1,.25],transport);
  object("Bicycle",bmxF,[1,1,.25],transport);
  object("Vacuum cleaner",vacF,[1,.25],props);
  object("Patrol car",copF,[1,.25],transport);
  object("TV car",kitCar,[1,.25],transport);
  object("TV van",vanF,[1,.25],transport);
  object("Starfighter",ship,[1,0],transport,["f_saga"]);
  object("Sailing ship",sailship,[0,1],transport,["f_kraken"]);
  object("Tentacle",arm2,[84,.31,0],people,["f_kraken"]);
  object("Clock face",dial,[48,.6],props,["f_silent"]);
  object("Winter hat",hat0,[1,0],props,["f_silent"]);
  object("Striped awning",awn,[0],setting,["f_silent"]);
  paint("X-ray",effects,["xray"],skel);
  const ticketColors = ["Red","Yellow","Green","Blue","Purple"];
  C.forEach((_,i)=>paint(ticketColors[i]+" Ferris wheel car",transport,["ferris"],g=>{
    gond(g,i,true); gond(g,i,false);
  },1));
  CAR.forEach((_,i)=>paint(["Red","Blue","Green","Purple"][i]+" carousel car",transport,["carousel"],g=>{
    const at = {x:0,y:0,k:1};
    car(g,at,i,true); car(g,at,i,false);
  },1));
  object("Amplifier",amp,[],music,["rock"]);
  object("Platform pipe",PIPE,[60],props,["platform"]);
  object("Parachute",chuteF,[34,0,35]);
  object("Tennis ball",tball,[10]);
  object("Teeth",TEETH,[.12]);
  object("Cowboy hat",hatF,[1,1]);
  object("Black hat",hatF,[1,-1,"#2a2a2a"],props,["f_duel"]);
  object("Blue blade",saberF,[-.7,42,"#5fd0ff"]);
  object("Red blade",saberF,[-.7,42,"#ff4a4a"]);
  object("Card",cardF,[1]);
  object("Blue card",cardF,[1,1,"o"]);
  object("Card with a frown",cardF,[1,1,"mad"],props,["tv_late"]);
  object("White glove",gloveF,[],props);
  object("Violin bow",bowF,[0,40],music);
  object("Guitar",gtrF,[-.12,1,0],music);
  object("Black guitar",gtrF,[-.12,1,1],music);
  object("Black wig",mopF,[0,0]);
  object("Brown wig",mopF,[0,1]);
  const instruments = [
    ["Sousaphone",sousaF],["Trombone",tromF,7],["Trumpet",trumF,1],["Bass drum",bassdF,20,0],
    ["Snare drum",snareF,.2],["Cymbals",cymF,8],["Band hat",shakoF,.25],
    ["Violin",fiddleF,1,0],["Cello",fiddleF,1,1]
  ];
  for (const [name,fn,...args] of instruments)
    paint(name,fn===shakoF?props:music,uses(fn.name),g=>fn(g,...args));

  object("Brown dinosaur",rexF,[1,.55,.12],people,["f_rex"]);
  object("Green dinosaur",rexF,[1,.63,.12,1,"green"],people,["f_synth"]);
  object("Gorilla",gorF,[1,{jaw:.45}],people);
  object("Winged pony",ponyF,[1,.18],people);
  object("Space puppy",pupF,[1,.25],people);
  object("Beagle statue",beagleF,[1],props);
  object("Shark with open jaws",sharkF,[1,1,.75,.38],people);
  object("Bath",tubF,[1,.1],props);
  CC.forEach((color,i)=>object(["Red","Pink","Blue","Orange"][i]+" cat",catF,[1,1,.2,color],people,["dots"]));
  object("Frightened cat",catF,[1,1,.2,CC[0],"fright"],people,["dots"]);
  object("Silver cat",catF,[1,1,.2,"#aab4cc"],people,["f_synth"]);
  ["Blue tang","Silver fish","Striped fish","Orange fish","Pufferfish","Green fish"].forEach((name,i)=>
    object(name,fishG,[1,1,.16,i],people));
  ["Bear","Cat","Duck","Ball","Star"].forEach((name,i)=>object("Plush "+name.toLowerCase(),plushF,[1,i,pal[i]],props));
  ["Pink cake","Chocolate cake","Layer cake","Lime cake"].forEach((name,i)=>
    object(name,cakeF,[1,78,50,i,1,.25],kitchen));

  object("Fern",fernF,[29,"#3f8a48",0],setting,["f_rex"]);
  object("Palm",palmF,[73,"#3f8a48"],setting,["f_rex"]);
  object("Redwood",redF,[95,1,"#294a38"],setting);
  object("Tree",treeF,[1,"#4a6a3a"],setting,uses("treeF","fairF"));
  object("Circus tent",tentF,[75,50,"#e54a4a","#f8e5b4"],setting,uses("fairF"));
  object("Skyscraper",empF,[142],setting);
  object("Smoke",puffF,[19,"#eef6fc"],effects,uses("puffF","fairF"));
  object("Splash",splashF,[.35,64],effects);
  object("Spiral",spinF,[66,.25],effects);
  paint("Color bars",effects,TVS.map(([key])=>"tv_"+key), g=>barsF({g,w:126,h:90}));
  for (const kind of ["earth","gas","rock","rust"])
    object(({earth:"Earth",gas:"Gas giant",rock:"Rocky moon",rust:"Red planet"})[kind],worldF,[34,kind],setting,
      kind==="gas"?["space","f_saga","tv_space"]:kind==="earth"?["tv_space"]:kind==="rock"?["space","tv_space"]:["space"]);
  [0,1,2].forEach(n=>object("Framed picture "+(n+1),artF,[44,38,n],setting));
  return results;
}

async function main(out) {
  if (!out) throw Error("Usage: node play-parts.cjs OUT");
  const stage = fs.readFileSync(path.join(out,"installer/stage.html"),"utf8");
  const hook = "window.zPlay = {";
  const gate = 'if (!new URLSearchParams(location.search).has("clip")) return;';
  if (!stage.includes(hook) || !stage.includes(gate)) throw Error("Review the installer stage entry point");
  const script = extract.toString().replace("function extract() {", ()=>"function extract() {\n"+localArt(stage));
  const content = stage.replace(gate,"").replace(hook,()=> "window.collectPlayParts = "+script+";\n"+hook);
  const browser = await chromium.launch({headless:true,executablePath:process.env.CHROME});
  try {
    const page = await browser.newPage({viewport:{width:960,height:620}});
    const errors = [];
    page.on("pageerror",e=>errors.push(e.message));
    // Fix all incidental clocks and particles for reproducible stills.
    await page.evaluate(()=>{
      performance.now=()=>0;
      let seed=67;
      Math.random=()=>(seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296;
    });
    await page.setContent(content);
    if (errors.length) throw Error(errors.join("\n"));
    const result = await page.evaluate(()=>window.collectPlayParts());
    const manifest = path.join(out,"installer/data.js");
    let keys;
    if (fs.existsSync(manifest)) {
      const data = fs.readFileSync(manifest,"utf8");
      const payload = data.match(/"theater":(\{.*\})\} \};/);
      if (!payload) throw Error("Missing installer program index");
      keys = new Set(Object.values(JSON.parse(payload[1])).flat().map(([id])=>id));
    }
    const dest = path.join(out,"parts/play");
    fs.mkdirSync(dest,{recursive:true});
    const names = new Set();
    for (const row of result) {
      if (keys) row.programs = row.programs.filter(id => keys.has(id));
      const key = row.name.toLowerCase().replace(/[^a-z0-9]+/g,"-");
      if (names.has(key)) throw Error("Duplicate sprite: "+key);
      names.add(key);
      row.src = "parts/play/"+key+".png";
      fs.writeFileSync(path.join(out,row.src),Buffer.from(row.png,"base64"));
      delete row.png;
    }
    fs.writeFileSync(path.join(out,"parts/play.json"),JSON.stringify(result,null,2)+"\n");
    console.log("Installer sprite library: "+result.length+" drawings");
  } finally { await browser.close(); }
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1;});
