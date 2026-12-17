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
    const fields = () => ({ title: sel("title").value, body: sel("body").value, handheld: sel("handheld") ? sel("handheld").value : "", found_on: sel("found_on") ? sel("found_on").value : "" });
    const kept = ZB.loadDraft(store, kind);
    if (kept && !sel("title").value && !sel("body").value) {
      sel("title").value = kept.title || ""; sel("body").value = kept.body || "";
      for (const n of ["handheld", "found_on"]) if (sel(n) && kept[n] && [...sel(n).options].some(o => o.value === kept[n])) sel(n).value = kept[n];
    }
    form.addEventListener("input", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("change", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("submit", () => { ZB.saveDraft(store, kind, fields()); if (flags) flags.setItem("zb-sent", "1"); });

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
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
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
  document.addEventListener("submit", e => {
    const b = e.target.querySelector("button[type=submit], button:not([type])");
    if (b && !e.defaultPrevented) setTimeout(() => b.setAttribute("aria-busy", "true"), 0);
  });

  // Copy buttons (the line a developer puts in a PR)
  document.addEventListener("click", async e => {
    const b = e.target.closest("[data-copy]");
    if (!b) return;
    try { await navigator.clipboard.writeText(b.getAttribute("data-copy")); b.textContent = "Copied"; setTimeout(() => { b.textContent = "Copy"; }, 1600); } catch {}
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
})();
