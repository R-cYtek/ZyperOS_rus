// SPDX-License-Identifier: GPL-3.0-only
// Player 2 and the design reference use the same poses from zyperbody.c.
// The origin is the top left of the body grid. Positions use whole cells.
window.zyperNap = function (N, t, moving, ms) {
  const lie = ms("move",160), doze = ms("zyper-doze",600);
  const elapsed = moving ? t - lie - doze : 0;
  if (elapsed < 0) {
    if (t < lie) return [["down-"+Math.floor(t/lie*N.down),0,0,1]];
    const u = (t-lie)/doze;
    return [[u>=.6 ? "doze-shut" : "doze-"+Math.round((1-(1-u)**5)*(N.doze-1)),0,0,1]];
  }
  const phase = moving ? (elapsed/ms("zyper-sleep",4000))%1 : 0;
  const breath = N.breaths ? N.breaths[Math.round((1-Math.abs(2*phase-1))*(N.breaths.length-1))] :
    Math.round((.5-.5*Math.cos(2*Math.PI*phase))*(N.frames-1));
  const layers = [["nap-"+breath,0,0,1]];
  const period = ms("zyper-z",3000);
  for (let i=0;i<3;i++) {
    const phase = moving ? (elapsed+i*period/3)%period/period : .5;
    const dx = Math.round(1+i*7+phase), dy = Math.round(2+i*5+phase*3);
    const opacity = Math.sin(Math.PI*phase)*(moving?Math.min(1,elapsed/900):1);
    layers.push(["zee-"+i,N.zee[0]+dx,N.zee[1]-dy-N.heights[i]+1,opacity]);
  }
  return layers;
};
