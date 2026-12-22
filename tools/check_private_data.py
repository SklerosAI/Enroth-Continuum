#!/usr/bin/env python3
"""Finds proprietary game data in tracked files, commits and drafted messages.

The checks follow docs/source-and-privacy.md. Without --data the tool checks paths only: nothing tracked under
local-game-data/ but its README, no game container or save format outside the upstream test/Data fixtures, and no new
file in test/Data. With --data it also reads each named MM6, MM7 or MM8 installation in place and flags a tracked file
that is a byte copy of a game file or an archive entry, and text that quotes too many decoded game strings.

Findings name the file and the rule, never the matched bytes or strings, so the report itself is safe to share.

Examples:
    tools/check_private_data.py --tree
    tools/check_private_data.py --range origin/master..HEAD --data "$MM8_DATA_PATH"
    tools/check_private_data.py --text draft-pr-body.md --data "$MM7_DATA_PATH"
"""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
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

# Game containers, game file formats and native saves. Generic media formats are left to the fingerprint check.
GAME_SUFFIXES = (
    '.lod', '.snd', '.vid', '.hwl', '.bik', '.smk', '.evt', '.str', '.odm', '.ddm', '.blv', '.dlv', '.dod', '.mm6',
    '.mm7', '.mm8', '.fnt', '.pcx', '.ec6', '.icd',
)

MIN_STRING_LENGTH = 30 # Decoded game strings shorter than this are names and labels that source may quote.
DEFAULT_QUOTE_LIMIT = 12 # Source labels a few string ids with their text. A longer list is an inventory.
MAX_TEXT_SIZE = 8 << 20

# Upstream OpenEnroth files that label every string or item id with its English text. The tree check skips their
# quotes, and the range check still counts any quote a new commit adds to them.
UPSTREAM_QUOTING = frozenset({
    'src/Engine/Localization.cpp',
    'src/Engine/LocalizationEnums.h',
    'src/Engine/Objects/ItemEnums.h',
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
    _, directory, _, _, count = struct.unpack_from('<16sIIII', data, 0x100)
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
        (stored,) = struct.unpack_from('<I', entry, name_size + 4)
        (unpacked,) = struct.unpack_from('<I', entry, name_size + 24)
        if stored and header + stored <= len(entry) and unpacked and entry[header:header + 1] == b'x':
            try:
                return zlib.decompress(entry[header:header + stored])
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

    def add_bytes(self, data: bytes) -> None:
        if len(data) >= 64: # Tiny entries collide with ordinary files.
            self.hashes.add(hashlib.sha256(data).hexdigest())

    def add_strings(self, strings: set[str]) -> None:
        self.prefixes.update(value[:MIN_STRING_LENGTH] for value in strings)


def index_data(roots: list[Path]) -> GameIndex:
    """
    @param roots                        Game installations, read in place.
    @return                             Hashes of every file and archive entry, and the long strings of every table.
    """
    index = GameIndex()
    for root in roots:
        if not root.is_dir():
            raise SystemExit(f'{root}: not a directory')
        for path in sorted(p for p in root.rglob('*') if p.is_file()):
            data = path.read_bytes()
            index.add_bytes(data)
            for name, entry in read_lod(data):
                index.add_bytes(entry)
                payload = unpack_entry(entry)
                if payload is not entry:
                    index.add_bytes(payload)
                if name.lower().endswith(('.txt', '.str')):
                    index.add_strings(game_strings(payload))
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


def quote_findings(where: str, data: bytes, index: GameIndex, quote_limit: int) -> list[Finding]:
    if len(data) > MAX_TEXT_SIZE or b'\0' in data[:8192]:
        return []
    quotes = quoted_strings(data.decode('utf-8', errors='replace'), index)
    if quotes > quote_limit:
        return [Finding(where, f'quotes {quotes} decoded game strings, more than {quote_limit}')]
    return []


def added_lines(repo: Path, commit: str, path: str) -> bytes:
    diff = git('show', '--format=', '--no-color', '--unified=0', commit, '--', path, cwd=repo)
    return b'\n'.join(line[1:] for line in diff.split(b'\n') if line.startswith(b'+') and not line.startswith(b'+++'))


def tracked_paths(repo: Path) -> list[str]:
    return [p for p in git('ls-files', '-z', cwd=repo).decode().split('\0') if p]


def check_tree(repo: Path, index: GameIndex | None, quote_limit: int, include_thirdparty: bool) -> list[Finding]:
    findings = []
    for path in tracked_paths(repo):
        if path.startswith('thirdparty/') and not include_thirdparty:
            continue
        findings += path_findings(path, new=False)
        file = repo / path
        if index is None or not file.is_file() or file.is_symlink():
            continue
        data = file.read_bytes()
        findings += copy_findings(path, data, index)
        if path not in UPSTREAM_QUOTING:
            findings += quote_findings(path, data, index, quote_limit)
    return findings


def check_range(repo: Path, revisions: str, index: GameIndex | None, quote_limit: int) -> list[Finding]:
    findings = []
    for commit in git('rev-list', '--reverse', revisions, cwd=repo).decode().split():
        short = commit[:12]
        if index is not None:
            message = git('log', '-1', '--format=%B', commit, cwd=repo)
            findings += quote_findings(f'{short} message', message, index, quote_limit)
        changes = git('diff-tree', '--no-commit-id', '-r', '-z', '--name-status', '--root', commit, cwd=repo)
        fields = [f for f in changes.decode().split('\0') if f]
        while fields:
            status = fields.pop(0)
            path = fields.pop(0)
            if status[0] in 'RC':
                path = fields.pop(0)
            if status[0] == 'D':
                continue
            findings += [Finding(f'{short} {f.where}', f.rule) for f in path_findings(path, new=status[0] in 'ACR')]
            if index is not None:
                findings += copy_findings(f'{short} {path}', git('show', f'{commit}:{path}', cwd=repo), index)
                findings += quote_findings(f'{short} {path}', added_lines(repo, commit, path), index, quote_limit)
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
        if index is None:
            parser.error('--text needs --data')
        findings = []
        for name in args.text:
            data = Path(name).read_bytes()
            findings += copy_findings(name, data, index) + quote_findings(name, data, index, args.quote_limit)
    elif args.range:
        findings = check_range(args.repo, args.range, index, args.quote_limit)
    else:
        findings = check_tree(args.repo, index, args.quote_limit, args.include_thirdparty)

    for finding in findings:
        print(finding)
    checked = 'paths and fingerprints' if index else 'paths only'
    print(f'{len(findings)} finding(s), {checked}', file=sys.stderr)
    return 1 if findings else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
