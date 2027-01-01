/* The preview starts with the exact SDK capture. Only the square moves.
   The C code still comes from the tutorial, and it runs on the SDK. */
(() => {
  "use strict";
  for (const lesson of document.querySelectorAll(".lesson")) {
    const get = s => lesson.querySelector(s);
    const profile = get("select"), stage = get(".lesson-display");
    const captures = stage.querySelectorAll("img");
    const status = get(".lesson-status"), light = get('[data-key="x"]');
    const canvas = document.createElement("canvas"), ctx = canvas.getContext("2d");
    const arrows = {ArrowUp:[0,-1], ArrowRight:[1,0], ArrowDown:[0,1], ArrowLeft:[-1,0]};
    const reset = () => ({x:0, y:0, lit:true});
    let pos = reset(), box, capture, timer, generation = 0, held = false;

    function paint() {
      if (!box) return;
      const {x,y,side,scale,ground,raised} = box;
      ctx.drawImage(capture,0,0);
      if (!pos.x && !pos.y && pos.lit) return;
      ctx.fillStyle = ground;
      ctx.fillRect(x,y,side,side);
      if (pos.lit) ctx.drawImage(capture,x,y,side,side,x+pos.x,y+pos.y,side,side);
      else {
        ctx.fillStyle = raised;
        ctx.beginPath();
        ctx.roundRect(x+pos.x,y+pos.y,side,side,16*scale);
        ctx.fill();
      }
    }

    // Find the accent square in the actual capture. Keep the original screenshot
    // as the fallback when the page cannot read canvas pixels.
    async function choose() {
      held = false;
      const ticket = ++generation;
      const opt = profile.selectedOptions[0], img = captures[profile.selectedIndex];
      if (!opt || !img) return;
      img.loading = "eager";
      try {
        await img.decode();
        if (ticket !== generation) return;
        const w=img.naturalWidth, h=img.naturalHeight, scale=h/768;
        canvas.width=w;
        canvas.height=h;
        ctx.drawImage(img,0,0);
        const rgba = (x,y) => ctx.getImageData(x,y,1,1).data;
        const color = a => 'rgb(' + a.slice(0,3).join(',') + ')';
        const row=ctx.getImageData(0,h/2,w,1).data;
        const ground=color(rgba(0,0));
        let lo=0,hi=w;
        while (lo<w && row[4*lo]===row[0]) lo++;
        while (hi>lo && row[(hi-1)*4]===row[0]) hi--;
        const side=hi-lo;
        if (!side || side!==Math.round(96*scale)) throw Error("Unexpected SDK capture");
        const raised = opt.dataset.raised;
        box={x:lo,y:(h-side)/2,side,scale,ground,raised};
        capture=img;
        pos=reset();
        paint();
        captures.forEach(item=>item.hidden=true);
        canvas.hidden=false;
        light.setAttribute("aria-pressed","true");
        get(".lesson-controls").hidden=false;
        get(".lesson-note").hidden=false;
      } catch {
        if (ticket !== generation) return;
        box=null;
        canvas.hidden=true;
        captures.forEach(item=>item.hidden=item!==img);
        get(".lesson-controls").hidden=true;
        get(".lesson-note").hidden=true;
      }
      get("[data-dimensions]").textContent=opt.dataset.size;
      get(".lesson-command code").textContent=opt.dataset.cmd;
      canvas.setAttribute("aria-label","Lantern Run · "+opt.dataset.label);
      canvas.setAttribute("aria-description",get(".lesson-note").textContent);
    }

    function press(key, on) {
      if (!box) return;
      if (key==="Home") pos=reset();
      else if (key==="x") pos.lit=on ?? !pos.lit;
      else if (Object.hasOwn(arrows,key)) {
        const {x,y,side,scale}=box;
        const [dx,dy]=arrows[key], safe=Math.round(24*scale);
        const clamp=(p,n,edge)=>Math.min(n-edge-side-safe,Math.max(safe-edge,p));
        pos.x=clamp(Math.round(pos.x+dx*8*scale),canvas.width,x);
        pos.y=clamp(Math.round(pos.y+dy*8*scale),canvas.height,y);
      }
      light.setAttribute("aria-pressed",String(pos.lit));
      paint();
    }

    canvas.tabIndex=0;
    canvas.setAttribute("role","group");
    stage.append(canvas);
    canvas.hidden=true;
    profile.hidden=false;
    get("[data-default]").hidden=true;
    profile.addEventListener("change",choose);
    choose();
    const isX = event => event.code==="KeyX" || event.key.toLowerCase()==="x";
    const release = () => {
      if (held) {
        held=false;
        press("x",false);
      }
    };
    lesson.addEventListener("keydown",event=>{
      if (!Object.hasOwn(arrows,event.key) && !isX(event) && event.key!=="Home") return;
      event.stopPropagation(); // The docs use left and right for page navigation.
      if (event.target!==canvas && !event.target.closest(".lesson-controls")) return;
      if (event.altKey || event.metaKey || event.ctrlKey) return;
      event.preventDefault();
      if (isX(event)) {
        if (!held) press("x",true);
        held=true;
      } else press(event.key);
    });
    window.addEventListener("keyup",event=>{if (isX(event)) release();});
    window.addEventListener("blur",release);
    lesson.addEventListener("focusout",event=>{
      if (!lesson.contains(event.relatedTarget)) release();
    });
    lesson.querySelectorAll("[data-key]").forEach(b=>b.addEventListener("click",()=>press(b.dataset.key)));
    get(".lesson-tabs").hidden=false;
    lesson.querySelectorAll("[data-block]").forEach(b=>b.addEventListener("click",()=>{
      lesson.querySelectorAll("[data-block]").forEach(t=>t.setAttribute("aria-pressed",String(t===b)));
      lesson.querySelectorAll("[data-snippet]").forEach(p=>p.hidden=p.dataset.snippet!==b.dataset.block);
    }));
    lesson.querySelectorAll("[data-lesson-copy]").forEach(b=>{
      b.hidden=false;
      b.addEventListener("click",async()=>{
        const code=b.closest(".lesson-source,.lesson-command").querySelector("code");
        try {
          await navigator.clipboard.writeText(code.textContent);
          status.textContent=status.dataset.copied;
        } catch {
          const range=document.createRange(), selection=getSelection();
          range.selectNodeContents(code);
          selection.removeAllRanges(); selection.addRange(range);
          status.textContent=status.dataset.manual;
        }
        clearTimeout(timer);
        timer=setTimeout(()=>status.textContent="",3200);
      });
    });
  }
})();
