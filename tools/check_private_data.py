#!/usr/bin/env python3
"""Finds proprietary game data in tracked files, commits and drafted messages.

The checks follow docs/source-and-privacy.md. Without --data the tool checks paths and inventory structure: nothing tracked under
local-game-data/ but its README, no game container or save format outside the upstream test/Data fixtures, and no new
file in test/Data. With --data it also reads each named MM6, MM7 or MM8 installation in place and flags a tracked file
that is a byte copy of a game file or an archive entry, text that quotes too many decoded game strings, and
clusters of native record names.

Findings name the file and the rule, never the matched bytes or strings, so the report itself is safe to share.

Examples:
    tools/check_private_data.py --tree
    tools/check_private_data.py --range origin/master..HEAD --data "$MM8_DATA_PATH"
    tools/check_private_data.py --text draft-pr-body.md --data "$MM7_DATA_PATH"
"""

from __future__ import annotations

import argparse
import collections
import dataclasses
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]

VAULT = 'local-game-data/'
VAULT_README = 'local-game-data/README.md'
FIXTURES = 'test/Data/'
FIXTURE_SUFFIXES = ('.mm7', '.json')
LEDGER_FILE = re.compile(r'^(?:mm[678]-.+-ledger(?:[-_.][^/]*)?|private-.+\.(?:md|json))$', re.IGNORECASE)
LEDGER_DIRS = {'private-ledger', 'private-ledgers', 'catalog-ledger', 'mm8-ledger', 'mm8-ledgers'}

# Game containers, game file formats and native saves. Generic media formats are left to the fingerprint check.
GAME_SUFFIXES = (
    '.lod', '.snd', '.vid', '.hwl', '.bik', '.smk', '.evt', '.str', '.odm', '.ddm', '.blv', '.dlv', '.dod', '.mm6',
    '.mm7', '.mm8', '.fnt', '.pcx', '.ec6', '.icd',
)

MIN_STRING_LENGTH = 30 # Decoded game strings shorter than this are names and labels that source may quote.
DEFAULT_QUOTE_LIMIT = 12 # Source labels a few string ids with their text. A longer list is an inventory.
MAX_TEXT_SIZE = 8 << 20
GITLINK_MODE = '160000' # A submodule commit. Its files live in another repository.
COMMENT_LABEL = re.compile(r'^(?://+|#+|/?\*+)\s*') # A table row's trailing comment can label it with a record name.
MIN_RECORDS = 12
NAME_WINDOW = 32
RECORD_KEY = re.compile(r'^(?:native[_ -]?)?(?:item|monster|npc|house|map|sprite|sound|spell|record|asset)[_ -]?(?:id|index|name|file)$')
# Text tables of interface labels rather than records. Upstream LocalizationEnums.h names every one of their rows, and
# their long strings still count as quotes.
LABEL_TABLES = frozenset({'global.txt'})
# Column 1 of items.txt is the picture and of spells.txt a number. Other tables name their rows in column 1.
NAME_COLUMNS = {'items.txt': 2, 'spells.txt': 2}
LEDGER_KEYS = (
    {'catalogDispositions', 'entryDispositions'}, {'evtRecords', 'opcodeDispositions'}, {'event_index', 'prerequisites'},
    {'classifiedExceptions', 'scriptResources'},
)

# Upstream OpenEnroth files, and the MM6 twin of upstream's monster spell parser, that label ids with their English
# text. The tree check skips their quotes and names, and the range check still counts any a new commit adds to them.
# The upstream test/Data traces are skipped the same way.
UPSTREAM_QUOTING = frozenset({
    'src/Engine/Data/SoundEnums.h', # Music ids name the maps that play them.
    'src/Engine/Localization.cpp',
    'src/Engine/LocalizationEnums.h',
    'src/Engine/Objects/ItemEnums.h',
    'src/Engine/Objects/MonsterEnums.h', # Monster ids name their monsters.
    'src/Engine/Objects/Monsters.cpp', # ParseSpellType reads the spell names monsters.txt uses.
    'src/Engine/MM6/MM6MonsterSpells.h', # Reads the spell names MM6's monsters.txt uses.
    'src/Scripting/GameBindings.cpp', # Lua names for the class, skill and monster enums.
})


