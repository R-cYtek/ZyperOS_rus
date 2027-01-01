# SPDX-License-Identifier: GPL-3.0-only
"""The reading layout. Text and addresses come from the selected book and locale."""
import html
import re

import docs
from . import lesson
from .design import DESIGN

esc = html.escape
GITHUB = 'https://github.com/tarikbc/ZyperOS'
ICONS = {
    'overview': 'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
    'apps': 'M3 4h18v16H3zM3 8h18M7 12l3 2-3 2m6 0h4',
    'system': 'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
    'design': 'M12 2l10 5-10 5L2 7zM2 12l10 5 10-5M2 17l10 5 10-5',
    'porting': 'M7 2h10q2 0 2 2v16q0 2-2 2H7q-2 0-2-2V4q0-2 2-2ZM8 5h8v7H8zM8 17h4m-2-2v4m4-1h.2m1.8-2h.2',
    'contributing': 'M6 4v11m0 4a2 2 0 1 0 0-4 2 2 0 1 0 0 4ZM6 13q11 0 11-5M17 8a2 2 0 1 0 0-4 2 2 0 1 0 0 4Z',
    'reference': 'M12 6q-5-3-10-1v14q5-2 10 1 5-3 10-1V5q-5-2-10 1v14',
    'search': 'M17 10.5a6.5 6.5 0 1 1-13 0 6.5 6.5 0 1 1 13 0ZM15 15l6 6',
    'next': 'm9 6 6 6-6 6', 'arrow':'M4 12h16m-6-6 6 6-6 6',
    'down': 'm6 9 6 6 6-6', 'external':'M6 18 18 6M7 6h11v11',
    'menu':'M3 6h18M3 12h18M3 18h18', 'x':'M6 6l12 12M6 18 18 6',
    'sun':'M7 12a5 5 0 1 0 10 0 5 5 0 1 0-10 0M12 1v2m0 18v2M1 12h2m18 0h2M4 4l1.5 1.5m13 13L20 20M4 20l1.5-1.5m13-13L20 4',
    'moon':'M21 13A9 9 0 1 1 11 3a7 7 0 0 0 10 10Z',
    'globe':'M2 12a10 10 0 1 0 20 0 10 10 0 1 0-20 0ZM2 12h20M12 2q-8 10 0 20 8-10 0-20',
    'github':'M9 22v-4c-4 1-4.5-2-6-2.5m12 6.5v-4c0-1.3-.5-2-1-2.4 3.4-.4 6.5-1.7 6.5-6a5 5 0 0 0-1.5-3.7 4.9 4.9 0 0 0-.1-3.7c-1.7-.1-3.2.8-4 1.3a15 15 0 0 0-5.8 0C8 2.8 6.8 2.1 5 2.2a5 5 0 0 0 0 3.7A5 5 0 0 0 3.5 10c0 4 3 5.3 6.5 5.6A3.5 3.5 0 0 0 9 18',
    'play':'M6 4l13 8-13 8Z', 'pause':'M7 5h2v14H7zM15 5h2v14h-2z',
    'checks':'M9 5h11M9 12h11M9 19h11M2 5l1.5 1.5L6 3.5M2 12l1.5 1.5 2.5-3M2 19l1.5 1.5 2.5-3',
    'sdk':'M8 6l-6 6 6 6m8-12 6 6-6 6M14 4l-4 16',
    'examples':'M3 5h8v6H3zM15 5h6v14h-6zM3 15h8v4H3z',
    'board':'M4 3h16v18H4zM8 7v6m4-6v10m4-10v3',
    'terminal':'m5 6 6 6-6 6m8 0h6',
}

def icon(key):
    return f'<svg class="di di-{key}" aria-hidden="true" viewBox="0 0 24 24"><path d="{ICONS[key]}"/></svg>'


def between(text, start, stop):
    a = text.index(start)
    return text[a:text.index(stop, a)]


def locale_menu(lang, path, languages):
    rows = ''.join(f'<a lang="{l["hreflang"]}" href="{docs.i18n.address(l, path)}"'
                   f'{" aria-current=\"page\"" if l == lang else ""}>{esc(l["name"])}</a>' for l in languages)
    return (f'<details class="language"><summary>{icon("globe")}<span>{esc(lang["name"])}</span>'
            f'{icon("down")}</summary><div>{rows}</div></details>')


