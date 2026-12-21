#!/usr/bin/env python3
"""Check owned Markdown classification and non-archival local links (offline)."""
import hashlib
import unicodedata
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / 'docs/catalog.json'
KINDS = {'current', 'reference', 'evidence', 'archive'}


def slug(heading):
    # GitHub retains adjacent spaces as separate dashes around punctuation.
    return ''.join(c for c in heading.lower() if unicodedata.category(c)[0] in 'LMN' or c in '_- ').replace(' ', '-')


def check_manual(errors):
    folder = ROOT / 'docs/manual'
    pack = json.loads((folder / 'screens.json').read_text())
    manifest = json.loads((folder / 'manifest.json').read_text())
    themes = json.loads((ROOT / 'docs/reference/themes.json').read_text())
    if pack['themes'] != [key.lower() for key in themes] or pack['default_theme'] != 'ocean':
        errors.append('Theme previews and firmware palettes disagree')
    rows = pack['frames']
    images = {row['file']:row['sha256'] for row in rows}
    if len(images)!=len(rows) or set(images)!={p.name for p in folder.glob('*.png')}:
        errors.append('Manual index must include each top-level PNG exactly once')
    if images!={row['file']:row['sha256'] for row in manifest['screens']}:
        errors.append('Manual indexes disagree')
    gallery = (folder / 'screens.html').read_text()
    for name, digest in images.items():
        file = folder / name
        if not file.is_file() or hashlib.sha256(file.read_bytes()).hexdigest()!=digest:
            errors.append(f'Missing or stale screenshot {name}')
        if f'src="{name}"' not in gallery:
            errors.append(f'Gallery is missing {name}')
    if hashlib.sha256((ROOT / 'tools/manual_render.cpp').read_bytes()).hexdigest()!=manifest['renderer_source_sha256']:
        errors.append('Rebuild the manual captures after changing the renderer fixtures')
    for path in (ROOT / 'docs').glob('user-manual*.md'):
        source = path.read_text()
        ids = {slug(h) for h in re.findall(r'^#+ (.+)', source, re.M)}
        for anchor in re.findall(r'\]\(#([^)]+)\)',source):
            if unquote(anchor) not in ids:
                errors.append(f'{path.name} has no heading for #{anchor}')


def main():
    entries = json.loads(CATALOG.read_text())['documents']
    owned = {'README.md', 'AGENTS.md', 'assets/README.md'}
    owned.update(str(p.relative_to(ROOT)) for p in (ROOT / 'docs').rglob('*.md'))
    for directory in ('assets/factory-library', 'assets/factory-synth-drums'):
        owned.update(str(p.relative_to(ROOT)) for p in (ROOT / directory).rglob('*.md'))
    errors = []
    for name in sorted(owned - entries.keys()):
        errors.append(f'{name}: not classified in docs/catalog.json')
    for name, kind in sorted(entries.items()):
        path = ROOT / name
        if name not in owned or not path.is_file():
            errors.append(f'{name}: stale catalog entry')
            continue
        if kind not in KINDS:
            errors.append(f'{name}: invalid classification {kind}')
        if kind == 'archive':
            continue  # Historical code paths and claims are not current contracts.
        source = re.sub(r'^```[^\n]*\n.*?^```\s*$', '', path.read_text(), flags=re.M | re.S)
        links = re.findall(r'!?\[[^\]]*\]\((<[^>]+>|[^\s)]+)(?:\s+"[^"]*")?\)', source)
        links += re.findall(r'^\[[^\]]+\]:\s*(\S+)', source, flags=re.M)
        for link in links:
            target = urlsplit(link.strip('<>'))
            if target.scheme or target.netloc or not target.path:
                continue
            destination = (path.parent / unquote(target.path)).resolve()
            if not destination.is_relative_to(ROOT) or not destination.exists():
                errors.append(f'{name}: missing local link {link}')
    check_manual(errors)
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        return 1
    print(f'Docs OK: {len(entries)} classified Markdown files; current/reference/evidence local paths exist.')
    print('Manual contents links, screenshot hashes and gallery coverage checked offline.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
