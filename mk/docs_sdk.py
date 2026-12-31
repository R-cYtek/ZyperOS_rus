#!/usr/bin/env python3
"""The app SDK's reference, for mk/docs.py: one page for each part of
sdk/include/zyper/zyper.h, made from the header itself.

A part is what stands under a `/* ---- Name ---- */` comment. Its functions
are the ZY_PUBLIC ones and its types the typedefs, each with the comment
over it as its text: nobody writes a reference page, so none can fall
behind. A function with no comment stops the build. `since` says for each
name the API level whose list has it (sdk/abi/zyper-<level>.txt); a
function no list has, and a listed name the header has not, are faults
that `make check-docs` reports. Under each function stands the first call
of it in one of the SDK's examples (sdk/examples/*/main.c).
"""
import html
import re
from pathlib import Path

esc = html.escape


def read_header(path):
    """zyper.h as sections of entries: every ZY_PUBLIC function with the
    comment over it, and every typedef with its own."""
    text = path.read_text(encoding='utf-8')
    lines = text.split('\n')
    sections, cur = [], None
    i = 0
    comment, comment_end = None, -1
    while i < len(lines):
        line = lines[i]
        m = re.match(r'^/\* ---- (.+?) ----(.*)$', line)
        if m:
            name = m.group(1)
            intro = []
            if '*/' not in line:
                i += 1
                while '*/' not in lines[i]:
                    intro.append(re.sub(r'^ \* ?', '', lines[i]))
                    i += 1
                last = re.sub(r'^ \* ?', '', lines[i]).replace('*/', '').rstrip()
                if last.strip():
                    intro.append(last)
            cur = {'name': name, 'intro': '\n'.join(intro).strip(), 'entries': [], 'line': i + 1}
            sections.append(cur)
            comment = None
            i += 1
            continue
        if line.startswith('/*'):
            start = i
            block = [re.sub(r'^/\* ?', '', line)]
            while '*/' not in lines[i]:
                i += 1
                block.append(re.sub(r'^ \* ?', '', lines[i]))
            block[-1] = block[-1].replace('*/', '').rstrip()
            comment, comment_end = '\n'.join(block).strip(), i
            i += 1
            continue
        if cur is not None and line.startswith('ZY_PUBLIC'):
            start = i
            sig = line
            while ';' not in lines[i]:
                i += 1
                sig += '\n' + lines[i]
            sig = re.sub(r'^ZY_PUBLIC ', '', sig)
            name = re.search(r'(zy_\w+)\s*\(', sig).group(1)
            doc = comment if comment is not None and comment_end == start - 1 else None
            if doc is None:
                # two functions under one comment: the second takes the first's
                prev = cur['entries'][-1] if cur['entries'] else None
                if prev and prev['kind'] == 'fn' and prev['end'] == start - 1:
                    doc = prev['doc']
                    prev['shared'] = True
            if doc is None:
                raise ValueError(f'{path.name}:{start + 1}: {name} has no comment over it, so the reference has no text for it')
            cur['entries'].append({'kind': 'fn', 'name': name, 'sig': sig, 'doc': doc, 'line': start + 1, 'end': i})
            comment = None
            i += 1
            continue
        if cur is not None and line.startswith('typedef'):
            start = i
            body = line
            depth = line.count('{') - line.count('}')
            while depth > 0 or ';' not in lines[i]:
                i += 1
                body += '\n' + lines[i]
                depth += lines[i].count('{') - lines[i].count('}')
            m = re.search(r'\}\s*(\w+);\s*$', body) or re.search(r'(\w+);\s*$', body)
            name = m.group(1)
            doc = comment if comment is not None and comment_end == start - 1 else ''
            cur['entries'].append({'kind': 'type', 'name': name, 'sig': body, 'doc': doc, 'line': start + 1, 'end': i})
            comment = None
            i += 1
            continue
        i += 1
    return sections


def first_sentence(doc):
    text = ' '.join(doc.split())
    m = re.match(r'^(.+?[.:;])(\s|$)', text)
    return (m.group(1) if m else text)[:200].rstrip(':;')


def enum_rows(sig):
    """An enum's names with the comment beside or over each."""
    rows, pending = [], []
    body = sig[sig.index('{') + 1:sig.rindex('}')]
    for raw in body.split('\n'):
        line = raw.strip()
        if not line:
            continue
        com = re.search(r'/\*(.*?)(\*/|$)', line)
        code = re.sub(r'/\*.*?(\*/|$)', '', line).strip()
        if line.startswith('*') and not code.replace('*', '').strip().startswith('ZY'):
            pending.append(line.lstrip('* ').replace('*/', '').strip())
            continue
        if not code and com:
            pending.append(com.group(1).strip())
            continue
        names = [n.strip() for n in code.split(',') if n.strip()]
        note = ' '.join(pending + ([com.group(1).strip()] if com else []))
        pending = []
        if names:
            rows.append((names, note))
    return rows


def slug(name):
    return 'sdk-' + re.sub(r'[^a-z0-9]+', '-', name.lower().replace("'", '')).strip('-')


