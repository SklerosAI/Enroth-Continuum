import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from mm8_resource_ledger import LANGUAGE_HEADER_SIZE, Lod


class LanguageDirectoryTest(unittest.TestCase):
    def test_duplicate_names_keep_their_own_payloads_in_the_census(self):
        name = b'synthetic-shared-directory-key.txt'
        first = name.ljust(LANGUAGE_HEADER_SIZE, b'\0') + b'first'
        second = b'short'
        index_size = 2 * 76
        archive = (b'LOD\0MMVIII'.ljust(172, b'\0') + struct.pack('<I', 1)).ljust(256, b'\0')
        archive += struct.pack('<16sIIIHH', b'language', 288, index_size + len(first) + len(second), 0, 2, 0)
        archive += struct.pack('<64sIII', name, index_size, len(first), 0)
        archive += struct.pack('<64sIII', name.upper(), index_size + len(first), len(second), 0)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'synthetic.lod'
            path.write_bytes(archive + first + second)
            lod = Lod(path)

        self.assertEqual(lod.raw(name.decode()), first)
        self.assertEqual(lod.normalized(name.decode())[:16], name[:15] + b'\0')
        self.assertEqual(lod.raw_entry(lod.entries[1]), second)
        with self.assertRaisesRegex(ValueError, 'Short MM8 language payload header'):
            lod.normalize_entry(lod.raw_entry(lod.entries[1]))
