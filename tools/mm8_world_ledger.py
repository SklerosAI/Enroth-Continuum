#!/usr/bin/env python3
"""Writes a private ledger of every MM8 map, its connections and the resources it references.

The script reads an MM8 install in place and never copies game files. The ledger it writes names textures, sprites
and decorations of the shipped data, so it belongs in a private folder, never in Git. `MM8WorldSweep.*` game tests
check the same facts against the running engine.

Usage: ENROTH_MM8_LEDGER_DIR=/absolute/private/dir mm8_world_ledger.py <MM8 install folder>
"""

import argparse
import json
import os
import struct
import sys
import zlib
from collections import defaultdict, deque
from pathlib import Path


class Lod:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        version = self.data[4:84].split(b'\0')[0]
        _, offset, _, _, count, _ = struct.unpack_from('<16sIIIHH', self.data, 256)
        wide = b'VIII' in version  # MM8 text and sound archives use 64-byte names.
        self.entries = {}
        pos = offset
        for _ in range(count):
            if wide:
                name, start, size, _ = struct.unpack_from('<64sIII', self.data, pos)
                pos += 76
            else:
                name, start, size, _, _ = struct.unpack_from('<16sIIII', self.data, pos)
                pos += 32
            self.entries[cstr(name)] = (offset + start, size)

    def __contains__(self, name):
        return name.lower() in self.entries

    def names(self, extension):
        return sorted(n for n in self.entries if n.endswith(extension))

    def get(self, name):
        start, size = self.entries[name.lower()]
        raw = self.data[start:start + size]
        for k in range(160):  # Entries carry a header of varying size in front of the zlib stream.
            if raw[k:k + 1] == b'x' and raw[k + 1:k + 2] in (b'\x9c', b'\x01', b'\xda', b'^'):
                try:
                    return zlib.decompress(raw[k:])
                except zlib.error:
                    pass
        return raw


def cstr(b):
    return b.split(b'\0')[0].decode('latin1').lower()


def find_file(folder, name):
    for root, _, files in os.walk(folder):
        for f in files:
            if f.lower() == name.lower():
                return os.path.join(root, f)
    raise FileNotFoundError(name)


class Exe:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        pe = struct.unpack_from('<I', self.data, 0x3c)[0]
        sections = struct.unpack_from('<H', self.data, pe + 6)[0]
        optional = struct.unpack_from('<H', self.data, pe + 20)[0]
        base = struct.unpack_from('<I', self.data, pe + 24 + 28)[0]
        self.sections = []
        pos = pe + 24 + optional
        for _ in range(sections):
            _, vsize, vaddr, _, raw = struct.unpack_from('<8sIIII', self.data, pos)
            self.sections.append((vaddr + base, vsize, raw))
            pos += 40

    def offset(self, address):
        for vaddr, vsize, raw in self.sections:
            if vaddr <= address < vaddr + vsize:
                return address - vaddr + raw
        raise ValueError(hex(address))

    def u8(self, address):
        return self.data[self.offset(address)]

    def i16(self, address):
        return struct.unpack_from('<h', self.data, self.offset(address))[0]


# MM8-Rel.exe travel tables, the same addresses `src/Engine/MM8/MM8TravelRules.cpp` decodes.
ROUTES, HOUSE_ROUTES, TOWN_PORTAL, BORDERS = 0x502D98, 0x5030B8, 0x4FEA98, 0x4FE960
FIRST_TRANSPORT_HOUSE = 54


def travel_tables(exe):
    routes = [exe.u8(ROUTES + 32 * i) for i in range(25)]
    houses = {FIRST_TRANSPORT_HOUSE + h: [exe.u8(HOUSE_ROUTES + 4 * h + c) for c in range(4)] for h in range(20)}
    borders = [[exe.u8(BORDERS + 4 * m + d) for d in range(4)] for m in range(13)]
    towns = [exe.i16(TOWN_PORTAL + 20 * t + 16) for t in range(6)]
    return routes, houses, borders, towns


def evt_records(blob):
    pos = 0
    while pos < len(blob) and blob[pos]:
        size = blob[pos]
        record = blob[pos + 1:pos + 1 + size]
        event, step, opcode = struct.unpack_from('<HBB', record, 0)
        yield event, step, opcode, record[4:]
        pos += size + 1


