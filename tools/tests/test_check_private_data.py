#!/usr/bin/env python3
"""Synthetic checks for tools/check_private_data.py.

Every repository and installation here is built in a temporary directory. No game data is read.
"""

from __future__ import annotations

from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'tools/check_private_data.py'

LINES = [f'Line number {i} of the made-up global table, long enough to count.' for i in range(20)]
NAMES = [f'Made-up Widget {i}' for i in range(16)]
LABELS = [f'Made-up Label {i}' for i in range(16)]
PICTURES = [f'picture{i:02}' for i in range(16)]
GADGETS = [f'Made-up Gadget {i}' for i in range(16)]
SPELLS = [f'Made-up Spell {i}' for i in range(16)]


def lod(entries: dict[str, bytes]) -> bytes:
    # An MM7-style LOD: header, one directory at 0x120, and compressed pseudo-image entries after it.
    directory = 0x120
    records = b''
    payloads = b''
    offset = 32 * len(entries)
    for name, payload in entries.items():
        packed = zlib.compress(payload)
        entry = struct.pack('<16sII16sII', name.encode(), 0, len(packed), b'', len(payload), 0x100) + packed
        records += struct.pack('<16sIII4x', name.encode(), offset + len(payloads), len(entry), 0)
        payloads += entry
    header = b'LOD\0MMVII'.ljust(0x100, b'\0') + struct.pack('<16sIIII', b'icons', directory, 0, 0, len(entries))
    return header.ljust(directory, b'\0') + records + payloads


class CheckPrivateDataTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.repo = self.root / 'repo'
        self.data = self.root / 'game'
        (self.data / 'data').mkdir(parents=True)
        rows = ''.join(f'{i}\t{line}\r\n' for i, line in enumerate(LINES + LABELS))
        self.table = ('Global Text\r\n\r\n' + rows).encode()
        self.sprite = bytes(range(256)) * 4
        catalog = '\n'.join(f'{i}\t{name}\t0' for i, name in enumerate(NAMES)).encode()
        items = '\n'.join(f'{i}\t{picture}\t{gadget}\t0' for i, (picture, gadget) in enumerate(zip(PICTURES, GADGETS)))
        pictures = '\n'.join(f'{i}\t{picture}' for i, picture in enumerate(PICTURES))
        spells = '\n'.join(f'{i}\t{i}\t{spell}\tschool' for i, spell in enumerate(SPELLS))
        entries = {'global.txt': self.table, 'sprite01': self.sprite, 'widget.txt': catalog, 'items.txt': items.encode(),
                   'gadget.txt': pictures.encode(), 'spells.txt': spells.encode()}
        entries.update((picture, self.sprite[:i + 1]) for i, picture in enumerate(PICTURES))
        (self.data / 'data/events.lod').write_bytes(lod(entries))
        self.repo.mkdir()
        self.git('init', '-q')
        self.git('config', 'user.email', 'test@example.invalid')
        self.git('config', 'user.name', 'Test')
        self.commit({'README.md': b'Public source.\n', 'local-game-data/README.md': b'Vault.\n',
                     'test/Data/issue_1.mm7': b'upstream save'})
        self.base = self.git('rev-parse', 'HEAD').strip()

    def tearDown(self) -> None:
        self.temp.cleanup()

    def git(self, *args: str) -> str:
        return subprocess.run(['git', *args], cwd=self.repo, check=True, capture_output=True, text=True).stdout

    def commit(self, files: dict[str, bytes], message: str = 'Change') -> None:
        for name, data in files.items():
            path = self.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            self.git('add', '-f', name)
        self.git('commit', '-q', '-m', message)

    def run_tool(self, *args: str, data: bool = True) -> tuple[int, str]:
        command = [sys.executable, str(SCRIPT), '--repo', str(self.repo), *args]
        if data:
            command += ['--data', str(self.data)]
        result = subprocess.run(command, capture_output=True, text=True)
        return result.returncode, result.stdout

    def test_clean_tree_passes_with_and_without_data(self) -> None:
        # The upstream save fixture and the vault README are allowed.
        self.assertEqual(self.run_tool('--tree', data=False), (0, ''))
        self.assertEqual(self.run_tool('--tree'), (0, ''))

    def test_vault_file_and_game_formats_are_refused_by_path(self) -> None:
        self.commit({'local-game-data/mm8/notes.md': b'private\n', 'assets/icons.lod': b'not even a real archive'})
        code, out = self.run_tool('--tree', data=False)
        self.assertEqual(code, 1)
        self.assertIn('local-game-data/mm8/notes.md: tracked inside the local-game-data vault', out)
        self.assertIn('assets/icons.lod: game container, game file or save format', out)

    def test_new_fixture_is_refused_in_a_range_but_old_ones_are_not(self) -> None:
        self.commit({'test/Data/issue_2.mm7': b'new save', 'src/a.cpp': b'int a;\n'})
        code, out = self.run_tool('--range', f'{self.base}..HEAD', data=False)
        self.assertEqual(code, 1)
        self.assertIn('test/Data/issue_2.mm7: new file in the upstream test/Data fixtures', out)
        self.assertNotIn('issue_1', out)
        self.assertEqual(self.run_tool('--tree', data=False)[0], 0)

    def test_named_ledger_and_renamed_record_table_fail_without_data(self) -> None:
        rows = '\n'.join(f'| {i} | Invented {i} | label |' for i in range(12))
        table = '| Item ID | Name | Type |\n| --- | --- | --- |\n' + rows
        self.commit({'docs/renamed.md': table.encode(), 'docs/catalog-ledger/stray.md': b'private',
                     'docs/private-report.json': b'{}', 'docs/catalog.json': b'{"catalogDispositions": [], "entryDispositions": {}}'})
        code, out = self.run_tool('--tree', data=False)
        self.assertEqual(code, 1)
        self.assertIn('docs/renamed.md: decoded per-record table structure', out)
        self.assertIn('docs/catalog-ledger/stray.md: tracked private ledger path', out)
        self.assertIn('docs/private-report.json: tracked private ledger path', out)
        self.assertIn('docs/catalog.json: decoded inventory structure', out)
        self.assertNotIn('Invented 0', out)

    def test_cluster_of_short_native_names_is_refused_without_echoing_names(self) -> None:
        self.commit({'docs/labels.md': '\n'.join(f'- {name}' for name in NAMES).encode(),
                     'src/small.cpp': ('{"' + '", "'.join(NAMES[:3]) + '"}').encode()})
        self.assertEqual(self.run_tool('--tree', data=False), (0, ''))
        code, out = self.run_tool('--tree')
        self.assertEqual(code, 1)
        self.assertIn('docs/labels.md: cluster of native record names', out)
        self.assertNotIn('small.cpp', out)
        self.assertNotIn(NAMES[0], out)

    def test_asset_ids_and_interface_labels_are_not_record_names(self) -> None:
        # Code names the pictures it loads, also when a table column lists them. A bare dump of the archive does not pass.
        self.commit({'src/art.cpp': '\n'.join(f'{{"{picture}", {i}}},' for i, picture in enumerate(PICTURES)).encode(),
                     'docs/art.md': '\n'.join(f'| `{picture}` | {i} |' for i, picture in enumerate(PICTURES)).encode(),
                     'docs/labels.md': '\n'.join(f'- {label}' for label in LABELS).encode()})
        self.assertEqual(self.run_tool('--tree'), (0, ''))
        self.commit({'docs/archive.md': '\n'.join(f'- {picture}' for picture in PICTURES).encode(),
                     'src/items.cpp': '\n'.join(f'{{"{gadget}", {i}}},' for i, gadget in enumerate(GADGETS)).encode()})
        code, out = self.run_tool('--tree')
        self.assertEqual(code, 1)
        self.assertEqual(sorted(out.splitlines()), ['docs/archive.md: cluster of native record names',
                                                    'src/items.cpp: cluster of native record names'])

    def test_upstream_fixtures_and_labelled_enums_are_skipped_in_the_tree_only(self) -> None:
        names = '\n'.join(f'"{name}",' for name in NAMES).encode()
        self.commit({'test/Data/issue_1.json': names, 'src/Engine/Objects/MonsterEnums.h': names}, 'Upstream')
        upstream = self.git('rev-parse', 'HEAD').strip()
        self.assertEqual(self.run_tool('--tree'), (0, ''))
        code, out = self.run_tool('--range', f'{self.base}..{upstream}')
        self.assertEqual(code, 1)
        self.assertIn('src/Engine/Objects/MonsterEnums.h: cluster of native record names', out)

    def test_row_comments_and_spell_names_count(self) -> None:
        self.commit({'src/rows.cpp': '\n'.join(f'    {{{i}, 0}}, // {name}.' for i, name in enumerate(NAMES)).encode(),
                     'docs/spells.md': '\n'.join(f'- {spell}' for spell in SPELLS).encode(),
                     'src/one.cpp': f'int bonus = 20; // {NAMES[0]}.\n'.encode()})
        code, out = self.run_tool('--tree')
        self.assertEqual(code, 1)
        self.assertEqual(sorted(out.splitlines()), ['docs/spells.md: cluster of native record names',
                                                    'src/rows.cpp: cluster of native record names'])

    def test_byte_copies_of_entries_and_payloads_are_refused(self) -> None:
        self.commit({'resources/sprite.bin': self.sprite, 'docs/global.txt': self.table})
        code, out = self.run_tool('--tree')
        self.assertEqual(code, 1)
        self.assertIn('resources/sprite.bin: byte copy of a game file or archive entry', out)
        self.assertIn('docs/global.txt: byte copy of a game file or archive entry', out)

    def test_a_few_quotes_pass_and_a_string_list_does_not(self) -> None:
        self.commit({'src/labels.cpp': '\n'.join(f'// "{line}"' for line in LINES[:3]).encode(),
                     'docs/inventory.md': '\n'.join(f'| {i} | {line} |' for i, line in enumerate(LINES)).encode()})
        code, out = self.run_tool('--tree')
        self.assertEqual(code, 1)
        self.assertIn('docs/inventory.md: quotes 20 decoded game strings, more than 12', out)
        self.assertNotIn('labels.cpp', out)
        self.assertNotIn(LINES[0], out) # Findings never repeat what they matched.

    def test_range_counts_only_added_lines_and_checks_messages(self) -> None:
        self.commit({'src/Engine/LocalizationEnums.h': '\n'.join(LINES).encode()}, 'Upstream labels')
        middle = self.git('rev-parse', 'HEAD').strip()
        self.commit({'src/Engine/LocalizationEnums.h': ('\n'.join(LINES) + '\n// More.\n').encode()}, 'Small edit')
        self.assertEqual(self.run_tool('--tree')[0], 0)
        self.assertEqual(self.run_tool('--range', f'{middle}..HEAD')[0], 0)
        self.commit({'src/b.cpp': b'int b;\n'}, 'Table follows.\n\n' + '\n'.join(LINES))
        code, out = self.run_tool('--range', f'{middle}..HEAD')
        self.assertEqual(code, 1)
        self.assertIn('message: quotes 20 decoded game strings', out)

    def test_range_checks_what_a_merge_resolution_adds(self) -> None:
        # Range mode read nothing but the message of a merge commit, so a file added while resolving it went unchecked.
        self.commit({'src/notes.cpp': b'int notes;\n'}, 'Shared start')
        start = self.git('rev-parse', 'HEAD').strip()
        self.git('checkout', '-q', '-b', 'side')
        self.commit({'src/notes.cpp': ('\n'.join(LINES[:3]) + '\nint side;\n').encode()}, 'Side')
        self.git('checkout', '-q', '-')
        self.commit({'src/notes.cpp': b'int main;\n'}, 'Main')
        subprocess.run(['git', 'merge', '-q', '--no-commit', 'side'], cwd=self.repo, capture_output=True)
        (self.repo / 'src/notes.cpp').write_bytes(('\n'.join(LINES) + '\n').encode())
        (self.repo / 'test/Data/issue_9.mm7').write_bytes(b'new save')
        self.git('add', '-f', 'src/notes.cpp', 'test/Data/issue_9.mm7')
        self.git('commit', '-q', '-m', 'Merge side')
        code, out = self.run_tool('--range', f'{start}..HEAD')
        self.assertEqual(code, 1)
        merge = self.git('rev-parse', 'HEAD').strip()[:12]
        self.assertIn(f'{merge} test/Data/issue_9.mm7: new file in the upstream test/Data fixtures', out)
        self.assertIn(f'{merge} src/notes.cpp: quotes 17 decoded game strings', out) # The side branch had three of them.

    def gitlink(self, path: str, commit: str) -> None:
        self.git('update-index', '--add', '--cacheinfo', f'160000,{commit},{path}')

    def test_range_passes_over_submodule_commits(self) -> None:
        # Range mode with data crashed reading a submodule entry, whose commit is in another repository.
        self.gitlink('thirdparty/lib', '1' * 40)
        self.git('commit', '-q', '-m', 'Add submodule')
        self.gitlink('thirdparty/lib', '2' * 40)
        self.git('commit', '-q', '-m', 'Bump submodule')
        start = self.git('rev-parse', 'HEAD').strip()
        self.git('checkout', '-q', '-b', 'side')
        self.gitlink('thirdparty/lib', '3' * 40)
        self.git('commit', '-q', '-m', 'Side bump')
        self.git('checkout', '-q', '-')
        self.gitlink('thirdparty/lib', '4' * 40)
        self.git('commit', '-q', '-m', 'Main bump')
        subprocess.run(['git', 'merge', '-q', '--no-commit', 'side'], cwd=self.repo, capture_output=True)
        self.gitlink('thirdparty/lib', '5' * 40)
        self.git('commit', '-q', '-m', 'Merge side')
        self.assertEqual(self.run_tool('--range', f'{self.base}..HEAD'), (0, ''))
        self.gitlink('assets/icons.lod', '6' * 40)
        self.git('commit', '-q', '-m', 'Submodule at a game file path')
        code, out = self.run_tool('--range', f'{start}..HEAD')
        self.assertEqual(code, 1)
        self.assertIn('assets/icons.lod: game container, game file or save format', out)

    def test_drafted_text_is_checked(self) -> None:
        draft = self.root / 'pr-body.md'
        draft.write_text('The fix.\n\n' + '\n'.join(LINES))
        code, out = self.run_tool('--text', str(draft))
        self.assertEqual(code, 1)
        self.assertIn('pr-body.md: quotes 20 decoded game strings', out)
        draft.write_text(f'The greeting now reads "{LINES[0]}".\n')
        self.assertEqual(self.run_tool('--text', str(draft))[0], 0)


if __name__ == '__main__':
    unittest.main()
