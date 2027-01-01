// SPDX-License-Identifier: GPL-3.0-only
// The installer draws these in JavaScript. Ask its own renderer for each
// separate part and for the outfits that show how the pieces fit together.
"use strict";
const { chromium } = require("playwright");
const fs = require("node:fs");
const path = require("node:path");
const { pathToFileURL } = require("node:url");

const headwear = {
  hard: "Hard hat", bubble: "Space helmet", pirate: "Pirate hat and eye patch",
  wizard: "Wizard hat", ninja: "Ninja mask", shades: "Sunglasses",
  alien: "Alien antennae", bobble: "Winter hat",
  sleuth: "Detective hat", crash: "Crash helmet", doctor: "Head mirror",
  chef: "Chef hat", party: "Party hat", beanie: "Propeller hat", wig: "Rainbow wig",
  nose: "Clown nose", mohawk: "Mohawk", glasses: "Reflective glasses",
  helmet: "Robot helmet", antenna: "Robot antenna"
};
const clothing = {
  box: "Robot body", key: "Wind-up key", cuff: "Robot leg cuff", pack: "Space backpack",
  scarf: "Winter scarf", bow: "Bow tie",
  bike: "Motorcycle", leather: "Leather jacket", tutu: "Tutu",
  floaty: "Duck swim ring", coat: "Doctor coat"
};

// One row per combination. The renderer also has two independent pieces
// without a current scene (the clown nose and tutu). Keep their links empty.
const costumes = [
  ["Robot", "helmet antenna box key cuff", "visit/robo"],
  ["Rocket pilot", "helmet", "launch"],
  ["Astronaut", "bubble pack", "visit/astronaut tv_space tv_late"],
  ["Pirate", "pirate", "visit/pirate f_kraken extra/level1 flipper"],
  ["Wizard", "wizard", "visit/wizard magic extra/level1"],
  ["Ninja", "ninja", "visit/ninja tv_saturday tv_action"],
  ["Disco dancer", "shades", "visit/disco time flipper f_muttrix"],
  ["Alien", "alien", "visit/abducted"],
  ["Snow day", "bobble scarf", "visit/snowball snow"],
  ["Winter cap", "bobble", "f_fin f_visitor f_silent f_ruff extra/level1"],
  ["Detective", "sleuth", "visit/detective sniff haunt f_rex f_idol f_noir extra/detective extra/level1"],
  ["Construction worker", "hard", "visit/handyman train extra/level1 extra/level3"],
  ["Cannonball", "crash", "visit/cannonball f_saga"],
  ["Doctor", "doctor coat", "extra/doctor tv_drama"],
  ["Chef", "chef", "chef cakes tv_bwnight tv_games tv_learn extra/level1"],
  ["Marching band", "party", "parade flipper extra/level1"],
  ["Bow tie", "bow", "tv_bwnight tv_games tv_drama tv_spooky tv_late"],
  ["Propeller cap", "beanie", "flipper"],
  ["Swimming", "beanie shades floaty", "extra/level2"],
  ["Rock musician", "mohawk leather", "rock extra/level3"],
  ["Rock musician with shades", "mohawk shades leather", "extra/level3"],
  ["Motorcycle rider", "mohawk leather bike", "extra/level3", {jy:22}],
  ["Rider with glasses", "mohawk leather bike glasses", "extra/level3", {jy:22}],
  ["Pilot glasses", "glasses", "f_jet time"],
  ["Getaway driver", "shades leather", "f_car f_walk f_muttrix f_synth tv_action"],
  ["Flying ace", "shades scarf", "f_kong f_synth"],
  ["Scarf", "scarf", "f_liner tv_saturday tv_drama"],
  ["Space detective", "scarf sleuth", "tv_space"],
  ["Action hero", "leather", "tv_bwnight tv_space tv_spooky"],
  ["Pirate with jacket", "pirate leather", "tv_drama"],
  ["Courtroom", "leather bow", "tv_drama"],
  ["Punk", "shades mohawk", "tv_action"],
  ["Painter", "wig", "tv_learn carwash"],
  ["Lab coat", "coat", "tv_spooky"],
  ["Ghost hunter", "pack", "tv_spooky"]
];

