"""Render the Markdown manual and its linked C clients into a portable offline site."""
import argparse
import html
import json
import os
from pathlib import Path
import re
import shutil
from urllib.parse import urlsplit, unquote

from markdown_it import MarkdownIt

from mesh_version import VERSION, DISTRIBUTION
from mesh_api_docs import ROOT, HtmlReferences, check_installed

ASSETS = ROOT / "tools/manual"
NAV = {
    "Getting started": [
        ("Manual", "index"), ("Install", "getting-started/installation"),
        ("First calculation", "getting-started/first-calculation"),
        ("Select a specialist", "getting-started/selecting-a-specialist"),
        ("Link a project", "getting-started/integration"), ("Tutorials", "tutorials/index"),
        ("Runnable examples", "tutorials/examples")],
    "Concepts": [
        ("Structured computation", "concepts/structured-computation"),
        ("Execution model", "concepts/execution-model"),
        ("Cost model", "concepts/computational-complexity"), ("Limits", "concepts/limitations"),
        ("Mathematical notes", "mathematics/index")],
    "Guides": [
        ("Representations", "guides/choosing-representations"), ("Host adapter", "guides/application-adapter"),
        ("Import", "guides/importing-data"), ("Calls", "guides/calling-operations"),
        ("Composition", "guides/combining-specialists"), ("Graphs and plans", "guides/graphs-and-plans"),
        ("Results", "guides/extracting-results"), ("Memory", "guides/memory-management"),
        ("Budgets", "guides/resource-budgets"), ("Work policies", "guides/work-accounting"),
        ("Error recovery", "guides/error-recovery"), ("Precision", "guides/precision"),
        ("Concurrency", "guides/concurrency"), ("Extensions", "guides/extensions")],
    "Reference": [
        ("Specialists", "specialists/index"), ("Operations", "reference/operations/index"),
        ("Import selectors", "reference/formats/imports"), ("Format matrix", "reference/formats/index"),
        ("Conversions", "reference/conversions"), ("C API", "reference/api/index"),
        ("Types", "reference/types/index"), ("Configuration", "reference/types/configuration"),
        ("Status codes", "reference/errors")],
    "Performance": [
        ("Choose a measurement", "performance/index"),
        ("Capacity", "performance/resource-measurement"), ("Qualification", "performance/qualification"),
        ("Measure a workload", "performance/methodology"), ("Run benchmarks", "performance/benchmarking"),
        ("Read results", "performance/interpreting-results"), ("Optimize", "performance/optimization"),
    ],
    "Support": [
        ("Troubleshooting", "troubleshooting"), ("Glossary", "glossary"), ("FAQ", "faq"),
        ("Contributing", "contributing/index"), ("Security", "security/index"),
        ("Development", "development/index")],
}


def escape(value):
    return html.escape(value, quote=True)


def local(path, parent):
    return Path(os.path.relpath(path, parent)).as_posix()


def slug(title, used):
    base = re.sub(r'[^\w\- ]', '', title.lower()).replace(' ', '-')
    anchor, suffix = base, 0
    while anchor in used:
        suffix += 1
        anchor = f"{base}-{suffix}"
    used.add(anchor)
    return anchor


def destination(source, source_root):
    if source.is_relative_to(source_root / "docs"):
        return source.relative_to(source_root / "docs").with_suffix(".html")
    return Path("files") / (source.relative_to(source_root).as_posix() + ".html")


