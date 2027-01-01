// SPDX-License-Identifier: GPL-3.0-only
// Render the assembled machines on a transparent canvas. Keep the hand-drawn
// cab, wheels and joints at their actual positions, without a page behind them.
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const {pathToFileURL} = require("node:url");
const {chromium} = require("playwright");
const {setupClock,times} = require("./posters.cjs");

function isolate(withPilot) {
  const c = document.createElement("canvas"), pad = 450;
  c.width=innerWidth+pad*2;
  c.height=innerHeight+pad*2;
  const g=c.getContext("2d",{willReadFrequently:true});
  g.translate(pad,pad);
  g.imageSmoothingEnabled=false;
  const pilot=document.querySelector(".fin-zy");
  if(withPilot && pilot) {
    const {x,y,width,height}=pilot.getBoundingClientRect();
    if(width && height) g.drawImage(pilot,Math.round(x),Math.round(y),Math.round(width),Math.round(height));
  }
  for (const prop of window.partsOfScene()) {
    if(!prop.draw) continue;
    g.save();
    prop.draw(g);
    g.restore();
  }
  const pixels=g.getImageData(0,0,c.width,c.height).data;
  let left=c.width,top=c.height,right=-1,bottom=-1;
  for(let y=0;y<c.height;y++)for(let x=0;x<c.width;x++){
    if(!pixels[(y*c.width+x)*4+3]) continue;
    left=Math.min(left,x);top=Math.min(top,y);right=Math.max(right,x);bottom=Math.max(bottom,y);
  }
  if(right<left)return null;
  const crop=document.createElement("canvas");
  crop.width=right-left+1;crop.height=bottom-top+1;
  crop.getContext("2d").drawImage(c,-left,-top);
  return {width:crop.width,height:crop.height,png:crop.toDataURL().split(",")[1]};
}

async function main(root){
  const temp=fs.mkdtempSync(path.join(os.tmpdir(),"zyper-rigs-"));
  const src=fs.readFileSync(path.join(root,"installer/stage.html"),"utf8");
  const stage=path.join(temp,"stage.html");
  const hook="function drawBits(dt) {";
  if (!src.includes(hook)) throw Error("Missing scene drawing hook");
  fs.writeFileSync(stage,src.replace(hook,"window.partsOfScene = () => props;\n"+hook));
  const dest=path.join(root,"parts/machines");
  fs.mkdirSync(dest,{recursive:true});
  const list=[];
  const browser=await chromium.launch({headless:true,executablePath:process.env.CHROME});
  try {
    const page=await browser.newPage({viewport:{width:960,height:620},reducedMotion:"no-preference"});
    await page.addInitScript(setupClock);
    const scenes = {
      backhoe:"Excavator", mech:"Mech suit", wrecking:"Wrecking crane",
      chef:"Kitchen", train:"Toy train", coaster:"Roller coaster",
      ferris:"Ferris wheel seats", carousel:"Carousel seats"
    };
    for(const [key,name] of Object.entries(scenes)){
      await page.goto(pathToFileURL(stage).href+"?clip="+key);
      await page.evaluate(t=>window.advance(t),times[key]||5700);
      for(const withPilot of (["carousel","ferris"].includes(key) ? [false] : [true,false])){
        const img=await page.evaluate(isolate,withPilot);
        if (!img) throw Error("Missing artwork for "+key);
        const {width,height,png}=img, file=key+(withPilot?"-zyper":"")+".png";
        fs.writeFileSync(path.join(dest,file),Buffer.from(png,"base64"));
        list.push({name:name+(withPilot?" with Zyper":""),group:"Machines",width,height,
          programs:[key], featured:withPilot, src:"parts/machines/"+file,path:"installer/ui/play.js"});
      }
    }
    fs.writeFileSync(path.join(root,"parts/machines.json"),JSON.stringify(list));
  }finally{
    await browser.close();
    fs.rmSync(temp,{recursive:true});
  }
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1;});