// Additional states of moving parts. Sample the two control lights
// independently and use the same glasses controls as the rider.
const variants = [
  ["antenna", "Robot antenna off", 650],
  ["box", "Robot body with green light", 400],
  ["box", "Robot body with red light", 760],
  ["box", "Robot body with lights off", 670],
  ["key", "Wind-up key on edge", 255],
  ["beanie", "Propeller hat in motion", 58],
  ["ninja", "Ninja mask with raised ties", 350],
  ["glasses", "Glasses with reflection", 0, {shine:.36}],
  ["glasses", "Putting on glasses", 0, {d:.15,arm:.2}]
];

function pictures(items) {
  const canvas = document.createElement("canvas");
  canvas.width = zyBody.C;
  canvas.height = zyBody.R;
  return items.map(({key, suit, pose, time = 0, put}) => {
    zyBody.put = put;
    const {cells} = suit ? zyBody({...zyBody.REST, ...pose, suit}, time) : zyBody.part(key, time);
    zyPaint(canvas, cells);
    let x0=canvas.width, y0=canvas.height, x1=-1, y1=-1;
    for (let i=0; i<cells.length; i++) {
      if (!cells[i]) continue;
      const x=i%canvas.width, y=Math.floor(i/canvas.width);
      x0=Math.min(x,x0); y0=Math.min(y,y0);
      x1=Math.max(x,x1); y1=Math.max(y,y1);
    }
    if (x1<0 || !x0 || !y0 || x1>=canvas.width-1 || y1>=canvas.height-1)
      throw Error("Empty or clipped costume: " + key);
    // Copy just the visible cells, including the native one-cell outline.
    const cropped = document.createElement("canvas");
    cropped.width=x1-x0+1;
    cropped.height=y1-y0+1;
    cropped.getContext("2d").drawImage(canvas,-x0,-y0);
    return {width:cropped.width, height:cropped.height, data:cropped.toDataURL().split(",")[1]};
  });
}

async function build(out) {
  const dest=path.join(out,"parts/body");
  fs.mkdirSync(dest,{recursive:true});
  const stage=path.join(out,"installer/stage.html");
  const text=fs.readFileSync(stage,"utf8");
  const source=text.match(/const SUIT = \{([\s\S]*?)\n\s*\};/);
  if (!source) throw Error("Missing zyBody wardrobe in stage.html");
  const keys=[...source[1].matchAll(/^\s*(\w+):/gm)].map(m=>m[1]).filter(k=>!["feelers","stripes","wings"].includes(k));
  const labels={...headwear,...clothing};
  if (keys.length !== Object.keys(labels).length || keys.some(k=>!labels[k]))
    throw Error("Update the costume index for the installer wardrobe.");
  const items = [];
  for (const [key,name] of Object.entries(labels)) {
    const programs = [...new Set(costumes.filter(([,parts])=>parts.split(" ").includes(key))
        .flatMap(([, ,acts])=>acts.split(" ")))];
    const group = key in headwear ? "Headwear" : "Clothing";
    items.push({name, key, group, programs});
    for (const [part, state, time, put] of variants) if (key===part)
      items.push({name:state, key, group, programs, time, put});
  }
  for (const [title,parts,acts,pose] of costumes) {
    const names = parts.split(" ").flatMap(p=>p==="cuff"?["cuff0","cuff1","cuff2","cuff3"]:[p]);
    const suit=Object.fromEntries(names.map(name=>[name,1]));
    items.push({name:"Zyper · "+title, key:title, group:"Costumes", suit, pose, programs:acts.split(" ")});
  }
  const browser=await chromium.launch({headless:true,executablePath:process.env.CHROME});
  try {
    const page=await browser.newPage();
    const url=pathToFileURL(stage);
    url.searchParams.set("clip","wardrobe");
    await page.goto(url.href);
    const images=await page.evaluate(pictures,items);
    const seen=new Set();
    const records=items.map(({name,group,programs},i)=>{
      const {width,height,data}=images[i];
      if(seen.has(data)) throw Error("Repeated sprite: "+name);
      seen.add(data);
      const slug=name.toLowerCase().replace(/[^a-z0-9]+/g,"-");
      const src="parts/body/"+slug+".png";
      fs.writeFileSync(path.join(out,src),Buffer.from(data,"base64"));
      return {name,group,src,width,height,path:"installer/ui/zybody.js",programs};
    });
    fs.writeFileSync(path.join(out,"parts/body.json"),JSON.stringify(records,null,2)+"\n");
    console.log(records.length+" installer wardrobe sprites");
  } finally {
    await browser.close();
  }
}
build(path.resolve(process.argv[2])).catch(e=>{console.error(e);process.exitCode=1;});
