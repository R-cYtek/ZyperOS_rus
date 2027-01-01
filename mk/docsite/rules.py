# SPDX-License-Identifier: GPL-3.0-only
"""Read the same specification for the standalone viewer and the site."""
import re
import docs

ROOT = docs.ROOT


def chapters():
    """Index by heading, not by number. Several 11.x numbers occur twice."""
    file = 'design/DESIGN.md'
    md = (ROOT / file).read_text()
    sections = [h for h in docs.headings(md) if h[2] <= 3]
    rules = []
    for i, (start, end, _, title) in enumerate(sections):
        body = md[end:sections[i + 1][0] if i + 1 < len(sections) else None].strip()
        if not body.strip('-\n '):
            continue
        page = docs.Page(dict(file=file, kind='home', text='# Rule\n\n' + body), {}, {})
        html = page.body
        rules.append(dict(title=title, id=docs.anchor(title), html=html.replace('<p>---</p>', ''),
                          line=md.count('\n', 0, start) + 1))
    if len(set(r['id'] for r in rules)) != len(rules):
        raise ValueError('Duplicate design heading')
    return rules


def notes():
    """Use the descriptions alongside the generated token tables."""
    md = (ROOT / 'design/DESIGN.md').read_text()
    result = {}
    for block in re.findall(r'<!-- generated:(?:type|space|shape|layout|motion) -->(.*?)<!--', md, re.S):
        for key, row in re.findall(r'^\| \*\*([\w-]+)\*\* (.+)\|$', block, re.M):
            result[key] = row.split('|')[-1].strip().replace('`', '')
    return result
