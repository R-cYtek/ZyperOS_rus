#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the developer site. Markdown, API docs, routes and translations
still belong to docs.py. The preview supplies the shell and interactive views."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

import docs
from docsite.shell import Edition
from docsite import media
from docsite.design import DESIGN, Reference, prepare

ROOT = docs.ROOT
UI = Path(__file__).with_name('docsite')
DEFAULT = ROOT / 'build-native/docs-review'


def read(path):
    return path.read_text(encoding='utf-8')


def save(path, text):
    path.write_text(text, encoding='utf-8')


def static(out, design):
    folder = out / 'docs-ui'
    folder.mkdir(exist_ok=True)
    for path in UI.iterdir():
        if path.suffix in ('.css','.js'):
            shutil.copyfile(path, folder / path.name)
    for file in ('favicon.ico', 'favicon.svg', 'apple-touch-icon.png', 'site.webmanifest',
                 'icon-192.png', 'icon-512.png'):
        shutil.copyfile(ROOT/'site'/file, out/file)
    (out/'img').mkdir(exist_ok=True)
    shutil.copyfile(ROOT/'res/web/icon.svg',out/'img/icon.svg')
    shutil.copyfile(ROOT/'res/readme/shelf.png',out/'img/shelf.png')
    shutil.copyfile(ROOT/'res/web/zyper.svg',folder/'zyper.svg')
    shutil.copytree(ROOT/'site/pixel/icons', out/'pixel/icons', dirs_exist_ok=True)
    (out/'fonts').mkdir(exist_ok=True)
    for font in (ROOT/'design/fonts/web').glob('*.woff2'):
        shutil.copyfile(font, out/'fonts'/font.name)
    shutil.copyfile(ROOT/'design/fonts/OFL.txt', out/'fonts/OFL.txt')
    for art, name in [('lockup','lockup'), ('lockup-light','lockup-light'),
                      ('parts/body/zyper-construction-worker','worker'),
                      ('parts/body/zyper-painter','painter')]:
        shutil.copyfile(design/(art+'.png'),folder/(name+'.png'))
    for key in ('pixel2','brick','r36s'):
        shutil.copyfile(ROOT/'design/handhelds/models'/f'{key}-thumb.png', folder/(key+'.png'))
    return {p.name:hashlib.sha256(p.read_bytes()).hexdigest()[:12] for p in folder.iterdir()}


def present(out, design, plain):
    languages = docs.i18n.site().LANGS
    labels = json.loads(read(UI/'labels.json'))
    assets = static(out,design)
    _, books, built = docs.load()
    data = prepare(out, design)
    for lang in languages:
        edition = Edition(lang,labels,books,built)
        if DESIGN in edition.routes:
            article = read(plain/lang['dir']/DESIGN.strip('/')/'index.html')
            edition.design = Reference(out, edition, article, data)
        for route,page in edition.routes.items():
            rel = Path(lang['dir']) / route.strip('/') / 'index.html'
            original = read(plain / rel)
            save(out/rel,edition.page(route,page,original,assets))
    print(f'Built {len(built)} documents in {len(languages)} languages.')


def build(out, design):
    # The standard builder recreates its docs/ directory. Only use a dedicated
    # preview directory, never the source checkout or a deployed site.
    if design.is_relative_to(out) or out.is_relative_to(design):
        raise ValueError('Keep design input and docs output in separate folders')
    if out.exists() and any(out.iterdir()) and not (out/'.docs-preview').is_file():
        raise ValueError(f'{out} is not an empty directory or a docs preview')
    if not (design/'registry.js').is_file():
        raise ValueError('Run make design-review or pass --design with a built design reference')
    out.parent.mkdir(parents=True, exist_ok=True)
    # Finish the entire preview before replacing the last good build.
    with tempfile.TemporaryDirectory(dir=out.parent,prefix='.docs-') as name:
        before, after = Path(name)/'old', Path(name)/'new'
        after.mkdir()
        (after/'.docs-preview').touch()
        shutil.copyfile(ROOT/'site/llms.txt',after/'llms.txt')
        save(after/'sitemap.xml','<?xml version="1.0" encoding="UTF-8"?>\n'
             '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n</urlset>\n')
        docs.build(after)
        present(after,design,after)
        import check_docs_review
        check_docs_review.check(after)
        if out.exists():
            out.rename(before)
        try:
            after.rename(out)
        except OSError:
            if before.exists():
                before.rename(out)
            raise
    print(f'Documentation preview: {out}/docs/index.html')


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out',type=Path,default=DEFAULT)
    p.add_argument('--design',type=Path,default=ROOT/'build-native/design-review'/DESIGN.strip('/'))
    p.add_argument('--site',type=Path,help='Add the developer site to an existing static site build')
    a=p.parse_args()
    if a.site:
        out = a.site.resolve()
        if not (out/'sitemap.xml').is_file() or not (out/'llms.txt').is_file():
            p.error('--site needs the output of mk/site.sh')
        docs.build(out)
        folder = out / DESIGN.strip('/')
        media.install(folder)
        present(out, folder, out)
    else:
        build(a.out.resolve(),a.design.resolve())