@dataclasses.dataclass(frozen=True)
class Finding:
    where: str
    rule: str

    def __str__(self) -> str:
        return f'{self.where}: {self.rule}'


def git(*args: str, cwd: Path) -> bytes:
    return subprocess.run(['git', *args], cwd=cwd, check=True, stdout=subprocess.PIPE).stdout


def path_findings(path: str, *, new: bool) -> list[Finding]:
    """
    @param path                         Repository path with forward slashes.
    @param new                          Whether the path is added by the checked commits rather than already tracked.
    @return                             Path rule violations of the path.
    """
    lower = path.lower()
    if lower.startswith(VAULT) and path != VAULT_README:
        return [Finding(path, 'tracked inside the local-game-data vault')]
    parts = lower.split('/')
    if LEDGER_DIRS.intersection(parts[:-1]) or LEDGER_FILE.fullmatch(parts[-1]):
        return [Finding(path, 'tracked private ledger path')]
    if path.startswith(FIXTURES):
        if new:
            return [Finding(path, 'new file in the upstream test/Data fixtures')]
        if lower.endswith(FIXTURE_SUFFIXES):
            return []
    if lower.endswith(GAME_SUFFIXES):
        return [Finding(path, 'game container, game file or save format')]
    return []


def read_lod(data: bytes) -> list[tuple[str, bytes]]:
    """
    @param data                         An MM6, MM7 or MM8 LOD archive.
    @return                             Its entries as (name, stored bytes), or nothing if this is not a LOD.
    """
    if len(data) < 0x120 or data[:4] != b'LOD\0':
        return []
    language = data[4:10] == b'MMVIII'
    _, directory, _, _, count, _ = struct.unpack_from('<16sIIIHH', data, 0x100)
    record = 76 if language else 32
    result = []
    for i in range(count):
        at = directory + i * record
        if at + record > len(data):
            break
        if language:
            name, offset, size = struct.unpack_from('<64sII', data, at)
        else:
            name, offset, size = struct.unpack_from('<16sII', data, at)
        start = directory + offset
        result.append((name.split(b'\0')[0].decode('latin-1'), data[start:start + size]))
    return result


def unpack_entry(entry: bytes) -> bytes:
    """
    @param entry                        Stored bytes of a LOD entry.
    @return                             Its payload with any compression header removed and zlib data inflated.
    """
    for name_size in (64, 16):
        header = name_size + 32
        if len(entry) < header:
            continue
        size, stored, fields, unpacked, flags = struct.unpack_from('<II16sII', entry, name_size)
        if size == 0 and stored and header + stored == len(entry) and fields == bytes(16) and flags & 0x100:
            try:
                return zlib.decompress(entry[header:]) if unpacked else entry[header:]
            except zlib.error:
                pass
    if len(entry) >= 16 and entry[4:8] == b'mvii':
        stored, unpacked = struct.unpack_from('<II', entry, 8)
        body = entry[16:16 + stored]
        try:
            return zlib.decompress(body) if unpacked else body
        except zlib.error:
            return entry
    return entry


def game_strings(text: bytes) -> set[str]:
    result = set()
    for cell in re.split(rb'[\t\r\n\0]+', text):
        value = cell.strip().strip(b'"').decode('latin-1')
        if len(value) >= MIN_STRING_LENGTH and ' ' in value:
            result.add(value)
    return result


@dataclasses.dataclass
class GameIndex:
    hashes: set[str] = dataclasses.field(default_factory=set)
    prefixes: set[str] = dataclasses.field(default_factory=set)
    names: dict[str, set[tuple[int, str]]] = dataclasses.field(default_factory=lambda: collections.defaultdict(set))

    def add_bytes(self, data: bytes) -> None:
        if len(data) >= 64: # Tiny entries collide with ordinary files.
            self.hashes.add(hashlib.sha256(data).hexdigest())

    def add_strings(self, strings: set[str]) -> None:
        self.prefixes.update(value[:MIN_STRING_LENGTH] for value in strings)

    def add_name(self, value: str, catalog: tuple[int, str]) -> None:
        value = value.strip().strip('"').strip().casefold()
        if 5 <= len(value) <= 64 and any(c.isalpha() for c in value) and len(value.split()) <= 8:
            self.names[value].add(catalog)


