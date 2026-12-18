/* The Board's page script. Every page works without it; it adds: the typed
 * post kept through sign-in, similar requests while you type, votes and
 * follows without a reload, and the waiting page that notices the email
 * link was opened elsewhere. */
(() => {
  const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
  const esc = v => String(v).replace(/[&<>"']/g, c => ESC[c]);
  const STATUS = { new: "New", accepted: "Accepted", progress: "In progress", ready: "Ready to test", released: "Released" };
  const KEY = "zb-draft";

  const ZB = {
    saveDraft(store, kind, fields) {
      try { store.setItem(KEY, JSON.stringify({ kind, fields, at: Date.now() })); } catch {}
    },
    loadDraft(store, kind) {
      try {
        const d = JSON.parse(store.getItem(KEY) || "null");
        return d && d.kind === kind && Date.now() - d.at < 7 * 864e5 ? d.fields : null;
      } catch { return null; }
    },
    clearDraft(store) { try { store.removeItem(KEY); } catch {} },
    similarHtml(list) {
      if (!list || !list.length) return "";
      return `<p class="small">Is it one of these? Your vote counts more than a second post.</p><ul class="simlist">${list.map(s =>
        `<li><span><a href="/board/${Number(s.id)}" target="_blank" rel="noopener"><b>${esc(s.title)}</b></a><small>${Number(s.votes) === 1 ? "1 vote" : Number(s.votes) + " votes"} · ${esc(STATUS[s.status] || "")}</small></span></li>`).join("")}</ul>`;
    },
    // The comment box's pictures: how many, and the ones kept (at most 3)
    picCount(n) { return n ? `${n} of 3 pictures` : "Up to 3 pictures"; },
    keepPics(list, drop) { return Array.from(list).filter((_, i) => i !== drop).slice(0, 3); },
  };
  globalThis.ZB = ZB;
  if (typeof document === "undefined") return;

  const store = (() => { try { return window.localStorage; } catch { return null; } })();
  const flags = (() => { try { return window.sessionStorage; } catch { return null; } })();

  // A post that reached its page: the kept text is no longer needed
  if (/^\/board\/\d+$/.test(location.pathname) && flags && flags.getItem("zb-sent")) { flags.removeItem("zb-sent"); if (store) ZB.clearDraft(store); }

  const form = document.querySelector("form[data-draft]");
  if (form && store) {
    const kind = form.elements.kind.value;
    const sel = n => form.elements[n];
    const val = n => (sel(n) ? sel(n).value : "");
    const fields = () => ({ title: val("title"), body: val("body"), handheld: val("handheld"), handheld_other: val("handheld_other"), board: val("board"), found_on: val("found_on") });
    const kept = ZB.loadDraft(store, kind);
    if (kept && !sel("title").value && !sel("body").value) {
      sel("title").value = kept.title || ""; sel("body").value = kept.body || "";
      if (sel("handheld_other")) sel("handheld_other").value = kept.handheld_other || "";
      for (const n of ["handheld", "found_on", "board"]) if (sel(n) && kept[n] && [...sel(n).options].some(o => o.value === kept[n])) sel(n).value = kept[n];
    }
    form.addEventListener("input", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("change", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("submit", () => { ZB.saveDraft(store, kind, fields()); if (flags) flags.setItem("zb-sent", "1"); });

    // the title's count, n/120
    const count = form.querySelector("[data-count]");
    const tally = () => { if (count) { const n = sel("title").value.length, max = sel("title").maxLength; count.textContent = `${n}/${max}`; count.classList.toggle("near", n > max - 15); } };
    sel("title").addEventListener("input", tally); tally();
    const box = form.querySelector("[data-similar]");
    let t = 0, last = "";
    const look = async () => {
      const q = form.elements.title.value.trim();
      if (q === last) return;
      last = q;
      if (q.length < 4) { box.innerHTML = ""; return; }
      try {
        const r = await fetch(`/board/api/similar?q=${encodeURIComponent(q)}&handheld=${encodeURIComponent(form.elements.handheld.value)}`);
        if (q === last) box.innerHTML = ZB.similarHtml(await r.json());
      } catch {}
    };
    form.elements.title.addEventListener("input", () => { clearTimeout(t); t = setTimeout(look, 250); });
    look();
  }

  // Votes without a reload; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".voteform");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".vote"), n = b.querySelector("span");
    const on = !b.classList.contains("on");
    b.classList.toggle("on", on);
    b.setAttribute("aria-pressed", String(on));
    n.textContent = String(Number(n.textContent) + (on ? 1 : -1));
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    say(on ? "voted" : "unvoted");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
      document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax";
    } catch { f.submit(); }
  });

  // Zyper blinks at rest, every three to six seconds (zyper-blink-gap), as
  // on the File Transfer page; he shuts his eyes while a code is typed
  const ms = n => parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--t-" + n)) || 0;
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  for (const zy of document.querySelectorAll(".zy")) {
    if (still) break;
    const blink = () => {
      if (!zy.classList.contains("tilt") && !zy.classList.contains("typing")) { zy.classList.add("shut"); setTimeout(() => zy.classList.remove("shut"), ms("zyper-blink") || 134); }
      setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
    };
    setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
  }
  const code = document.getElementById("code"), gz = document.querySelector(".gatehead .zy");
  if (code && gz) {
    code.addEventListener("focus", () => gz.classList.add("shut", "typing"));
    code.addEventListener("blur", () => gz.classList.remove("shut", "typing"));
  }

  // A form sent once: its button says so and takes no second press
  // The track's tooltips: a tap or click keeps one open (touch has no hover),
  // a tap elsewhere or Escape closes it
  const segs = [...document.querySelectorAll(".segs .seg")];
  if (segs.length) {
    const close = () => segs.forEach(s => s.classList.remove("show"));
    // Keep the tooltip 8 px inside the screen, measured as it opens
    const fit = s => {
      const t = s.querySelector(".tip"); t.style.marginLeft = "0px";
      const r = t.getBoundingClientRect(), m = 8, w = document.documentElement.clientWidth;
      t.style.marginLeft = (r.left < m ? m - r.left : r.right > w - m ? w - m - r.right : 0) + "px";
    };
    segs.forEach(s => {
      const b = s.querySelector(".segb");
      b.addEventListener("pointerenter", () => fit(s));
      b.addEventListener("focus", () => fit(s));
      b.addEventListener("click", e => { const on = s.classList.contains("show"); close(); if (!on) { fit(s); s.classList.add("show"); } e.stopPropagation(); });
    });
    document.addEventListener("click", close);
    document.addEventListener("keydown", e => { if (e.key === "Escape") close(); });
  }

  // The board's finder: a changed select shows its list at once
  const finder = document.querySelector("form.finder");
  if (finder) finder.querySelectorAll("select").forEach(x => x.addEventListener("change", () => finder.requestSubmit ? finder.requestSubmit() : finder.submit()));

  // Email sign-in: Cloudflare's human check runs when Send is pressed, out of
  // sight; only if it needs a click does it open, in a popup over the page
  const hf = document.querySelector("form[data-human]");
  if (hf) {
    const dlg = document.querySelector("dialog.human"), box = dlg.querySelector(".human-box");
    const err = dlg.querySelector("[data-human-err]"), tok = hf.querySelector("[name=cf-turnstile-response]");
    const btn = hf.querySelector("button:not([type=button])");
    let wid = null, tries = 0;
    const idle = () => btn.removeAttribute("aria-busy");
    const fail = () => { err.hidden = false; if (!dlg.open) dlg.showModal(); idle(); };
    dlg.querySelector("[data-human-close]").addEventListener("click", () => { dlg.close(); idle(); if (wid !== null) window.turnstile.reset(wid); });
    dlg.addEventListener("cancel", idle);
    const run = () => {
      if (!window.turnstile) { if (++tries > 40) return fail(); return setTimeout(run, 150); }
      err.hidden = true;
      if (wid === null) wid = window.turnstile.render(box, {
        sitekey: hf.dataset.human, execution: "execute", appearance: "interaction-only", size: "flexible", "response-field": false,
        callback: t => { tok.value = t; if (dlg.open) dlg.close(); hf.submit(); },
        "before-interactive-callback": () => { if (!dlg.open) dlg.showModal(); },
        "error-callback": fail, "timeout-callback": fail, "expired-callback": () => { tok.value = ""; },
      });
      window.turnstile.execute(box);
    };
    hf.addEventListener("submit", e => {
      if (tok.value) return;
      e.preventDefault();
      btn.setAttribute("aria-busy", "true");
      run();
    });
  }

  document.addEventListener("submit", e => {
    const b = e.target.querySelector("button[type=submit], button:not([type])");
    if (b && !e.defaultPrevented) setTimeout(() => b.setAttribute("aria-busy", "true"), 0);
  });

  // One-line messages (DESIGN.md 11.8): the action's word, held for
  // hold-short and gone in fade-out, while Zyper in the header hops
  const SAY = {
    voted: "Voted. You follow it now.", unvoted: "Vote taken back.", followed: "Following. You hear when it moves.", unfollowed: "Not following now.",
    commented: "Comment posted.", claimed: "It's yours. Put the PR line in your PR.", asked: "Asked. A maintainer OKs it once the design is agreed.",
    approved: "Approved. The work can start.", joined: "You joined the work.", still: "Thanks. The 14 days start again.", letgo: "It's open for others again.",
    ended: "The claim ended.", declined: "Not yet: the design comes first.", edited: "Saved.", saved: "Saved.", "not-version": "Not a version. Type it as 1.1.3.", "commented-no-pics": "Commented. Its pictures did not save: that is a day's uploads.", "not-done": "It could not run now. The draft still waits; see why on it.", accepted: "Accepted. It's on the board.",
    closed: "Closed. The reporter sees why.", merged: "Merged. Votes and followers moved.", hidden: "Hidden.", "hidden-comment": "Comment hidden.",
    blocked: "Hidden and blocked.", picture: "Picture added.", logs: "Logs added. Thank you.", "asked-reporter": "Asked. You hear when they answer.", "taken-down": "Taken down. You can open it again for 30 days.", "close-asked": "Asked. A maintainer decides.", reopened: "Open again.", kept: "Kept open.",
    works: "Thanks for testing it.", broken: "Sent to the developers.", sent: "Sent.", name: "Name saved.",
    "messages-on": "Messages on.", "messages-off": "Messages off.", copied: "Copied.",
  };
  const headZy = document.querySelector(".bbar .zy");
  function hop() {
    if (!headZy || still) return;
    headZy.classList.remove("hop"); void headZy.offsetWidth; headZy.classList.add("hop");
    setTimeout(() => headZy.classList.remove("hop"), (ms("zyper-hop") || 280) + (ms("hold-zyper-open") || 80) + 40);
  }
  let toastT = 0;
  function say(code) {
    const text = SAY[code]; if (!text) return;
    let t = document.querySelector(".toast");
    if (!t) { t = document.createElement("div"); t.className = "toast"; t.setAttribute("role", "status"); document.body.append(t); }
    t.innerHTML = '<svg class="px" viewBox="0 0 7 7" aria-hidden="true" shape-rendering="crispEdges"><path fill="currentColor" d="M6 0h1v1h-1zM5 1h2v1h-2zM0 2h1v1h-1zM4 2h2v1h-2zM0 3h2v1h-2zM3 3h2v1h-2zM1 4h3v1h-3zM2 5h1v1h-1z"/></svg><span></span>';
    t.querySelector("span").textContent = text;
    t.classList.remove("out"); t.classList.add("in");
    clearTimeout(toastT);
    toastT = setTimeout(() => { t.classList.add("out"); }, ms("hold-short") || 1600);
    hop();
  }
  const ok = (document.cookie.match(/(?:^|; )zb_ok=([\w-]+)/) || [])[1];
  if (ok) { document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax"; say(ok); }
  ZB.say = say;

  // Copy buttons (the line a developer puts in a PR)
  document.addEventListener("click", async e => {
    const b = e.target.closest("[data-copy]");
    if (!b) return;
    try { await navigator.clipboard.writeText(b.getAttribute("data-copy")); b.textContent = "Copied"; say("copied"); setTimeout(() => { b.textContent = "Copy"; }, ms("hold-short") || 1600); } catch {}
  });

  // The waiting page: once the link was opened in another tab, carry on here
  const wait = document.querySelector("[data-wait]");
  if (wait) {
    const go = wait.getAttribute("data-wait") || "/board";
    const tick = async () => {
      try { if ((await (await fetch("/board/api/me", { cache: "no-store" })).json()).signedIn) { location.href = go; return; } } catch {}
      setTimeout(tick, 3000);
    };
    setTimeout(tick, 3000);
  }

  // The comment box: each chosen picture as a thumbnail you can take off.
  // The file input itself keeps the kept pictures, so the form sends them.
  const pics = document.getElementById("cpics");
  const thumbs = document.querySelector("[data-thumbs]"), pcount = document.querySelector("[data-pcount]");
  if (pics && thumbs && pcount && typeof DataTransfer === "function") {
    let urls = [];
    const set = list => { const dt = new DataTransfer(); list.forEach(f => dt.items.add(f)); pics.files = dt.files; draw(); };
    const draw = () => {
      urls.forEach(u => URL.revokeObjectURL(u));
      const files = Array.from(pics.files);
      urls = files.map(f => URL.createObjectURL(f));
      thumbs.hidden = !files.length;
      thumbs.innerHTML = files.map((f, i) => `<span class="thumb"><img src="${urls[i]}" alt="Picture ${i + 1}"><button type="button" class="x" aria-label="Take picture ${i + 1} off" data-drop="${i}">×</button></span>`).join("");
      pcount.textContent = ZB.picCount(files.length);
    };
    // A second choice adds to the first (a file input alone would replace it)
    let kept = [];
    pics.addEventListener("change", () => { kept = ZB.keepPics([...kept, ...pics.files], -1); set(kept); });
    thumbs.addEventListener("click", e => { const b = e.target.closest("[data-drop]"); if (b) { kept = ZB.keepPics(kept, Number(b.dataset.drop)); set(kept); } });
  }
})();
