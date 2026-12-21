#!/usr/bin/env python3
"""Publish default-theme frames and controls from the current manual renderer."""
import csv
import hashlib
import html
import json
import shutil
import subprocess
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parents[1]
output = root / 'docs/manual'
themes = list(json.loads((root / 'docs/reference/themes.json').read_text()))
index = themes.index('OCEAN')
source = root / 'build/manual-themes' / str(index)
# Capture every state in the default theme. The other swatches use the
# same PAD view so the underlying selection can be compared directly.
for i in reversed(range(len(themes))):
    subprocess.run([root / 'build/manual-render', '--theme', str(i)], cwd=root, check=True)
    capture=source.parent / str(i)
    shutil.copyfile(root/'build/manual-controls.tsv',capture/'controls.tsv')
    with (capture/'type-placements.tsv').open() as report:
        for placement in csv.DictReader(report,delimiter='\t'):
            if int(placement['errors']):
                raise ValueError(f"Text placement error in {themes[i]} {placement['frame']}")

with (source / 'frames.tsv').open() as stream:
    rows = list(csv.DictReader(stream, delimiter='\t'))
frames = []
for row in rows + [dict(frame='icons', mode='CATALOG', engine=-1, page=0, title='Icons')]:
    name = row['frame']
    target = output / (name + '.png')
    with Image.open(source / (name + '.ppm')) as img:
        assert img.size==(960,272)
        img.save(target,optimize=True)
    frames.append(dict(page=name, mode=row['mode'], engine=int(row['engine']), engine_page=int(row['page']),
                       title=row['title'], theme='ocean', file=target.name,
                       sha256=hashlib.sha256(target.read_bytes()).hexdigest()))
for i,theme in enumerate(themes):
    if i==index:continue
    name='theme-'+theme.lower()
    target=output/(name+'.png')
    with Image.open(source.parent/str(i)/'pad.ppm') as image:
        assert image.size==(960,272)
        image.save(target,optimize=True)
    frames.append(dict(frames[0],page=name,title=theme,theme=theme.lower(),file=target.name,
                       sha256=hashlib.sha256(target.read_bytes()).hexdigest()))
if len({frame['page'] for frame in frames}) != len(frames):
    raise ValueError('duplicate renderer frame names')
listing = {'renderer':'tools/manual_render.cpp','physical_images':False,'default_theme':'ocean',
           'themes':[t.lower() for t in themes],'frames':frames}
(output/'screens.json').write_text(json.dumps(listing, indent=2)+'\n')
def card(frame):
    name=html.escape(frame['file'])
    label=html.escape(frame['page'].replace('-', ' '))
    title=html.escape(frame['mode'])
    return (f'<a href="{name}"><img loading="lazy" width="960" height="272" src="{name}" '
            f'alt="{label}"><span>{label}</span> <small>{title}</small></a>')
template=(root/'tools/screen-gallery.html').read_text()
(output/'screens.html').write_text(template.replace('<!-- frames -->','\n'.join(map(card,frames))))
shutil.copyfile(root/'build/synth-control-audit.tsv', output/'synth-control-audit.tsv')
shutil.copyfile(root/'build/manual-controls.tsv', output/'controls.tsv')
# Both current indexes describe exactly the PNG bytes published above.
manifest_path = output/'manifest.json'
manifest = json.loads(manifest_path.read_text())
manifest['status']='Current display captures and theme previews'
manifest['scope']='Screens and overlays at 960 x 272 pixels, rendered without hardware'
manifest['renderer_source_sha256'] = hashlib.sha256((root/'tools/manual_render.cpp').read_bytes()).hexdigest()
manifest['screens'] = sorted(({'file': f['file'], 'sha256': f['sha256']} for f in frames), key=lambda f: f['file'])
manifest_path.write_text(json.dumps(manifest, indent=2)+'\n')
print(f'{len(frames)} indexed images and matching controls')