def index_data(roots: list[Path]) -> GameIndex:
    """
    @param roots                        Game installations, read in place.
    @return                             Hashes of every file and archive entry, and the long strings of every table.
    """
    index = GameIndex()
    for title_index, root in enumerate(roots):
        if not root.is_dir():
            raise SystemExit(f'{root}: not a directory')
        for path in sorted(p for p in root.rglob('*') if p.is_file()):
            data = path.read_bytes()
            index.add_bytes(data)
            for name, entry in read_lod(data):
                index.add_name(name, (title_index, path.relative_to(root).as_posix()))
                index.add_bytes(entry)
                payload = unpack_entry(entry)
                if payload is not entry:
                    index.add_bytes(payload)
                if name.lower().endswith(('.txt', '.str')):
                    index.add_strings(game_strings(payload))
                    if name.lower() in LABEL_TABLES:
                        continue
                    column = NAME_COLUMNS.get(name.lower(), 1)
                    for line in payload.decode('latin-1').splitlines():
                        cells = line.split('\t', 3)
                        if len(cells) > column and cells[0].strip().isdigit():
                            index.add_name(cells[column], (title_index, name))
    for catalogs in index.names.values():
        if any(archive.lower().endswith('.lod') for _, archive in catalogs):
            # A table cell that is also an archive entry name, such as a picture column, is an asset id.
            catalogs.intersection_update({c for c in catalogs if c[1].lower().endswith('.lod')})
    return index


def quoted_strings(text: str, index: GameIndex) -> int:
    """
    @return                             How many distinct decoded game strings the text quotes, counted by prefix.
    """
    found = set()
    for match in re.finditer(r'(?<![A-Za-z0-9])[A-Za-z0-9"\'(]', text):
        key = text[match.start():match.start() + MIN_STRING_LENGTH]
        if len(key) == MIN_STRING_LENGTH and key in index.prefixes:
            found.add(key)
    return len(found)


def copy_findings(where: str, data: bytes, index: GameIndex) -> list[Finding]:
    if hashlib.sha256(data).hexdigest() in index.hashes:
        return [Finding(where, 'byte copy of a game file or archive entry')]
    return []


def record_key(value: str) -> bool:
    return bool(RECORD_KEY.fullmatch(value.strip().casefold()))


def json_inventory(value: object) -> bool:
    if isinstance(value, dict):
        return any(keys <= value.keys() for keys in LEDGER_KEYS) or any(json_inventory(item) for item in value.values())
    if isinstance(value, list):
        rows = sum(isinstance(row, dict) and any(record_key(key) for key in row) and
                   any(key in row for key in ('id', 'name', 'source', 'provider', 'disposition')) for row in value)
        return rows >= MIN_RECORDS or any(json_inventory(item) for item in value)
    return False


