// The article, side links, code and screen captures also work without JS.
(() => {
  const q = selector => document.querySelector(selector);
  const all = selector => [...document.querySelectorAll(selector)];
  const root = document.documentElement;
  const nav = q("#doc-rail"), menu = q(".doc-top [data-menu]");
  const lang = q(".language"), light = q("[data-light]");
  function theme(name) {
    root.dataset.theme=name;
    light.setAttribute("aria-pressed",String(name==="light"));
    q(".wordmark img").src="/docs-ui/lockup"+(name==="light"?"-light":"")+".png";
  }
  try { theme(localStorage.getItem("zy-docs-mode")==="light"?"light":"dark"); }
  catch { theme("dark"); }
  light.addEventListener("click",()=>{
    theme(root.dataset.theme==="light" ? "dark" : "light");
    try { localStorage.setItem("zy-docs-mode",root.dataset.theme); }
    catch { /* Private storage may be unavailable. */ }
  });
  const mark = nav.querySelector('[aria-current="page"]');
  const books = nav.querySelector(".books");
  function reveal() {
    if(mark && mark.offsetTop>books.clientHeight-80) books.scrollTop=mark.offsetTop-books.clientHeight/2;
  }
  reveal();

  function setMenu(show) {
    root.classList.toggle("menu-open",show);
    menu.setAttribute("aria-expanded",String(show));
    q(".doc-body").inert=show;
    if(show) {reveal();nav.querySelector(".query").focus();}
    else menu.focus({preventScroll:true});
  }
  all("[data-menu]").forEach(b=>b.addEventListener("click",()=>setMenu(!root.classList.contains("menu-open"))));
  document.addEventListener("keydown",e=>{
    if(e.key==="Escape") {
      if(lang.open) {lang.open=false; lang.querySelector("summary").focus();}
      else if(root.classList.contains("menu-open") && !q("dialog[open]")) setMenu(false);
    }
  });
  matchMedia("(max-width: 1020px)").addEventListener("change",()=>{
    if(root.classList.contains("menu-open")) setMenu(false);
  });
  document.addEventListener("click",e=>{
    if(!lang.contains(e.target))lang.open=false;
    if(e.target.closest("[data-search-open], .books a") && root.classList.contains("menu-open"))setMenu(false);
  },true);
  lang.addEventListener("toggle",()=>{
    if(lang.open) for(const a of lang.querySelectorAll("a")) a.hash=location.hash;
  });
  // Retain the source image, alt text and caption when the reader enlarges it.
  const shots = all("article figure img");
  if(shots.length) {
    const view=document.createElement("dialog");
    view.className="inspect";
    const close=document.createElement("button");
    close.type="button";
    close.setAttribute("aria-label",q("[data-menu]").getAttribute("aria-label"));
    close.textContent="×";
    close.onclick=()=>view.close();
    const photo=document.createElement("img"), caption=document.createElement("p");
    view.append(close,photo,caption);
    document.body.appendChild(view);
    view.onclick=e=>{if(e.target===view)view.close()};
    for(const img of shots) {
      if(img.closest("a"))continue;
      img.tabIndex=0;
      img.setAttribute("role","button");
      img.setAttribute("aria-haspopup","dialog");
      img.onclick=()=>{
        photo.src=img.currentSrc || img.src;
        photo.alt=img.alt;
        caption.textContent=img.closest("figure").querySelector("figcaption")?.textContent || img.alt;
        view.setAttribute("aria-label",img.alt||caption.textContent);
        view.showModal();
      };
      img.onkeydown=e=>{if(e.key==="Enter" || e.key===" "){e.preventDefault();img.click();}};
    }
  }
  for(const h of all(".prose h2[id],.prose h3[id],.sym[id] h3")) {
    const a = document.createElement("a");
    a.className="anchor";
    a.href="#"+(h.id||h.closest("[id]").id);
    a.setAttribute("aria-label","# "+h.textContent);
    a.textContent="#";
    h.append(a);
  }
})();
