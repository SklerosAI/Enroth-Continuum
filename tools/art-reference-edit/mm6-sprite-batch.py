"""Procedural trilogy art pass: FLUX.2 Klein reference edit for every canonical sprite and texture, with no agent in the loop.

--game mm6 (the default) reads the MM6 production inventory. --game mm7 and --game mm8 read the inventories written
by mm-inventory.py. Every game has its own output root, CRC bundle and review board.

Each asset's original RGBA image is the image input. Textures are padded with their own wrapped edges so the
render stays continuous across the tiling seam, then cropped back. The prompt is a fixed wrapper around the inventory's stored
per-sprite description and pose note, so nothing is authored per frame. The model is loaded once per process.
Every frame takes the shared gpu-render.lock, writes a receipt and is skipped on rerun once completed.

Usage:
  mm6-sprite-batch.py plan                       Write queue.json and print counts.
  mm6-sprite-batch.py run [--kind sprite|texture|all] [--limit N] [--ids S00001,T00002] [--family bat]
  mm6-sprite-batch.py run --force --ids ...      Re-render selected assets even if completed.
  mm6-sprite-batch.py refinish [--ids ...]       Reapply crop, mask, halo and color steps to existing renders.
  mm6-sprite-batch.py sheet [--ids ...] [--family ...] [--limit N]   Original-versus-result review sheet.
Effect sprites get a plain 4x Lanczos upscale unless --generative-effects is given, because the model invents faces
and objects in dark flame centers. Create OUT/STOP to finish the current frame and exit cleanly.
"""
import argparse, collections, datetime, fcntl, hashlib, json, math, os, shutil, sys, time
import numpy as np
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

D = Path('/Volumes/EnrothDev/Enroth-Continuum')
T = D / 'tools/claude-local-images'
GAME = sys.argv[sys.argv.index('--game') + 1] if '--game' in sys.argv else 'mm6'
GALLERY_SOURCE = D / 'artifacts/mm6/full-graphics-8up-2026-12-09/project/gallery'  # The owner's review board code.
PROJECT = GALLERY_SOURCE.parent if GAME == 'mm6' else D / f'artifacts/{GAME}/reference-edit-batch/project'
OUT = D / f'artifacts/{GAME}/reference-edit-batch'
SEED = 610101
MAX_REDRAWS = 3  # Review FAILs after this many redraws wait for the owner instead of another round.
STEPS = 4
BACKGROUND = (120, 120, 120)
MAX_AREA = 1_050_000  # FLUX.2 Klein 4B in Q4 stays near 5.5 GB of MLX memory at this size on the M2.
MIN_AREA = 262_144  # Below about 512x512 the model loses structure, so small sprites render larger and scale down.
MAX_ASPECT = 7.5  # FLUX.2 Klein refuses canvases beyond 8:1, so thin beams and bars get padded.
MARGIN = 2  # Native pixels kept around the visible bounding box.
DESCRIPTION_LIMIT = 1400
WRAP = 0.25  # Fraction of a texture tile added on each side from the opposite edge before rendering.

SHELL_HEAD = ('Use the reference image as the exact design. Re-render this same game sprite as a higher-resolution, '
              'more finely detailed version of the same late-1990s prerendered 3D fantasy game sprite. Keep everything '
              'identical: shape, pose, silhouette, proportions, camera angle, framing, color palette and lighting '
              'direction. Only add finer surface detail, crisper edges and richer material definition.')
SHELL_TAIL = ('Plain flat neutral grey background. Do not add, remove or redesign anything. No text, no floor, '
              'no cast shadow, no added glow, no extra objects.')
EFFECT_PREFIXES = ('pro', 'exp', 'fla', 'spl', 'eff', 'fir', 'ckf', 'cmp', 'i2_', 'i6_', 'lsr', 'zre')
EFFECT_HEAD = ('Use the reference image as the exact design. Re-render this same glowing magical game effect as a '
               'higher-resolution, more finely detailed version of the same late-1990s fantasy game effect sprite. '
               'Keep everything identical: shape, silhouette, color palette, brightness and glow. It is luminous fire, '
               'light or magical energy, not a solid object. Only add finer flame, spark and energy detail and crisper edges.')
EFFECT_TAIL = ('Plain flat neutral grey background. Do not add, remove or redesign anything. No text, no solid objects, '
               'no creatures, no faces.')
BACKGROUND_TOLERANCE = 24  # RGB distance from the render's own border colour that still counts as background.
STD_RATIO = (0.7, 1.4)  # Colour matching may change each channel's contrast at most this much.
TEXTURE_HEAD = ('Use the reference image as the exact design. Re-render this same game texture as a higher-resolution, '
                'more finely detailed version of the same late-1990s fantasy game texture. Keep everything identical: '
                'layout, pattern, shapes, color palette and lighting. Only add finer surface detail, crisper edges and '
                'richer material definition.')
TEXTURE_TAIL = ('It is a flat orthographic surface texture that repeats, so keep the pattern continuous to every edge. '
                'Do not add, remove or redesign anything. No perspective, no added text, no added objects.')


FREE_FLOOR_BYTES = 10 * 1024**3 + 4_000_000_000
IMAGE = Path('/Volumes/TB/EnrothDevelopment.sparseimage')


def budget_ok():
    """Free space in the mounted image and on the TB drive that backs it must stay above the 10 GiB floor plus reserve."""
    return min(shutil.disk_usage('/Volumes/EnrothDev').free, shutil.disk_usage(IMAGE.parent).free) >= FREE_FLOOR_BYTES


def require_ssd():
    """Refuses to continue unless the development image is mounted, so nothing lands on the internal disk."""
    if not os.path.ismount('/Volumes/EnrothDev'):
        raise SystemExit('The EnrothDev SSD image is not mounted. Run tools/dev-on-ssd.py first.')


