// SPDX-License-Identifier: GPL-3.0-only
// Use the installer's own cells, palette and drawing routines at native size.
// This file reads the generated local fixtures, never a live installer.
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const {chromium} = require("playwright");

function between(source, from, to) {
  const a = source.indexOf(from), b = source.indexOf(to, a + from.length);
  if (a < 0 || b < 0) throw Error("Installer source changed at " + from);
  return source.slice(a, b);
}

function visitors(source) {
  const visit = between(source, "const V = {", "function* chaseBall");
  const names = [...visit.matchAll(/^\s*\*(\w+)\(/gm)];
  const using = re => names.filter((m,i)=>m[1]!=="beesuit" && re.test(visit.slice(m.index,names[i+1]?.index))).map(m=>"visit/"+m[1]);
  const shared = {
    BALL:["Ball",using(/\bchaseBall\(/)], HEART:["Heart",using(/\bHEART\b/)],
    ZED:["Sleep mark",using(/\bZED\b/)], STAR:["Dizzy star",using(/\bSTAR\b|\bdizzy\(/)],
    MARK:["Exclamation mark",using(/\bMARK\b/)], HUH:["Question mark",using(/\bHUH\b/)],
    BONEP:["Bone",[...using(/\bBONEP\b/),"visit/tv"]],
  };
  const extracts = [between(source,"const PAL = {","let H = innerHeight")];
  for (const [id, [name,keys]] of Object.entries(shared)) {
    extracts.push('save('+JSON.stringify(name)+','+id+','+JSON.stringify(keys)+');');
  }
  // These are local drawings inside a single visit. Keep the original
  // expressions, including the direction-dependent magnet and board rows.
  for (const [act, label, start, end, expr] of [
    ["pirate","Ship hull","const HULL = art(",";", "HULL"],
    ["detective","Magnifying glass","const GLASS = art(",", prints","GLASS"],
    ["magnet","Magnet","const MAG = art(",", junk","MAG"],
    ["magnet","Nut","const MAG = art(",", junk","NUT[0]"],
    ["magnet","Bolt","const MAG = art(",", junk","NUT[1]"],
    ["fishing","Boot","BOOT = art(",", FISH","BOOT"],
    ["fishing","Fish","FISH = art(",", fish =","FISH"],
    ["handyman","Hammer","const v = art(",";", "v"],
    ["skate","Skateboard","const BOARD = art(",";", "BOARD"],
  ]) {
    const at = visit.indexOf("*"+act+"(");
    if (at < 0) throw Error("No visit " + act);
    let code = between(visit.slice(at),start,end);
    if (!code.startsWith("const ")) code = "const " + code;
    extracts.push('{'+code+';save('+JSON.stringify(label)+','+expr+',"visit/'+act+'");}');
  }
  extracts.push(between(source,"const CAT = ","const V = {"));
  extracts.push("{"+between(visit,"const KIND = CATS,", "\n")+ `
    GH.forEach((cat,i)=>{
      for(const action of ["run","flee"]) cat[action].forEach((image,j)=>
        save(["Grey","Orange","White"][i]+" cat, "+action+" "+(j+1), image, "visit/arcade"));
    });
    for(const n of [20,40,80]) save("Arcade "+n,num(n),"visit/arcade");
  }`);
  extracts.push("{const "+between(visit,"NUM = [","\n")+`
    D.forEach((image,i)=>save("Score digit "+i, image, "visit/ricochet"));
    for(const n of [10,50,100,150,200,300,500,600]) save("Bonus +"+n, say1(n),"visit/ricochet");
  }`);
  // drawTv paints its channels into a separate 32 by 24 cell canvas.
  extracts.push(`const tv={g:1}, clamp=(n,a,b)=>Math.min(b,Math.max(a,n)), sin=Math.sin;
  `+between(source,"const SW = 34","g.save(); g.translate(px(midx(t))")+ `
  }
  for(const channel of ["bone","cat"]) {
    tv.show = channel; drawTv(); save("TV channel, "+channel,screen,"visit/tv");
  }`);
  return `(() => {const save=(n,c,keys)=>record(n,c,"Visit props","visits.js",keys);
    ${extracts.join("\n")}
  })();`;
}

function wagon(source) {
  // Initialise just the scene's paint functions. No animation clock.
  return between(source,"// Zyper's backup", "const rise = (t, x, y, p, q =") + `
    const save = (name,canvas) => record(name,canvas,"Backup wagon","hoard.js","extra/wagon");
    const labels={drum:"Drumstick",big:"Large teddy bear",teddy:"Teddy bear",octo:"Octopus",game:"Game cartridge",dino:"Dinosaur"};
    for(const [k] of LOAD) save(labels[k] || k[0].toUpperCase()+k.slice(1),toy[k]);
    save("Heart",heart); save("Sleep mark",zed);
    dpr=1; W=130; cv.width=W; cv.height=H; g.imageSmoothingEnabled=false;
    for(const n of [0,LOAD.length]) {
      g.clearRect(0,0,W,H); wagon({x:54,n});
      save(n?"Loaded wagon":"Empty wagon",cv);
    }
    g.clearRect(0,0,W,H); wheel(64,0); save("Wagon wheel",cv);
  }; })();
  zHoard(document.createElement("canvas"));`;
}

function prepare() {
  window.parts = [];
  window.record = (name,canvas,group,file,keys)=>{
    const {width:w,height:h}=canvas;
    const px=canvas.getContext("2d").getImageData(0,0,w,h).data;
    let left=w,top=h,right=-1,bottom=-1;
    for(let y=0;y<h;y++)for(let x=0;x<w;x++)if(px[4*(x+y*w)+3]) {
      left=Math.min(left,x);top=Math.min(top,y);right=Math.max(right,x);bottom=Math.max(bottom,y);
    }
    if(right<left)throw Error("Blank drawing: "+name);
    const c=document.createElement("canvas");
    c.width=right-left+1;c.height=bottom-top+1;
    c.getContext("2d").drawImage(canvas,-left,-top);
    const png=c.toDataURL().split(",")[1], programs=[keys].flat();
    if(!programs.length)throw Error("No matching installer program: "+name);
    const same=parts.find(p=>p.path==="installer/ui/"+file && p.png===png);
    if(same) same.programs=[...new Set([...same.programs,...programs])];
    else parts.push({name,group,width:c.width,height:c.height,path:"installer/ui/"+file,programs,png});
  };
}

async function main(out) {
  const read = name=>fs.readFileSync(path.join(out,"installer",name+".html"),"utf8");
  const browser = await chromium.launch({headless:true,executablePath:process.env.CHROME});
  let parts;
  try {
    const page=await browser.newPage({colorScheme:"light"});
    const errors=[];
    page.on("pageerror",e=>errors.push(e.message));
    await page.evaluate(prepare);
    for (const text of [visitors(read("stage")),wagon(read("extra"))]) {
      await page.addScriptTag({content:text});
      if(errors.length)throw Error(errors.join("\n"));
    }
    parts=await page.evaluate(()=>window.parts);
  } finally {await browser.close();}
  const dest=path.join(out,"parts/visits");
  fs.mkdirSync(dest,{recursive:true});
  const files=new Set();
  for(const item of parts){
    const key=(item.group+"-"+item.name).toLowerCase().replace(/[^a-z0-9]+/g,"-");
    if(files.has(key))throw Error("Duplicate drawing: "+key);
    files.add(key);
    item.src="parts/visits/"+key+".png";
    fs.writeFileSync(path.join(out,item.src),Buffer.from(item.png,"base64"));
    delete item.png;
  }
  fs.writeFileSync(path.join(out,"parts/visits.json"),JSON.stringify(parts)+"\n");
  console.log(parts.length+" visit and wagon drawings");
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1;});
