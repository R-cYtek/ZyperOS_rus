/* The build renders every link. JavaScript adds only the mobile disclosure. */
(() => {
  // The page's language's words for the ones this script writes (mk/site_i18n.py; none on the English page)
  const t = (() => { let w = {}; try { w = JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { /* English */ } return s => w[s] || s; })();
  const header = document.querySelector('[data-site-header]');
  if (!header) return;
  const toggle = header.querySelector('.zy-site-header__toggle');
  const menu = header.querySelector('.zy-site-header__links');
  const label = toggle.querySelector('[data-site-menu-label]');
  const mobile = matchMedia('(max-width: 900px)');
  let open = false;

  function setOpen(next, restoreFocus = false) {
    open = mobile.matches && next;
    menu.hidden = mobile.matches && !open;
    toggle.setAttribute('aria-expanded', String(open));
    label.textContent = open ? t('Close') : t('Menu');
    if (restoreFocus && mobile.matches) toggle.focus();
  }
  function resize() {
    const focusedLink = menu.contains(document.activeElement);
    const focusedToggle = document.activeElement === toggle;
    toggle.hidden = !mobile.matches;
    setOpen(false, mobile.matches && focusedLink);
    if (!mobile.matches && focusedToggle) menu.querySelector('a').focus();
  }
  toggle.addEventListener('click', () => setOpen(!open));
  header.addEventListener('keydown', event => {
    if (event.key === 'Escape' && open) {
      event.preventDefault();
      setOpen(false, true);
    }
  });
  menu.addEventListener('click', event => {
    if (event.target.closest('a') && open) setOpen(false, true);
  });
  document.addEventListener('click', event => {
    if (open && !header.contains(event.target)) setOpen(false, menu.contains(document.activeElement));
  });
  header.addEventListener('focusout', () => {
    setTimeout(() => {
      if (open && !header.contains(document.activeElement)) setOpen(false);
    }, 0);
  });
  mobile.addEventListener('change', resize);
  resize();

  // The globe: this page in each language (mk/site_i18n.py's lang_menu). It
  // works without this script, as a <details>; this closes it on a click
  // elsewhere and on Escape.
  const globe = header.querySelector('.zy-lang');
  if (globe) {
    document.addEventListener('click', event => { if (globe.open && !globe.contains(event.target)) globe.open = false; });
    globe.addEventListener('keydown', event => {
      if (event.key === 'Escape' && globe.open) { event.preventDefault(); globe.open = false; globe.querySelector('summary').focus(); }
    });
  }

  // A visitor whose browser asks for another of the site's languages is
  // offered this page in it, in its own words, at the foot of the screen,
  // where it moves nothing. A pick in the globe or a footer's list, or No, is
  // kept: the offer does not come back. It never moves anyone on its own.
  try {
    const list = [...header.querySelectorAll('.zy-lang a[hreflang]')];
    const here = document.documentElement.lang.toLowerCase();
    const of = w => list.find(a => {
      const c = a.hreflang.toLowerCase();
      if (w === c) return true;
      if (c === 'zh-hans') return /^zh(-cn|-sg|-hans.*)?$/.test(w);
      return w.split('-')[0] === c.split('-')[0];
    });
    const keep = code => { try { localStorage.setItem('zyperos-language', code); } catch { /* a private window */ } };
    document.querySelectorAll('.zy-lang a[hreflang], .f-langs a[hreflang], footer .langs a[hreflang]').forEach(a => a.addEventListener('click', () => keep(a.hreflang)));
    const wanted = (navigator.languages || [navigator.language]).map(w => String(w).toLowerCase()).map(of).find(Boolean);
    let kept = null;
    try { kept = localStorage.getItem('zyperos-language'); } catch { /* a private window */ }
    if (wanted && wanted.hreflang.toLowerCase() !== here && !kept) {
      const bar = document.createElement('aside');
      bar.className = 'lang-offer';
      bar.lang = wanted.hreflang;
      bar.setAttribute('aria-label', wanted.textContent);
      const go = document.createElement('a');
      go.href = wanted.getAttribute('href') + location.search + location.hash;
      go.hreflang = wanted.hreflang;
      go.textContent = wanted.dataset.offer;
      go.addEventListener('click', () => keep(wanted.hreflang));
      const no = document.createElement('button');
      no.type = 'button';
      no.textContent = wanted.dataset.close;
      no.addEventListener('click', () => { keep(here); bar.remove(); });
      bar.append(go, no);
      document.body.append(bar);
    }
  } catch { /* the page in its own language */ }
})();
