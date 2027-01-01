# SPDX-License-Identifier: GPL-3.0-only
"""Installer actions driven by a page, a warning or a result, outside zPlay.kinds."""
from base64 import b64encode
import json
import re


GROUPS = {
    "Backup": [("wagon", "Zyper's wagon")],
    "Card help": [("lock", "Unlock the SD card"), ("reseat", "Insert the card again"),
                  ("handheld", "Use a card reader"), ("size", "512 GB surprise")],
    "Idle": [("doctor", "Dr. Zyper"), ("detective", "Help detective"),
             ("wave", "Handheld wave"), ("drops", "Cartridge parachutes")],
    "Zyper Mode": [("level1", "Activate Zyper Mode"), ("level2", "Level two"),
                   ("level3", "Level three and repair"), ("leveloff", "Turn off the score display")],
    "Results": [("done", "Finish with a cape"), ("failed", "Copy error"),
                ("stopped", "Copy stopped"), ("return", "The card is back"),
                ("eject", "Move the card"), ("takeaway", "Return to setup"), ("digup", "Add more files")],
}


STYLE = """
:root {--frame:1.5px;--mark:#bef23c;--accent-ink:#bef23c;--surface:#1d201e;--text:#e4e2d8;
       --text-soft:#c3c3ba;--warning:#e0705a;--meta:15px;--body:17px}
.lockup {position:relative;flex:none}
.zv-face,.zv-ring {display:block}
.lockup[data-lv] .fun-num {display:grid}
html.fin-on #main {visibility:hidden}
#bottom .sdp {border:0;background:transparent url("CARD_IMAGE") no-repeat center / contain;color:transparent;image-rendering:pixelated;height:58px}
.pick img,.pic {max-width:100%}
.pick {height:90px}
.lk-card {width:610px; padding:18px 22px}
.lk svg.pic {height:230px}
.lk .x {padding:2px 9px}
.extra .two,.extra #bottom .next {display:none}
.extra #bottom {height:74px}
.extra #bottom button {margin-right:auto}
.extra .wf-in {margin:84px auto 0;width:94%}
.wf-size img,.wagon {image-rendering:pixelated}
.wf-size {background:var(--surface)}
.wf-size .zs-o.next {background:transparent}
.wf-size.on {border-color:var(--accent)}
.wagon {width:436px;height:84px;transform:scale(2);display:block;margin:80px auto 62px}
.job,.dropzone,.mk-px-card,#help {padding:24px;border:1.5px solid var(--edge);border-radius:16px;background:var(--surface)}
.job p,.mk-px-card p {color:var(--text-soft)}
.job .bar {width:100%}
.dropzone {margin-top:40px;display:grid;place-items:center;height:300px;border-style:dashed}
.mk-px-card {display:flex;align-items:center;gap:40px;margin:85px 40px}
.mk-pxz-home {flex:none;width:160px;height:130px}
#help {margin:48px 0 0 auto;width:520px}
#help li {padding:16px 0}
#fin .fin-foot .sp {flex:1}
#fin .go {color:var(--on-accent);background:var(--accent)}
#fin .link {border:0;background:none}
#fin .fin-ok {line-height:1}
#fin .fin-step img {object-fit:contain}
"""

