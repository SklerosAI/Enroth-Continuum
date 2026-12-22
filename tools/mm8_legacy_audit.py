#!/usr/bin/env python3
"""Audits MM7 assumptions that MM8 reaches, against an MM8 installation read in place.

The ledger has five sections:
    requests    every literal icon, bitmap, sprite, font and table name the source requests, and whether MM8 has it
    strings     every MM7 global.txt id whose MM8 line differs, and the source lines that use the id
    fonts       every font the engine loads, the same in icons.lod and EnglishT.lod or not, and the bytes MM8's text
                tables use that a font has no glyph for
    maps        every source line that names a MapId, and whether its function checks the game title
    summary     counts only

Each source site carries a title guess from its function: `mm8` when the function names GameTitle::MM8, `other` when
it names only MM6 or MM7, and `none` when it names no title. The guess sorts the review, it doesn't replace it.

The ledger names game files and quotes game strings, so it is private. The tool refuses to write it into a tracked part
of a repository. Only the summary goes to stdout.

Example:
    tools/mm8_legacy_audit.py --mm8 "$MM8_DATA_PATH" --mm7 "$MM7_DATA_PATH" --out local-game-data/mm8/audit
"""

from __future__ import annotations

import argparse
import collections
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]

REQUEST = re.compile(r'(getIcon|getLocalizedIcon|getBitmap|getSprite|getMM8PaperdollIcon|LoadFont|eventsData|'
                     r'->icon|->localizedIcon|->bitmap|->sprite|LoadTexture)\(\s*(?:fmt::format\(\s*)?"([^"]*)"')
ARCHIVES = {
    'getIcon': ['icons'], '->icon': ['icons'], 'getMM8PaperdollIcon': ['icons'], 'LoadFont': ['icons'],
    'getLocalizedIcon': ['englishd'], '->localizedIcon': ['englishd'],
    'getBitmap': ['bitmaps'], '->bitmap': ['bitmaps'], 'LoadTexture': ['bitmaps', 'icons'],
    'getSprite': ['sprites'], '->sprite': ['sprites'], 'eventsData': ['englisht'],
}
LSTR = re.compile(r'\b(LSTR_[A-Z0-9_]+)\s*=\s*(\d+)\s*,')
LSTR_USE = re.compile(r'\bLSTR_[A-Z0-9_]+\b|static_cast<LstrId>\(\s*(\d+)\s*\)')
MAP_USE = re.compile(r'\bMAP_[A-Z0-9_]+\b')
MAP_NEUTRAL = {'MAP_INVALID', 'MAP_FIRST', 'MAP_LAST'}
FUNCTION_START = re.compile(r'^[A-Za-z].*\)\s*(const\s*)?(override\s*)?(noexcept\s*)?\{\s*$|^[A-Za-z][^;]*\($')


def read_lod(path: Path) -> dict[str, bytes]:
    data = path.read_bytes()
    if data[:4] != b'LOD\0':
        raise SystemExit(f'{path}: not a LOD archive')
    language = data[4:10] == b'MMVIII'
    _, directory, _, _, count = struct.unpack_from('<16sIIII', data, 0x100)
    record = 76 if language else 32
    result = {}
    for i in range(count):
        if language:
            name, offset, size = struct.unpack_from('<64sII', data, directory + i * record)
        else:
            name, offset, size = struct.unpack_from('<16sII', data, directory + i * record)
        result[name.split(b'\0')[0].decode('latin-1').lower()] = data[directory + offset:directory + offset + size]
    return result


def unpack(entry: bytes, name_size: int) -> bytes:
    header = name_size + 32
    (stored,) = struct.unpack_from('<I', entry, name_size + 4)
    (unpacked,) = struct.unpack_from('<I', entry, name_size + 24)
    body = entry[header:header + stored]
    return zlib.decompress(body) if unpacked else body


def find_file(root: Path, name: str) -> Path:
    for path in root.rglob('*'):
        if path.name.lower() == name.lower():
            return path
    raise SystemExit(f'{root}: no {name}')


def global_strings(table: bytes) -> dict[int, str]:
    result = {}
    for line in table.decode('latin-1').split('\r\n')[2:]:
        cells = line.split('\t')
        if cells and cells[0].strip().isdigit():
            value = cells[1] if len(cells) > 1 else ''
            result[int(cells[0])] = value[1:-1] if len(value) >= 2 and value[0] == value[-1] == '"' else value
    return result


def source_files(src: Path) -> list[Path]:
    return sorted(p for p in src.rglob('*') if p.suffix in ('.cpp', '.h') and '/Tests/' not in str(p))


def title_guess(lines: list[str], index: int) -> str:
    start = index
    while start > 0 and not FUNCTION_START.match(lines[start]) and lines[start] != '}':
        start -= 1
    body = '\n'.join(lines[start:index + 1])
    if 'GameTitle::MM8' in body:
        return 'mm8'
    if 'GameTitle::MM7' in body or 'GameTitle::MM6' in body:
        return 'other'
    return 'none'


def audit_requests(src: Path, lods: dict[str, dict[str, bytes]]) -> list[dict]:
    rows = []
    for path in source_files(src):
        lines = path.read_text(errors='replace').split('\n')
        for number, line in enumerate(lines):
            for match in REQUEST.finditer(line):
                api, name = match.groups()
                pattern = '{' in name
                regex = re.compile(re.sub(r'\\\{[^}]*\\\}', '.+', re.escape(name.lower())) + '$') if pattern else None
                found = [a for a in ARCHIVES[api]
                         if (any(regex.match(n) for n in lods[a]) if pattern else name.lower() in lods[a])]
                rows.append({'site': f'{path.relative_to(src.parent)}:{number + 1}', 'api': api, 'name': name,
                             'pattern': pattern, 'found': found, 'title': title_guess(lines, number)})
    return rows