class Edition:
    def __init__(self, lang, labels, books, built):
        self.design = None
        self.lang = lang
        self.base = f'/{lang["dir"]}' if lang["dir"] else ''
        self.frame = docs.i18n.table("frame", lang['code']) if self.base else {}
        self.ui = labels[lang["code"]]
        self.books = books
        self.built = built
        self.routes = {docs.address(v.entry): v for v in built.values()}
        self.chapters = {}
        self.titles = {}
        for book in books:
            pages = [p for p in docs.pages_of([book]) if p['key'] in built]
            if not pages:
                continue
            k = book['id']
            self.titles[k] = self.word(book['tab'])
            items = []
            for name, group in book['groups']:
                rows = []
                for item in group:
                    if item['key'] not in built or docs.address(item) == DESIGN:
                        continue
                    url = self.base + docs.address(item)
                    rows.append(f'<a href="{url}">{self.word(built[item["key"]].title)}</a>')
                if rows:
                    items.append(f'<p>{self.word(name)}</p>' + ''.join(rows))
            self.chapters[k] = (self.base + docs.address(pages[0]), ''.join(items))
        self.titles["design"] = self.ui["design"]

    def word(self, name):
        return esc(html.unescape(self.frame.get(docs.i18n.key(name), name)), quote=False)

    def link(self, label, path, glyph):
        return f'<a href="{path}">{icon(glyph)}<span>{label}</span></a>'

    def rail(self, route, current):
        ui, base = self.ui, self.base
        here = ' aria-current="page"' if route == '/docs/' else ''
        items = [f'<a href="{base}/docs/"{here}>{icon("overview")}{ui["home"]}</a>',
                 f'<p class="nav-section">{ui["guides"]}</p>']
        for key in ('apps','system','design','porting','contributing','reference'):
            if key == 'design' and self.design:
                active = route == DESIGN
                items.append(f'<details class="nav-book"{" open" if active else ""}>'
                             f'<summary>{icon(key)}<span>{self.titles[key]}</span>{icon("next")}</summary>'
                             f'<div class="nav-links" id="design-links">{self.design.links}</div></details>')
            elif key in self.chapters:
                url, links = self.chapters[key]
                active = current == key
                if active:
                    links = links.replace(f'href="{base}{route}"', f'href="{base}{route}" aria-current="page"')
                items.append(f'<details class="nav-book"{" open" if active else ""}>'
                             f'<summary>{icon(key)}<span>{self.titles[key]}</span>{icon("next")}</summary>'
                             f'<div class="nav-links">{links}</div></details>')
        shortcuts = [('sdk','The app SDK','/docs/reference/sdk-opening/'),
                     ('terminal','The commands','/docs/reference/zyper/'),
                     ('examples','The five examples','/docs/apps/examples/'),
                     ('checks','The checks','/docs/reference/checks/')]
        items.append(f'<p class="nav-section">{ui["quick"]}</p>')
        for glyph,label,link in shortcuts:
            if link in self.routes:
                items.append(self.link(self.word(label), base + link, glyph))
        if DESIGN in self.routes:
            items.append(self.link(ui['handhelds'], base+DESIGN+'#handhelds','porting'))
        items.append(self.link(self.word("The Board"), docs.SITE + '/board', 'board').replace('</a>', icon("external")+'</a>'))
        return f'''<aside id="doc-rail">
  <div class="nav-head"><a class="wordmark" href="{base}/docs/"><img alt="ZyperOS" width="162" height="46" src="/docs-ui/lockup.png"></a>
    <button class="d-icon on-small" data-menu aria-label="{self.word("Close")}">{icon("x")}</button></div>
  <button class="query" data-search-open>{icon("search")}{self.word("Search the docs")}<kbd>/</kbd></button>
  <nav class="books" aria-label="{self.word("Docs")}">{''.join(items)}</nav>
  <a class="nav-exit" href="{docs.SITE}{base}/">{icon("external")} ZyperOS.com</a>
</aside>
<button class="d-shade" data-menu aria-label="{self.word("Close")}"></button>'''

    def bar(self, route, section, title):
        folder = '<a class="top-docs" href="'+self.base+'/docs/">'+self.ui['docs']+'</a>'
        chapter = ''
        if route == DESIGN:
            chapter = f'<a class="trail" href="{self.base}{DESIGN}">{self.ui["design"]}</a>'
            chapter = icon("next") + chapter
            title = f'<span id="current">{html.escape(self.design.text("Overview"))}</span>'
        elif section in self.chapters:
            chapter = f'{icon("next")}<a class="trail" href="{self.chapters[section][0]}">{self.titles[section]}</a>'
        lang = locale_menu(self.lang, route, docs.i18n.site().LANGS)
        return f'''<header class="doc-top"><button class="d-icon on-small" data-menu aria-controls="doc-rail" aria-expanded="false" aria-label="{self.word('Docs')}">{icon("menu")}</button>
          <div class="trail-wrap">{folder}{chapter}{icon("next")}<span>{title}</span></div>
          <button class="d-icon on-small" data-search-open aria-label="{self.word('Search the docs')}">{icon("search")}</button>
          {lang}<button class="d-icon" data-light aria-label="{self.ui["theme"]}">{icon("sun")}{icon("moon")}</button>
          <a class="repo" href="{GITHUB}" target="_blank" rel="noopener" aria-label="GitHub">{icon("github")} <span>GitHub</span>{icon("external")}</a>
        </header>'''

    def home(self, compiled, widgets):
        # Render the home page from the same translated material as the
        # Markdown reader. Keep title, lead, link labels and hrefs together.
        ui, base = self.ui, self.base
        intro, paths, refs, notes = re.findall(r'<section[^>]*>(.*?)</section>', compiled, re.S)
        intro = intro.strip().replace('class="btn go"', 'class="d-button primary"').replace('class="btn alt"', 'class="d-button secondary"')
        intro = re.sub(r'(<a class="d-button primary"[^>]*>[^<]+)', rf'\1{icon("arrow")}', intro)
        intro = intro.replace('class="lead"', 'class="banner-summary"')
        hero = f'''<div class="mast">
  <canvas data-sky width="432" height="120" aria-hidden="true"></canvas>
  <div class="mast-copy">{intro}</div>
  <button class="d-icon sky-stop" data-pause="{ui['pause']}" data-play="{ui['play']}" aria-label="{ui['pause']}" hidden>{icon("pause")}{icon("play")}</button>
</div>'''
        topics = {}
        for href, title, desc in re.findall(r'<li><a href="([^"]+)">.*?<b>(.*?)</b><span>(.*?)</span>', paths, re.S):
            name = href.split('/docs/')[-1].split('/')[0] if '/docs/' in href else 'board'
            topics[name] = (href, title, desc)
        if DESIGN in self.routes:
            topics['design'] = (base + DESIGN, ui['design'], ui['blurb'])
        art = {
            'apps': '''<div class="pic-pad"><img src="/pixel/icons/heart.png" alt=""><img src="/pixel/icons/pad.png" alt=""><img src="/pixel/icons/star.png" alt=""></div>''',
            'design': '''<div class="pic-painter"><i></i><i></i><i></i><img src="/docs-ui/painter.png" alt=""></div>''',
            'porting': '''<div class="pic-devices"><img src="/docs-ui/brick.png" alt=""><img src="/docs-ui/pixel2.png" alt=""><img src="/docs-ui/r36s.png" alt=""></div>''',
            'contributing': '<img class="pic-laptop" src="/pixel/icons/laptop.png" alt="">',
        }
        def topic(key, feature):
            href, title, desc = topics[key]
            if key == 'porting':
                title = self.word('Port to a handheld')
            picture = f'<div class="topic-art" aria-hidden="true">{art[key]}</div>' if feature else icon(key)
            return f'''<a class="topic" href="{href}">{picture}
            <div><h3>{title} {icon("arrow")}</h3><p>{desc}</p></div></a>'''
        featured = [k for k in ('apps', 'design', 'porting', 'contributing') if k in topics][:3]
        cards = ''.join(topic(k,True) for k in featured)
        more = ''.join(topic(k,False) for k in topics if k not in featured)
        refs = refs.replace('class="refs"', 'class="lookup"')
        notes = notes.replace('class="made"', 'class="principles"')
        demo = self.lesson if 'lantern-run' in widgets and 'apps' in self.chapters else ''
        return f'''<main id="content" class="start" tabindex="-1">{hero}
<section><h2>{ui['topics']}</h2><div class="topic-grid">{cards}</div>
<div class="more-topics">{more}</div></section>
{demo}
<section>{refs}</section><section>{notes}</section>
<p class="page-source"><a href="{docs.SOURCE}docs/index.md">docs/index.md {icon("external")}</a><a href="/docs.md">{self.word('Read it as text')}</a></p></main>'''

    @property
    def lesson(self):
        return lesson.render(docs.ROOT, self.base, highlight=docs.hl_c)

    def read(self, route, compiled, widgets):
        body = between(compiled, '<div id="content">', '<footer class="foot">')
        # The rail replaces both the book bar and the old in-page sidebar.
        body = re.sub(r'<nav class="side" .*?</nav>\s*', '', body, count=1, flags=re.S)
        body = re.sub(r'<nav class="crumbs" .*?</nav>\s*', '', body, count=1, flags=re.S)
        body = body.replace('<div id="content">', '<div id="content" tabindex="-1">', 1)
        if 'lantern-run' in widgets and 'apps' in self.chapters:
            body = body.replace('<p class="page-source">', self.lesson + '<p class="page-source">', 1)
        if 'example-gallery' in widgets:
            # The examples' headings and screenshots stay in Markdown.
            # Build a visual contents list and link each example to its C file.
            strip = []
            def example(m):
                anchor, title, image, key = m.group(1,2,3,4)
                path = f'sdk/examples/{key}/main.c'
                if not (docs.ROOT/path).is_file():
                    raise docs.Fault(f'Missing SDK example: {path}')
                strip.append(f'<a href="#{anchor}"><img src="{image}" alt="">{title}</a>')
                return m[0] + f'<a class="example-source" href="{docs.SOURCE}{path}">{path} {icon("external")}</a>'
            body = re.sub(r'<h2 id="([\w-]+)">(.*?)</h2>\s*<figure class="screen"><img src="(/docs/img/sdk-examples-([\w-]+)-shots-1.png)"[^>]*>.*?</figure>',
                          example,body)
            if not strip:
                raise docs.Fault('No example images in the SDK examples page')
            body = body.replace('</header>', '<div class="shot-nav">' + ''.join(strip) + '</div></header>',1)
        if 'device-links' in widgets:
            def device(m):
                key,label=m.groups()
                if not (docs.ROOT / f'design/handhelds/models/{key}-thumb.png').is_file():
                    return m[0]
                return (f'<tr id="{key}"><th scope="row"><a class="device-link" href="{self.base}{DESIGN}#handhelds/{key}">'
                        f'<img loading="lazy" width="42" height="49" alt="" src="{DESIGN}handhelds/{key}-thumb.png">'
                        f'<span>{label}</span></a></th>')
            body = re.sub(r'<tr id="([a-z0-9]+)"><th scope="row"(?: lang="en")?>([^<]+)</th>',device,body)
        if 'design-link' in widgets:
            body = body.replace('</header>',f'<a class="launch-design" href="{self.base}{DESIGN}">{icon("design")}{self.ui["design"]} {icon("arrow")}</a></header>',1)
        return body

    def page(self, route, page, compiled, assets):
        home = page.entry['kind'] == 'home'
        current = 'design' if route == DESIGN else page.entry['book']
        head = compiled.partition('</head>')[0]
        head = head.replace('<meta name="color-scheme" content="light dark">', '<meta name="color-scheme" content="dark light">')
        head += f'''<link rel="stylesheet" href="/docs-ui/interface.css?v={assets["interface.css"]}">
<noscript><link rel="stylesheet" href="/docs-ui/static.css"></noscript>
<script src="/docs-ui/site.js?v={assets["site.js"]}" defer></script>'''
        if home:
            head += f'\n<script src="{DESIGN}clock.js" defer></script>\n<script src="/docs-ui/cover.js?v={assets["cover.js"]}" defer></script>'
        widgets = page.entry.get('widgets', ())
        body = (self.home(between(compiled, '<main class="home">', '</main>'), widgets)
                if home else self.read(route, compiled, widgets))
        if route == DESIGN:
            head += '\n' + self.design.head()
            body = self.design.embed(body)
        if 'class="lesson"' in body:
            head += f'''<link rel="stylesheet" href="/docs-ui/lesson.css?v={assets["lesson.css"]}">
<script src="/docs-ui/lesson.js?v={assets["lesson.js"]}" defer></script>'''
        title = self.ui["home"] if home else self.word(page.title)
        return f'''{head}
</head>
<body class="manual" data-dir="{self.lang['dir']}">
<a class="skip" href="#content">{self.word("Skip to the page")}</a>
{self.rail(route, current)}
<div class="doc-body">
{self.bar(route, current, title)}
{body}
</div>
{compiled[compiled.index('<dialog class="search"'):]}'''
