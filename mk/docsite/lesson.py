# SPDX-License-Identifier: GPL-3.0-only
"""A progressive example from the first app tutorial and its actual captures."""
from html import escape
import json
from pathlib import Path
import re
from struct import unpack


# tools/docs-tutorial-check.py captures these four configurations after step 5.
VIEWS = (
    ("look", "GKD Pixel 2", "4:3", "Light", "pixel2"),
    ("dark", "GKD Pixel 2", "4:3", "Dark", "pixel2"),
    ("wide", "TrimUI Smart Pro", "16:9", "Light", "smartpro"),
    ("square", "R36S Plus", "1:1", "Light", "r36splus"),
)


def render(root, base='', highlight=escape):
    root = Path(root)
    words = json.loads(Path(__file__).with_name('lesson-words.json').read_text(encoding='utf-8'))
    row = words[base.strip('/') or 'en']
    if row.keys() != words['en'].keys():
        raise ValueError(f'Incomplete lesson translation for {base}')
    ui = {key: escape(value, quote=True) for key, value in row.items()}
    tutorial = (root / 'sdk/docs/start.md').read_text(encoding='utf-8')
    tests = (root / 'sdk/docs/test.md').read_text(encoding='utf-8')
    tokens = (root / 'sdk/include/zyper/tokens.h').read_text(encoding='utf-8')
    raised = dict(re.findall(r'^#define ZY_(LIGHT|DARK)_RAISED\s+0x([0-9a-fA-F]{6})', tokens, re.M))
    options = []
    for shot, device, aspect, theme, model in VIEWS:
        name = f'first-app-{shot}.png'
        with (root / 'sdk/docs/shots' / name).open('rb') as f:
            f.seek(16)
            w, h = unpack('>II', f.read(8))
        cmd = ('ZY_THEME=dark ' if theme == 'Dark' else '') + f'zyper run --as {model}'
        if f'shots/{name}' not in tutorial or cmd not in tests:
            raise ValueError(f'Check the Lantern Run tutorial profile for {device} in {theme}')
        options.append((f'/docs/img/sdk-docs-shots-{name}', f'{device} · {aspect} · {ui[theme]}', w, h, cmd, raised[theme.upper()]))
    _, label, width, height, command, _ = options[0]
    choices = ''.join(
        f'<option data-label="{title}" data-size="{w} × {h}" data-cmd="{cmd}" data-raised="#{color}">{title}</option>'
        for _, title, w, h, cmd, color in options)
    # The HTML owns all capture URLs. JavaScript switches by position,
    # including when canvas is unavailable and a static image must stay.
    captures = ''.join(
        f'<img loading="lazy" src="{url}" alt="Lantern Run · {title}"'
        f' width="{w}" height="{h}"{" hidden" if n else ""}>'
        for n, (url, title, w, h, _, _) in enumerate(options))
    # One source of truth for the full, copyable C blocks and their line links.
    blocks = {m[1].splitlines()[0]: (m[1], tutorial.count('\n', 0, m.start(1)) + 1)
              for m in re.finditer(r'^```c title="main.c"\n(.*?)\n```$', tutorial, re.M | re.S)}
    tabs, panels = [], []
    for n, (title, start) in enumerate([('Draw', 'static void draw('), ('Input', 'while (running)'), ('Sound', 'case ZY_EV_DOWN:')]):
        title = ui[title]
        code, line = next(v for name, v in blocks.items() if name.startswith(start))
        end = line + code.count('\n')
        url = f'https://github.com/tarikbc/ZyperOS/blob/main/sdk/docs/start.md#L{line}-L{end}'
        tabs.append(f'<button type="button" aria-pressed="{str(n == 0).lower()}" data-block="{n}">{title}</button>')
        panels.append(f'<div class="lesson-source" data-snippet="{n}"{" hidden" if n else ""}>'
                      f'<div class="lesson-file"><a href="{url}">main.c · {title}</a>'
                      f'<button type="button" hidden data-lesson-copy>{ui["copyCode"]}</button></div>'
                      f'<pre tabindex="0"><code>{highlight(code)}</code></pre></div>')
    href = escape(base.rstrip('/'), quote=True) + '/docs/apps/first-app/#5-make-it-look-like-zyperos'
    return f'''<section class="lesson" aria-label="Lantern Run">
<div class="lesson-heading"><h2>{ui['title']}</h2><a href="{href}">{ui['step']}</a></div>
<p>{ui['lead']}</p>
<div class="lesson-grid">
  <div class="lesson-preview">
    <div class="lesson-profile">
      <select aria-label="{ui['profile']}" hidden>{choices}</select>
      <span data-default>{label}</span><span data-dimensions>{width} × {height}</span>
    </div>
    <div class="lesson-display">
      {captures}
    </div>
    <div class="lesson-controls" hidden>
      <div class="lesson-pad" role="group" aria-label="{ui['move']}">
        <button type="button" aria-label="{ui['left']}" data-key="ArrowLeft">←</button>
        <button type="button" aria-label="{ui['up']}" data-key="ArrowUp">↑</button>
        <button type="button" aria-label="{ui['down']}" data-key="ArrowDown">↓</button>
        <button type="button" aria-label="{ui['right']}" data-key="ArrowRight">→</button>
      </div>
      <button type="button" data-key="x" aria-pressed="true">A · {ui['lamp']}</button>
      <button type="button" data-key="Home">{ui['reset']}</button>
    </div>
  </div>
  <div class="lesson-code">
    <div class="lesson-tabs" role="group" aria-label="{ui['examples']}" hidden>{''.join(tabs)}</div>
    {''.join(panels)}
    <div class="lesson-command"><code>{command}</code><button type="button" hidden data-lesson-copy>{ui['copy']}</button></div>
  </div>
</div>
<p class="lesson-note" hidden>{ui['note']}</p>
<span class="lesson-status" role="status" data-copied="{ui['copied']}" data-manual="{ui['manual']}"></span>
</section>'''
