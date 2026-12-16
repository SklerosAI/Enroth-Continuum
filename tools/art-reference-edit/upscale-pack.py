#!/usr/bin/env python3
"""Builds the private Upscale artwork pack for MM6, MM7 or MM8 from the installed archives.

Every reference-edit sprite, and for MM6 and MM7 every world texture, is a 4x Lanczos upscale of its original, taken straight from the native
palette indices. Each opaque pixel maps back to a colour index the original image already used, so monster ranks
that share one sprite with different palettes keep their colours. Native UI stays byte-identical. The pack is a data
root for Atlas: generated-art.json, replacement archives, and links to every other installed file.
"""
import argparse, hashlib, importlib.util, json, multiprocessing, os, shutil, struct, zlib
from pathlib import Path

from pack_files import write_pack_text

import numpy as np
from PIL import Image

D = Path('/Volumes/EnrothDev/Enroth-Continuum')
CODEC = D / 'artifacts/mm6/full-graphics-8up-2026-12-09/project/scripts/mm6-pack-codec.py'
MASKS = Path('/Users/tburton2/Desktop/Repos/Enroth-Continuum/resources/data/resource_mask_table.json')
GAMES = Path.home() / 'Library/Application Support/Enroth Continuum/Game Data'
SCALE = 4
LAYOUT = {  # Installed root, data folder, archives, the frame-table archive and record size, and the replaced archives.
    'mm6': {'root': GAMES / 'MM6/app', 'data': 'data', 'bitmaps': 'BITMAPS.LOD', 'sprites': 'SPRITES.LOD',
            'tables': 'icons.lod', 'record': 56, 'replaced': ('bitmaps', 'sprites', 'tables'),
            'manifest': ['data/bitmaps.lod', 'data/sprites.lod', 'data/icons.lod']},
    'mm7': {'root': GAMES / 'MM7', 'data': 'DATA', 'bitmaps': 'BITMAPS.LOD', 'sprites': 'SPRITES.LOD',
            'tables': 'Events.lod', 'record': 60, 'replaced': ('bitmaps', 'sprites', 'tables'),
            'manifest': ['data/bitmaps.lod', 'data/sprites.lod', 'data/events.lod']},
    'mm8': {'root': GAMES / 'MM8', 'data': 'Data', 'bitmaps': 'bitmaps.lod', 'sprites': 'sprites.lod',
            'tables': 'EnglishT.lod', 'record': 60, 'replaced': ('sprites', 'tables'),
            'manifest': ['data/sprites.lod', 'data/englisht.lod']},
}
IMAGE1, FIDGET, IMAGES3 = 0x10, 0x40, 0x10000

spec = importlib.util.spec_from_file_location('codec', CODEC)
codec = importlib.util.module_from_spec(spec)
spec.loader.exec_module(codec)


