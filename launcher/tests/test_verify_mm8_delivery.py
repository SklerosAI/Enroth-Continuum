"""Exercise release receipt checks without running or building an app."""

import json
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest import mock


with mock.patch.object(sys, "path", [str(Path(__file__).resolve().parents[1])] + sys.path):
    import game_icons
    import verify_mm8_delivery as delivery


class VerifyMM8Delivery(unittest.TestCase):
    def test_receipt_detects_mutation_after_staging(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            installed = root / "installed.app"
            installed.mkdir()
            resource = installed / "resource"
            resource.write_bytes(b"verified stage")
            receipt = root / "receipt.json"
            receipt.write_text(json.dumps({"format": 1, "atlas_sha256": delivery.tree_digest(installed)}))
            with mock.patch.object(delivery, "verify_atlas"), mock.patch("builtins.print"), \
                    mock.patch.object(sys, "argv", ["verify_mm8_delivery.py", "installed", str(installed), str(receipt)]):
                delivery.main()
                resource.write_bytes(b"installed mutation")
                with self.assertRaisesRegex(ValueError, "differs from the verified staged candidate"):
                    delivery.main()

    def test_rejects_sibling_payload_and_record_changes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            before, after = root / "before.app", root / "after.app"
            for app in (before, after):
                for title in ("MM6", "MM7"):
                    helper = app / delivery.HELPERS / f"{title}.app"
                    helper.mkdir(parents=True)
                    (helper / title).write_bytes(title.encode())
                (app / delivery.RECORDS).mkdir(parents=True)
                (app / delivery.RECORDS / "MM6-ICON-SOURCE.json").write_text("{}")

            self.assertEqual(set(delivery.verify_siblings(after, before)), {"MM6", "MM7"})
            record = after / delivery.RECORDS / "MM6-ICON-SOURCE.json"
            record.unlink()
            with self.assertRaisesRegex(ValueError, "Sibling helper record changed"):
                delivery.verify_siblings(after, before)
            record.write_text("{}")

            (after / delivery.HELPERS / "MM7.app/MM7").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "Sibling helper changed"):
                delivery.verify_siblings(after, before)

    def test_rejects_version_linkage_build_record_and_icon_mismatches(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory)
            helper = app / delivery.HELPERS / "MM8.app/Contents"
            binary = helper / "MacOS/MM8"
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b"synthetic helper")
            binary.chmod(0o755)
            resources = helper / "Resources"
            resources.mkdir()
            (app / delivery.RECORDS).mkdir(parents=True)
            expected = {"version": "frozen", "commit": "frozen commit"}
            record = app / delivery.RECORDS / "MM8-BUILD-INFO.txt"
            record.write_text("version: frozen\ncommit: frozen commit\n")
            metadata = {
                "CFBundleIdentifier": "org.sklerosai.enrothcontinuum.mm8",
                "CFBundleExecutable": "MM8",
                "CFBundlePackageType": "APPL",
                "CFBundleName": "Enroth Continuum MM8",
                "CFBundleShortVersionString": "frozen",
                "CFBundleVersion": "frozen",
                "CFBundleLongVersionString": "frozen",
                "CFBundleIconFile": "MM8.icns",
                "NSHumanReadableCopyright": "OpenEnroth and Enroth Continuum contributors (LGPL-3.0-or-later)",
            }
            info = helper / "Info.plist"
            info.write_bytes(plistlib.dumps(metadata))
            icon = resources / "MM8.icns"
            icon.write_bytes(b"original icon")
            (app / delivery.RECORDS / "MM8-ICON-SOURCE.json").write_text(json.dumps({"original": True}))
            links = mock.Mock(stdout="MM8:\n /System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL (compatibility version 1.0.0)\n")

            with mock.patch.object(delivery, "read_native_icon", return_value=(b"original icon", {"original": True})), \
                    mock.patch.object(delivery, "run", side_effect=lambda command, *_: mock.Mock(stdout="arm64") if command.endswith("lipo") else links):
                self.assertEqual(delivery.verify_mm8(app, expected, Path("unused"))["metadata"], metadata)

                info.write_bytes(plistlib.dumps({**metadata, "CFBundleVersion": "stale"}))
                with self.assertRaisesRegex(ValueError, "CFBundleVersion"):
                    delivery.verify_mm8(app, expected, Path("unused"))
                info.write_bytes(plistlib.dumps(metadata))

                links.stdout += "/opt/homebrew/lib/libpng.dylib (compatibility version 1.0.0)\n"
                with self.assertRaisesRegex(ValueError, "non-system dynamic library"):
                    delivery.verify_mm8(app, expected, Path("unused"))
                links.stdout = links.stdout.split("/opt/homebrew/")[0]

                record.write_text("version: frozen\ncommit: stale\n")
                with self.assertRaisesRegex(ValueError, "frozen build: commit"):
                    delivery.verify_mm8(app, expected, Path("unused"))
                record.write_text("version: frozen\ncommit: frozen commit\n")

                icon.write_bytes(b"Atlas icon")
                with self.assertRaisesRegex(ValueError, "differs from the original executable"):
                    delivery.verify_mm8(app, expected, Path("unused"))

            # Without the original executable the tracked artwork icon must match its record
            artwork, record = game_icons.bundled_icon("MM8")
            icon.write_bytes(artwork)
            (app / delivery.RECORDS / "MM8-ICON-SOURCE.json").write_text(json.dumps(record))
            with mock.patch.object(delivery, "run", side_effect=lambda command, *_: mock.Mock(stdout="arm64") if command.endswith("lipo") else links):
                self.assertEqual(delivery.verify_mm8(app, expected, None)["metadata"], metadata)
                icon.write_bytes(artwork + b"tampered")
                with self.assertRaisesRegex(ValueError, "Invalid ICNS|tracked artwork"):
                    delivery.verify_mm8(app, expected, None)
                icon.write_bytes(b"original icon")
                (app / delivery.RECORDS / "MM8-ICON-SOURCE.json").write_text(json.dumps({"original": True}))
                with self.assertRaisesRegex(ValueError, "no artwork or custom provenance"):
                    delivery.verify_mm8(app, expected, None)


if __name__ == "__main__":
    unittest.main()