def inventory_findings(where: str, data: bytes, index: GameIndex | None, quote_limit: int) -> list[Finding]:
    if data.lstrip().startswith(b'{') and any(all(f'"{key}"'.encode() in data for key in keys) for keys in LEDGER_KEYS):
        return [Finding(where, 'decoded inventory structure')]
    if len(data) > MAX_TEXT_SIZE or b'\0' in data[:8192]:
        return []
    try:
        text = data.decode('utf-8-sig')
    except UnicodeDecodeError:
        text = data.decode('cp1252', errors='replace')
    if text.lstrip().startswith(('{', '[')):
        try:
            value = json.loads(text)
        except (ValueError, RecursionError):
            pass
        else:
            if json_inventory(value):
                return [Finding(where, 'decoded inventory structure')]
    if re.search(r'(?m)^\s*\|?.*(?:\||\t).*$', text):
        table_rows = 0
        key_column = None
        for line in text.splitlines():
            cells = [cell.strip() for cell in re.split(r'[|\t]', line.strip().strip('|'))]
            if len(cells) < 3:
                key_column = None
                table_rows = 0
                continue
            if key_column is None:
                key_column = next((i for i, cell in enumerate(cells) if record_key(cell)), None)
            elif len(cells) > key_column and re.search(r'\w', cells[key_column]):
                table_rows += 1
                if table_rows >= MIN_RECORDS:
                    return [Finding(where, 'decoded per-record table structure')]
    quotes = quoted_strings(text, index) if index else 0
    if quotes > quote_limit:
        return [Finding(where, f'quotes {quotes} decoded game strings, more than {quote_limit}')]
    if index and index.names:
        recent = collections.deque()
        seen = collections.Counter()
        counts = collections.Counter()
        for number, line in enumerate(text.splitlines()):
            quoted = re.findall(r'"([^"\\\n]{5,64})"|`([^`\n]{5,64})`', line)
            list_line = re.sub(r'^\s*(?:[-*]|\d+[.)])\s+', '', line).strip()
            cells = re.split(r'[|,\t]', list_line)
            bare_names = {cell.strip().casefold() for cell in cells}
            names = {cell.strip().strip('"`').casefold() for cell in cells}
            names |= {COMMENT_LABEL.sub('', cell.strip()).rstrip('.').strip().casefold() for cell in cells}
            quoted_names = {(a or b).casefold() for a, b in quoted}
            for name in (names | quoted_names) & index.names.keys():
                for catalog in index.names[name]:
                    if name not in bare_names and catalog[1].lower().endswith('.lod'):
                        continue # Source and docs name the assets and files they use as string literals and code spans.
                    key = (catalog, name)
                    if not seen[key]:
                        counts[catalog] += 1
                    seen[key] += 1
                    recent.append((number, key))
            while recent and recent[0][0] <= number - NAME_WINDOW:
                _, key = recent.popleft()
                seen[key] -= 1
                if not seen[key]:
                    del seen[key]
                    counts[key[0]] -= 1
            if max(counts.values(), default=0) >= MIN_RECORDS:
                return [Finding(where, 'cluster of native record names')]
    return []


def added_lines(repo: Path, commit: str, path: str) -> bytes:
    diff = git('show', '--format=', '--no-color', '--unified=0', commit, '--', path, cwd=repo)
    return b'\n'.join(line[1:] for line in diff.split(b'\n') if line.startswith(b'+') and not line.startswith(b'+++'))


def merge_added_lines(repo: Path, commit: str, path: str, parents: int) -> bytes:
    diff = git('show', '--cc', '--format=', '--no-color', '--unified=0', commit, '--', path, cwd=repo)
    hunk, added = b'@' * (parents + 1) + b' ', []
    inside = False
    for line in diff.split(b'\n'):
        if line.startswith(b'diff --'):
            inside = False
        elif line.startswith(hunk):
            inside = True
        elif inside and line[:parents] == b'+' * parents:
            added.append(line[parents:]) # Lines that no parent has are the resolution's own.
    return b'\n'.join(added)


def tracked_paths(repo: Path) -> list[str]:
    return [p for p in git('ls-files', '-z', cwd=repo).decode().split('\0') if p]


def check_tree(repo: Path, index: GameIndex | None, quote_limit: int, include_thirdparty: bool) -> list[Finding]:
    findings = []
    for path in tracked_paths(repo):
        findings += path_findings(path, new=False)
        if path.startswith('thirdparty/') and not include_thirdparty:
            continue
        file = repo / path
        if not file.is_file() or file.is_symlink():
            continue
        data = file.read_bytes()
        if index:
            findings += copy_findings(path, data, index)
        upstream = path in UPSTREAM_QUOTING or (path.startswith(FIXTURES) and path.lower().endswith(FIXTURE_SUFFIXES))
        findings += inventory_findings(path, data, None if upstream else index, quote_limit)
    return findings


