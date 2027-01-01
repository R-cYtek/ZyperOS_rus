// The cover uses the handheld's actual sky and the construction outfit.
// The small terminal uses one cell per pixel, including its blinking cursor.
(() => {
  const canvas=document.querySelector("[data-sky]");
  if (!canvas || !window.ZyperClock) return;
  const g=canvas.getContext("2d"), button=document.querySelector(".sky-stop");
  const reduced=matchMedia("(prefers-reduced-motion: reduce)");
  const dog=new Image();
  dog.src="/docs-ui/worker.png";
  const inks=["","#11131a","#b3b5bc","#676d79","#e9e7dd","#bef23c","#7fa827","#3e4350"];
  function terminal(x,y,cursor) {
    g.save();
    g.translate(x,y);
    const box=(x,y,w,h,c)=>{g.fillStyle=inks[c];g.fillRect(x,y,w,h);};
    box(4,0,40,30,1);box(3,1,42,30,1);box(4,1,40,29,3);box(4,1,40,1,4);box(4,2,1,27,2);
    box(6,3,36,25,1);box(7,4,34,1,7);
    box(0,30,48,4,1);box(2,34,44,1,1);box(1,31,46,2,2);box(1,31,46,1,4);box(3,33,42,1,3);box(20,31,8,2,3);
    for(let i=0;i<7;i++) box(12+(3-Math.abs(3-i))*2,9+i*2,3,2,5);
    if(cursor) box(24,21,10,2,5);
    box(37,29,3,1,5);g.restore();
  }
  let visible=true, running=!reduced.matches, timer, elapsed=0, last, clock;
  const frame=()=>{
    const {width:w,height:h}=canvas;
    const ms=Math.floor(elapsed);
    const ptr=clock._picture(-1,ms,0,6,8,19,5,0,w,0);
    g.putImageData(new ImageData(new Uint8ClampedArray(clock.HEAPU8.buffer,ptr,w*h*4),w,h),0,0);
    g.imageSmoothingEnabled=false;
    const foot=108;
    g.fillStyle="#111629";g.fillRect(230,foot,w-230,12);
    g.fillStyle="#383552";g.fillRect(240,foot,192,2);
    g.fillStyle="#55516f";g.fillRect(271,foot,128,1);
    for (const [x,y,z] of [[245,30,3],[384,23,2],[405,65,2],[273,13,1],[353,46,2],[218,60,1],[293,28,1]]) {
      g.fillStyle=Math.sin(ms*.002+x)>.5 ? "#fff6c1" : "#ffda92";
      g.fillRect(x-z,y,2*z+1,1);g.fillRect(x,y-z,1,2*z+1);
    }
    g.fillStyle="#151330";g.fillRect(258,107,139,3);
    g.drawImage(dog,258,foot-dog.naturalHeight*2,dog.naturalWidth*2,dog.naturalHeight*2);
    terminal(339,foot-35,!running||ms%1200<780);
    canvas.classList.add("is-ready");
  };
  function loop(now) {
    if(!visible || !running || document.hidden || !clock) return;
    elapsed+=last ? Math.min(150,now-last) : 0;
    last=now;
    frame();
    timer=setTimeout(()=>loop(performance.now()),100);
  }
  function update(){
    clearTimeout(timer);last=0;
    if(!clock) return;
    button.hidden=false;
    button.setAttribute("aria-label",running?button.dataset.pause:button.dataset.play);
    button.classList.toggle("is-paused",!running);
    frame();
    loop(performance.now());
  }
  button.onclick=()=>{running=!running;update()};
  reduced.addEventListener("change",()=>{running=!reduced.matches;update()});
  new IntersectionObserver(([entry])=>{visible=entry.isIntersecting;update()}).observe(canvas);
  document.addEventListener("visibilitychange",update);
  Promise.all([ZyperClock(), dog.decode()]).then(([module])=>{clock=module;update()});
})();