def sha(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def lanczos(channel, size):
    return np.array(Image.fromarray(channel.astype(np.float32), 'F').resize(size, Image.Resampling.LANCZOS))


def upscale_colors(index, palette, visible):
    """Premultiplied 4x Lanczos of an indexed image, so hidden pixels never bleed into the edge colours."""
    h, w = index.shape
    size = (w * SCALE, h * SCALE)
    alpha = visible.astype(np.float32)
    rgb = palette[index].astype(np.float32) * alpha[..., None]
    a = lanczos(alpha, size)
    color = np.stack([lanczos(rgb[..., k], size) for k in range(3)], axis=-1) / np.maximum(a, 1e-3)[..., None]
    return np.clip(color, 0, 255).astype(np.uint8), a


def nearest(color, palette, allowed):
    """Maps each pixel to the closest colour among the allowed palette indices."""
    allowed = np.asarray(sorted(allowed), np.uint8)
    padded = np.concatenate([palette[allowed], np.repeat(palette[allowed[:1]], 256 - len(allowed), axis=0)])
    target = Image.new('P', (1, 1))
    target.putpalette(padded.astype(np.uint8).ravel().tolist())
    q = np.array(Image.fromarray(color).quantize(palette=target, dither=Image.Dither.NONE))
    return allowed[np.minimum(q, len(allowed) - 1)]


def encode_sprite(source_raw, q):
    rows, stream = bytearray(), bytearray()
    for row in q:
        positions = np.flatnonzero(row)
        if len(positions):
            lo, hi = int(positions[0]), int(positions[-1]) + 1
            rows.extend(struct.pack('<hhI', lo, hi, len(stream)))
            stream.extend(row[lo:hi].tobytes())
        else:
            rows.extend(struct.pack('<hhI', 0, 0, 0))
    height, width = q.shape
    nonempty = np.flatnonzero((q > 0).any(axis=1))
    bottom = height - int(nonempty[-1]) - 1 if len(nonempty) else height
    _, meta = codec.decode_sprite(source_raw)
    packed = zlib.compress(stream, 9) if stream else b''
    header = bytes(source_raw[:12]) + struct.pack('<IHHHHHHI', len(packed), width, height, meta['palette'],
                                                  meta['unknown'], bottom, meta['flags'], len(stream))
    raw = header + rows + packed
    decoded, _ = codec.decode_sprite(raw)
    assert np.array_equal(decoded, q)
    return raw


def encode_bitmap(source_raw, q, flags):
    data = q.tobytes()
    packed = zlib.compress(data, 9)
    header = bytearray(source_raw[:48])
    h, w = q.shape

    def log2(value):
        return value.bit_length() - 1 if value & (value - 1) == 0 else 0
    struct.pack_into('<IIHHhhhh', header, 16, len(data), len(packed), w, h, log2(w), log2(h), w - 1, h - 1)
    struct.pack_into('<II', header, 40, len(data), flags & ~2)  # Mip levels are rebuilt by the renderer.
    size = struct.unpack_from('<I', source_raw, 20)[0]
    raw = bytes(header) + packed + bytes(source_raw[48 + size:48 + size + 768])
    decoded, _, _ = codec.decode_bitmap(raw)
    assert np.array_equal(decoded, q)
    return raw


STATE = {}


def setup(game, masks):
    layout = LAYOUT[game]
    data = layout['root'] / layout['data']
    STATE['bitmaps'] = codec.LodReader(data / layout['bitmaps'])
    STATE['sprites'] = codec.LodReader(data / layout['sprites'])
    STATE['masks'] = masks


def palette(number):
    name = f'pal{number:03d}'
    if name not in STATE['bitmaps'].entries:
        return None
    return codec.decode_bitmap(STATE['bitmaps'].raw(name))[1]


def make_sprite(job):
    name, out = job
    raw = STATE['sprites'].raw(name)
    index, meta = codec.decode_sprite(raw)
    pal = palette(meta['palette'])
    used = set(np.unique(index[index > 0]).tolist())
    if pal is None or not used:
        return name, None
    color, a = upscale_colors(index, pal, index > 0)
    opaque = a >= 0.5
    q = np.where(opaque, nearest(color, pal, used), 0).astype(np.uint8)
    Path(out).write_bytes(encode_sprite(raw, q))
    return name, out


def make_texture(job):
    name, out = job
    raw = STATE['bitmaps'].raw(name)
    index, pal, flags = codec.decode_bitmap(raw)
    reserved = codec.bitmap_transparent_indices(pal, flags, STATE['masks'].get(name, 'default'))
    hidden = np.isin(index, list(reserved)) if reserved else np.zeros(index.shape, bool)
    used = set(np.unique(index[~hidden]).tolist()) - reserved
    if not used:
        return name, None
    h, w = index.shape
    color, _ = upscale_colors(index, pal, ~hidden)
    mask = np.array(Image.fromarray(hidden.astype(np.uint8)).resize((w * SCALE, h * SCALE), Image.Resampling.NEAREST), bool)
    q = nearest(color, pal, used)
    if reserved:
        q[mask] = min(reserved)
    Path(out).write_bytes(encode_bitmap(raw, q, flags))
    return name, out


class Mm8Lod:
    """An MMVIII archive, whose directory entries are a 64-byte name, offset, size and a zero word."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        assert self.data[:4] == b'LOD\0' and self.data[4:10] == b'MMVIII'
        self.base, = struct.unpack_from('<I', self.data, 272)
        count, = struct.unpack_from('<H', self.data, 284)
        self.entries = {}
        for i in range(count):
            name, offset, size, zero = struct.unpack_from('<64sIII', self.data, self.base + 76 * i)
            assert zero == 0 and self.base + offset + size <= len(self.data)
            self.entries[name.split(b'\0')[0].decode('latin-1').lower()] = (i, offset, size)

    def raw(self, name):
        _, offset, size = self.entries[name]
        return self.data[self.base + offset:self.base + offset + size]

    def entry(self, name):
        """A payload in the MM6/MM7 form, its 64-byte name field cut to the 16 bytes of the shared image header."""
        raw = self.raw(name)
        assert not any(raw[16:64])
        return raw[:16] + raw[64:]

    def native(self, name, entry):
        """The inverse of entry(): the MM6/MM7 form payload with this archive's 64-byte name field restored."""
        return self.raw(name)[:64] + entry[16:]

    def write(self, out, replacements):
        """Writes a copy with the named payloads replaced, every other byte of every other payload unchanged."""
        count = len(self.entries)
        directory, payloads, offset = bytearray(self.data[self.base:self.base + 76 * count]), [], 76 * count
        for name, (i, _, _) in sorted(self.entries.items(), key=lambda e: e[1][1]):  # Payloads keep their on-disk order.
            payload = replacements.get(name, self.raw(name))
            struct.pack_into('<II', directory, 76 * i + 64, offset, len(payload))
            payloads.append(payload)
            offset += len(payload)
        prefix = bytearray(self.data[:self.base])
        struct.pack_into('<I', prefix, 276, offset)
        Path(out).write_bytes(bytes(prefix) + directory + b''.join(payloads))
        check = Mm8Lod(out)
        assert list(check.entries) == list(self.entries)
        assert all(check.raw(n) == replacements.get(n, self.raw(n)) for n in self.entries)


def table_archive(path):
    return Mm8Lod(path) if Path(path).read_bytes()[4:10] == b'MMVIII' else codec.LodReader(path)


def unwrap(raw):
    if raw[4:8] == b'mvii':
        packed, unpacked = struct.unpack_from('<II', raw, 8)
        return zlib.decompress(raw[16:16 + packed])
    size, = struct.unpack_from('<I', raw, 20)
    unpacked, = struct.unpack_from('<I', raw, 40)
    body = raw[48:48 + size]
    return zlib.decompress(body) if unpacked else bytes(body)


def view_names(texture, flags):
    """Stored sprite names a frame can draw, under both the MM6 and MM7 view rules."""
    if flags & IMAGE1:
        return {texture}
    if flags & IMAGES3:
        return {texture + v for v in '024'}
    if flags & FIDGET:
        return {texture + v for v in '012'} | {texture[:-3] + 'sta3', texture[:-3] + 'sta4'}
    return {texture + str(i) for i in range(8)} | {texture}


def scaled_frames(table, record, replaced, existing, protected):
    count, = struct.unpack_from('<I', table)
    out = bytearray(table)
    scaled = 0
    for i in range(count):
        at = 8 + record * i
        _, texture, _, value, flags = struct.unpack_from('<12s12s16sii', table, at)
        texture = texture.split(b'\0')[0].decode('latin-1').strip().lower()
        names = view_names(texture, flags) & existing
        if i in protected or not names or not names <= replaced:
            continue
        struct.pack_into('<i', out, at + 40, (value + SCALE // 2) // SCALE)
        scaled += 1
    return bytes(out), scaled


def build(args):
    game, layout = args.game, LAYOUT[args.game]
    source = layout['root']
    out = Path(args.out)
    assert not out.exists(), f'{out} exists'
    work = out.parent / (out.name + '.work')
    shutil.rmtree(work, ignore_errors=True)
    batch = D / f'artifacts/{game}/reference-edit-batch/review-project/reports'
    inventory = json.loads((batch / 'inventory.json').read_text())['assets']
    protection = json.loads((batch / 'native-ui-protection.json').read_text())
    keep_sprites = set(protection.get('protected_stored_sprites', []))
    keep_bitmaps = {a['name'] for a in protection.get('additional_bitmap_assets', [])}
    masks = json.loads(MASKS.read_text()).get('bitmaps', {}) if MASKS.exists() else {}
    masks = {k.lower(): v for k, v in masks.items()} if isinstance(masks, dict) else {}
    sprites = sorted({a['name'].lower() for a in inventory if a['kind'] == 'sprite'} - keep_sprites)
    textures = sorted({a['name'].lower() for a in inventory if a['kind'] == 'texture'} - keep_bitmaps)
    if 'bitmaps' not in layout['replaced']:
        textures = []
    for kind in ('sprites', 'bitmaps'):
        (work / kind).mkdir(parents=True)
    with multiprocessing.Pool(args.jobs, setup, (game, masks)) as pool:
        done_sprites = dict(r for r in pool.imap_unordered(make_sprite, [(n, str(work / 'sprites' / n)) for n in sprites], 16) if r[1])
        done_textures = dict(r for r in pool.imap_unordered(make_texture, [(n, str(work / 'bitmaps' / n)) for n in textures], 8) if r[1])
    print(json.dumps({'sprites': len(done_sprites), 'skipped_sprites': len(sprites) - len(done_sprites),
                      'textures': len(done_textures), 'skipped_textures': len(textures) - len(done_textures)}), flush=True)

    data_in = source / layout['data']
    tables = table_archive(data_in / layout['tables'])
    original = tables.entry('dsft.bin') if isinstance(tables, Mm8Lod) else tables.raw('dsft.bin')
    existing = set(codec.LodReader(data_in / layout['sprites']).entries)
    table, count = scaled_frames(unwrap(original), layout['record'], set(done_sprites), existing,
                                 set(protection.get('protected_frame_indices', [])))
    frames, = struct.unpack_from('<I', table)
    wrapped = work / 'dsft.bin'
    wrapped.write_bytes(wrap_table(bytes(original), table))
    assert unwrap(wrapped.read_bytes()) == table

    data_out = out / layout['data']
    data_out.mkdir(parents=True)
    archives = []
    replacements = {'bitmaps': done_textures, 'sprites': done_sprites, 'tables': {'dsft.bin': str(wrapped)}}
    for key in layout['replaced']:
        name = layout[key]
        if isinstance(tables, Mm8Lod) and key == 'tables':
            tables.write(data_out / name, {'dsft.bin': tables.native('dsft.bin', wrapped.read_bytes())})
        else:
            codec.stream_lod(data_in / name, data_out / name, replacements[key])
        archives.append({'path': f'data/{name.lower()}',
                         'byteCount': (data_out / name).stat().st_size, 'sha256': sha(data_out / name),
                         'sourceSHA256': sha(data_in / name)})
    replaced = {layout[k].lower() for k in layout['replaced']}
    for item in data_in.iterdir():
        if item.name.lower() not in replaced:
            (data_out / item.name).symlink_to(item, target_is_directory=item.is_dir())
    for item in source.iterdir():
        if item.name.lower() not in {'data', 'saves', 'profiles'}:
            (out / item.name).symlink_to(item, target_is_directory=item.is_dir())
    assert [a['path'] for a in archives] == layout['manifest']
    manifest = {'formatVersion': 1, 'game': game, 'status': 'complete',
                'worldTextureScale': SCALE if done_textures else 1, 'spriteScale': SCALE,
                'generatedAssetCount': len(done_sprites) + len(done_textures), 'nativeUIUnchanged': True,
                'archives': archives}
    write_pack_text(out, 'generated-art.json', json.dumps(manifest, indent=2) + '\n')
    what = 'every sprite and world texture' if done_textures else 'every sprite'
    write_pack_text(out, 'README.txt', f'Upscale artwork pack: {what} is a 4x Lanczos upscale of the original, mapped back '
                                    'to the original palette indices. Native UI is unchanged.\n')
    shutil.rmtree(work)
    print(json.dumps({'pack': str(out), 'frames': frames, 'scaled_frames': count, 'archives': archives}), flush=True)


def wrap_table(original, payload):
    if original[4:8] == b'mvii':
        header = bytearray(original[:16])
        packed = zlib.compress(payload, 9)
        struct.pack_into('<II', header, 8, len(packed), len(payload))
        return bytes(header) + packed
    old, = struct.unpack_from('<I', original, 20)
    header = bytearray(original[:48])
    packed = zlib.compress(payload, 9)
    struct.pack_into('<I', header, 20, len(packed))
    struct.pack_into('<I', header, 40, len(payload))
    return bytes(header) + packed + original[48 + old:]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', choices=sorted(LAYOUT), required=True)
    parser.add_argument('--out', required=True)
    parser.add_argument('--jobs', type=int, default=max(1, os.cpu_count() - 2))
    build(parser.parse_args())
