// SPDX-License-Identifier: GPL-3.0-only
// Browser regression checks for the local preview, with the same Playwright
// installation as the sprite exporter. No state on a handheld is involved.
"use strict";
const {chromium} = require("playwright");
const assert = require("node:assert/strict");
const {languages} = require("../../site/i18n/languages.json");
const base = new URL(process.argv[2] || "http://127.0.0.1:8742");
if (!["127.0.0.1","localhost","[::1]"].includes(base.hostname)) throw Error("Use the local preview server");

async function edition(page, language) {
  const prefix = language.dir ? "/"+language.dir : "";
  const route = prefix+"/docs/system/design/";
  await page.goto(new URL(route+"#components",base).href, {waitUntil:"domcontentloaded"});
  await page.locator(".skip").focus();
  await page.keyboard.press("Enter");
  assert.equal(new URL(page.url()).hash, "#components");
  const count = await page.evaluate(()=>library.controls.length);
  assert.ok(await page.evaluate(()=>library.devices.every(d=>d.glyphs.length && !d.example)));
  const brick = await page.evaluate(()=>library.devices.findIndex(d=>d.id==="brick"));
  await page.selectOption("#demo-tutorial select",{index:brick});
  await page.locator("#demo-tutorial .dc-key").evaluate(img=>img.decode());
  assert.ok(await page.locator("#demo-tutorial .dc-key").evaluate(img=>img.naturalWidth>img.naturalHeight));
  assert.equal(await page.locator(".dc-card").count(),count);
  assert.equal(await page.locator("dialog.search").count(),1);
  assert.equal(await page.locator("#finder").count(),0);
  await page.fill("#dc-filter","ds_action_draw");
  assert.equal(await page.locator(".dc-card:visible").count(),1);
  await page.fill("#dc-filter","");
  await page.click("#demo-switch .dc-toggle");
  assert.equal(await page.getAttribute(".dc-toggle","aria-pressed"),"false");
  await page.click("#demo-switch [data-again]");
  assert.equal(await page.getAttribute(".dc-toggle","aria-pressed"),"true");
  await page.click(".language summary");
  await page.waitForFunction(()=>document.querySelector(".language a").hash==="#components");
  await page.keyboard.press("Escape");
  await page.click(".query");
  await page.fill("[data-search-input]","ds_action_draw");
  const link = page.locator("[data-search-results] a").first();
  await link.waitFor();
  assert.equal(await link.getAttribute("href"),route+"#components/action");
  await page.keyboard.press("Enter");
  await page.waitForSelector("#demo-action details[open]");
  await page.locator(".query").focus();
  await page.keyboard.press("/");
  await page.fill("[data-search-input]","DS_GRID");
  await page.click('[data-search-results] a[href$="#spacing/DS_GRID"]');
  await page.waitForSelector(".tokenSection");
  assert.equal(await page.inputValue("#filter"),"DS_GRID");
  const open = async key=>{
    await page.evaluate(key=>location.hash=key,key);
    await page.waitForFunction(key=>document.querySelector("#design-links [aria-current]")?.hash==="#"+key.split("/")[0],key);
  };
  await open("checklist");
  await page.locator(".checks input").first().check();
  await open("screens");
  const pair = page.locator("[data-screen] img");
  assert.equal(await pair.count(),2);
  await pair.evaluateAll(images=>Promise.all(images.map(img=>img.decode())));
  if(language.dir) assert.ok((await pair.first().getAttribute("src")).includes("/captures/"+language.dir+"/"));
  await open("animations/stage/mech");
  await page.waitForSelector("#viewer[open]");
  await page.keyboard.press("Escape");
  await open("assets/item/media%2Fmicrosd");
  await page.waitForSelector("#viewer .variants a[download]");
  await page.keyboard.press("Escape");
  await page.click(".query");
  await page.fill("[data-search-input]", "media/microsd");
  await page.waitForSelector('[data-search-results] a[href$="item/media%2Fmicrosd"]');
  await page.keyboard.press("Enter");
  await page.waitForSelector("#viewer .variants a[download]");
  await page.keyboard.press("Escape");
  await page.setViewportSize({width:375,height:812});
  for(const key of ["overview","handhelds/rx6h","components","motion","installer","rules","pipeline"]) {
    await open(key);
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1),language.code+" "+key);
  }
  await page.click(".doc-top [data-menu]");
  await page.click('#design-links a[href$="#components"]');
  await page.waitForSelector(".dc-card");
  assert.equal(await page.locator("html.menu-open").count(),0);
  await page.setViewportSize({width:1390,height:900});
  console.log(language.code,"passed");
}

async function run() {
  const browser = await chromium.launch({headless:true,executablePath:process.env.CHROME||undefined});
  try {
    const page=await browser.newPage({viewport:{width:1390,height:900},reducedMotion:"reduce"});
    const errors=[];
    page.on("pageerror",error=>errors.push(error.message));
    page.on("response",res=>{if(res.status()>=400)errors.push(res.url());});
    for(const language of languages) await edition(page,language);
    assert.deepEqual(errors,[]);
  } finally {
    await browser.close();
  }
}
run().catch(error=>{ console.error(error); process.exitCode=1; });
