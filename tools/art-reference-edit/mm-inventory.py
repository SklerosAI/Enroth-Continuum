#!/usr/bin/env python3
"""Builds a reference-edit inventory for MM7 or MM8 in the MM6 production inventory schema, with no model calls.

Sprites and world bitmaps are decoded from the installed archives with exact index-0 transparency. Animation
contexts come from the game's sprite frame table and monster list, resolved per view the way
src/Engine/Graphics/Sprites.cpp does, so the review board can group creatures and play their clips.
"""
import argparse, collections, hashlib, importlib.util, json, re, struct, subprocess, zlib
from pathlib import Path

import numpy as np
from PIL import Image

D = Path('/Volumes/EnrothDev/Enroth-Continuum')
T = D / 'tools/claude-local-images'
LODTOOL = Path('/Users/tburton2/Desktop/Repos/Enroth-Continuum/build/src/Bin/LodTool/LodTool')
GAMES = Path.home() / 'Library/Application Support/Enroth Continuum/Game Data'
LAYOUT = {  # Archive names as installed, and the archive holding dsft.bin and dmonlist.bin.
    'mm7': {'dir': 'MM7/DATA', 'sprites': 'SPRITES.LOD', 'bitmaps': 'BITMAPS.LOD', 'tables': 'Events.lod', 'name_len': 32},
    'mm8': {'dir': 'MM8/Data', 'sprites': 'sprites.lod', 'bitmaps': 'bitmaps.lod', 'tables': 'EnglishT.lod', 'name_len': 64},
}
IMAGE1, FIDGET, HAS_MORE, IMAGES3 = 0x10, 0x40, 0x1, 0x10000
GLOWING, TRANSPARENT, LIT = 0x20000, 0x40000, 0x2

spec = importlib.util.spec_from_file_location('mm_lod', T / 'mm-lod.py')
mm_lod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mm_lod)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def cstr(raw):
    return raw.split(b'\0')[0].decode('latin-1').strip().lower()


def table(archive, name):
    data = subprocess.run([str(LODTOOL), 'cat', str(archive), name], check=True, capture_output=True).stdout
    if data[:len(name)].decode('latin-1').lower() == name:  # MM8 language entry: 64-byte name, then the MM6 image header tail.
        data_size, = struct.unpack_from('<I', data, 68)
        unpacked, = struct.unpack_from('<I', data, 88)
        body = data[96:96 + data_size]
        data = zlib.decompress(body) if unpacked else body
    return data


def view_names(texture, flags, game):
    """The stored sprite name for each of the 8 logical views of one frame, and whether that view is mirrored."""
    if flags & IMAGE1:
        return [(texture, False)] * 8
    if flags & IMAGES3:
        return [(texture + {0: '0', 1: '0', 7: '0', 2: '2', 6: '2'}.get(i, '4'), False) for i in range(8)]
    if flags & FIDGET:
        base = texture[:-3]
        return [(texture + '0', False), (texture + '1', False), (texture + '2', False), (base + 'sta3', False),
                (base + 'sta4', False), (base + 'sta3', False), (texture + '2', False), (texture + '1', False)]
    result = []
    for i in range(8):
        if flags & (0x100 << i):
            result.append((texture + str((8 - i) % 8), True))
        else:
            result.append((texture + str(i) if len(texture) < 7 else texture, False))
    return result


def frames(game, archive):
    data = table(archive, 'dsft.bin')
    count, _ = struct.unpack_from('<II', data)
    out = []
    for i in range(count):
        name, texture, _, _, flags, _, palette, _, length, _, _ = struct.unpack_from('<12s12s16siihhhhhh', data, 8 + 60 * i)
        out.append({'sequence': cstr(name), 'texture': cstr(texture), 'flags': flags, 'palette': palette, 'duration': length})
    sequences, current = {}, None
    for frame in out:
        if frame['sequence'] and (current is None or frame['sequence'] != current['name']):
            current = {'name': frame['sequence'], 'frames': []}
            sequences.setdefault(current['name'], current)
        if current is not None:
            current['frames'].append(frame)
            if not frame['flags'] & HAS_MORE:
                current = None
    return sequences


def monsters(game, archive):
    data = table(archive, 'dmonlist.bin')
    count = struct.unpack_from('<I', data)[0]
    name_len = LAYOUT[game]['name_len']
    size = 20 + name_len + 100
    out = []
    for i in range(count):
        base = 4 + size * i
        name = cstr(data[base + 20:base + 20 + name_len])
        sprites = [cstr(data[base + 20 + name_len + 10 * k:base + 30 + name_len + 10 * k]) for k in range(8)]
        out.append({'index': i, 'name': name, 'sprites': sprites})
    return out


def aspect_group(w, h):
    ratio = w / h
    return 'thin-vertical' if ratio < .26 else 'vertical' if ratio < .72 else 'square' if ratio < 1.4 else 'horizontal' if ratio < 4 else 'thin-horizontal'