def changed_paths(repo: Path, commit: str, combined: bool) -> list[tuple[str, str, str]]:
    """
    List the paths a commit changes, with the mode each one has after it.

    @param repo                         Repository to check.
    @param commit                       Commit to list.
    @param combined                     List a merge's paths whose content differs from every parent.
    @return                             `(status, mode, path)` for each change. A rename or copy gives its new path.
    """
    style = ['--cc'] if combined else ['--root']
    changes = git('diff-tree', '--no-commit-id', '-r', '-z', '--raw', *style, commit, cwd=repo)
    fields, result = changes.decode().split('\0'), []
    while len(fields) > 1:
        header, path = fields.pop(0), fields.pop(0)
        parents = len(header) - len(header.lstrip(':'))
        words = header.lstrip(':').split()
        status = words[-1]
        if status[0] in 'RC':
            path = fields.pop(0)
        result.append((status, words[parents], path))
    return result


def merge_findings(repo: Path, commit: str, parents: int, index: GameIndex | None, quote_limit: int) -> list[Finding]:
    """
    Check what a merge commit itself adds: the paths whose merged content differs from every parent.

    @param repo                         Repository to check.
    @param commit                       Merge commit.
    @param parents                      Number of parents of `commit`.
    @param index                        Fingerprints of the game installations, or None.
    @param quote_limit                  Distinct long game strings one file may quote.
    @return                             Findings, each labelled with the short commit hash.
    """
    short, findings = commit[:12], []
    for status, mode, path in changed_paths(repo, commit, combined=True):
        if set(status) == {'D'}:
            continue
        findings += [Finding(f'{short} {f.where}', f.rule) for f in path_findings(path, new='A' in status)]
        if mode == GITLINK_MODE:
            continue
        if index:
            findings += copy_findings(f'{short} {path}', git('show', f'{commit}:{path}', cwd=repo), index)
        findings += inventory_findings(f'{short} {path}', merge_added_lines(repo, commit, path, parents), index, quote_limit)
    return findings


def check_range(repo: Path, revisions: str, index: GameIndex | None, quote_limit: int) -> list[Finding]:
    findings = []
    for commit in git('rev-list', '--reverse', revisions, cwd=repo).decode().split():
        short = commit[:12]
        message = git('log', '-1', '--format=%B', commit, cwd=repo)
        findings += inventory_findings(f'{short} message', message, index, quote_limit)
        parents = len(git('rev-list', '--parents', '-n', '1', commit, cwd=repo).split()) - 1
        if parents > 1:
            findings += merge_findings(repo, commit, parents, index, quote_limit)
            continue
        for status, mode, path in changed_paths(repo, commit, combined=False):
            if status[0] == 'D':
                continue
            findings += [Finding(f'{short} {f.where}', f.rule) for f in path_findings(path, new=status[0] in 'ACR')]
            if mode == GITLINK_MODE:
                continue
            if index:
                findings += copy_findings(f'{short} {path}', git('show', f'{commit}:{path}', cwd=repo), index)
            findings += inventory_findings(f'{short} {path}', added_lines(repo, commit, path), index, quote_limit)
    return findings


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--tree', action='store_true', help='check every tracked file of the work tree (default)')
    mode.add_argument('--range', metavar='REVS', help='check the commits, files and messages of a revision range')
    mode.add_argument('--text', metavar='FILE', nargs='+', help='check drafted issue, PR or message text')
    parser.add_argument('--data', metavar='DIR', action='append', default=[], type=Path,
                        help='game installation to fingerprint, read in place, can repeat')
    parser.add_argument('--repo', type=Path, default=ROOT, help='repository to check')
    parser.add_argument('--quote-limit', type=int, default=DEFAULT_QUOTE_LIMIT,
                        help='distinct long game strings one file may quote')
    parser.add_argument('--include-thirdparty', action='store_true', help='also check thirdparty/ in tree mode')
    args = parser.parse_args(argv)

    index = index_data(args.data) if args.data else None
    if args.text:
        findings = []
        for name in args.text:
            data = Path(name).read_bytes()
            if index:
                findings += copy_findings(name, data, index)
            findings += inventory_findings(name, data, index, args.quote_limit)
    elif args.range:
        findings = check_range(args.repo, args.range, index, args.quote_limit)
    else:
        findings = check_tree(args.repo, index, args.quote_limit, args.include_thirdparty)

    for finding in findings:
        print(finding)
    checked = 'paths, structure and native fingerprints' if index else 'paths and structure'
    print(f'{len(findings)} finding(s), {checked}', file=sys.stderr)
    return 1 if findings else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
