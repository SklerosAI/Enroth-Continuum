"""Builds side-by-side contact sheets of original and finished frames for Claude review, 16 pairs a sheet.

Usage: review-sheets.py --game mm6|mm7|mm8 [--round <name>] [--unlabelled | --ids <file>]

Sheets go to <output root>/claude-review-<round>/. A frame is included when it has a finished non-effect render
whose current image no earlier sheet of any round recorded, so a rerun after a re-render round picks up exactly the
new images. index.json maps each sheet to [id, sha256 of the reviewed image] pairs, which `rerender` reads to tell a
FAIL on the current image from one a later render already answered. With --unlabelled the sheets hold instead every
finished frame that frame-labels.jsonl lists without a label, whether or not an earlier sheet recorded its image. With --ids they hold every finished frame the file lists, one id a
line.
"""
import argparse, importlib.util, json, sys
from PIL import Image, ImageDraw, ImageFont

ap = argparse.ArgumentParser()
ap.add_argument('--game', required=True)
ap.add_argument('--round', default='r1')
ap.add_argument('--unlabelled', action='store_true')
ap.add_argument('--ids')
args = ap.parse_args()
sys.argv = ['x', '--game', args.game]
spec = importlib.util.spec_from_file_location('b', __file__.replace('review-sheets.py', 'mm6-sprite-batch.py'))
b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)

out = b.OUT / f'claude-review-{args.round}'
out.mkdir(exist_ok=True)
seen = set()
for index in b.OUT.glob('*review*/index.json'):
    for cells in json.loads(index.read_text()).values():
        seen |= {tuple(c) for c in cells if isinstance(c, list)}
assets = [a for a in b.load_queue('all') if not b.is_effect(a) and b.done(a['id'])]
if args.unlabelled:
    rows = [json.loads(line) for line in (b.OUT / 'frame-labels.jsonl').read_text().splitlines()]
    seen, want = set(), {r['id'] for r in rows if not r['label']}
    assets = [a for a in assets if a['id'] in want]
if args.ids:
    seen, want = set(), set(open(args.ids).read().split())
    assets = [a for a in assets if a['id'] in want]
todo = [(a, sha) for a in assets if (a['id'], sha := b.file_sha(b.paths(a['id'])['final'])) not in seen]
idx_path = out / 'index.json'
index = json.loads(idx_path.read_text()) if idx_path.exists() else {}
cell, label = 180, 16
font = ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 12)
first = len(index) + 1
for s in range(0, len(todo), 16):
    chunk = todo[s:s + 16]
    sheet = Image.new('RGB', (cell * 8, (cell + label) * 4), (24, 27, 31))
    draw = ImageDraw.Draw(sheet)
    for i, (a, _) in enumerate(chunk):
        x, y = (i % 4) * cell * 2, (i // 4) * (cell + label)
        view = b.creature_view(a)
        draw.text((x + 3, y + 1), f"{i + 1:02d} {a['id']} {a['name']}" + (f' v{view}' if view is not None else ''),
                  font=font, fill='white')
        for col, src in enumerate([a['native_reference'], b.paths(a['id'])['final']]):
            im = Image.open(src).convert('RGBA')
            k = min((cell - 4) / im.width, (cell - 4) / im.height)
            size = (max(1, round(im.width * k)), max(1, round(im.height * k)))
            im = im.resize(size, Image.Resampling.NEAREST if col == 0 else Image.Resampling.LANCZOS)
            box = Image.new('RGBA', (cell, cell), b.BACKGROUND + (255,))
            box.alpha_composite(im, ((cell - im.width) // 2, (cell - im.height) // 2))
            sheet.paste(box.convert('RGB'), (x + col * cell, y + label))
    name = f'sheet-{len(index) + 1:04d}'
    sheet.save(out / f'{name}.png')
    index[name] = [[a['id'], sha] for a, sha in chunk]
idx_path.write_text(json.dumps(index))
print(json.dumps({'game': args.game, 'frames': len(todo), 'sheets': len(index) - first + 1, 'dir': str(out)}))
