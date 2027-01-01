#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Validate the developer docs in a finished site directory."""
import argparse
from collections import Counter
import html
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urljoin, urlsplit

import docs


DESIGN = "/docs/system/design/"
STYLES = {"/docs.css", "/docs-ui/interface.css"}
SCRIPTS = {"/docs.js", "/docs-ui/site.js"}
DOC_PATH = re.compile(r"^/(?:[a-z]{2}(?:-[a-z]+)?/)?docs(?:[/.]|$)")
ATTR = re.compile(r'''(?:^|\s)([\w:-]+)\s*=\s*(?:"([^"]*)"|'([^']*)')''')
LINKS = re.compile(r"<(link|script|a|img|dialog|html)\b([^>]*)>", re.I)
ID = re.compile(r'''\sid=["']([^"']+)["']''')
TOC = re.compile(r'<(aside|details|nav)\b[^>]*class="[^"]*\btoc(?:-inline)?\b[^"]*"[^>]*>(.*?)</\1>', re.S)
HREF = re.compile(r'''\shref=["']([^"']+)["']''')


class DocumentTags(HTMLParser):
    """Collect actual markup for link checks, ignoring comments and raw script/style text."""

    def __init__(self):
        super().__init__()
        self.tags = []

    def handle_starttag(self, tag, attrs):
        self.tags.append(self.get_starttag_text())

    def handle_endtag(self, tag):
        self.tags.append(f'</{tag}>')

    @classmethod
    def read(cls, source):
        parser = cls()
        parser.feed(source)
        parser.close()
        return ''.join(parser.tags)


def attrs(tag):
    return {k.lower(): html.unescape(x or y) for k, x, y in ATTR.findall(tag)}


