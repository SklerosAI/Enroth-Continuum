"""Synthetic native-alias regressions for all title pack documentation, without game data."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('pack_files', Path(__file__).resolve().parents[1] / 'art-reference-edit/pack_files.py')
pack_files = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(pack_files)


class PackDocumentationTests(unittest.TestCase):
    def test_each_title_replaces_case_colliding_readme_alias_without_touching_native(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            for title in ('mm6', 'mm7', 'mm8'):
                for index, casing in enumerate(('Readme.txt', 'README.txt', 'readme.TXT')):
                    with self.subTest(title=title, casing=casing):
                        root = base / (title + '-' + str(index))
                        root.mkdir()
                        native = base / (title + '-' + str(index) + '.original')
                        native.write_bytes(b'original native documentation\n')
                        before = native.stat()
                        (root / casing).symlink_to(native)
                        pack_files.write_pack_text(root, 'README.txt', 'optional pack documentation\n')
                        self.assertEqual(native.read_bytes(), b'original native documentation\n')
                        self.assertEqual(native.stat().st_mtime_ns, before.st_mtime_ns)
                        self.assertEqual(native.stat().st_ino, before.st_ino)
                        self.assertFalse((root / casing).is_symlink())
                        self.assertEqual((root / casing).read_text(), 'optional pack documentation\n')
                        self.assertEqual(len(list(root.iterdir())), 1)

    def test_dangling_manifest_alias_never_creates_its_native_target(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / 'pack'
            root.mkdir()
            missing_native = Path(temp) / 'native-missing.json'
            (root / 'generated-art.json').symlink_to(missing_native)
            pack_files.write_pack_text(root, 'generated-art.json', '{}\n')
            self.assertFalse(missing_native.exists())
            self.assertFalse((root / 'generated-art.json').is_symlink())
            self.assertEqual((root / 'generated-art.json').read_text(), '{}\n')

    def test_aliased_pack_directory_or_escaping_name_refuses_without_native_writes(self):
        with tempfile.TemporaryDirectory() as temp:
            native = Path(temp) / 'native'
            native.mkdir()
            alias = Path(temp) / 'alias'
            alias.symlink_to(native, target_is_directory=True)
            with self.assertRaises(ValueError):
                pack_files.write_pack_text(alias, 'README.txt', 'wrong')
            with self.assertRaises(ValueError):
                pack_files.write_pack_text(native, '../README.txt', 'wrong')
            self.assertEqual(list(native.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