def audit_strings(src: Path, mm7: dict[int, str], mm8: dict[int, str]) -> list[dict]:
    names = {}
    for match in LSTR.finditer((src / 'Engine/LocalizationEnums.h').read_text()):
        names[int(match.group(2))] = match.group(1)
    differing = {i for i in mm7 if mm8.get(i) != mm7[i]}
    uses = collections.defaultdict(list)
    for path in source_files(src):
        if path.name == 'LocalizationEnums.h':
            continue
        lines = path.read_text(errors='replace').split('\n')
        for number, line in enumerate(lines):
            for match in LSTR_USE.finditer(line):
                lstr = match.group(0)
                id_ = int(match.group(1)) if match.group(1) else next((i for i, n in names.items() if n == lstr), None)
                if id_ in differing:
                    uses[id_].append({'site': f'{path.relative_to(src.parent)}:{number + 1}',
                                      'title': title_guess(lines, number)})
    return [{'id': i, 'name': names.get(i), 'mm7': mm7[i], 'mm8': mm8.get(i), 'uses': uses[i]} for i in sorted(differing)]


def font_glyphs(font: bytes) -> list[int]:
    return [struct.unpack_from('<iii', font, 32 + 12 * c)[1] for c in range(256)]


def audit_fonts(src: Path, icons: dict[str, bytes], text: dict[str, bytes]) -> list[dict]:
    loaded = sorted({m.group(1).lower() for p in source_files(src)
                     for m in re.finditer(r'LoadFont\(\s*"([^"]+)"', p.read_text(errors='replace'))})
    used = collections.Counter()
    for name, entry in text.items():
        if name.endswith(('.txt', '.str')):
            used.update(b for b in unpack(entry, 64) if b >= 0x80)
    rows = []
    for name in loaded:
        icon = unpack(icons[name], 16)
        language = unpack(text[name], 64) if name in text else None
        glyphs = font_glyphs(icon)
        rows.append({'font': name, 'same_in_englisht': icon == language,
                     'missing_glyphs': sorted(hex(b) for b in used if glyphs[b] == 0)})
    return rows


def audit_maps(src: Path) -> list[dict]:
    rows = []
    for path in source_files(src):
        if path.name in ('MapEnums.h', 'MapEnumFunctions.h', 'MapEnums.cpp'):
            continue
        lines = path.read_text(errors='replace').split('\n')
        for number, line in enumerate(lines):
            names = sorted(set(MAP_USE.findall(line)) - MAP_NEUTRAL)
            if names:
                rows.append({'site': f'{path.relative_to(src.parent)}:{number + 1}', 'maps': names,
                             'title': title_guess(lines, number)})
    return rows


def refuse_tracked_destination(out: Path) -> None:
    probe = out if out.exists() else out.parent
    while not probe.exists():
        probe = probe.parent
    result = subprocess.run(['git', 'rev-parse', '--show-toplevel'], cwd=probe, capture_output=True, text=True)
    if result.returncode != 0:
        return
    top = Path(result.stdout.strip()).resolve()
    relative = out.resolve().relative_to(top).as_posix() + '/'
    if not relative.startswith('local-game-data/'):
        raise SystemExit(f'{out}: refusing to write a private ledger into a tracked part of {top}')


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mm8', type=Path, required=True, help='MM8 installation, read in place')
    parser.add_argument('--mm7', type=Path, required=True, help='MM7 installation, read in place, for global.txt')
    parser.add_argument('--src', type=Path, default=ROOT / 'src', help='source tree to audit')
    parser.add_argument('--out', type=Path, required=True, help='private output folder')
    args = parser.parse_args(argv)
    refuse_tracked_destination(args.out)

    lods = {key: read_lod(find_file(args.mm8, name)) for key, name in [
        ('icons', 'icons.lod'), ('englishd', 'EnglishD.lod'), ('englisht', 'EnglishT.lod'),
        ('bitmaps', 'bitmaps.lod'), ('sprites', 'sprites.lod')]}
    mm7_events = read_lod(find_file(args.mm7, 'events.lod'))
    mm7_global = global_strings(unpack(mm7_events['global.txt'], 16))
    mm8_global = global_strings(unpack(lods['englisht']['global.txt'], 64))

    ledger = {
        'requests': audit_requests(args.src, lods),
        'strings': audit_strings(args.src, mm7_global, mm8_global),
        'fonts': audit_fonts(args.src, lods['icons'], lods['englisht']),
        'maps': audit_maps(args.src),
    }
    absent = [r for r in ledger['requests'] if not r['found']]
    ledger['summary'] = {
        'requests': len(ledger['requests']),
        'requests_absent_in_mm8': len(absent),
        'requests_absent_in_mm8_by_title_guess': dict(collections.Counter(r['title'] for r in absent)),
        'mm7_global_ids': len(mm7_global),
        'mm7_global_ids_differing_in_mm8': len(ledger['strings']),
        'differing_ids_used': sum(1 for s in ledger['strings'] if s['uses']),
        'fonts_loaded': len(ledger['fonts']),
        'fonts_differing_from_englisht': sum(1 for f in ledger['fonts'] if not f['same_in_englisht']),
        'fonts_missing_used_glyphs': sum(1 for f in ledger['fonts'] if f['missing_glyphs']),
        'map_sites': len(ledger['maps']),
        'map_sites_by_title_guess': dict(collections.Counter(r['title'] for r in ledger['maps'])),
    }
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / 'private-mm8-legacy-audit.json').write_text(json.dumps(ledger, indent=1, ensure_ascii=False))
    print(json.dumps(ledger['summary'], indent=1))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
