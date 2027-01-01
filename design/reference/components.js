// SPDX-License-Identifier: GPL-3.0-only
// Browser examples use the exported palette, geometry, artwork and motion.
// controls.py resolves the native API and example screen for each card.
function mountComponents(host, selected) {
  const tr = viewLabel;
  const byId = new Map(assets.map(a=>[a.id,a]));
  const glyph = id => `<i aria-hidden="true" class="dc-glyph" style="mask-image:url('${mediaRoot}${byId.get("launcher/"+id).src}')"></i>`;
  const art = id => `<img alt="" class="dc-pixel" src="${mediaRoot}${byId.get(id).src}">`;
  const systems = ["Game Boy Color","Super Nintendo","Game Boy Advance"];
  const palette = key => Object.entries(T.themes[key].color).map(([role,value])=>`--dc-${role}:${value}`).join(";");
  const timing = ["move","press","quick","spin"].map(k=>`--dc-${k}:${T.motion[k].ms}ms`).join(";");
  const sizes = Object.entries({...T.space,...T.shape,...T.layout}).filter(([k])=>
    ["grid","bar","radius-row","radius-panel","radius-key","radius-chip","frame","menu-row","action-w","action-pad",
     "badge","badge-ring","ring","confirm-glyph","confirm-glyph-gap","scale-track","scale-knob","rec-pill","wait-dot","wait-dot-gap"].includes(k))
    .map(([k,n])=>`--dc-${k}:${n/2}px`).join(";");
  const catalog = library.controls;
  const groups = ["All",...new Set(catalog.map(c=>c.group))];
  const first = catalog.find(c=>c.key===selected);
  const tags = groups.map((g,i)=>`<button data-family="${i}" aria-pressed="${!i}">${tr(g)}</button>`).join("");
  const card = c => `<section class="dc-card" id="demo-${c.key}">
    <header><h2><a href="#components/${c.key}">${tr(c.title)}</a></h2>
    <button type="button" data-again class="icon" aria-label="${tr("Reset")} · ${tr(c.title)}" title="${tr("Reset")}">${icon("replay")}</button></header>
    <p>${tr(c.hint)}</p>
    <div class="dc-stage" role="group" aria-label="${tr(c.title)}"></div>
    <details><summary><code>${esc(c.symbol)}()</code>${icon("next")}</summary>
      <pre>${esc(c.declaration)}</pre>
      <div class="dc-links">${source(c.path+"#L"+c.line,c.path)}
      <a href="#rules/${c.rule}">${tr("Design rule")} ${esc(c.section)}</a>
      <a href="#screens/${encodeURIComponent(c.screen)}">${tr(c.screen)} ${icon("arrow")}</a></div>
    </details></section>`;
  host.innerHTML = `<div class="dc-intro"><div>${pageTitle("Components","Try the controls, change their state and inspect the source code.")}</div>
    <a href="#screens" class="secondary">${tr("Screens")} ${icon("arrow")}</a></div>
    <div class="dc-tools">${filter("Find a component or C function","dc-filter")}
      <div class="dc-pick">${["light","dark"].map(mode=>`<button data-mode="${mode}" aria-pressed="${theme===mode}">${icon(mode==="light"?"sun":"moon")}${tr(T.themes[mode].name)}</button>`).join("")}</div>
    </div>
    <div class="dc-families">${tags}<span class="fine" role="status"></span></div>
    <div class="dc-grid" style="${timing};${sizes}">${catalog.map(card).join("")}</div>
    <p class="empty" hidden>${tr("Try another component or clear the filter.")}</p>`;

  const grid = $(".dc-grid",host);
  const cards = $$(".dc-card",grid);
  const search = $("#dc-filter",host);
  let family=0;
  function filterCards() {
    let n=0;
    catalog.forEach((c,i)=>{
      const haystack = [c.title,c.group,c.hint,c.screen,c.path,c.symbol].flatMap(v=>[v,viewText(v)]).join(" ");
      cards[i].hidden = !!(family && c.group!==groups[family]) || !match(haystack,search.value);
      if(!cards[i].hidden) n++;
    });
    $(".dc-families .fine",host).textContent=n+" / "+cards.length;
    $(".empty",host).hidden=!!n;
  }
  search.oninput=filterCards;
  $$("[data-family]",host).forEach(b=>b.onclick=()=>{
    family=+b.dataset.family;
    $$("[data-family]",host).forEach(other=>other.setAttribute("aria-pressed",String(b===other)));
    filterCards();
  });
  filterCards();

  const stop=[];
  let mode=theme;
  const redraw=[];
  function setMode(key) {
    mode=key;
    grid.style.cssText=timing+";"+sizes+";"+palette(key);
    $$(".dc-pick button",host).forEach(b=>b.setAttribute("aria-pressed",String(b.dataset.mode===key)));
    for(const refresh of redraw) refresh();
  }
  $$(".dc-pick button",host).forEach(b=>b.onclick=()=>setMode(b.dataset.mode));
  const observer=new MutationObserver(()=>setMode(document.documentElement.dataset.theme));
  observer.observe(document.documentElement,{attributeFilter:["data-theme"]});
  setMode(mode);
  const reduce = matchMedia("(prefers-reduced-motion: reduce)").matches;

  // Each card owns its state and timers. Nothing here changes a device setting.
  function demo(c,container) {
    const stage = $(".dc-stage",container), key=c.key;
    const title=tr(c.title);
    let n, value, words, alt, elapsed, job, deviceIndex=0;
    const btn=(content,cmd="next",style="",pressed=null,label="")=>
      `<button type="button" data-cmd="${cmd}" class="${style}"${pressed===null?"":` aria-pressed="${pressed}"`}${label?` aria-label="${tr(label)}"`:""}>${content}</button>`;
    const row=inside=>`<div class="dc-line">${inside}</div>`;
    const pill=(s,cmd,primary=false)=>btn(tr(s),cmd,primary?"dc-fill":"");
    const dial=(min,max,v,label=c.title,cls="")=>`<input class="${cls}" type="range" min="${min}" max="${max}" value="${v}" aria-label="${tr(label)}">`;
    const output=s=>`<output>${s}</output>`;
    const actions=names=>row(names.map((s,i)=>btn(tr(s),i,"",i===n%names.length)).join(""));
    const device=()=>library.devices[deviceIndex];
    const picker=()=>`<select aria-label="${tr("Handheld")}">${library.devices.map((d,i)=>
      `<option value="${i}" ${i===deviceIndex?"selected":""}>${esc(d.name)}</option>`).join("")}</select>`;
    const keyOf=id=>device().glyphs.find(g=>g.id===id);
    const cap=(id,on=false)=>{
      const glyph=keyOf(id);
      return `<img class="dc-key" src="${handheldKeys.image(glyph,mode,on)}" alt="${esc(handheldKeys.name(glyph))}">`;
    };
    const picture=name=>canvas(animations.find(a=>a.name===name),0);
    const arrow=(cmd,sym)=>btn(icon(sym),cmd,"dc-arrow",null,cmd==="prev"?"Back":"Next");
    const bar=()=>`<div class="dc-bar"><i style="width:${value}%"></i></div>`;
    const ring=()=>`<div class="dc-ring${alt?" dc-spin":""}" style="--turn:${alt?28:value}%"></div>`;
    const keyRow=(names,labels=names)=>row(names.map((s,i)=>btn(s,s,"dc-cap",s===words,labels[i])).join(""));
    const stamp=()=>String(Math.floor(elapsed/60)).padStart(2,"0")+":"+String(elapsed%60).padStart(2,"0");
    const levels=()=>Array.from({length:alt?11:20},(_,i)=>`<i class="${i<value?"lit":""}"></i>`).join("");
    const stepper=(v)=>row(arrow("prev","prev")+`<strong>${v}</strong>`+arrow("next","next"));
    function draw() {
      const active = stage.contains(document.activeElement) ? document.activeElement.dataset.cmd : null;
      stage.classList.toggle("dc-alt",alt);
      stage.innerHTML=content();
      if(active!=null) $$("button",stage).find(b=>b.dataset.cmd===active)?.focus({preventScroll:true});
      if(key==="stick") stick($("svg",stage));
      if(key==="shelf" || key==="system") Player.refresh();
    }
    function content() {
      switch(key) {
        case "action":
          return btn((n===1||n===2?ring():cap("A",true))+tr(["Download","Pause","Resume","Complete"][n]),"next","dc-action "+(n===2?"":"dc-fill"));
        case "switch":
          return btn(glyph("wifi")+`<span>${tr("Wi-Fi")}</span><span>${tr(n%2?"Off":"On")}</span><b class="dc-disc">${glyph("check")}</b>`,"next","dc-toggle",!(n%2));
        case "scale":
          return `<strong>${tr("Saturation")}</strong>`+row(dial(-10,10,value,c.title,"dc-scale")+output((value>0?"+":"")+value));
        case "tabs":
          return `<div class="dc-tabs">${actions(["Games","Apps","Favorites"])}</div>`+glyph(["play","grid","heart"][n%3]);
        case "choice":
          return `<small>${tr("Screen layout")}</small>`+stepper(tr(["List","Grid","Shelf"][n%3]));
        case "keys":
          return picker()+handheldKeys.grid(device(),mode,words)+
            output(esc(handheldKeys.name(keyOf(words))));
        case "keyboard":
          return output(esc(words)+"▏")+keyRow([...(alt?"QWERTY":"qwerty")])+row(btn(glyph("shift"),"shift","",alt,"Shift")+btn(glyph("delete"),"erase","",null,"Delete"));
        case "secret":
          return output(alt?esc(words):"● ".repeat(words.length))+keyRow(["1","2","3","4","5"])+row(pill(alt?"Hide":"Show","alt")+btn(glyph("delete"),"erase","",null,"Delete"));
        case "stick":
          return `<svg class="dc-stick" viewBox="-100 -100 200 200" tabindex="0" role="group" aria-label="${tr(c.hint)}">
             <circle r="80" stroke-dasharray="5 6"/><path d="M-14 0h28M0 -14v28"/>
             ${Array.from({length:8},(_,i)=>`<circle cy="-80" r="4" fill="currentColor" transform="rotate(${i*45})"/>`).join("")}
             <circle class="dc-dot" r="10"/></svg>${output("0, 0")}`;
        case "tiles":
          return row(["charge","transfer"].map((id,i)=>btn(glyph(id)+tr(i?"File transfer":"Charge only"),i,"dc-tile",i===n)).join(""));
        case "shelf":
          return row(systems.map((s,i)=>btn(picture(s),i,"dc-system",n===i,s)).join(""))+output(systems[n]);
        case "rail":
          return stepper((n%20+1)+" / 20")+`<div class="dc-rail"><i style="left:${90*(n%20)/19}%"></i></div>`;
        case "menu":
          return `<div class="dc-panel"><strong>${tr("Settings")}</strong>${["Sound","Network","Storage"].map((s,i)=>btn(tr(s)+icon("next"),i,"dc-row",i===n)).join("")}</div>`;
        case "system":
          return `<div class="dc-panel"><strong style="border-color:${["#e0b23a","#8a6fc0","#7654af"][n%3]}">${systems[n%3]}</strong>${stepper(picture(systems[n%3]))}</div>`;
        case "bottom":
          return n%2===0 ? pill("Menu","next",true) : `<div class="dc-panel dc-rise"><strong>${tr("Quick Settings")}</strong>${row(pill("Sound","next")+pill("Back","next"))}</div>`;
        case "legend":
          return picker()+row(btn(cap("A",true)+tr(n%2?"Apply":"Select"),"next","dc-fill")+
            btn(cap("B")+tr(n%2?"Cancel":"Back"),"back")+
            btn(cap(n%2?"START":"MENU")+tr(n%2?"Start":"Menu"),"menu"));
        case "focus":
        case "badge":
          return row(["wifi","heart","cloud","trophy"].map((id,i)=>btn(glyph(id),i,key==="badge"?"dc-disc":"dc-focus",n===i,byId.get("launcher/"+id).name)).join(""));
        case "preview":
          return `<div class="dc-mini" style="${palette(alt?(mode==="dark"?"light":"dark"):mode)}">${art("brand/zyper")}${tr("ZyperOS")}</div>`+
            row(pill(alt?"Back":mode==="light"?"Dark":"Light","alt")+pill("Apply","apply",true));
        case "page":
          return btn(art("brand/zyper")+`<span>${tr(["Storage","Downloads","Music"][n%3])}<small>${[ "12 GB", "3 / 5", "02:18"][n%3]}</small></span>`,"next","dc-heading");
        case "colors":
          return `<div class="dc-chart" style="filter:saturate(${value}%)">${library.chart.map(color=>`<i style="background:${color}"></i>`).join("")}</div>`+row(dial(0,200,value,"Saturation")+output(value+"%"));
        case "play":
          return btn(icon(n%2?"pause":"play"),"next","dc-disc dc-play dc-fill",!!(n%2),n%2?"Pause":"Play")+`<div class="dc-wave ${n%2?"active":""}">${Array.from({length:16},(_,i)=>`<i style="animation-delay:-${i*.17}s"></i>`).join("")}</div>`;
        case "wait":
          return `<div class="dc-dots ${alt?"hold":""}"><i></i><i></i><i></i></div>`+pill(alt?"Resume":"Pause","alt");
        case "progress":
          return output(value+"%")+bar()+dial(0,100,value);
        case "ring":
          return ring()+row(dial(0,100,value)+pill(alt?"Stop":"Start","alt"));
        case "levels":
          return row(btn(icon("sounds"),0,"",!alt,"Volume")+btn(icon("sun"),1,"",alt,"Brightness"))+
            `<div class="dc-meter">${levels()}</div>`+row(dial(0,alt?11:20,value,alt?"Brightness":"Volume")+output(value));
        case "record":
          return `<div class="dc-rec">${alt?glyph("key"):"<i></i>"}${output(stamp())}</div>`+row(pill(n%2?"Stop":"Start","next",true)+btn(tr("Private"),"alt","",alt));
        case "storage":
          return output(value+" / 64 GB")+`<div class="dc-space"><i style="width:${value/64*100}%"></i></div>`+dial(0,64,value);
        case "status":
          return row("<strong>10:08</strong>"+btn(glyph("wifi"),"alt","",!alt,"Wi-Fi")+`<b class="dc-battery">${output(value)}%</b>`)+dial(0,100,value,"Battery");
        case "caption":
          return `<div class="dc-caption" style="font-size:${value}px">ZyperOS · ${tr("Captions")}</div>`+dial(12,32,value,"Size");
        case "confirm":
          return n ? row(output(tr(n===1?"Cancel":"Confirm"))+pill("Restart","restart")) :
            `<div class="dc-panel"><strong>${tr("Delete")}?</strong>${row(btn(cap("B",true)+tr("Cancel"),1,"dc-fill")+pill("Delete",2))}</div>`;
        case "permission":
          return btn(glyph("cloud")+tr("Network")+icon("next"),"alt","dc-row",alt)+
            (alt?row(glyph("wifi")+tr("Wi-Fi")+" · "+tr("File transfer")):"");
        case "notice":
          return btn(n%2?glyph("check")+tr("Complete"):tr("Download")+" · 60%"+bar(),"next","dc-panel");
        case "message":
          return (n?`<div class="dc-toast" role="status">${glyph("check")}${tr("Saved")}</div>`:"")+pill("Show message","next");
        case "panel":
          return n%2 ? pill("Open","next",true) : `<div class="dc-panel"><strong>${tr("Settings")}</strong>${row(pill("Close","next",true))}</div>`;
        case "tutorial": {
          const d=device(), part=["menu","shoulder","front"][n%3];
          const id=part==="menu"?"MENU":"L1";
          return picker()+row(`<img class="dc-device" alt="${esc(d.name)}" src="${mediaRoot}${d.drawings[part+"-"+mode]}">`+
            btn(part==="front"?tr("Done"):cap(id,true),"next","dc-fill dc-prompt"));
        }
      }
    }
    function stick(svg) {
      const dot = $(".dc-dot",svg);
      let x=0, y=0;
      function move(a,b) {
        const r=Math.max(1,Math.hypot(a,b));
        x=a/r; y=b/r;
        dot.setAttribute("cx",80*x);
        dot.setAttribute("cy",80*y);
        $("output",stage).textContent=[x,y].map(v=>Math.round(v*100)).join(", ");
      }
      function drag(e) {
        if(!svg.hasPointerCapture(e.pointerId))return;
        const box=svg.getBoundingClientRect();
        move(((e.clientX-box.left)/box.width-.5)*2.5,((e.clientY-box.top)/box.height-.5)*2.5);
      }
      let pointer=null;
      svg.onpointerdown=e=>{
        if(pointer!==null || !e.isPrimary || e.button!==0) return;
        pointer=e.pointerId;
        svg.setPointerCapture(pointer);
        drag(e);
      };
      svg.onpointermove=drag;
      svg.onpointercancel=svg.onlostpointercapture=e=>{
        if(e.pointerId!==pointer)return;
        pointer=null;
        move(0,0);
      };
      svg.onkeydown=e=>{
        const d={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]}[e.key];
        if(!d)return;
        e.preventDefault();
        move(x+d[0]*.1,y+d[1]*.1);
      };
    }
    function reset() {
      clearInterval(job);
      n=elapsed=deviceIndex=0;
      value=({action:0,scale:3,levels:13,storage:36,colors:100,status:82,caption:20})[key]??60;
      words=key==="secret"?"123":key==="keyboard"?"Zyper":key==="keys"?"MENU":"";
      alt=reduce && key==="wait";
      draw();
    }
    container.querySelector("[data-again]").onclick=reset;
    stage.oninput=e=>{
      const el=e.target;
      if(el.tagName==="SELECT") {
        deviceIndex=+el.value;
        if(key==="keys" && !keyOf(words)) words="MENU";
        if(key==="tutorial") n=0;
        draw();
        $("select",stage).focus({preventScroll:true});
        return;
      }
      value=+el.value;
      const out=$("output",stage);
      if(out) out.textContent=({scale:(value>0?"+":"")+value,storage:value+" / 64 GB",
        colors:value+"%",progress:value+"%"})[key]??value;
      if(key==="levels") $(".dc-meter",stage).innerHTML=levels();
      if(key==="progress") $(".dc-bar i",stage).style.width=value+"%";
      if(key==="storage") $(".dc-space i",stage).style.width=(value/64*100)+"%";
      if(key==="ring") $(".dc-ring",stage).style.setProperty("--turn",value+"%");
      if(key==="caption") $(".dc-caption",stage).style.fontSize=value+"px";
      if(key==="colors") $(".dc-chart",stage).style.filter="saturate("+value+"%)";
    };
    stage.onclick=e=>{
      const b=e.target.closest("button");
      if(!b) return;
      const cmd=b.dataset.cmd;
      if(cmd==="restart" || (key==="action" && n===3)) {reset();return;}
      if(cmd==="alt" || cmd==="shift") alt=!alt;
      else if(cmd==="apply"){
        const target=alt?(mode==="dark"?"light":"dark"):mode;
        alt=false;
        setMode(target);
      }
      else if(cmd==="erase") words=words.slice(0,-1);
      else if(key==="keys") words=cmd;
      else if(key==="keyboard" || key==="secret") words=(words+cmd).slice(-10);
      else if(key==="levels") {alt=cmd==="1";value=alt?7:13;}
      else if(cmd==="next" || key==="legend") n++;
      else if(cmd==="prev") n=(n+(key==="rail"?19:2))%(key==="rail"?20:3);
      else n=+cmd;
      if(key==="message") {
        clearInterval(job);
        job=setTimeout(reset,2200);
      }
      if(key==="record" && cmd==="next") {
        clearInterval(job);
        if(n%2) job=setInterval(()=>{elapsed++;$("output",stage).textContent=stamp();},1000);
      }
      if(key==="action") {
        if(n===3) n=1; // Resume from the current percentage.
        clearInterval(job);
        if(n===1) {
          job=setInterval(()=>{
            value=Math.min(100,value+2);
            $(".dc-ring",stage).style.setProperty("--turn",value+"%");
            if(value===100) {clearInterval(job);n=3;draw();}
          },100);
        }
      }
      draw();
    };
    if(["tutorial","preview","keys","legend","action","confirm"].includes(key)) redraw.push(draw);
    stop.push(()=>clearInterval(job));
    reset();
  }
  catalog.forEach((c,i)=>demo(c,cards[i]));
  if(first) {
    const card=cards[catalog.indexOf(first)];
    $("details",card).open=true;
    card.classList.add("dc-selected");
    card.scrollIntoView({block:"center",behavior:"instant"});
  }
  return ()=>{observer.disconnect();stop.forEach(dispose=>dispose());};
}
