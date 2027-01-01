# SPDX-License-Identifier: GPL-3.0-only
"""Connect browser demos to current launcher declarations, screens and rules."""
import json
from pathlib import Path
import re


def catalogue(root, library):
    groups = json.loads(Path(__file__).with_name('components.json').read_text())
    result = []
    screens = {c['name'] for c in library['components']}
    for group, items in groups.items():
        for key, title, hint, owner, symbol, number, screen in items:
            path = f'src/{owner}.h'
            header = (root / path).read_text()
            decl = re.search(r'^\w[ \w*]*\b' + re.escape(symbol) + r'\([^;{]*?\);', header, re.M)
            # Two headings share 11.19. The controls belong to the scraper.
            heading = '11.19 Scraper' if number == '11.19' else number + ' '
            rule = next((r for r in library['rules'] if r['title'].startswith(heading)), None)
            if not decl or not rule or screen not in screens or any(c['key'] == key for c in result):
                raise ValueError(f'Check the design component {key}: {path}, {symbol}, {number}, {screen}')
            result.append(dict(key=key, group=group, title=title, hint=hint, path=path, symbol=symbol,
                               declaration=' '.join(decl[0].split()), line=header.count('\n', 0, decl.start())+1,
                               section=number, rule=rule['id'], screen=screen))
    chart = (root/'src/ds/colorref.c').read_text().split('CHART[24][3] = {')[1].split('};')[0]
    library['chart'] = ['#%02x%02x%02x' % tuple(map(int, row)) for row in
                        re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\}', chart)]
    if len(library['chart']) != 24:
        raise ValueError('Check the screen color chart in src/ds/colorref.c')
    library['controls'] = result
