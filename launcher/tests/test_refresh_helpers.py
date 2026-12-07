"""Synthetic staging and mutation-boundary checks, without game data or game processes."""

import importlib.util
import json
from pathlib import Path
import plistlib
import struct
import sys
import tempfile
import unittest
from unittest import mock


sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
spec = importlib.util.spec_from_file_location("refresh_helpers", Path(__file__).resolve().parents[1] / "refresh_helpers.py")
refresh = importlib.util.module_from_spec(spec)
spec.loader.exec_module(refresh)
CANONICAL_ATLAS_INFO = plistlib.loads((Path(__file__).resolve().parents[1] / "Info.plist").read_bytes())


def macho(code=b"A" * 32, signature=b"S" * 16):
    header = struct.pack("<8I", 0xFEEDFACF, 0x0100000C, 0, 2, 1, 16, 0, 0)
    return header + struct.pack("<4I", 0x1D, 16, 80, len(signature)) + code + signature


def bundle(path, title, payload=b"old"):
    (path / "Contents/MacOS").mkdir(parents=True)
    (path / "Contents/Resources").mkdir()
    (path / "Contents/Info.plist").write_bytes(plistlib.dumps({
        "CFBundleIdentifier": CANONICAL_ATLAS_INFO["CFBundleIdentifier"] if title == "Atlas" else "org.sklerosai.enrothcontinuum." + title.lower(),
        "CFBundleExecutable": title if title != "Atlas" else "EnrothContinuum"}))
    (path / "Contents/MacOS" / (title if title != "Atlas" else "EnrothContinuum")).write_bytes(macho() if title == "Atlas" else payload)
    (path / "Contents/Resources/unchanged").write_bytes(payload)


class HelperRefreshTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        self.source = self.root / "Atlas.app"
        bundle(self.source, "Atlas")
        (self.source / "Contents/Resources/Helpers").mkdir()
        for title in sorted(refresh.TITLES):
            bundle(self.source / f"Contents/Helpers/{title}.app", title)
            (self.source / f"Contents/Resources/Helpers/{title}-BUILD-INFO.txt").write_text("old")
        (self.source / "Contents/_CodeSignature").mkdir()
        (self.source / "Contents/_CodeSignature/CodeResources").write_text("old seal")
        self.helper = self.root / "MM6.app"
        bundle(self.helper, "MM6", b"new")
        self.record = self.root / "BUILD-INFO.txt"
        self.record.write_text("title: MM6\nactual_source_commit: " + "a" * 40 + "\n")
        self.output = self.root / "stage/Atlas.app"
        self.receipt = self.root / "receipt.json"

    def stage(self, **overrides):
        values = dict(source=self.source, output=self.output, helpers={"MM6": self.helper},
                      build_infos={"MM6": self.record}, icon_sources={}, receipt=self.receipt)
        values.update(overrides)
        with mock.patch.object(refresh, "run"), mock.patch.object(refresh, "verify_helper"):
            return refresh.refresh(**values)

    def test_selected_helper_changes_without_touching_atlas_or_siblings(self):
        before = refresh.manifest(self.source)
        result = self.stage()
        self.assertTrue(result["verified"])
        self.assertEqual(refresh.manifest(self.source), before)
        self.assertEqual(json.loads(self.receipt.read_text()), result)
        self.assertEqual((self.output / refresh.ATLAS_BINARY).read_bytes(), (self.source / refresh.ATLAS_BINARY).read_bytes())
        self.assertEqual((self.output / "Contents/Helpers/MM6.app/Contents/MacOS/MM6").read_bytes(), b"new")
        for title in ("MM7", "MM8"):
            self.assertEqual(refresh.manifest(self.output / f"Contents/Helpers/{title}.app"),
                             refresh.manifest(self.source / f"Contents/Helpers/{title}.app"))

    def test_atlas_identity_matches_tracked_plist_and_rejects_wrong_case(self):
        self.assertEqual(refresh.ATLAS_BUNDLE_ID, CANONICAL_ATLAS_INFO["CFBundleIdentifier"])
        path = self.source / "Contents/Info.plist"
        info = plistlib.loads(path.read_bytes())
        info["CFBundleIdentifier"] = CANONICAL_ATLAS_INFO["CFBundleIdentifier"].lower()
        path.write_bytes(plistlib.dumps(info))
        with self.assertRaisesRegex(ValueError, "canonical Atlas"):
            self.stage()
        self.assertFalse(self.output.exists())

    def test_multiple_titles_require_one_explicit_record_each(self):
        with self.assertRaises(ValueError):
            self.stage(helpers={"MM6": self.helper, "MM7": self.source / "Contents/Helpers/MM7.app"})
        record = self.root / "MM7-BUILD-INFO.txt"
        record.write_text("title: MM7\ncommit: " + "b" * 40 + "\n")
        result = self.stage(helpers={"MM6": self.helper, "MM7": self.source / "Contents/Helpers/MM7.app"},
                            build_infos={"MM6": self.record, "MM7": record})
        self.assertEqual(result["titles"], ["MM6", "MM7"])

    def test_unknown_titles_and_mismatched_records_are_refused(self):
        with self.assertRaises(ValueError):
            self.stage(helpers={"OpenEnroth": self.helper})
        self.record.write_text("title: MM7\ncommit: " + "a" * 40 + "\n")
        with self.assertRaisesRegex(ValueError, "title-matched"):
            self.stage()
        self.assertFalse(self.output.exists())

    def test_live_outputs_and_input_overlap_are_refused(self):
        for path in (Path("/Applications/Atlas.app"), Path.home() / "Applications/Atlas.app", self.source / "stage.app"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.stage(output=path)
        with self.assertRaises(ValueError):
            self.stage(receipt=self.source / "receipt.json")
        self.assertFalse(self.output.exists())

    def test_linked_paths_and_bundle_payloads_are_refused(self):
        alias = self.root / "alias"
        alias.symlink_to(self.source, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, "Linked"):
            self.stage(source=alias)
        (self.helper / "Contents/Resources/link").symlink_to(self.record)
        with self.assertRaisesRegex(ValueError, "link or special"):
            self.stage()

    def test_existing_stage_is_preserved(self):
        self.output.mkdir(parents=True)
        sentinel = self.output / "sentinel"
        sentinel.write_text("keep")
        with self.assertRaises(ValueError):
            self.stage()
        self.assertEqual(sentinel.read_text(), "keep")

    def test_existing_native_icon_is_retained_without_reading_private_sources(self):
        resources = self.source / "Contents/Helpers/MM6.app/Contents/Resources"
        (resources / "MM6.icns").write_bytes(b"owner icon")
        record = self.source / "Contents/Resources/Helpers/MM6-ICON-SOURCE.json"
        record.write_text('{"source": "retained private provenance"}')
        with mock.patch.object(refresh, "install_staged_mm6_icon") as install:
            result = self.stage()
        install.assert_called_once()
        self.assertEqual(install.call_args.args[1:], (b"owner icon", {"source": "retained private provenance"}))
        self.assertEqual((self.output / record.relative_to(self.source)).read_bytes(), record.read_bytes())
        self.assertNotIn(record.relative_to(self.source).as_posix(), result["changed"])

    def test_only_parent_signature_blob_can_change_in_atlas_binary(self):
        before = {refresh.ATLAS_BINARY: {"sha256": "before"}}
        after = {refresh.ATLAS_BINARY: {"sha256": "after"}}
        self.assertEqual(refresh.validate_delta(before, after, {"MM6"}, set(), macho(), macho(signature=b"T" * 16)), [refresh.ATLAS_BINARY])
        with self.assertRaisesRegex(ValueError, "outside"):
            refresh.validate_delta(before, after, {"MM6"}, set(), macho(), macho(code=b"B" * 32))
        with self.assertRaises(ValueError):
            refresh.signature_payload(macho() + b"unexpected tail")

    def test_unselected_resources_siblings_and_icon_records_cannot_change(self):
        for name in ("Contents/Resources/Atlas/index.html", "Contents/Helpers/MM7.app/Contents/MacOS/MM7",
                     "Contents/Resources/Helpers/MM6-ICON-SOURCE.json"):
            with self.subTest(path=name), self.assertRaisesRegex(ValueError, "Unexpected"):
                refresh.validate_delta({name: {"sha256": "old"}}, {name: {"sha256": "new"}}, {"MM6"}, set(), macho(), macho())

    def test_manifest_records_modes_and_rejects_links(self):
        first = refresh.manifest(self.helper)
        (self.helper / "Contents/MacOS/MM6").chmod(0o755)
        self.assertNotEqual(first, refresh.manifest(self.helper))
        (self.helper / "linked").symlink_to(self.record)
        with self.assertRaises(ValueError):
            refresh.manifest(self.helper)


if __name__ == "__main__":
    unittest.main()
