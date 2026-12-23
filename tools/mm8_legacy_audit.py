#!/usr/bin/env python3
"""Audits MM7 assumptions that MM8 reaches, against an MM8 installation read in place.

The ledger has five sections:
    requests    every literal icon, bitmap, sprite, font and table name the source requests, and whether MM8 has it
    strings     every MM7 global.txt id whose MM8 line differs, and the source lines that use the id
    fonts       every font the engine loads, the same in icons.lod and EnglishT.lod or not, and the bytes MM8's text
                tables use that a font has no glyph for
    maps        every source line that names a MapId, and whether its function checks the game title
    siblings    explicit MM7 types, constants, providers and archives mentioned in shared engine code
    summary     counts only

Each source site carries a title guess from its function: `mm8` when the function names GameTitle::MM8, `other` when
it names only MM6 or MM7, and `none` when it names no title. The guess sorts the review, it doesn't replace it.

The ledger names game files and quotes game strings, so it is private. The tool refuses to write it into a tracked part
of a repository. Only the summary goes to stdout.

Example:
    ENROTH_MM8_LEDGER_DIR=<private directory> tools/mm8_legacy_audit.py --mm8 "$MM8_DATA_PATH" --mm7 "$MM7_DATA_PATH"

The unclassified list holds requests without a provider, differing localization uses, map sites and explicit MM7
references. Give reviewed rows an evidence-backed disposition in a private JSON object keyed by reviewKey and pass it
with --review. A stale review key is reported separately.
"""

from __future__ import annotations

import argparse
import collections
import json
import os
from pathlib import Path
import re
from string import Formatter
import struct
import sys
import zlib

from mm8_resource_ledger import refuse_tracked_output, write_private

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
MM7_REFERENCE = re.compile(r'\b(?:\w*MM7\w*|mm7|events\.lod|audio\.snd|might7\.vid|magic7\.vid)\b')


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
                regex = None
                if pattern:
                    try:
                        regex = re.compile(''.join(re.escape(literal) + ('.+' if field is not None else '')
                                                   for literal, field, _, _ in Formatter().parse(name.lower())))
                    except ValueError:
                        pass
                found = [a for a in ARCHIVES[api]
                         if (any(regex.fullmatch(n) for n in lods[a]) if regex else name.lower() in lods[a])]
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


def audit_siblings(src: Path) -> list[dict]:
    rows = []
    for path in source_files(src):
        if any(part in ('MM6', 'MM7') for part in path.relative_to(src).parts[:-1]):
            continue
        lines = path.read_text(errors='replace').splitlines()
        for number, line in enumerate(lines):
            names = sorted(set(MM7_REFERENCE.findall(line)))
            if names:
                rows.append({'site': f'{path.relative_to(src.parent)}:{number + 1}', 'names': names,
                             'title': title_guess(lines, number)})
    return rows


def review_candidates(ledger: dict, reviews: dict[str, str]) -> tuple[list[dict], list[str]]:
    candidates = [
        ('request', row, f"{row['api']} {row['name']}") for row in ledger['requests'] if not row['found']
    ] + [
        ('string', use, str(row['id'])) for row in ledger['strings'] for use in row['uses']
    ] + [
        ('map', row, ' '.join(row['maps'])) for row in ledger['maps']
    ] + [
        ('sibling', row, ' '.join(row['names'])) for row in ledger['siblings']
    ]
    unclassified = []
    unmatched = set(reviews)
    for kind, row, name in candidates:
        key = f"{kind} {row['site']} {name}"
        row['reviewKey'] = key
        disposition = reviews.get(key, '').strip()
        if disposition:
            row['disposition'] = disposition
            unmatched.discard(key)
        else:
            unclassified.append({'reviewKey': key, 'title': row['title']})
    return unclassified, sorted(unmatched)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mm8', type=Path, default=os.environ.get('OPENENROTH_MM8_PATH'), help='MM8 installation, read in place')
    parser.add_argument('--mm7', type=Path, required=True, help='MM7 installation, read in place, for global.txt')
    parser.add_argument('--src', type=Path, default=ROOT / 'src', help='source tree to audit')
    parser.add_argument('--out', type=Path, default=os.environ.get('ENROTH_MM8_LEDGER_DIR') or None,
                        help='private output folder, defaults to ENROTH_MM8_LEDGER_DIR')
    parser.add_argument('--review', type=Path, help='private JSON object mapping review keys to evidence-backed dispositions')
    args = parser.parse_args(argv)
    if not args.mm8:
        parser.error('Pass --mm8 or set OPENENROTH_MM8_PATH')
    if not args.out:
        parser.error('Pass --out or set ENROTH_MM8_LEDGER_DIR')
    output = (args.out / 'private-mm8-legacy-audit.json').resolve()
    refuse_tracked_output(output)
    reviews = json.loads(args.review.read_text()) if args.review else {}
    if not isinstance(reviews, dict) or not all(isinstance(value, str) and value.strip() for value in reviews.values()):
        parser.error('--review must contain a JSON object with a nonempty explanation for each review key')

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
        'siblings': audit_siblings(args.src),
    }
    ledger['unclassified'], ledger['staleReviews'] = review_candidates(ledger, reviews)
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
        'explicit_mm7_sites': len(ledger['siblings']),
        'unclassified': len(ledger['unclassified']),
        'stale_reviews': len(ledger['staleReviews']),
    }
    output.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    write_private(output, lambda stream: json.dump(ledger, stream, indent=1, ensure_ascii=False))
    print(json.dumps(ledger['summary'], indent=1))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
