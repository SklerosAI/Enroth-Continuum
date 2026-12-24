"""Tracked artwork icons, custom ICNS checks and staged helper icon installation, without game data."""

import hashlib
import json
from pathlib import Path
import plistlib
import struct
import sys
import tempfile
import unittest
from unittest import mock


with mock.patch.object(sys, "path", [str(Path(__file__).resolve().parents[1])] + sys.path):
    import game_icons


def icns(*chunks):
    body = b"".join(kind + struct.pack(">I", len(payload) + 8) + payload for kind, payload in chunks)
    return b"icns" + struct.pack(">I", len(body) + 8) + body


PNG_ICNS = icns((b"ic10", game_icons.PNG_SIGNATURE + b"pixels"))


def helper(root, title, identity=None):
    bundle = root / f"{title}.app"
    (bundle / "Contents/Resources").mkdir(parents=True)
    (bundle / "Contents/Info.plist").write_bytes(plistlib.dumps({
        "CFBundleIdentifier": identity or game_icons.HELPER_IDENTITIES.get(title, "other"), "CFBundleExecutable": title,
        "CFBundleIconFile": "AtlasIcon", "CFBundleIconName": "OpenEnroth", "OtherSetting": "keep"}))
    for name in (*game_icons.COMPETING_ICONS, "unrelated"):
        (bundle / "Contents/Resources" / name).write_bytes(name.encode())
    return bundle


class GameIcons(unittest.TestCase):
    def test_tracked_icons_match_their_recorded_masters_and_artwork(self):
        # Every tracked icon is a valid ICNS whose bytes and 1024px master match ICON-SOURCES.json
        records = json.loads(game_icons.SOURCES.read_text())
        self.assertEqual(set(records), {"MM6", "MM7", "MM8", "Atlas"})
        for name, record in records.items():
            with self.subTest(name=name):
                data, provenance = game_icons.bundled_icon(name)
                self.assertIn("ic10", game_icons.validate_icns(data))
                master = (game_icons.ICONS / f"{name}.png").read_bytes()
                self.assertEqual(hashlib.sha256(master).hexdigest(), record["master_png_sha256"])
                self.assertEqual(master[16:24], struct.pack(">II", 1024, 1024))
                self.assertEqual(provenance["source_kind"], game_icons.ARTWORK_KIND)
                self.assertEqual(len(record["artwork"]), 3 if name == "Atlas" else 1)
                self.assertEqual({len(source["crop"]) for source in record["artwork"]}, {4})

    def test_invalid_icns_is_refused(self):
        for data in (b"", b"icns" + struct.pack(">I", 99) + bytes(8), PNG_ICNS + b"tail",
                     icns((b"is32", b"rle pixels")),
                     b"icns" + struct.pack(">I", 20) + b"ic10" + struct.pack(">I", 4) + bytes(4)):
            with self.subTest(data=data[:24]), self.assertRaises(ValueError):
                game_icons.validate_icns(data)

    def test_custom_icon_records_its_name_and_digest(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Chosen.icns"
            path.write_bytes(PNG_ICNS)
            self.assertEqual(game_icons.custom_icon(path), (PNG_ICNS, {
                "source_kind": game_icons.CUSTOM_KIND, "source_name": "Chosen.icns", "icns_sha256": hashlib.sha256(PNG_ICNS).hexdigest()}))
            png = Path(directory) / "Chosen.png"
            png.write_bytes(PNG_ICNS)
            with self.assertRaises(ValueError):
                game_icons.custom_icon(png)

    def test_install_selects_the_title_icon_and_drops_competing_icons(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data, provenance = game_icons.bundled_icon("MM7")
            bundle = helper(root, "MM7")
            game_icons.install_staged_icon(bundle, "MM7", data, provenance)
            self.assertEqual(plistlib.loads((bundle / "Contents/Info.plist").read_bytes()), {
                "CFBundleIdentifier": "org.sklerosai.enrothcontinuum.mm7", "CFBundleExecutable": "MM7",
                "CFBundleIconFile": "MM7.icns", "OtherSetting": "keep"})
            self.assertEqual(sorted(path.name for path in (bundle / "Contents/Resources").iterdir()), ["MM7.icns", "unrelated"])
            self.assertEqual((bundle / "Contents/Resources/MM7.icns").read_bytes(), data)

    def test_install_refuses_other_bundles_installed_apps_and_mismatched_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data, provenance = game_icons.bundled_icon("MM6")
            for bundle, title in ((helper(root / "a", "MM7"), "MM6"), (helper(root / "b", "MM6", "org.example.mm6"), "MM6"),
                                  (helper(root / "c", "OpenEnroth"), "OpenEnroth")):
                with self.subTest(bundle=bundle), self.assertRaises(ValueError):
                    game_icons.install_staged_icon(bundle, title, data, provenance)
                self.assertEqual((bundle / "Contents/Resources/AtlasIcon.icns").read_bytes(), b"AtlasIcon.icns")
            with self.assertRaises(ValueError):
                game_icons.install_staged_icon(Path("/Applications/MM6.app"), "MM6", data, provenance)
            bundle = helper(root / "d", "MM6")
            with self.assertRaises(ValueError):
                game_icons.install_staged_icon(bundle, "MM6", PNG_ICNS, provenance)
            self.assertFalse((bundle / "Contents/Resources/MM6.icns").exists())

    def test_recorded_icons_are_checked_against_their_kind(self):
        data, provenance = game_icons.bundled_icon("MM8")
        game_icons.verify_recorded_icon("MM8", data, provenance)
        custom = {"source_kind": game_icons.CUSTOM_KIND, "source_name": "x.icns", "icns_sha256": hashlib.sha256(PNG_ICNS).hexdigest()}
        game_icons.verify_recorded_icon("MM8", PNG_ICNS, custom)
        for icon, record in ((PNG_ICNS, provenance), (data, {**provenance, "icon_file": "elsewhere"}), (data, custom),
                             (data, {"source_kind": "owner-installed-mm8-executable-icon"})):
            with self.subTest(record=record.get("source_kind")), self.assertRaises(ValueError):
                game_icons.verify_recorded_icon("MM8", icon, record)


if __name__ == "__main__":
    unittest.main()