def check(out):
    out = Path(out).resolve()
    _, books, built = docs.load()
    langs = docs.i18n.site().LANGS
    errors, expected_rows, anchors = [], Counter(), {}
    linked, expected_sitemap = set(), set()
    titles = {b["id"]: b["title"] for b in books}
    pages = {docs.address(p.entry): p for p in built.values()}

    def need(ok, where, message):
        if not ok:
            errors.append(f"{where}: {message}")

    def read(rel):
        f = out / rel.lstrip("/")
        if not f.is_file():
            errors.append(f"{rel}: missing file")
            return ""
        return f.read_text(encoding="utf-8")

    def local(href, route):
        if href.startswith("#"):
            return None
        if href.startswith("/") and not href.startswith("//"):
            return unquote(href.split("?", 1)[0].split("#", 1)[0])
        url = urlsplit(urljoin(docs.SITE + route, href))
        return unquote(url.path) if url.netloc == urlsplit(docs.SITE).netloc else None

    # Page.text() also handles split pages, conditional sections, and API pages
    # generated from SDK headers. All languages point to the same English copy.
    md = set()
    routes = {docs.i18n.address(lang, route) for lang in langs for route in pages}
    for route, p in pages.items():
        twin = docs.text_copy(p.entry)
        md.add(twin)
        need(read(twin) == p.text(), twin, "differs from the current Markdown source")
        if p.entry["kind"] != "home":
            rows = docs.search_entries(p, titles[p.entry["book"]])
            expected_rows.update(r["u"] for r in rows)

    for route, p in pages.items():
        name = docs.i18n.table_name(p.entry)
        live = docs.announced(p.entry, books)
        expected = {l["hreflang"]: docs.SITE + docs.i18n.address(l, route)
                    for l in langs if docs.i18n.written(name, l)}
        if live:
            expected_sitemap.update(expected.values())
        expected["x-default"] = docs.SITE + route
        twin = docs.text_copy(p.entry)
        headings = {key for key, _ in p.toc}
        ids = set(ID.findall(p.body)) | ({p.top} if p.top else set())
        for lang in langs:
            where = docs.i18n.address(lang, route)
            source = read(where + "index.html")
            if not source:
                continue
            head = source.partition("</head>")[0]
            titles_found = re.findall(r"<title>(.*?)</title>", head, re.S)
            need(len(titles_found) == 1 and bool(titles_found[0].strip()), where, "missing or duplicate title")
            if not lang["dir"]:
                need([html.unescape(t) for t in titles_found] == [docs.tab_title(p.title)],
                     where, "title differs from source")
            robots = [a.get("content", "") for a in map(attrs, re.findall(r"<meta\b[^>]*>", head))
                      if a.get("name") == "robots"]
            need(("noindex" in " ".join(robots).lower()) != live, where, "incorrect robots rule")

            doc = DocumentTags.read(source)
            anchors[where] = set(ID.findall(doc))
            for missing in sorted(ids - anchors[where]):
                errors.append(f"{where}: missing original anchor #{missing}")
            canon, alternate, styles, scripts, nav, languages = [], [], set(), set(), set(), {}
            search, language_tags = [], []
            for tag, raw in LINKS.findall(doc):
                a = attrs(raw)
                if tag == "html":
                    language_tags.append(a.get("lang"))
                if tag == "dialog" and "data-search" in raw:
                    search.append(a.get("data-search-index", "/docs/search.json"))
                href = a.get("href") or a.get("src")
                if not href:
                    continue
                target = local(href, where)
                if target and (DOC_PATH.match(target) or target.startswith("/docs-ui/")):
                    linked.add((where, target))
                if tag == "link":
                    if a.get("rel") == "canonical":
                        canon.append(href)
                    if a.get("rel") == "alternate":
                        if "hreflang" in a:
                            languages[a["hreflang"]] = href
                        if a.get("type") == "text/markdown":
                            alternate.append(href)
                    if a.get("rel") == "stylesheet":
                        styles.add(target)
                if tag == "script":
                    scripts.add(target)
                if tag == "a":
                    nav.add(href)

            canonical = expected.get(lang["hreflang"], docs.SITE + route)
            need(language_tags == [lang["hreflang"]], where, "incorrect HTML language")
            need(canon == [canonical], where, "incorrect canonical URL")
            need(alternate == [docs.SITE + twin], where, "incorrect Markdown alternate")
            need(languages == expected, where, "incorrect hreflang links")
            need(STYLES <= styles, where, "missing developer stylesheet")
            need(SCRIPTS <= scripts, where, "missing developer script")
            need(search == [docs.i18n.address(lang, "/docs/search.json")], where, "wrong search index")
            need(f'property="og:url" content="{canonical}"' in head, where, "incorrect share URL")
            articles = re.findall(r'<script type="application/ld\+json">(.*?)</script>', head, re.S)
            try:
                article = next((obj for obj in map(json.loads, articles) if obj.get("@type") == "TechArticle"), {})
                need(article.get("url") == canonical, where, "incorrect structured URL")
                language = lang["hreflang"] if canonical == docs.SITE + where else "en"
                need(article.get("inLanguage") == language, where, "incorrect structured language")
            except (ValueError, AttributeError):
                errors.append(f"{where}: invalid structured data")
            if route == DESIGN:
                need(DESIGN + "embedded.css" in styles and where + "library.js" in scripts,
                     where, "missing design library")
                need('id="design-view"' in doc and 'id="finder"' not in doc, where, "extra search interface")
            if DESIGN in pages:
                viewer = docs.i18n.address(lang, DESIGN)
                need('id="doc-rail"' in doc and 'class="language"' in doc and
                     {viewer + "#" + key for key in ("overview","assets","handhelds","animations","rules")} <= nav,
                     where, "missing localized design navigation")
            widgets = p.entry.get('widgets', ())
            if 'lantern-run' in widgets and '/docs/apps/first-app/' in pages:
                need(doc.count('class="lesson"') == 1 and 'data-snippet="2"' in doc,
                     where, "missing tutorial widget or C excerpt")
                need("/docs-ui/lesson.js" in scripts and "/docs-ui/lesson.css" in styles,
                     where, "missing lesson resources")
            if 'example-gallery' in widgets:
                examples = (docs.ROOT/'sdk/examples').glob('*/main.c')
                for example in examples:
                    need(docs.SOURCE + example.relative_to(docs.ROOT).as_posix() in nav,
                         where, f'missing source link to {example.parent.name}')
            if 'device-links' in widgets:
                for key in re.findall(r'<tr id="([a-z0-9]+)">', doc):
                    if (docs.ROOT/f'design/handhelds/models/{key}.glb').is_file():
                        need(docs.i18n.address(lang, DESIGN) + '#handhelds/' + key in nav, where, f'missing viewer for {key}')

            if p.entry["kind"] != "home":
                ref = getattr(p, "made_from", None) or p.file + ("#" + p.top if p.top else "")
                need(docs.SOURCE + ref in nav, where, "missing source link")
                need(twin in nav, where, "missing text link")
                tocs = TOC.findall(doc)
                if len(headings) > 1:
                    need(bool(tocs), where, "missing table of contents")
                for _, block in tocs:
                    found = {unquote(u[1:]) for u in HREF.findall(block) if u.startswith("#")}
                    need(found == headings and found <= anchors[where], where, "incorrect table of contents links")

    for where, target in sorted(linked):
        if target in routes or target in md:
            continue
        if not (out / target.lstrip("/")).is_file():
            errors.append(f"{where}: broken documentation URL {target}")

    total_rows = 0
    design_rows = None
    for lang in langs:
        prefix = "/" + lang["dir"] if lang["dir"] else ""
        for path in (out / lang["dir"] / "docs").glob("*/*/index.html"):
            route = "/" + path.parent.relative_to(out).as_posix() + "/"
            need(route in routes, route, "unexpected documentation page")
        file = prefix + "/docs/search.json"
        try:
            rows = json.loads(read(file))
        except ValueError:
            errors.append(f"{file}: invalid JSON")
            continue
        if not isinstance(rows, list):
            errors.append(f"{file}: expected an array")
            continue
        found = Counter()
        for i, row in enumerate(rows):
            if not isinstance(row, dict) or not all(isinstance(row.get(k), str) for k in ("k","t","p","x","u")):
                errors.append(f"{file}: bad row {i}")
                continue
            url = row["u"]
            path, _, fragment = url.partition("#")
            if path not in routes or not path.startswith(prefix + "/docs/"):
                errors.append(f"{file}: invalid page {url}")
                continue
            if fragment and path != prefix + DESIGN and unquote(fragment) not in anchors.get(path, set()):
                errors.append(f"{file}: missing heading {url}")
            found[url[len(prefix):]] += 1
        missing = expected_rows - found
        for url in missing:
            errors.append(f"{file}: missing search result {prefix}{url}")
        for url, count in found.items():
            if url.startswith(DESIGN+"#"):
                need(count == 1, file, "duplicate design result " + url)
        extra = found - expected_rows
        if design_rows is None:
            design_rows = extra
        need(extra == design_rows, file, "design search targets differ across languages")
        if DESIGN in pages:
            for part in ("rules/", "components/", "screens/", "assets/item/", "animations/stage/", "handhelds/", "spacing/DS_"):
                need(any(url.startswith(DESIGN + "#" + part) for url in extra), file, "missing " + part)
        for url in extra:
            if not url.startswith(DESIGN + "#"):
                errors.append(f"{file}: unexpected search result {prefix}{url}")
        total_rows += len(rows)

    # The complete site creates both files before building the docs.
    sitemap = set(re.findall(r"<loc>([^<]+)</loc>", read("sitemap.xml")))
    need(expected_sitemap == {u for u in sitemap if DOC_PATH.match(urlsplit(u).path)},
         "sitemap.xml", "the announced developer pages do not match the site map")
    llms = read("llms.txt")
    for p in built.values():
        target = docs.SITE + docs.text_copy(p.entry)
        need(("](" + target + ")" in llms) == docs.announced(p.entry, books), "llms.txt", target)

    if errors:
        errors = list(dict.fromkeys(errors))
        print("\n".join(errors[:25]), file=sys.stderr)
        raise SystemExit(f"Developer docs review failed with {len(errors)} errors")
    print(f"Developer docs review passed. {len(routes)} pages, {len(md)} Markdown files, "
          f"{len(langs)} search indexes and {total_rows} search rows.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    check(parser.parse_args().site)