def build(game):
    layout = LAYOUT[game]
    root = GAMES / layout['dir']
    sprites, bitmaps = mm_lod.Lod(root / layout['sprites']), mm_lod.Lod(root / layout['bitmaps'])
    out = D / 'artifacts' / game / 'reference-edit-batch/project'
    native = out / 'references/native'
    native.mkdir(parents=True, exist_ok=True)
    (out / 'reports').mkdir(exist_ok=True)
    sequences = frames(game, root / layout['tables'])
    roster = monsters(game, root / layout['tables'])
    by_sequence = collections.defaultdict(list)
    for m in roster:
        for state, seq in enumerate(m['sprites']):
            if seq:
                by_sequence[seq].append({'monster_index': m['index'], 'monster_name': m['name'], 'state_index': state})
    references = collections.defaultdict(list)
    for seq in sequences.values():
        for phase, frame in enumerate(seq['frames']):
            for view, (stored, mirrored) in enumerate(view_names(frame['texture'], frame['flags'], game)):
                references[stored].append({'logical_view': view, 'mirrored': mirrored, 'palette': frame['palette'], 'flags': frame['flags'],
                                           'contexts': [{'sequence': seq['name'], 'phase': phase, 'phase_count': len(seq['frames']),
                                                         'duration': frame['duration'], 'monster_contexts': by_sequence.get(seq['name'], [])}]})
    assets, seen, skipped = [], {'texture': {}, 'sprite': {}}, collections.Counter()
    for kind, lod in [('texture', bitmaps), ('sprite', sprites)]:
        for index, name in enumerate(lod.entries):
            if kind == 'texture' and name.startswith('pal') and name[3:].isdigit():
                continue
            raw = lod.raw(name)
            key = sha(bytes(raw[16:] if kind == 'texture' else raw[12:]))
            aid = ('T' if kind == 'texture' else 'S') + f'{index:05}'
            if key in seen[kind]:
                assets.append({'id': aid, 'name': name, 'kind': kind, 'canonical_id': seen[kind][key], 'source_sha256': sha(bytes(raw)), 'status': 'alias'})
                continue
            if kind == 'texture':
                size, w, h = struct.unpack_from('<IHH', raw, 20)
                unpacked, flags = struct.unpack_from('<II', raw, 40)
                if not w or not h or flags & 0x100:
                    skipped['texture-not-image'] += 1
                    continue
                pix = bytes(raw[48:48 + size])
                pix = zlib.decompress(pix) if unpacked else pix
                idx = np.frombuffer(pix[:w * h], np.uint8).reshape(h, w)
                pal = np.frombuffer(bytes(raw[48 + size:48 + size + 768]), np.uint8).reshape(256, 3)
                alpha = np.where(idx > 0, 255, 0).astype(np.uint8) if flags & 0x200 else np.full((h, w), 255, np.uint8)
                im = Image.fromarray(np.dstack([pal[idx], alpha]))
                bbox, family, context, effect = [0, 0, w, h], aspect_group(w, h), {}, False
            else:
                idx, header_palette, _ = mm_lod.sprite_indices(raw)
                h, w = idx.shape
                ref = references.get(name, [])
                preferred = next((r for r in ref if any(c['monster_contexts'] for c in r['contexts'])), ref[0] if ref else None)
                number = preferred['palette'] if preferred and mm_lod.palette(bitmaps, preferred['palette']) is not None else header_palette
                pal = mm_lod.palette(bitmaps, number)
                if pal is None:
                    skipped['sprite-missing-palette'] += 1
                    continue
                im = Image.fromarray(np.dstack([pal[idx], np.where(idx > 0, 255, 0).astype(np.uint8)]))
                box = im.getbbox()
                if box is None:
                    skipped['sprite-blank'] += 1
                    continue
                bbox = list(box)
                monsters_here = [c for r in ref for x in r['contexts'] for c in x['monster_contexts']]
                family = re.sub(r'\s+[abc]$', '', monsters_here[0]['monster_name']).replace(' ', '') if monsters_here else (
                    preferred['contexts'][0]['sequence'] if preferred else re.sub(r'\d+$', '', name)[:6] or name)
                context = dict(preferred or {}, contexts=[c for r in ref for c in r['contexts']])
                effect = bool(preferred and preferred['flags'] & (GLOWING | TRANSPARENT | LIT) and not monsters_here)
            seen[kind][key] = aid
            path = native / f'{aid}.png'
            im.save(path)
            asset = {'id': aid, 'name': name, 'kind': kind, 'canonical_id': aid, 'source_sha256': sha(bytes(raw)),
                     'source_size': [w, h], 'source_bbox': bbox, 'native_reference': str(path), 'family': family,
                     'semantic_description': None, 'native_context': context, 'effect': effect, 'priority': 2,
                     'target_size': [w * 4, h * 4], 'status': 'brief_ready'}
            if kind == 'sprite' and context.get('contexts'):
                first = next((c for c in context['contexts'] if c['monster_contexts']), None)
                if first:
                    states = ['standing', 'walking', 'attacking', 'casting', 'recoiling from a hit', 'dying', 'lying dead', 'fidgeting']
                    view = ['facing the viewer', 'turned three-quarters', 'in side view', 'turned three-quarters away',
                            'seen from behind', 'turned three-quarters away', 'in side view', 'turned three-quarters'][preferred['logical_view']]
                    asset['pose_description'] = f"{states[first['monster_contexts'][0]['state_index']]}, {view}."
            assets.append(asset)
    inventory = {'coverage': {'game': game.upper(), 'assets': len(assets), 'skipped': dict(skipped),
                              'source_archives': {str(root / layout[k]): sha(Path(root / layout[k]).read_bytes()) for k in ['sprites', 'bitmaps', 'tables']}},
                 'assets': assets}
    (out / 'reports/inventory.json').write_text(json.dumps(inventory, indent=1) + '\n')
    (out / 'reports/native-ui-protection.json').write_text(json.dumps({'frames': [], 'additional_bitmap_assets': []}) + '\n')
    counts = collections.Counter((a['kind'], a['status']) for a in assets)
    print(json.dumps({'game': game, 'counts': {f'{k}:{s}': n for (k, s), n in counts.items()}, 'skipped': dict(skipped),
                      'effects': sum(bool(a.get('effect')) for a in assets),
                      'creature_frames': sum(bool(a.get('pose_description')) for a in assets),
                      'families': len({a['family'] for a in assets if a.get('family')})}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('game', choices=sorted(LAYOUT))
    build(parser.parse_args().game)