def blv(b):
    face_data, sector_data, light_data, _ = struct.unpack_from('<4i', b, 104)
    pos = 136
    vertices = struct.unpack_from('<I', b, pos)[0]
    pos += 4 + 6 * vertices
    count = struct.unpack_from('<I', b, pos)[0]
    faces = [b[pos + 4 + 0x60 * i:pos + 4 + 0x60 * (i + 1)] for i in range(count)]
    pos += 4 + 0x60 * count + face_data
    textures = [cstr(b[pos + 10 * i:pos + 10 * (i + 1)]) for i in range(count)]
    pos += 10 * count
    extras = struct.unpack_from('<I', b, pos)[0]
    pos += 4 + 46 * extras
    sectors = struct.unpack_from('<I', b, pos)[0]
    pos += 4 + 0x78 * sectors + sector_data + light_data
    doors = struct.unpack_from('<I', b, pos)[0]
    decorations = map_decorations(b, pos + 4)
    attributes = [struct.unpack_from('<I', f, 44)[0] for f in faces]
    return {'faces': list(zip(textures, attributes)), 'sectors': sectors, 'doors': doors, 'decorations': decorations}


def map_decorations(blob, offset):
    count, = struct.unpack_from('<I', blob, offset)
    result = []
    for i in range(count):
        record = offset + 4 + 32 * i
        name_start = record + 32 * count
        flags, = struct.unpack_from('<H', blob, record + 2)
        result.append((cstr(blob[name_start:name_start + 32]), flags))
    return result


def odm(b):
    result = {'bank': b[95], 'sky': cstr(b[96:128]), 'tileTypes': [struct.unpack_from('<HH', b, 160 + 4 * i)[1] for i in range(4)]}
    pos = 180
    result['tileMap'] = b[pos + 16384:pos + 2 * 16384]
    pos += 3 * 16384
    normals = struct.unpack_from('<I', b, pos)[0]
    pos += 4 + 131072 + 65536 + 12 * normals
    models = struct.unpack_from('<I', b, pos)[0]
    pos += 4
    headers = [b[pos + 188 * i:pos + 188 * (i + 1)] for i in range(models)]
    pos += 188 * models
    faces = []
    for header in headers:
        vertices, = struct.unpack_from('<I', header, 68)
        count, = struct.unpack_from('<I', header, 76)
        nodes, = struct.unpack_from('<I', header, 92)
        pos += 12 * vertices
        attributes = [struct.unpack_from('<I', b, pos + 308 * i + 28)[0] for i in range(count)]
        pos += 308 * count + 2 * count + 8 * nodes
        faces += zip([cstr(b[pos + 10 * i:pos + 10 * (i + 1)]) for i in range(count)], attributes)
        pos += 10 * count
    result['decorations'] = map_decorations(b, pos)
    result['faces'] = faces
    result['models'] = models
    return result


def tile_table(blob):
    count = struct.unpack_from('<I', blob, 0)[0]
    return [cstr(blob[4 + 26 * i:4 + 26 * i + 16]) for i in range(count)]


