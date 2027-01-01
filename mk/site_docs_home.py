"""Render docs/index.md after docs.py has selected the visible branches."""
from html import escape
import re


# Keep presentation details out of the Markdown and its plain-text twin.
ICONS = {
    '../sdk/docs/start.md': 'pad',
    'contributing/start-here.md': 'laptop',
    'porting/before-you-start.md': 'handheld',
    'https://zyperos.com/board': 'users',
    '../sdk/include/zyper/zyper.h': 'pad',
    '../sdk/docs/commands.md': 'laptop',
    'system/parts.md': 'chip',
    'system/start.md': 'power',
    'system/words.md': 'book',
    'contributing/find-work.md': 'magnifier',
    'contributing/ask.md': 'ask',
    'contributing/test-a-build.md': 'flask',
    'contributing/translate.md': 'globe',
    'reference/checks.md': 'check',
    '../CONTRIBUTING.md': 'branch',
    None: 'pad',  # the SDK path before the apps switch opens
}


def link(line):
    match = re.fullmatch(r'\[([^\]]+)\]\(([^\s)]+)\)', line)
    if not match:
        raise ValueError(f'expected a Markdown link, got {line!r}')
    return match.groups()


def paragraphs(text):
    return [' '.join(p.split()) for p in re.split(r'\n\s*\n', text.strip())]


def render(page, src):
    """Four sections: introduction, starting points, references and notes.
    A list item has a title link, a paragraph and a caption. An unavailable
    path has a bold title in place of the link.
    """
    def inline(text):
        # Preserve the translation keys. Only multiword code needs a no-break span here.
        return re.sub(r'<code class="nb">(?=\S+</code>)', '<code>', page.inline(text))

    before, *sections = re.split(r'^## ', src, flags=re.M)
    if before.strip() or len(sections) != 4:
        raise ValueError('The home page needs four level 2 headings after its title.')
    intro, paths, refs, notes = sections
    title, body = intro.split('\n', 1)
    lead, actions, note = re.split(r'\n\s*\n', body.strip())
    out = ['<section class="hero">', '<div>', f'<h1>{inline(title)}</h1>',
           f'<p class="lead">{inline(lead)}</p>', '<div class="hero-go">']
    for index, line in enumerate(actions.splitlines()):
        label, target = link(line.removeprefix('- '))
        style = 'go' if index == 0 else 'alt'
        out.append(f'<a class="btn {style}" href="{escape(page.href(target))}">{inline(label)}</a>')
    out += ['</div>', f'<p class="hero-note">{inline(note)}</p>', '</div>', '</section>']

    for kind, section in [('paths', paths), ('refs', refs)]:
        heading, *items = re.split(r'^- ', section, flags=re.M)
        title, _, subtitle = heading.strip().partition('\n')
        out += ['<section>', f'<h2>{inline(title)}</h2>']
        if subtitle:
            out.append(f'<p class="sub">{inline(subtitle.strip())}</p>')
        out.append(f'<ul class="{kind}">')
        for item in items:
            fields = paragraphs(item)
            if len(fields) != 3:
                raise ValueError(f'Expected a title, a description and a caption for {fields[0]!r}.')
            first, description, caption = fields
            if first.startswith('**') and first.endswith('**'):
                label, target = first[2:-2], None
            else:
                label, target = link(first)
            icon = ICONS.get(target, 'book')
            image = f'<img src="/pixel/icons/{icon}.png" alt="" width="40" height="40">'
            body = f'<b>{inline(label)}</b><span>{inline(description)}</span>'
            if kind == 'paths':
                # The space before the emphasized title is a visual line break on the site.
                caption = inline(caption).replace(' <em>', '<em>')
                body = f'<div>{body}</div><div class="first">{caption}</div>'
            else:
                body += f'<span class="n">{inline(caption.strip("*"))}</span>'
            if target:
                out.append(f'<li><a href="{escape(page.href(target))}">{image}{body}</a></li>')
            else:
                out.append(f'<li><div class="soon">{image}{body}</div></li>')
        out += ['</ul>', '</section>']

    title, *sections = re.split(r'^### ', notes, flags=re.M)
    out += ['<section>', f'<h2>{inline(title.strip())}</h2>', '<div class="made">']
    for section in sections:
        heading, text = paragraphs(section)
        out.append(f'<div><h3>{inline(heading)}</h3><p>{inline(text)}</p></div>')
    out += ['</div>', '</section>']
    return '\n'.join(out)