def levels(abi_dir):
    """Each name's API level, from sdk/abi/zyper-<level>.txt."""
    since = {}
    for f in sorted(abi_dir.glob('zyper-*.txt'), key=lambda p: int(re.search(r'(\d+)', p.stem).group(1))):
        level = int(re.search(r'(\d+)', f.stem).group(1))
        for line in f.read_text(encoding='utf-8').split('\n'):
            name = line.strip()
            if name and not name.startswith('#'):
                since.setdefault(name, level)
    return since


def example_use(examples, name):
    """The first place one of the SDK's examples calls `name`, with the
    line before it and the line after."""
    for ex in sorted(examples.iterdir()):
        f = ex / 'main.c'
        if not f.is_file():
            continue
        lines = f.read_text(encoding='utf-8').split('\n')
        for n, line in enumerate(lines):
            if re.search(r'\b' + name + r'\s*\(', line) and not line.lstrip().startswith(('*', '/*')):
                block = lines[max(0, n - 1):min(len(lines), n + 2)]
                while block and not block[0].strip():
                    block = block[1:]
                while block and not block[-1].strip():
                    block = block[:-1]
                indent = min(len(l) - len(l.lstrip('\t')) for l in block if l.strip())
                return f'{ex.name}/main.c', n + 1, '\n'.join(l[indent:] for l in block)
    return None