def global_tile(bases, local):
    if local < 90:
        return local
    if local >= 198:
        return bases[3] + local - 198
    return bases[(local - 90) // 36] + (local - 90) % 36


def sprite_frames(blob):
    count = struct.unpack_from('<I', blob, 0)[0]
    frames = []
    for i in range(count):
        r = blob[8 + 60 * i:8 + 60 * (i + 1)]
        frames.append((cstr(r[12:24]), struct.unpack_from('<i', r, 44)[0], struct.unpack_from('<h', r, 50)[0]))
    return frames


def frame_images(texture, flags, has):
    # Mirrors `SpriteFrameTable::InitializeSprite` for MM8.
    if flags & 0x10:
        return [texture]
    if flags & 0x10000:
        return [texture + s for s in '420']
    if flags & 0x40:
        return [texture + '0', texture[:-3] + 'sta4', texture[:-3] + 'sta3', texture + '2', texture + '1']
    if texture == 'null':
        return []
    names = []
    for octant in range(8):
        if flags & (0x100 << octant):
            if octant:
                names.append(texture + str(8 - octant))
        elif len(texture) < 7 or not has(texture):
            names.append(texture + str(octant))
        else:
            names.append(texture)
    return names


def output_path(folder):
    directory = Path(os.environ.get('ENROTH_MM8_LEDGER_DIR', '')).expanduser()
    if not directory.is_absolute() or not directory.is_dir():
        raise ValueError('ENROTH_MM8_LEDGER_DIR must name an existing absolute private directory')
    directory = directory.resolve()
    if directory.is_relative_to(folder) or any((parent / '.git').exists() for parent in (directory, *directory.parents)):
        raise ValueError('Keep the world ledger outside the installation and Git checkouts')
    return directory / 'mm8-world-ledger.json'


def build_ledger(folder):
    games, text = Lod(find_file(folder, 'games.lod')), Lod(find_file(folder, 'EnglishT.lod'))
    bitmaps, sprites, icons = Lod(find_file(folder, 'bitmaps.lod')), Lod(find_file(folder, 'sprites.lod')), Lod(find_file(folder, 'icons.lod'))
    routes, houses, borders, towns = travel_tables(Exe(find_file(folder, 'MM8-Rel.exe')))

    rows = {}
    for line in text.get('mapstats.txt').decode('latin1').split('\r\n'):
        cells = line.split('\t')
        if cells and cells[0].strip().isdigit() and len(cells) > 6 and cells[2]:
            rows[int(cells[0])] = {'file': cells[2].lower(), 'refillDays': int(cells[6])}
    by_file = {r['file']: n for n, r in rows.items()}
    archived_bases = set(games.names('.blv')) | set(games.names('.odm'))
    archived_deltas = set(games.names('.dlv')) | set(games.names('.ddm'))
    expected_deltas = {f'{name[:-4]}.{"dlv" if name.endswith(".blv") else "ddm"}' for name in by_file}
    unclassified = []
    exceptions = []

    def record(rows, source, kind, detail):
        rows.append({'source': source, 'kind': kind, 'detail': detail})

    for name in sorted(archived_bases ^ by_file.keys()):
        record(unclassified, name, 'base/mapstats mismatch', 'archive only' if name in archived_bases else 'mapstats only')
    for name in sorted(archived_deltas ^ expected_deltas):
        record(unclassified, name, 'base/delta mismatch', 'unexpected delta' if name in archived_deltas else 'missing delta')

    declist = text.get('ddeclist.bin')
    decorations = {}
    for i in range(struct.unpack_from('<I', declist, 0)[0]):
        record = declist[4 + 84 * i:4 + 84 * (i + 1)]
        decorations.setdefault(cstr(record[:32]), struct.unpack_from('<H', record, 72)[0])
    frames = sprite_frames(text.get('dsft.bin'))
    banks = [tile_table(text.get(n)) for n in ('dtile.bin', 'dtile2.bin', 'dtile3.bin')]

    def missing_sprites(frame):
        result = []
        while True:
            texture, flags, palette = frames[frame]
            result += [n for n in frame_images(texture, flags, lambda n: n in sprites) if n not in sprites]
            if palette and 'pal%03d' % palette not in bitmaps:
                result.append('pal%03d' % palette)
            if not flags & 1:
                return result
            frame += 1

    edges = []
    dangling = []
    script_resources = defaultdict(list)
    for script in text.names('.evt'):
        for event, step, opcode, payload in evt_records(text.get(script)):
            if opcode == 10:
                record(unclassified, script, 'script weather', (event, step))
            elif opcode == 11:
                texture = cstr(payload[4:])
                script_resources[script].append((event, step, 'texture', texture))
                if texture not in bitmaps:
                    record(unclassified, script, 'script texture', (event, step, texture))
            elif opcode == 13:
                cog, visible = struct.unpack_from('<IB', payload)
                name = cstr(payload[5:])
                if name in ('', '0'):
                    continue
                script_resources[script].append((event, step, 'decoration', name))
                if name in decorations:
                    for missing in missing_sprites(decorations[name]):
                        record(unclassified, script, 'script decoration resource', (event, step, name, missing))
                elif script == 'out07.evt' and not visible and 20 <= cog <= 24:
                    record(exceptions, script, 'hidden petrified villager', (event, step, name))
                else:
                    record(unclassified, script, 'script decoration', (event, step, name))

    for number, row in sorted(rows.items()):
        stem = row['file'][:-4]
        for event, step, opcode, payload in evt_records(text.get(stem + '.evt')):
            if opcode == 6:
                target = cstr(payload[27:])
                if target and not target.startswith('0'):
                    if target in by_file:
                        edges.append((number, by_file[target], 'door'))
                    else:
                        dangling.append('%s event %d' % (row['file'], event))
            elif opcode == 2 and struct.unpack_from('<I', payload, 0)[0] in houses:  # SpeakInHouse.
                for route in houses[struct.unpack_from('<I', payload, 0)[0]]:
                    if route != 255:
                        edges.append((number, routes[route], 'transport'))
        if row['file'].startswith('out') and len(row['file']) == 9 and int(row['file'][3:5]) <= 13:
            for target in borders[int(row['file'][3:5]) - 1]:
                if target:
                    edges.append((number, by_file['out%02d.odm' % target], 'border'))
        edges += [(number, town, 'town portal') for town in towns]

    start = by_file['out01.odm']
    reached = {start: 'start'}
    queue = deque([start])
    while queue:
        source = queue.popleft()
        for a, b, kind in edges:
            if a == source and b not in reached:
                reached[b] = '%s from %s' % (kind, rows[a]['file'])
                queue.append(b)

    maps = []
    for number, row in sorted(rows.items()):
        file = row['file']
        entry = {'row': number, 'file': file, 'refillDays': row['refillDays'], 'reachedBy': reached.get(number),
                 'connections': sorted({'%s %s' % (k, rows[b]['file']) for a, b, k in edges if a == number and k != 'town portal'})}
        maps.append(entry)
        if number not in reached:
            record(exceptions if file == 'out15.odm' else unclassified, file, 'unreachable', 'no incoming route from the start')
        if file not in archived_bases:
            continue
        if file.endswith('.blv'):
            level = blv(games.get(file))
            entry['sectors'] = level['sectors']
            entry['doorCount'] = level['doors']
        else:
            level = odm(games.get(file))
            bases = level['tileTypes']
            used = {level['tileMap'][y * 128 + x] for y in range(127) for x in range(127)}
            tiles = {banks[level['bank']][global_tile(bases, local)] for local in used}
            entry['tileTable'] = ('dtile.bin', 'dtile2.bin', 'dtile3.bin')[level['bank']]
            entry['models'] = level['models']
            entry['tileTextures'] = len(tiles)
            entry['missingTileTextures'] = sorted(t for t in tiles if t not in bitmaps)
            entry['baseSky'] = level['sky']
            if level['sky']:
                record(unclassified, file, 'unexpected authored sky', level['sky'])
            for texture in entry['missingTileTextures']:
                record(unclassified, file, 'tile texture', texture)
        visible = [(t, a) for t, a in level['faces'] if not a & 0x2001]
        textures = {t for t, _ in visible if t}
        entry['faces'] = len(level['faces'])
        entry['faceTextures'] = len(textures)
        entry['missingFaceTextures'] = sorted(t for t in textures if t not in bitmaps)
        entry['untexturedVisibleFaces'] = sum(1 for t, _ in visible if not t)
        for texture in entry['missingFaceTextures']:
            record(unclassified, file, 'face texture', texture)
        if entry['untexturedVisibleFaces']:
            known_guild_faces = file == 'd19.blv' and entry['untexturedVisibleFaces'] == 14
            record(exceptions if known_guild_faces else unclassified, file, 'bare visible faces', entry['untexturedVisibleFaces'])
        entry['decorations'] = len(level['decorations'])
        for name, flags in sorted(set(level['decorations'])):
            if name and name not in decorations:
                known_torch = file == 'd42.blv' and name == 'torch01' and flags & 0x20
                record(exceptions if known_torch else unclassified, file, 'missing decoration', (name, flags))
            elif name in decorations:
                for missing in missing_sprites(decorations[name]):
                    record(unclassified, file, 'placed decoration resource', (name, missing))

    for move in dangling:
        record(unclassified, 'travel', 'unknown destination', move)
    for image in ['plansky3', *(f'{liquid}{i:03}' for liquid in ('hdwtr', 'hdlav', 'hwoil') for i in range(7))]:
        if image not in bitmaps:
            record(unclassified, 'bitmaps.lod', 'sky or liquid frame', image)
    for i in range(1, 9):
        if (icon := f'chest{i:02}') not in icons:
            record(unclassified, 'icons.lod', 'chest icon', icon)

    return {
        'scanned': 'MM8 games.lod, EnglishT.lod, bitmaps.lod, sprites.lod, icons.lod and MM8-Rel.exe',
        'mapRows': len(maps),
        'gamesLodMaps': len(games.names('.blv')) + len(games.names('.odm')),
        'danglingMoves': dangling,
        'unreached': [m['file'] for m in maps if not m['reachedBy']],
        'chestIcons': sorted(n for n in icons.entries if n.startswith('chest')),
        'liquidFrames': sorted(n for n in bitmaps.entries if n[:5] in ('hdwtr', 'hdlav', 'hwoil')),
        'skies': sorted(n for n in bitmaps.entries if 'sky' in n),
        'scriptResources': dict(sorted(script_resources.items())),
        'classifiedExceptions': exceptions,
        'unclassified': unclassified,
        'maps': maps,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path)
    args = parser.parse_args()
    try:
        folder = args.install.resolve(strict=True)
        output = output_path(folder)
        if output.exists():
            raise ValueError('The ledger already exists. Use a new private directory')
    except (OSError, ValueError) as error:
        parser.error(str(error))
    ledger = build_ledger(folder)
    with os.fdopen(os.open(output, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), 'w', encoding='utf-8') as f:
        json.dump(ledger, f, indent=1)
        f.write('\n')
    if ledger['unclassified']:
        print('The world ledger has unclassified rows. Review it in the private output directory.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