def use_ssd_caches():
    os.environ.update(json.loads((T / 'environment.json').read_text()))
    os.environ.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', TOKENIZERS_PARALLELISM='false',
                      TMPDIR=str(D / 'tmp') + '/')


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def sentences(text, limit):
    text = ' '.join((text or '').split())
    if len(text) <= limit:
        return text
    cut = text[:limit]
    return cut[:cut.rfind('. ') + 1] if '. ' in cut else cut


def is_effect(asset):
    if 'effect' in asset:  # MM7 and MM8 inventories mark glowing, transparent and self-lit non-creature frames.
        return asset['effect']
    return asset['kind'] == 'sprite' and asset['family'].startswith(EFFECT_PREFIXES)


CORRECTION = 'An earlier attempt went wrong, so take particular care:'
VIEW_PROMPTS = {  # Without these the model turns rear and side views of creatures to face the camera.
    1: 'Camera angle: front three-quarter view, turned about 45 degrees away from the camera. Keep this exact turn.',
    2: 'Camera angle: side profile, facing sideways across the image and not toward the camera. Keep this exact '
       'profile.',
    3: 'Camera angle: rear three-quarter view, facing away from the camera at about 45 degrees. The face and chest '
       'are hidden. Do not turn the figure toward the camera.',
    4: 'Camera angle: seen from directly behind, facing away from the camera. Show only the back of the head, hair, '
       'hood or cloak and the back of the body. No face, no chest and no front details are visible. Do not turn the '
       'figure toward the camera.',
}


def creature_view(asset):
    context = asset.get('native_context') or {}
    if any(c.get('monster_contexts') for c in context.get('contexts', [])):
        return context.get('logical_view')
    return None


def prompt_for(asset, correction=None, label=None):
    """The render prompt. label is a reviewer's description of this exact frame, used when the frame has no
    family description or the family description shows the wrong side."""
    head, tail = ((TEXTURE_HEAD, TEXTURE_TAIL) if asset['kind'] == 'texture' else
                  (EFFECT_HEAD, EFFECT_TAIL) if is_effect(asset) else (SHELL_HEAD, SHELL_TAIL))
    view = creature_view(asset)
    description = None if view in (3, 4) else asset.get('semantic_description')  # Descriptions list front details.
    description = description or (label and f'The image shows {label}.')
    parts = [head, VIEW_PROMPTS.get(view), sentences(description, DESCRIPTION_LIMIT),
             sentences(asset.get('pose_description'), 400),
             f'{CORRECTION} {correction}' if correction else None, tail]
    return ' '.join(p for p in parts if p)


def load_queue(kind='all'):
    inv = json.loads((PROJECT / 'reports/inventory.json').read_text())['assets']
    kinds = ['sprite', 'texture'] if kind == 'all' else [kind]
    assets = [a for a in inv if a['kind'] in kinds and a['id'] == a['canonical_id'] and a['status'] != 'native_ui_retained']
    assets.sort(key=lambda a: (kinds.index(a['kind']), a.get('priority', 9), a['family'], a['id']))
    return assets


def fit_area(w, h):
    area = w * h
    return math.sqrt(MAX_AREA / area) if area > MAX_AREA else math.sqrt(MIN_AREA / area) if area < MIN_AREA else 1.0