class Reference:
    """The header read once: its parts, where each name's entry is, and the
    pages. `base` is the address the pages stand under, with its last slash."""

    def __init__(self, header, abi_dir, examples, base, source_url):
        self.header, self.examples, self.base, self.source_url = header, examples, base, source_url
        self.rel = source_url.rsplit('/main/', 1)[-1]
        self.parts = [s for s in read_header(header) if s['entries']]
        self.since = levels(abi_dir)
        self.api = {}
        for s in self.parts:
            page = f'{base}{slug(s["name"])}/'
            for e in s['entries']:
                # The original level 1 runtime does not export the two
                # sheet functions. Keep them in the reference and search,
                # without promising them to level 1 apps. Once the ABI
                # lists give them their own level, use it normally.
                if e['name'] in ('zy_sheet_draw', 'zy_sheet_row_box') and self.since.get(e['name']) == 1:
                    e['pending'] = True
                    e['doc'] = 'The original level 1 library lacks this function. Use it with API level 2.\n\n' + e['doc']
                self.api[e['name']] = f'{page}#{e["name"]}'
                if e['kind'] == 'type':
                    for m in re.finditer(r'\b(ZY_[A-Z0-9_]+)\b', e['sig']):
                        self.api.setdefault(m.group(1), f'{page}#{e["name"]}')

    def problems(self):
        out = []
        fns = {e['name'] for s in self.parts for e in s['entries'] if e['kind'] == 'fn'}
        for name in sorted(fns - set(self.since)):
            out.append(f'{self.rel}: {name} is in no list of sdk/abi, so the reference cannot say since which level it is')
        for name in sorted(set(self.since) - fns):
            out.append(f'sdk/abi lists {name}, and {self.rel} has no such function: the reference has no entry for it')
        return out

    # a name of the SDK in running text or in code, as a link to its entry
    def linked(self, text, here=None):
        def one(m):
            name = m.group(1)
            if name in self.api and name != here:
                return f'<a class="codelink" href="{self.api[name]}"><code>{name}</code></a>'
            return f'<code>{name}</code>'
        return re.sub(r'\b(zy_\w+|ZY_\w+)\b', one, text)

    def hl(self, src, here=None):
        """C as spans, with the SDK's own names as links to their entries."""
        words = set('''if else while for return switch case break default const static struct enum typedef sizeof void int
        char float bool unsigned size_t true false NULL long continue do'''.split())
        out, i = [], 0
        token = re.compile(r'''(/\*.*?\*/|//[^\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(\#\s*\w+)|(\b\d[\w.]*\b)|(\b[A-Za-z_]\w*\b)''', re.S)
        for m in token.finditer(src):
            out.append(esc(src[i:m.start()]))
            i = m.end()
            text = esc(m.group(0))
            word = m.group(5)
            if m.group(1):
                out.append(f'<span class="t-com">{text}</span>')
            elif m.group(2):
                out.append(f'<span class="t-str">{text}</span>')
            elif m.group(3) or (word and word in words):
                out.append(f'<span class="t-key">{text}</span>')
            elif m.group(4):
                out.append(f'<span class="t-num">{text}</span>')
            elif word in self.api and word != here:
                out.append(f'<a class="t-api" href="{self.api[word]}">{text}</a>')
            else:
                out.append(text)
        out.append(esc(src[i:]))
        return ''.join(out)

    def doc(self, text, here=None):
        """A header comment as paragraphs, with its indented lines as code."""
        out, para, code = [], [], []

        def flush():
            if para:
                s = self.linked(esc(' '.join(para), quote=False), here)
                out.append('<p>' + re.sub(r'`([^`]+)`', r'<code>\1</code>', s) + '</p>')
                para.clear()
            if code:
                lead = min(len(l) - len(l.lstrip(' ')) for l in code)
                out.append('<pre class="doc-code"><code>' + esc('\n'.join(l[lead:] for l in code)) + '</code></pre>')
                code.clear()

        for line in text.split('\n'):
            if re.match(r'^(    |\t| {2}\w+ {2,})', line) and line.strip():
                if para:
                    flush()
                code.append(line)
            elif not line.strip():
                flush()
            elif code and line.startswith('  '):
                code.append(line)
            else:
                if code:
                    flush()
                para.append(line.strip())
        flush()
        return '\n'.join(out)

    def pages(self):
        """Each part as a dict: slug, title, lead (HTML), body, toc, facts,
        search rows and its text as Markdown."""
        for s in self.parts:
            fns = [e for e in s['entries'] if e['kind'] == 'fn']
            types = [e for e in s['entries'] if e['kind'] == 'type']
            intro = s['intro']
            first, _, rest = intro.partition('\n\n')
            lead = self.linked(esc(' '.join(first.split()), quote=False)) if first.strip() and not re.match(r'^(    |\t)', first) else ''
            lead = re.sub(r'`([^`]+)`', r'<code>\1</code>', lead)
            if not lead:
                # a part with no words of its own over it: its names say what it is
                lead = 'In this part: ' + ', '.join(f'<code>{e["name"]}</code>' for e in s['entries']) + '.'
                rest = intro
            body, toc, rows = [], [], []
            if rest.strip():
                body.append('<div class="ref-intro">' + self.doc(rest) + '</div>')
            if fns:
                body.append('<div class="table-wrap quick"><table><thead><tr><th>Function</th><th>What it does</th></tr></thead><tbody>')
                for e in fns:
                    what = re.sub(r'`([^`]+)`', r'<code>\1</code>', self.linked(esc(first_sentence(e['doc']), quote=False), e['name']))
                    body.append(f'<tr><th scope="row"><a href="#{e["name"]}"><code>{e["name"]}</code></a></th><td>{what}</td></tr>')
                body.append('</tbody></table></div>')
            seen = None
            for e in s['entries']:
                name = e['name']
                toc.append((name, name))
                level = self.since.get(name)
                chip = f'<div class="chip ok">Level {level}</div>' if level else ''
                if e.get('pending'):
                    chip = '<div class="chip">Planned for level 2</div>'
                kind = 'Function' if e['kind'] == 'fn' else 'Type'
                body.append(f'<section class="sym" id="{name}">')
                body.append(f'<h2 class="sym-name"><a href="#{name}">{name}</a></h2>')
                # Boxes, not running text: each chip is a text of its own to
                # translate, one row for all of them, and the line is none
                body.append(f'<div class="sym-meta"><div class="chip">{kind}</div>{chip}'
                            f'<a class="src" translate="no" href="{self.source_url}#L{e["line"]}">{self.header.name}:{e["line"]}</a></div>')
                if e['kind'] == 'type' and 'enum' in e['sig'].split('{')[0]:
                    if e['doc']:
                        body.append(self.doc(e['doc'], name))
                    body.append('<div class="table-wrap"><table><thead><tr><th>Name</th><th>Meaning</th></tr></thead><tbody>')
                    for names, note in enum_rows(e['sig']):
                        cell = ' '.join(f'<code>{n.split("=")[0].strip()}</code>' for n in names)
                        note = re.sub(r'`([^`]+)`', r'<code>\1</code>', self.linked(esc(note, quote=False), name))
                        body.append(f'<tr><th scope="row">{cell}</th><td>{note}</td></tr>')
                    body.append('</tbody></table></div>')
                else:
                    body.append(f'<div class="code sig"><pre><code>{self.hl(e["sig"], name)}</code></pre></div>')
                    if e['doc'] and e['doc'] != seen:
                        body.append(self.doc(e['doc'], name))
                    elif e['doc']:
                        body.append('<p class="soft">Described with the function over it.</p>')
                    seen = e['doc']
                if e['kind'] == 'fn':
                    use = example_use(self.examples, name)
                    if use:
                        where, line, block = use
                        body.append(f'<div class="code file used"><div class="code-head"><span>In an example: {esc(where)}, line {line}</span></div>'
                                    f'<pre><code>{self.hl(block)}</code></pre></div>')
                    rows.append((name, first_sentence(e['doc']).replace('`', '')))
                body.append('</section>')
            md = f'# {s["name"]}\n\n' + (intro + '\n\n' if intro else '') + '\n\n'.join(
                '## ' + e['name'] + '\n\n```c\n' + e['sig'] + '\n```\n\n' + (e['doc'] or '') for e in s['entries']) + '\n'
            yield {'slug': slug(s['name']), 'title': s['name'], 'lead': lead, 'body': '\n'.join(body), 'toc': toc, 'rows': rows, 'md': md,
                   'facts': [('Header', '`<zyper/zyper.h>`'),
                             ('On this page', f'{len(fns)} function{"" if len(fns) == 1 else "s"}, {len(types)} type{"" if len(types) == 1 else "s"}')]}