def render(md, source, queue, index, source_root, label, editions):
    page = destination(source, source_root)
    prefix = "../" * (len(page.parts) - 1)
    content = source.read_text(encoding="utf-8")
    if source.suffix != ".md":
        language = "c" if source.suffix in (".c", ".h") else "text"
        content = f"# {source.name}\n\n~~~{language}\n{content}\n~~~\n"
    tokens = md.parse(content)
    anchors, toc = set(), []
    title, section, fragment = "", "", ""
    parts = []

    def record():
        if parts:
            index.append([title, section, page.as_posix() + fragment, " ".join(parts).lower()])
            parts.clear()

    for i, token in enumerate(tokens):
        if token.type == "heading_open":
            record()
            raw = tokens[i+1].content
            section = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', raw).replace(chr(96), '')
            anchor = slug(raw, anchors)
            token.attrSet("id", anchor)
            if token.tag == "h1":
                title = section
            else:
                fragment = "#" + anchor
                if token.tag == "h2":
                    toc.append(f'<a href="#{escape(anchor)}">{escape(section)}</a>')
        if token.type in ("fence", "code_block"):
            parts.append(token.content)
        for child in token.children or []:
            if child.type in ("text", "code_inline"):
                parts.append(child.content)
            # Keep badge links usable offline without fetching remote images.
            if child.type == "image" and urlsplit(child.attrGet("src")).netloc:
                child.type = "text"
                child.tag = ""
                child.attrs.clear()
            if child.type != "link_open":
                continue
            link = urlsplit(child.attrGet("href"))
            if not link.path or link.scheme or link.netloc:
                continue
            target = (source.parent / unquote(link.path)).resolve()
            if not target.is_relative_to(source_root) or not target.is_file():
                raise ValueError(f"Invalid manual link in {source}: {target}")
            queue.add(target)
            name = local(destination(target, source_root), page.parent)
            child.attrSet("href", name + ("#" + link.fragment if link.fragment else ""))
    record()
    if not title:
        raise ValueError(f"Missing document title in {source}")
    body = md.renderer.render(tokens, md.options, {})
    body = body.replace("<table>", '<div class="scroll"><table>').replace("</table>", "</table></div>")
    nav = []
    for group, items in NAV.items():
        nav.append(f'<h2>{group}</h2>')
        for chapter, path in items:
            if source_root != ROOT and not (source_root / "docs" / (path + ".md")).is_file():
                continue
            path += ".html"
            current = ' aria-current="page"' if page.as_posix() == path else ''
            nav.append(f'<a href="{prefix}{path}"{current}>{chapter}</a>')
    edition_link = f'<a href="{prefix}versions.html">Versions</a>' if editions else ""
    trail = ' / '.join(p.replace('-', ' ').title() for p in page.parent.parts) or "Library guide"
    sidebar = '<aside><h2>On this page</h2>' + ''.join(toc) + '</aside>' if toc else ''
    return f'''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(title)} · Mesh</title><link rel="stylesheet" href="{prefix}manual.css">
<script defer src="{prefix}search-index.js"></script><script defer src="{prefix}manual.js"></script></head>
<body data-root="{prefix}"><a class="skip" href="#content">Skip navigation</a>
<header><button id="menu" aria-controls="chapters" aria-expanded="false">Menu</button>
<a class="brand" href="{prefix}index.html">Mesh <small>C11 library</small></a>
<div class="search"><input id="query" type="search" aria-label="Search the manual" placeholder="Search functions, formats, tasks…    /" autocomplete="off">
<div id="results" aria-live="polite" hidden></div></div><span class="release">{escape(label)}</span></header>
<div class="layout"><nav aria-label="Chapters" id="chapters">{''.join(nav)}</nav>
<main id="content"><div class="trail">{escape(trail)}</div>{body}
<footer><a href="{prefix}index.html">Manual home</a>{edition_link}<a href="#content">Back to top ↑</a></footer></main>{sidebar}</div></body></html>'''


def build(root, *, source_root=ROOT, label=f"v{VERSION} {DISTRIBUTION}", editions=False):
    if check_installed(source_root):
        raise SystemExit(1)
    root = root.resolve()
    if root.is_relative_to(source_root / "docs") or root == source_root:
        raise ValueError("Choose a separate output directory")
    root.mkdir(parents=True, exist_ok=True)
    md = MarkdownIt("commonmark", {"html": False}).enable("table")
    queue = set((source_root / "docs").rglob("*.md"))
    index, rendered = [], {}
    for asset in ("manual.css", "manual.js"):
        shutil.copyfile(ASSETS / asset, root / asset)
    while queue:
        source = min(queue)
        queue.remove(source)
        output = root / destination(source, source_root)
        if output in rendered:
            continue
        data = render(md, source, queue, index, source_root, label, editions)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(data, encoding="utf-8")
        parsed = HtmlReferences()
        parsed.feed(data)
        rendered[output] = parsed
    (root / "search-index.js").write_text("const meshIndex=" + json.dumps(index, ensure_ascii=False) + ";\n",
                                           encoding="utf-8")
    if editions:
        # The site builder writes a version directory in every edition.
        rendered[root / "versions.html"] = HtmlReferences()
    for file, parsed in rendered.items():
        for href in parsed.links:
            url = urlsplit(href)
            if url.scheme or url.netloc:
                continue
            target = (file.parent / unquote(url.path)).resolve() if url.path else file
            if not target.is_file() or (target.suffix == '.html' and target not in rendered) or (
                    url.fragment and unquote(url.fragment) not in rendered[target].anchors):
                raise ValueError(f"{file} has an unresolved rendered link: {href}")
    print(f"Checked {len(rendered)} pages and {len(index)} search entries. Open {root / 'index.html'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build/docs/html")
    build(parser.parse_args().output)
