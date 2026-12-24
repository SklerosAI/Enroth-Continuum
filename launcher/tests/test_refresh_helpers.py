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
ARTWORK_ICONS = {name: refresh.bundled_icon(name) for name in ("MM6", "MM7", "MM8", "Atlas")}


def icns(payload=b"custom"):
    png = b"\x89PNG\r\n\x1a\n" + payload
    chunk = b"ic10" + struct.pack(">I", len(png) + 8) + png
    return b"icns" + struct.pack(">I", len(chunk) + 8) + chunk


def macho(code=b"A" * 32, signature=b"S" * 16):
    header = struct.pack("<8I", 0xFEEDFACF, 0x0100000C, 0, 2, 1, 16, 0, 0)
    return header + struct.pack("<4I", 0x1D, 16, 80, len(signature)) + code + signature


def bundle(path, title, payload=b"old"):
    (path / "Contents/MacOS").mkdir(parents=True)
    (path / "Contents/Resources").mkdir()
    (path / "Contents/Info.plist").write_bytes(plistlib.dumps({
        "CFBundleIdentifier": CANONICAL_ATLAS_INFO["CFBundleIdentifier"] if title == "Atlas" else "org.sklerosai.enrothcontinuum." + title.lower(),
        "CFBundleExecutable": title if title != "Atlas" else "EnrothContinuum",
        "CFBundleIconFile": "AtlasIcon"}))
    (path / "Contents/MacOS" / (title if title != "Atlas" else "EnrothContinuum")).write_bytes(macho() if title == "Atlas" else payload)
    (path / "Contents/Resources/unchanged").write_bytes(payload)
    (path / "Contents/Resources/AtlasIcon.icns").write_bytes(b"compass")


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

    def helper_icon(self, title, root=None):
        resources = (root or self.output) / f"Contents/Helpers/{title}.app/Contents/Resources"
        info = plistlib.loads((resources.parent / "Info.plist").read_bytes())
        record = (root or self.output) / f"Contents/Resources/Helpers/{title}-ICON-SOURCE.json"
        return (info["CFBundleIconFile"], (resources / f"{title}.icns").read_bytes() if (resources / f"{title}.icns").exists() else None,
                (resources / "AtlasIcon.icns").exists(), json.loads(record.read_text()) if record.exists() else None)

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
        self.assertEqual(self.helper_icon("MM6"), ("MM6.icns", ARTWORK_ICONS["MM6"][0], False, ARTWORK_ICONS["MM6"][1]))
        self.assertEqual(result["icon_sha256"], {"MM6": ARTWORK_ICONS["MM6"][1]["icns_sha256"]})
        self.assertEqual((self.output / refresh.ATLAS_ICON).read_bytes(), b"compass")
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
        # Retaining icons keeps the recorded native MM6 icon without reading the private MM6 installation
        resources = self.source / "Contents/Helpers/MM6.app/Contents/Resources"
        (resources / "MM6.icns").write_bytes(icns(b"owner icon"))
        record = self.source / "Contents/Resources/Helpers/MM6-ICON-SOURCE.json"
        provenance = {"source_kind": "owner-installed-mm6-gog-icon", "icns_sha256": refresh.sha256(resources / "MM6.icns")}
        record.write_text(json.dumps(provenance))
        with mock.patch.object(refresh, "read_native_icon") as native:
            result = self.stage(retain_icons=True)
        native.assert_not_called()
        self.assertEqual(self.helper_icon("MM6"), ("MM6.icns", icns(b"owner icon"), False, provenance))
        self.assertNotIn(record.relative_to(self.source).as_posix(), result["changed"])

    def test_retained_helper_without_icon_record_keeps_its_own_icon(self):
        # Retaining icons leaves a replaced helper's own icon when the Atlas has no record for it
        self.stage(retain_icons=True)
        self.assertEqual(self.helper_icon("MM6"), ("AtlasIcon", None, True, None))

    def test_custom_icns_wins_over_the_tracked_artwork(self):
        # A chosen local .icns replaces the tracked artwork icon and records its own digest
        custom = self.root / "chosen.icns"
        custom.write_bytes(icns())
        result = self.stage(custom_icons={"MM6": custom})
        record = {"source_kind": "local-icns-file", "source_name": "chosen.icns", "icns_sha256": refresh.sha256(custom)}
        self.assertEqual(self.helper_icon("MM6"), ("MM6.icns", icns(), False, record))
        self.assertEqual(result["icon_sha256"], {"MM6": record["icns_sha256"]})
        custom.write_bytes(b"not an icon")
        for overrides in ({"custom_icons": {"MM6": custom}, "output": self.root / "bad/Atlas.app", "receipt": self.root / "bad.json"},
                          {"custom_icons": {"MM7": custom}, "output": self.root / "other/Atlas.app", "receipt": self.root / "other.json"}):
            with self.subTest(overrides=overrides), self.assertRaises(ValueError):
                self.stage(**overrides)
            self.assertFalse(overrides["output"].exists())

    def test_restyled_helpers_and_atlas_change_only_their_icons(self):
        # Restyling keeps every helper binary and build record and changes only the icons, their records and the seal
        before = refresh.manifest(self.source)
        result = self.stage(helpers={}, build_infos={}, restyled={"MM6", "MM7", "MM8"}, atlas_icon=True)
        self.assertEqual(refresh.manifest(self.source), before)
        self.assertEqual(result["restyled"], ["MM6", "MM7", "MM8"])
        for title in ("MM6", "MM7", "MM8"):
            self.assertEqual(self.helper_icon(title), (f"{title}.icns", ARTWORK_ICONS[title][0], False, ARTWORK_ICONS[title][1]))
            self.assertEqual((self.output / f"Contents/Helpers/{title}.app/Contents/MacOS/{title}").read_bytes(), b"old")
            self.assertEqual((self.output / f"Contents/Resources/Helpers/{title}-BUILD-INFO.txt").read_text(), "old")
        self.assertEqual((self.output / refresh.ATLAS_ICON).read_bytes(), ARTWORK_ICONS["Atlas"][0])
        self.assertEqual(json.loads((self.output / refresh.ATLAS_ICON_RECORD).read_text()), ARTWORK_ICONS["Atlas"][1])
        self.assertTrue(all(name.startswith(("Contents/Helpers/", "Contents/_CodeSignature")) or name in {
            refresh.ATLAS_ICON, refresh.ATLAS_ICON_RECORD, *(f"Contents/Resources/Helpers/{t}-ICON-SOURCE.json" for t in ("MM6", "MM7", "MM8"))}
            for name in result["changed"]))

    def test_restyle_and_replacement_of_one_title_is_refused(self):
        # A title is either replaced with a new helper or restyled in place, never both
        with self.assertRaises(ValueError):
            self.stage(restyled={"MM6"})
        with self.assertRaises(ValueError):
            self.stage(helpers={}, build_infos={}, restyled={"OpenEnroth"})
        self.assertFalse(self.output.exists())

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
                     "Contents/Resources/Helpers/MM6-ICON-SOURCE.json", refresh.ATLAS_ICON, refresh.ATLAS_ICON_RECORD):
            with self.subTest(path=name), self.assertRaisesRegex(ValueError, "Unexpected"):
                refresh.validate_delta({name: {"sha256": "old"}}, {name: {"sha256": "new"}}, {"MM6"}, set(), macho(), macho())
        for name in (refresh.ATLAS_ICON, refresh.ATLAS_ICON_RECORD):
            self.assertEqual(refresh.validate_delta({}, {name: {"sha256": "new"}}, set(), set(), macho(), macho(), atlas_icon=True), [name])

    def test_manifest_records_modes_and_rejects_links(self):
        first = refresh.manifest(self.helper)
        (self.helper / "Contents/MacOS/MM6").chmod(0o755)
        self.assertNotEqual(first, refresh.manifest(self.helper))
        (self.helper / "linked").symlink_to(self.record)
        with self.assertRaises(ValueError):
            refresh.manifest(self.helper)


if __name__ == "__main__":
    unittest.main()