def canvas_for(rw, rh):
    pw, ph = max(rw, math.ceil(rh / MAX_ASPECT)), max(rh, math.ceil(rw / MAX_ASPECT))
    canvas = (math.ceil(pw / 16) * 16, math.ceil(ph / 16) * 16)
    return list(canvas), [(canvas[0] - rw) // 2, (canvas[1] - rh) // 2]


def geometry(asset):
    """Render box: native crop or wrapped tile, target size, model canvas size and placement."""
    nw, nh = asset['source_size']
    tw, th = asset['target_size']
    scale = tw / nw
    if asset['kind'] == 'texture':
        pw, ph = tw * (1 + 2 * WRAP), th * (1 + 2 * WRAP)
        k = fit_area(pw, ph)
        rw, rh = max(16, round(pw * k)), max(16, round(ph * k))
        canvas, offset = canvas_for(rw, rh)
        return {'wrap': WRAP, 'render': [rw, rh], 'canvas': canvas, 'offset': offset, 'target': [tw, th], 'scale': scale}
    x0, y0, x1, y1 = asset['source_bbox']
    x0, y0, x1, y1 = max(0, x0 - MARGIN), max(0, y0 - MARGIN), min(nw, x1 + MARGIN), min(nh, y1 + MARGIN)
    cw, ch = round((x1 - x0) * scale), round((y1 - y0) * scale)
    k = fit_area(cw, ch)
    rw, rh = max(16, round(cw * k)), max(16, round(ch * k))
    canvas, offset = canvas_for(rw, rh)
    return {'native_crop': [x0, y0, x1, y1], 'target_crop': [cw, ch], 'render': [rw, rh], 'canvas': canvas,
            'offset': offset, 'target': [tw, th], 'scale': scale}


def paths(sid):
    return {k: OUT / k / f'{sid}.png' for k in ['inputs', 'raw', 'final']} | {'receipt': OUT / 'receipts' / f'{sid}.json'}


def wrapped(native, wrap):
    """The tile with a band of its own opposite edges around it, as it looks when repeated."""
    nw, nh = native.size
    grid = Image.new('RGB', (nw * 3, nh * 3))
    for gx in range(3):
        for gy in range(3):
            grid.paste(native, (gx * nw, gy * nh))
    mx, my = round(nw * wrap), round(nh * wrap)
    return grid.crop((nw - mx, nh - my, 2 * nw + mx, 2 * nh + my))


def opaque(native):
    flat = Image.new('RGBA', native.size, BACKGROUND + (255,))
    flat.alpha_composite(native)
    return flat.convert('RGB')


def prepare(asset, g, p):
    if asset['kind'] == 'texture':
        tile = wrapped(opaque(Image.open(asset['native_reference']).convert('RGBA')), g['wrap'])
        canvas = Image.new('RGB', tuple(g['canvas']), BACKGROUND)
        canvas.paste(tile.resize(tuple(g['render']), Image.Resampling.LANCZOS), tuple(g['offset']))
        canvas.save(p['inputs'])
        return
    src = Image.open(asset['native_reference']).convert('RGBA').crop(g['native_crop'])
    big = src.resize(tuple(g['render']), Image.Resampling.LANCZOS)
    canvas = Image.new('RGBA', tuple(g['canvas']), BACKGROUND + (255,))
    canvas.alpha_composite(big, tuple(g['offset']))
    canvas.convert('RGB').save(p['inputs'])


def match_colors(rgb, reference, mask):
    """Shift each channel's mean and spread toward the original's, inside the opaque mask."""
    out = rgb.astype(np.float32)
    for c in range(3):
        a, b = out[..., c][mask], reference[..., c][mask].astype(np.float32)
        if a.size < 16:
            return rgb
        ratio = float(np.clip((b.std() + 1e-3) / (a.std() + 1e-3), *STD_RATIO))
        out[..., c] = (out[..., c] - a.mean()) * ratio + b.mean()
    return np.clip(out, 0, 255).astype(np.uint8)


def background_halo(rgb, mask, border_color):
    """Background-coloured pixels inside the mask that connect to the outside, where the render drew a narrower shape."""
    near = np.linalg.norm(rgb.astype(np.float32) - border_color, axis=-1) < BACKGROUND_TOLERANCE
    outside = ~mask
    grow = outside.copy()
    for _ in range(4096):
        spread = grow.copy()
        spread[1:] |= grow[:-1]
        spread[:-1] |= grow[1:]
        spread[:, 1:] |= grow[:, :-1]
        spread[:, :-1] |= grow[:, 1:]
        spread &= near | outside
        if (spread == grow).all():
            break
        grow = spread
    return grow & mask


def border_color(raw):
    a = np.asarray(raw.convert('RGB'), dtype=np.float32)
    ring = np.concatenate([a[:4].reshape(-1, 3), a[-4:].reshape(-1, 3), a[:, :4].reshape(-1, 3), a[:, -4:].reshape(-1, 3)])
    return np.median(ring, axis=0)


def finish(asset, g, p):
    """Crop the render back, scale it to the 4x target and apply the original sprite's own transparency mask."""
    ox, oy = g['offset']
    rw, rh = g['render']
    native = Image.open(asset['native_reference']).convert('RGBA')
    tw, th = g['target']
    if asset['kind'] == 'texture':
        band_x, band_y = rw * g['wrap'] / (1 + 2 * g['wrap']), rh * g['wrap'] / (1 + 2 * g['wrap'])
        box = (round(ox + band_x), round(oy + band_y), round(ox + rw - band_x), round(oy + rh - band_y))
        tile = Image.open(p['raw']).convert('RGB').crop(box).resize((tw, th), Image.Resampling.LANCZOS)
        reference = np.asarray(opaque(native).resize((tw, th), Image.Resampling.LANCZOS))
        tile = Image.fromarray(match_colors(np.asarray(tile), reference, np.ones((th, tw), bool))).convert('RGBA')
        if native.getchannel('A').getextrema()[0] < 255:  # Cutout textures keep their native transparent pixels.
            tile.putalpha(native.getchannel('A').resize((tw, th), Image.Resampling.NEAREST))
        tile.save(p['final'])
        return
    body = Image.open(p['raw']).convert('RGB').crop((ox, oy, ox + rw, oy + rh)).resize(tuple(g['target_crop']), Image.Resampling.LANCZOS)
    mask = native.getchannel('A').resize((tw, th), Image.Resampling.LANCZOS).point(lambda v: 255 if v >= 128 else 0)
    full = Image.new('RGB', (tw, th), BACKGROUND)
    x0, y0 = g['native_crop'][:2]
    full.paste(body, (round(x0 * g['scale']), round(y0 * g['scale'])))
    rgb, opaque_mask = np.asarray(full), np.asarray(mask) > 0
    opaque_mask = opaque_mask & ~background_halo(rgb, opaque_mask, border_color(Image.open(p['raw'])))
    reference = np.asarray(opaque(native).resize((tw, th), Image.Resampling.LANCZOS))
    result = Image.fromarray(match_colors(rgb, reference, opaque_mask))
    result.putalpha(Image.fromarray((opaque_mask * 255).astype(np.uint8)))
    result.save(p['final'])


class Renderer:
    def __init__(self):
        sys.path.insert(0, str(next((T / 'mflux-venv/lib').glob('python3*/site-packages'))))
        from mflux.models.common.compute_precision import ComputePrecision
        from mflux.models.common.config.model_config import AVAILABLE_MODELS
        from mflux.models.common.resolution.config_resolution import ConfigResolution
        from mflux.models.flux2.variants import Flux2KleinEdit
        model_path = json.loads((T / 'models-hf.json').read_text())['mflux_model']
        family = tuple(k for k in AVAILABLE_MODELS if k.startswith('flux2-') and k != 'flux2-klein-4b')
        config = ConfigResolution.resolve_restricted(model_path, 'flux2-klein-4b', model_path=model_path,
                                                     extra_keys=family, base_model='flux2-klein-4b')
        self.model = Flux2KleinEdit(model_config=config, quantize=4, model_path=model_path,
                                    compute_precision=ComputePrecision.dtype_for('float16'))
        self.model_path = model_path

    def render(self, prompt, size, input_path, output_path):
        image = self.model.generate_image(seed=SEED, prompt=prompt, width=size[0], height=size[1], guidance=1.0,
                                          image_paths=[input_path], num_inference_steps=STEPS,
                                          scheduler='flow_match_euler_discrete')
        image.save(path=str(output_path), export_json_metadata=False)


def select(queue, args):
    if args.ids:
        wanted = set(args.ids.split(','))
        queue = [a for a in queue if a['id'] in wanted]
    if args.family:
        queue = [a for a in queue if a['family'] == args.family]
    return queue


def done(sid):
    r = paths(sid)['receipt']
    return r.exists() and json.loads(r.read_text()).get('status') == 'completed' and paths(sid)['final'].exists()


def upscale_only(asset, p):
    native = Image.open(asset['native_reference']).convert('RGBA')
    tw, th = asset['target_size']
    rgb = opaque(native).resize((tw, th), Image.Resampling.LANCZOS)
    rgb.putalpha(native.getchannel('A').resize((tw, th), Image.Resampling.LANCZOS).point(lambda v: 255 if v >= 128 else 0))
    rgb.save(p['final'])


def refinish(args):
    queue = [a for a in select(load_queue(args.kind), args) if paths(a['id'])['raw'].exists()
             and json.loads(paths(a['id'])['receipt'].read_text()).get('method') != 'lanczos-upscale']
    for asset in queue:
        finish(asset, geometry(asset), paths(asset['id']))
    print(json.dumps({'refinished': len(queue)}))


def run(args):
    queue = [a for a in select(load_queue(args.kind), args) if args.force or not done(a['id'])]
    if args.limit:
        queue = queue[:args.limit]
    print(json.dumps({'pending': len(queue)}), flush=True)
    if not queue:
        return
    use_ssd_caches()
    renderer = None
    lock = T / 'gpu-render.lock'
    lock.touch(exist_ok=True)
    for asset in queue:
        require_ssd()
        if (OUT / 'STOP').exists():
            print(json.dumps({'stopped': 'STOP file present'}), flush=True)
            return
        if not budget_ok():
            print(json.dumps({'stopped': 'SSD free-space floor reached'}), flush=True)
            return
        sid = asset['id']
        p, g = paths(sid), geometry(asset)
        if is_effect(asset) and not args.generative_effects:
            upscale_effect(asset, p)
            continue
        if renderer is None:
            renderer = Renderer()
        prompt = prompt_for(asset)
        prepare(asset, g, p)
        rec = {'id': sid, 'kind': asset['kind'], 'name': asset['name'], 'family': asset['family'],
               'method': 'flux2-klein-reference-edit', 'geometry': g, 'seed': SEED, 'steps': STEPS,
               'model': 'FLUX.2 Klein 4B Q4 (MFLUX edit)', 'model_path': renderer.model_path, 'prompt': prompt,
               'prompt_sha256': hashlib.sha256(prompt.encode()).hexdigest(), 'native_reference': asset['native_reference'],
               'cloud_rendering': False, 'status': 'running', 'started_utc': now()}
        start = time.monotonic()
        try:
            with lock.open('r+') as held:
                fcntl.flock(held, fcntl.LOCK_EX)  # Shared with the comparison runners so the M2 renders one image at a time.
                renderer.render(prompt, g['canvas'], p['inputs'], p['raw'])
            finish(asset, g, p)
            rec.update(status='completed', final_sha256=hashlib.sha256(p['final'].read_bytes()).hexdigest())
            p['inputs'].unlink(missing_ok=True)  # Rebuilt by prepare() on any rerun.
        except Exception as e:  # One bad frame must not end a multi-day run.
            rec.update(status='failed', error=repr(e))
        rec.update(elapsed_seconds=round(time.monotonic() - start, 2), ended_utc=now())
        p['receipt'].write_text(json.dumps(rec, indent=2) + '\n')
        log_progress(rec)
        print(json.dumps({k: rec[k] for k in ['id', 'name', 'status', 'elapsed_seconds']}), flush=True)


RERENDER = '--rerender' in sys.argv
BUNDLE = OUT / ('rerender-bundle' if RERENDER else 'crc-bundle')


def log_progress(rec):
    with (OUT / 'progress.jsonl').open('a') as log:
        log.write(json.dumps({k: rec[k] for k in ['id', 'name', 'family', 'status', 'elapsed_seconds', 'ended_utc']}) + '\n')


def upscale_effect(asset, p):
    start = time.monotonic()
    upscale_only(asset, p)
    rec = {'id': asset['id'], 'kind': asset['kind'], 'name': asset['name'], 'family': asset['family'],
           'method': 'lanczos-upscale', 'status': 'completed', 'native_reference': asset['native_reference'],
           'final_sha256': hashlib.sha256(p['final'].read_bytes()).hexdigest(), 'started_utc': now()}
    rec.update(elapsed_seconds=round(time.monotonic() - start, 2), ended_utc=now())
    p['receipt'].write_text(json.dumps(rec, indent=2) + '\n')
    log_progress(rec)


def export(args):
    """Writes the CRC bundle: prepared inputs and one manifest line per render, dealt round-robin into shards."""
    require_ssd()
    queue = [a for a in select(load_queue(args.kind), args) if args.force or not done(a['id'])]
    renders = []
    for asset in queue:
        if is_effect(asset) and not args.generative_effects:
            upscale_effect(asset, paths(asset['id']))
        else:
            renders.append(asset)
    (BUNDLE / 'inputs').mkdir(parents=True, exist_ok=True)
    lines = []
    for asset in sorted(renders, key=lambda a: -math.prod(geometry(a)['canvas'])):  # Largest first spreads load evenly.
        g = geometry(asset)
        target = BUNDLE / 'inputs' / f"{asset['id']}.png"
        prepare(asset, g, {'inputs': target})
        lines.append({'id': asset['id'], 'shard': len(lines) % args.shards, 'width': g['canvas'][0],
                      'height': g['canvas'][1], 'prompt': prompt_for(asset)})
    (BUNDLE / 'manifest.jsonl').write_text(''.join(json.dumps(line) + '\n' for line in lines))
    family = {a['id']: (a['kind'], a['family']) for a in renders}
    boards = collections.defaultdict(list)
    for line in lines:
        boards[family[line['id']]].append(line['id'])
    tasks = [{'board': f'sprite:{f}', 'ids': ids} for (k, f), ids in sorted(boards.items(), key=lambda b: -len(b[1])) if k == 'sprite']
    for (k, f), ids in sorted(boards.items()):
        if k == 'texture':  # Textures share only a shape class, so they go in tens.
            tasks += [{'board': f'texture:{f}#{i // 10 + 1}', 'ids': ids[i:i + 10]} for i in range(0, len(ids), 10)]
    split = []
    for task in tasks:  # A long creature board is split so no single task sets the run's finish time.
        parts = -(-len(task['ids']) // 40)
        size = -(-len(task['ids']) // parts)
        split += [task] if parts == 1 else [{'board': f"{task['board']}#{i + 1}/{parts}", 'ids': task['ids'][i * size:(i + 1) * size]}
                                            for i in range(parts)]
    tasks = split
    (BUNDLE / 'boards.json').write_text(json.dumps(tasks))
    print(json.dumps({'renders': len(lines), 'tasks': len(tasks), 'bundle': str(BUNDLE)}))


def import_renders(args):
    """Finishes CRC renders found in the bundle's raw folder exactly as local renders are finished."""
    require_ssd()
    manifest = {json.loads(line)['id']: json.loads(line) for line in (BUNDLE / 'manifest.jsonl').read_text().splitlines()}
    assets = {a['id']: a for a in load_queue('all')}
    count = 0
    for raw in sorted((BUNDLE / 'raw').glob('*.png')):
        sid = raw.stem
        if RERENDER and receipt_prompt(sid) == manifest.get(sid, {}).get('prompt'):
            continue
        if sid not in manifest or (done(sid) and not args.force and not RERENDER) or not (BUNDLE / 'raw' / f'{sid}.json').exists():
            continue  # A PNG without its JSON is still being written on CRC.
        asset, p = assets[sid], paths(sid)
        g = geometry(asset)
        meta = json.loads((BUNDLE / 'raw' / f'{sid}.json').read_text())
        rec = {'id': sid, 'kind': asset['kind'], 'name': asset['name'], 'family': asset['family'],
               'method': 'flux2-klein-reference-edit', 'geometry': g, 'seed': manifest[sid].get('seed', SEED),
               'steps': STEPS, 'model': meta['model'], 'render_host': meta['host'], 'gpu': meta['gpu'],
               'prompt': manifest[sid]['prompt'], 'prompt_sha256': hashlib.sha256(manifest[sid]['prompt'].encode()).hexdigest(),
               'native_reference': asset['native_reference'], 'cloud_rendering': False, 'started_utc': meta['started_utc']}
        try:
            shutil.copyfile(raw, p['raw'])
            finish(asset, g, p)
            rec.update(status='completed', final_sha256=hashlib.sha256(p['final'].read_bytes()).hexdigest())
        except Exception as e:  # One bad frame must not stop the import.
            rec.update(status='failed', error=repr(e))
        rec.update(elapsed_seconds=meta['elapsed_seconds'], ended_utc=meta['ended_utc'])
        p['receipt'].write_text(json.dumps(rec, indent=2) + '\n')
        log_progress(rec)
        count += 1
    print(json.dumps({'imported': count, 'missing': len([i for i in manifest if not done(i)])}))


def receipt_prompt(sid):
    r = paths(sid)['receipt']
    return json.loads(r.read_text()).get('prompt') if r.exists() else None


def review_findings():
    """Every review finding, oldest first, each with the hash of the image it judged (None for early sheets that
    recorded no hash)."""
    out = []
    for findings in sorted(OUT.glob('*review*/findings*.jsonl'), key=lambda f: (f.parent.name.startswith('claude-review'), f.stat().st_mtime, f.name)):
        index = findings.parent / 'index.json'
        reviewed = {(sheet, sid): sha for sheet, cells in json.loads(index.read_text()).items()
                    if isinstance(cells[0], list) for sid, sha in cells} if index.exists() else {}
        for line in findings.read_text().splitlines():
            f = json.loads(line)
            out.append(dict(f, sha=reviewed.get((f.get('sheet'), f['id'])), source=findings.parent.name))
    return out


def restore(args):
    """Puts back the images and receipts kept in --kept for the frames named by --ids."""
    require_ssd()
    wanted = args.ids.split(',') if args.ids else []
    for sid in wanted:
        shutil.copy2(Path(args.kept) / f'{sid}.png', paths(sid)['final'])
        shutil.copy2(Path(args.kept) / f'{sid}.json', paths(sid)['receipt'])
    print(json.dumps({'restored': len(wanted)}))


def upscale(args):
    """Replaces the finished frames named by --ids with the plain 4x upscale of their originals."""
    require_ssd()
    assets = {a['id']: a for a in load_queue('all')}
    wanted = args.ids.split(',') if args.ids else []
    for sid in wanted:
        upscale_effect(assets[sid], paths(sid))
    print(json.dumps({'upscaled': len(wanted)}))


def labels(args):
    """Writes frame-labels.jsonl, one line per frame with its identity, view, reviewer label and latest verdict."""
    latest = {}
    for f in review_findings():
        keep = latest.get(f['id'], {})
        latest[f['id']] = dict(f, label=f.get('label') or keep.get('label'))
    lines = []
    for asset in load_queue('all'):
        f = latest.get(asset['id'], {})
        lines.append({'id': asset['id'], 'name': asset['name'], 'family': asset['family'], 'kind': asset['kind'],
                      'effect': is_effect(asset), 'view': creature_view(asset), 'pose': asset.get('pose_description'),
                      'label': f.get('label'), 'verdict': f.get('verdict'), 'note': f.get('note'),
                      'reviewed_sha': f.get('sha'), 'current_sha': file_sha(paths(asset['id'])['final']),
                      'review': f.get('source')})
    (OUT / 'frame-labels.jsonl').write_text(''.join(json.dumps(line) + '\n' for line in lines))
    print(json.dumps({'frames': len(lines), 'labelled': sum(bool(line['label']) for line in lines),
                      'verdicts': collections.Counter(line['verdict'] for line in lines)}))


def file_sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.exists() else None


def rerender(args):
    """Archives every frame that needs another render, with its reasons and its own corrected prompt, as a CRC bundle
    of one task per frame. Sources are frames with no finished render, FAIL verdicts on the frames' current images
    and the owner's queued redo requests on those images. An owner's approval of a frame's current image overrides
    Claude's FAIL on it."""
    require_ssd()
    if (BUNDLE / 'manifest.jsonl').exists():
        previous = [json.loads(line) for line in (BUNDLE / 'manifest.jsonl').read_text().splitlines()]
        upscaled = lambda sid: (paths(sid)['receipt'].exists() and
                                json.loads(paths(sid)['receipt'].read_text()).get('method') == 'lanczos-upscale')
        waiting = [m['id'] for m in previous if receipt_prompt(m['id']) != m['prompt'] and not upscaled(m['id'])]
        if waiting:
            raise SystemExit(f'{len(waiting)} renders of the previous round are not imported yet, for example {waiting[0]}. '
                             'Run import --rerender first.')
        shutil.rmtree(BUNDLE)
    assets = {a['id']: a for a in load_queue('all')}
    reasons = collections.defaultdict(list)
    for sid, asset in assets.items():
        if not is_effect(asset) and not done(sid):
            reasons[sid].append({'reason': 'no finished render'})
    label, warned = {}, {}
    for f in review_findings():
        label[f['id']] = f.get('label') or label.get(f['id'])
        prompt = receipt_prompt(f['id'])
        current = (f['sha'] == file_sha(paths(f['id'])['final']) if f['sha'] else  # Early sheets recorded no hash.
                   prompt is not None and CORRECTION not in prompt)
        if f.get('verdict') == 'FAIL' and f['id'] in assets and current:
            reasons[f['id']].append({'reason': 'review FAIL', 'note': f['note'], 'fix': f.get('fix'),
                                     'source': f['source'], 'upscale': f.get('upscale', False)})
        if args.warn and f['id'] in assets and current:
            warned[f['id']] = f if f.get('verdict') == 'WARN' else None  # Only the latest verdict on the image counts.
    for sid, f in warned.items():
        if f and not reasons.get(sid):
            reasons[sid].append({'reason': 'review WARN', 'note': f['note'], 'fix': None, 'source': f['source']})
    state = REVIEW / 'reviews/review-state.json'
    requests = list(json.loads(state.read_text())['rerenders'].values()) if state.exists() else []
    changed = {(r['group_id'], r['requested_utc']) for r in requests  # One decision covers every unit of a creature.
               if any(not paths(sid)['final'].exists() or file_sha(paths(sid)['final']) != sha
                      for sid, sha in r['source_hashes'].items())}
    for request in requests:
        unchanged = (request['group_id'], request['requested_utc']) not in changed  # A changed set needs a new look.
        for sid in request['asset_ids'] if request['status'] == 'queued' and unchanged else []:
            if sid in assets:
                reasons[sid].append({'reason': 'owner redo', 'note': request['note'],
                                     'fix': f"The reviewer asked for this change: {request['note']}"})
    for unit in (json.loads(state.read_text())['units'].values() if state.exists() else []):
        for sid, sha in unit['hashes'].items() if unit['decision'] == 'approved' else []:
            if sid in reasons and paths(sid)['final'].exists() and file_sha(paths(sid)['final']) == sha:
                reasons[sid] = [r for r in reasons[sid] if r['reason'] not in ('review FAIL', 'review WARN')]
                if not reasons[sid]:
                    del reasons[sid]
    archive = OUT / 'rerender'
    archive.mkdir(exist_ok=True)
    listed = archive / 'upscale.txt'  # Curated ids of technical images, one per line, # starts a comment.
    plain = {line.split('#')[0].strip() for line in listed.read_text().splitlines()} - {''} if listed.exists() else set()
    plain |= {sid for sid, rs in reasons.items() if any(r.get('upscale') for r in rs)}
    plain &= set(reasons)
    for sid in sorted(plain):
        upscale_effect(assets[sid], paths(sid))
        del reasons[sid]
    attempts = collections.Counter(json.loads(line)['id'] for done_round in archive.glob('round-*.jsonl')
                                   for line in done_round.read_text().splitlines())
    exhausted = {sid for sid, rs in reasons.items()
                 if attempts[sid] >= MAX_REDRAWS and not any(r['reason'] == 'owner redo' for r in rs)}
    for sid in exhausted:
        del reasons[sid]
    (BUNDLE / 'inputs').mkdir(parents=True, exist_ok=True)
    kept = archive / f'kept-{datetime.datetime.now():%Y%m%d-%H%M%S}'
    for sid in reasons:
        if done(sid):
            kept.mkdir(exist_ok=True)
            shutil.copy2(paths(sid)['final'], kept / f'{sid}.png')
            shutil.copy2(paths(sid)['receipt'], kept / f'{sid}.json')
    entries, lines = [], []
    for sid in sorted(reasons):
        asset = assets[sid]
        correction = ' '.join(r['fix'] or f"Avoid this fault: {r['note']}." for r in reasons[sid] if 'note' in r) or None
        prompt = prompt_for(asset, correction, label.get(sid))
        g = geometry(asset)
        prepare(asset, g, {'inputs': BUNDLE / 'inputs' / f'{sid}.png'})
        entries.append({'id': sid, 'name': asset['name'], 'family': asset['family'], 'view': creature_view(asset),
                        'reasons': reasons[sid], 'prompt': prompt, 'attempt': attempts[sid] + 1})
        seed = SEED + 1000 * attempts[sid]  # A repeat attempt starts from fresh noise as well as a sharper prompt.
        lines.append({'id': sid, 'shard': 0, 'width': g['canvas'][0], 'height': g['canvas'][1], 'prompt': prompt,
                      'seed': seed})
    (archive / 'queue.jsonl').write_text(''.join(json.dumps(e) + '\n' for e in entries))
    shutil.copy2(archive / 'queue.jsonl', archive / f'round-{datetime.datetime.now():%Y%m%d-%H%M%S}.jsonl')
    lines.sort(key=lambda m: -m['width'] * m['height'])
    (BUNDLE / 'manifest.jsonl').write_text(''.join(json.dumps(m) + '\n' for m in lines))
    (BUNDLE / 'boards.json').write_text(json.dumps([{'board': f"frame:{m['id']}", 'ids': [m['id']]} for m in lines]))
    print(json.dumps({'rerenders': len(lines), 'upscaled': len(plain), 'left_for_owner': len(exhausted), 'archive': str(archive / 'queue.jsonl'), 'bundle': str(BUNDLE),
                      'by_reason': collections.Counter(r['reason'] for rs in reasons.values() for r in rs)}))


REVIEW = OUT / 'review-project'
BOARD_EXTRAS = ('quick-review.js', 'quick-review.css')  # Quick review and animation theatre modes, kept outside the board code.


def patch(path, old, new):
    text = path.read_text()
    assert text.count(old) == 1, f'{path.name} no longer has the line the board extras hook into'
    path.write_text(text.replace(old, new))
BOARD_FILES = ('build_catalog.py', 'review_server.py', 'review_store.py', 'review_units.py', 'approval_gate.py',
               'verify_catalog.py', 'index.html', 'gallery.css', 'gallery.js', 'review.css', 'review.js',
               'review-config.js', 'tags.json', 'README.md', 'REVIEWING.md', 'Open Review Board.command')


def approve_upscales(args):
    """Approves board units whose every image is a plain upscale of its original, at the owner's request.

    Run after the board's catalog is built. The approval names its own actor, so it stays apart from the owner's.
    """
    require_ssd()
    sys.path.insert(0, str(REVIEW / 'gallery'))
    import review_units
    store = review_units.ReviewStore(REVIEW)
    upscaled = lambda sid: (paths(sid)['receipt'].exists() and
                            json.loads(paths(sid)['receipt'].read_text()).get('method') == 'lanczos-upscale')
    with store.locked():
        state = store.read()
        units = store.current()[2]
        stamp = review_units.now()
        chosen = [u for uid, u in units.items()
                  if not u['missing'] and u['assetIds'] and all(upscaled(sid) for sid in u['assetIds'])
                  and not (state['units'].get(uid, {}).get('decision') == 'approved'
                           and state['units'][uid]['fingerprint'] == u['fingerprint'])]
        auto = {uid for uid, u in state['units'].items() if u.get('actor') == 'claude-auto-approve-upscale'}
        auto |= {u['id'] for u in chosen}
        requests = state['rerenders'].values()
        lapsed = [q for q in requests if q['status'] == 'queued' and any(  # One rejection covers a creature's units.
                  r['group_id'] == q['group_id'] and r['requested_utc'] == q['requested_utc'] and r['unit_id'] in auto
                  for r in requests)]
        if chosen or lapsed:
            for q in lapsed:
                q.update(status='cancelled', cancelled_utc=stamp)
                if state['units'].get(q['unit_id'], {}).get('decision') == 'rejected':
                    del state['units'][q['unit_id']]  # The rest of the creature waits for the owner again.
            for u in chosen:
                state['units'][u['id']] = {'decision': 'approved', 'fingerprint': u['fingerprint'], 'hashes': u['hashes'],
                                           'note': 'Plain upscale of the original, approved automatically.',
                                           'decided_utc': stamp, 'actor': 'claude-auto-approve-upscale'}
                for q in state['rerenders'].values():
                    if q['unit_id'] == u['id'] and q['status'] == 'queued':
                        q.update(status='cancelled', cancelled_utc=stamp)
            ids = sorted(u['id'] for u in chosen)
            state['revision'] += 1
            state['updated_utc'] = stamp
            state['events'].append({'request_id': f'auto-upscale-{state["revision"]}',
                                    'payload_sha256': hashlib.sha256(json.dumps(ids).encode()).hexdigest(),
                                    'action': 'approve', 'unit_ids': ids, 'before': {}, 'note': 'auto-approve upscales',
                                    'utc': stamp, 'revision': state['revision']})
            review_units.atomic(store.path, state)
    print(json.dumps({'game': GAME, 'approved': len(chosen), 'reopened': len(lapsed)}))


def review(args):
    """Rebuilds a private copy of the owner's MM6 review board over this pass's finished assets.

    The board code is copied from the production gallery, and its ledger lists only this pass's final images,
    so approvals here are stored apart from the production review state.
    """
    require_ssd()
    reports, board = REVIEW / 'reports', REVIEW / 'gallery'
    reports.mkdir(parents=True, exist_ok=True)
    board.mkdir(exist_ok=True)
    for name in BOARD_FILES:
        shutil.copy2(GALLERY_SOURCE / name, board / name)
    if GAME != 'mm6':
        for name in ('build_catalog.py', 'index.html'):
            text = (board / name).read_text()
            (board / name).write_text(text.replace("'game':'MM6'", f"'game':'{GAME.upper()}'").replace('MM6', GAME.upper())
                                      if name == 'index.html' else text.replace("'game':'MM6'", f"'game':'{GAME.upper()}'"))
    for name in BOARD_EXTRAS:
        shutil.copy2(T / 'board' / name, board / name)
    patch(board / 'index.html', '<script src="review.js" defer></script>',
          '<script src="review.js" defer></script>\n  <link rel="stylesheet" href="quick-review.css">'
          '\n  <script src="quick-review.js" defer></script>')
    patch(board / 'review_units.py', 'effective[uid]=dict(u,decision=value,stale=stale,',
          "effective[uid]=dict(u,decision=value,stale=stale,previous=old['decision']if old else None,")  # Lets the theatre hide approvals of since-upscaled sets.
    patch(board / 'review_server.py', "'review-config.js']}", "'review-config.js'," + ','.join(f"'{n}'" for n in BOARD_EXTRAS) + ']}')
    patch(board / 'review_server.py', "server=http.server.ThreadingHTTPServer(('127.0.0.1',args.port),Handler)",
          "server=type('Server',(http.server.ThreadingHTTPServer,),{'request_queue_size':128})(('127.0.0.1',args.port),Handler)")
    for name in ('inventory.json', 'native-ui-protection.json'):
        shutil.copy2(PROJECT / 'reports' / name, reports / name)
    queue = load_queue('all')
    cells = REVIEW / 'assets/cells'  # The review server only accepts images inside its own project's assets folder.
    cells.mkdir(parents=True, exist_ok=True)
    lines, finished = [], 0
    for asset in queue:
        if not done(asset['id']):
            continue
        final = cells / f"{asset['id']}.png"
        source = paths(asset['id'])['final']
        if not final.exists() or final.stat().st_ino != source.stat().st_ino:
            final.unlink(missing_ok=True)
            os.link(source, final)  # A hard link costs no space and follows later refinishes of the same file.
        receipt = json.loads(paths(asset['id'])['receipt'].read_text())
        lines.append({'id': 'REF-' + asset['id'], 'status': 'generated', 'review': 'pending', 'author': receipt.get('method', 'flux2-klein-reference-edit'),
                      'cells': [{'id': asset['id'], 'path': str(final), 'sha256': hashlib.sha256(final.read_bytes()).hexdigest()}]})
        finished += 1
    (reports / 'generation-ledger.jsonl').write_text(''.join(json.dumps(line) + '\n' for line in lines))
    (reports / 'progress.json').write_text(json.dumps({'goal_status': 'active', 'generated_canonical_assets': finished,
                                                       'target_generated_world_canonical_assets': len(queue)}, indent=2) + '\n')
    print(json.dumps({'review_board': str(board / 'Open Review Board.command'), 'finished': finished, 'target': len(queue)}))


def plan(args):
    queue = load_queue(args.kind)
    completed = sum(done(a['id']) for a in queue)
    entries = [{'id': a['id'], 'kind': a['kind'], 'name': a['name'], 'family': a['family'], 'has_description': bool(a.get('semantic_description')),
                'geometry': geometry(a)} for a in queue]
    (OUT / 'queue.json').write_text(json.dumps({'created_utc': now(), 'count': len(entries), 'entries': entries}, indent=1) + '\n')
    print(json.dumps({'assets': len(queue), 'sprites': sum(a['kind'] == 'sprite' for a in queue),
                      'textures': sum(a['kind'] == 'texture' for a in queue), 'completed': completed, 'remaining': len(queue) - completed,
                      'without_description': sum(not e['has_description'] for e in entries)}))


def sheet(args):
    queue = [a for a in select(load_queue(args.kind), args) if done(a['id'])]
    if args.limit:
        queue = queue[:args.limit]
    cell = 320
    canvas = Image.new('RGB', (cell * 2, (cell + 24) * max(1, len(queue))), (24, 27, 31))
    draw = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 16)
    except OSError:
        font = ImageFont.load_default()
    for row, asset in enumerate(queue):
        y = row * (cell + 24)
        draw.text((8, y + 4), f"{asset['id']} {asset['name']} ({asset['family']})", font=font, fill='white')
        for col, src in enumerate([asset['native_reference'], paths(asset['id'])['final']]):
            im = Image.open(src).convert('RGBA')
            if asset['kind'] == 'texture':  # Tiled 2x2 so a broken seam shows as a visible cross.
                tiled = Image.new('RGBA', (im.width * 2, im.height * 2))
                for gx in range(2):
                    for gy in range(2):
                        tiled.paste(im, (gx * im.width, gy * im.height))
                im = tiled
            s = min(cell / im.width, cell / im.height)
            im = im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))),
                           Image.Resampling.NEAREST if col == 0 else Image.Resampling.LANCZOS)
            box = Image.new('RGBA', (cell, cell), BACKGROUND + (255,))
            box.alpha_composite(im, ((cell - im.width) // 2, (cell - im.height) // 2))
            canvas.paste(box.convert('RGB'), (col * cell, y + 24))
    target = OUT / 'sheets' / f"sheet-{args.family or 'selection'}-{datetime.datetime.now():%Y%m%d-%H%M%S}.png"
    canvas.save(target)
    print(json.dumps({'sheet': str(target), 'frames': len(queue)}))


if __name__ == '__main__':
    require_ssd()
    parser = argparse.ArgumentParser()
    parser.add_argument('action', choices=['plan', 'run', 'refinish', 'sheet', 'export', 'import', 'review', 'rerender', 'labels', 'upscale', 'restore', 'approve-upscales'])
    parser.add_argument('--shards', type=int, default=128)
    parser.add_argument('--game', choices=['mm6', 'mm7', 'mm8'], default='mm6')
    parser.add_argument('--force', action='store_true')
    parser.add_argument('--generative-effects', action='store_true')
    parser.add_argument('--kind', choices=['sprite', 'texture', 'all'], default='all')
    parser.add_argument('--limit', type=int)
    parser.add_argument('--ids')
    parser.add_argument('--family')
    parser.add_argument('--rerender', action='store_true')
    parser.add_argument('--warn', action='store_true')
    parser.add_argument('--kept')
    args = parser.parse_args()
    for sub in ['inputs', 'raw', 'final', 'receipts', 'sheets']:
        (OUT / sub).mkdir(parents=True, exist_ok=True)
    {'plan': plan, 'run': run, 'refinish': refinish, 'sheet': sheet, 'export': export, 'import': import_renders, 'review': review, 'rerender': rerender, 'labels': labels, 'upscale': upscale, 'restore': restore, 'approve-upscales': approve_upscales}[args.action](args)