# App state is synthetic. Run the published graphics inside the same inert
# iframe as the rest of the installer. All card events stay in memory.
RUN = """
const demo = key.slice(6), one = q => document.querySelector(q);
const sample = {id:"sample", device:"brick", volume:"ZyperOS"};
state.cards = [sample];
const host = one("#main"), stageTitle = one(".wf-t");
const frame = (ms, fn) => {
    const start = performance.now();
    function tick(t) { if (t - start >= ms) fn(); else requestAnimationFrame(tick); }
    requestAnimationFrame(tick);
};
const screen = (title, html) => {
    stageTitle.textContent = title;
    document.body.classList.add("extra");
    one(".picks").hidden = true;
    one(".status-row").hidden = true;
    one(".status-row").style.display = "none";
    one("#rn").insertAdjacentHTML("beforeend", html);
};
if (demo === "wagon") {
    screen("Back up the card", '<canvas class="wagon"></canvas><section class="job"><p>Copying files to this computer</p><div class="bar"><i></i></div><p>65% of 64 GB</p></section>');
    const wagon = zHoard(one(".wagon"));
    wagon.start();
} else if (["lock","reseat","handheld"].includes(demo)) {
    zHow({lock:"locked", reseat:"reopen", handheld:"handheld"}[demo], sample);
} else if (demo === "size") {
    screen("Choose a card size", '<div class="wf-step on"><div class="wf-in"></div></div>');
    one(".wf-in").append(zSizes.make(0));
    frame(1500, () => {
        const btn = one("#wf-size-512");
        btn.classList.add("on");
        zSizes.pick(btn, () => {});
    });
} else if (demo === "wave" || demo === "drops") {
    if (demo === "drops") screen("Add games", '<div class="dropzone"><b>Drop games here</b></div>');
    beat = null;
    script = demo === "wave" ? wave() : drops();
} else if (demo === "doctor" || demo === "detective") {
    if (demo === "doctor") {
        screen("Check the files", '<div class="mk-px"><div class="mk-px-card"><div class="mk-pxz-home"></div><div><h2 class="mk-px-of">Check the game files</h2><p>One file needs attention.</p></div></div></div>');
        frame(9100, () => {
            one(".mk-px-of").textContent = "All files are ready";
            one(".mk-px-card p").textContent = "The check is complete.";
        });
    } else screen("Help", '<aside id="help"><h2>Set up a card</h2><ol><li>Choose a handheld</li><li>Choose the card</li><li>Select the files</li><li>Review your choices</li></ol></aside>');
    setLevel(2, false);
} else if (demo.startsWith("level")) {
    one("header").append(chip);
    if (demo === "leveloff") {
        setLevel(2, false);
        frame(1500, () => setLevel(0));
    } else setLevel(Number(demo.at(-1)));
} else {
    const stopped = demo === "stopped", removed = demo === "return";
    const ok = !stopped && !removed && demo !== "failed";
    screen("Copy files", '<div class="wf-in job"><p>Copying games and saves</p><div class="bar"><i></i></div></div>');
    if (removed) state.cards = [];
    zEnd.present({
        ok, calm:stopped, device:sample.device, cardId:sample.id, eject:{}, more:true,
        title:ok ? "Files copied" : stopped ? "Copy stopped" : "Copy incomplete",
        sub:ok ? "The card is ready." : "Some files remain on this computer.",
        problem:ok ? null : {kind:removed ? "removed" : "failed",
            head:removed ? "Insert the card again" : stopped ? "You stopped the copy" : "The card is full",
            say:"Three games remain.",go:stopped ? "" : "Try again"},
        rows:[], details:[], notes:[], tiles:[["12","Games"],["38","Saves"]],
        steps:[["Eject the card","Before you remove it"],["Insert the card","TrimUI Brick"],["Turn it on","Start ZyperOS"]],
        tally:{install:0,update:0,games:0,systems:[],saved:0,movies:0,songs:0,migrated:0},
        card:()=>({total:64, had:25, added:7, free:32, label:"Used"}), points:25
    });
    if (removed) frame(4200, () => { state.cards = [sample]; zEnd.cards(); });
    if (["eject","digup","takeaway"].includes(demo)) {
        const whenReady = () => {
            if (mode !== "check") return requestAnimationFrame(whenReady);
            if (demo === "eject") eject({currentTarget:fin.querySelector("[data-eject]")});
            else leave(demo === "digup" ? digUp : takeAway, () => {
                stageTitle.textContent = demo === "digup" ? "Add files" : "Choose a handheld";
                one(".job").remove();
                one(".picks").hidden = false;
            });
        };
        requestAnimationFrame(whenReady);
    }
}
"""


def build(ui, dest):
    """Add page-specific actions after installer.make_stage writes stage.html."""
    page = (dest / "stage.html").read_text()
    card = (ui.parents[1] / "site/pixel/icons/sd.png").read_bytes()
    style = STYLE.replace("CARD_IMAGE", "data:image/png;base64," + b64encode(card).decode())
    css = (ui / "stages.css").read_text()
    def span(a, b):
        start = css.index(a)
        return css[start:css.index(b, start)]
    styles = [span(".wf-sizes {", ".wf-size-p {"), span(".sdp {", ".sdp.none {"),
              span(".zv-face {", ".zv-bits {"), (ui / "howto.css").read_text(), style]
    sizes = (ui / "sizes.js").read_text()
    art = {f"zyper/{pose}-{i}.svg": "data:image/svg+xml;base64," +
           b64encode((ui / "zyper" / f"{pose}-{i}.svg").read_bytes()).decode()
           for pose in ("wag", "pose-hop") for i in range(6)}
    sizes = sizes.replace('new Image().src = "zyper/" + f + "-" + i + ".svg"', 'new Image().src = frames["zyper/" + f + "-" + i + ".svg"]')
    sizes = sizes.replace('src: "zyper/wag-0.svg"', 'src: frames["zyper/wag-0.svg"]')
    sizes = sizes.replace('!== s) x.img.src = s;', '!== frames[s]) x.img.src = frames[s];')
    how = (ui / "howto.js").read_text().split("window.zHow = show;")[0] + "window.zHow = show;\n})();"
    how = how.replace("foot.lastChild.focus({ preventScroll: true });", "")
    spring = re.search(r"^const REF_SPRING = .*", (ui / "app.js").read_text(), re.M)[0]
    # Wire only drawing modules. The sample card does not call app.js.
    scripts = ['const h = el;', 'const frames = ' + json.dumps(art) + ';', (ui / "motion.js").read_text(),
               spring, sizes, how, (ui / "hoard.js").read_text()]
    # Replace the page's desktop-only bindings with preview data.
    page = re.sub(r'const poster = \(\) => el\("img", .*?;', 'const poster = () => el("img", {src:document.getElementById("sample-brick").src, alt:""});', page, count=1)
    page = page.replace('const fin = el("section"', '''
    const size = n => n + " GB", cardGB = size, endEject = async () => { END.eject.done = true; };
    const fin = el("section"''', 1)
    page = page.replace("</style>\n<body>", "\n".join(styles) + "\n</style>\n<body>", 1)
    page = page.replace('<main class="body"', '<div id="track" class="track"></div><main class="body"', 1)
    start = page.rindex('if (key.startsWith("visit/"))')
    end = page.index('\n});', start)
    page = page[:start] + '\n'.join(scripts) + '\n' + RUN + page[end:]
    (dest / "extra.html").write_text(page)
    return {group: [("extra/" + key, name) for key, name in actions] for group, actions in GROUPS.items()}
