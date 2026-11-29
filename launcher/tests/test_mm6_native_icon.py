"""Synthetic format fixtures only: no proprietary MM6 artwork or installation required."""
import hashlib
import importlib.util
from pathlib import Path
import plistlib
import struct
import tempfile
import unittest
import zlib

spec = importlib.util.spec_from_file_location("mm6_native_icon", Path(__file__).resolve().parents[1] / "mm6_native_icon.py")
icon = importlib.util.module_from_spec(spec)
spec.loader.exec_module(icon)


def chunk(kind, value):
    return struct.pack(">I", len(value)) + kind + value + struct.pack(">I", zlib.crc32(kind + value) & 0xffffffff)


def png(width=256, height=256):
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    pixels = (b"\x00" + bytes(width * 4)) * height
    return icon.PNG_SIGNATURE + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(pixels)) + chunk(b"IEND", b"")


def ico(payload=None, width=0, height=0):
    payload = png() if payload is None else payload
    return struct.pack("<HHHBBBBHHII", 0, 1, 1, width, height, 0, 0, 1, 32, len(payload), 22) + payload


class NativeMM6Icon(unittest.TestCase):
    def test_png_bytes_are_verbatim_and_icns_lengths_exact(self):
        payload = png()
        self.assertEqual(icon.extract_256_png(ico(payload)), payload)
        wrapped = icon.wrap_icns(payload)
        self.assertEqual(wrapped[:4], b"icns")
        self.assertEqual(struct.unpack_from(">I", wrapped, 4)[0], len(wrapped))
        self.assertEqual(wrapped[8:12], b"ic08")
        self.assertEqual(struct.unpack_from(">I", wrapped, 12)[0], len(payload) + 8)
        self.assertEqual(wrapped[16:], payload)

    def test_best_256_png_is_selected_among_legacy_and_lower_depth_entries(self):
        first = png()
        second = first[:33] + chunk(b"tEXt", b"synthetic fixture") + first[33:]
        entries = [(32, 32, 8, b"legacy DIB"), (0, 0, 32, b"legacy 256 DIB"),
                   (0, 0, 8, first), (0, 0, 32, second)]
        position = 6 + 16 * len(entries)
        headers = []
        payloads = []
        for width, height, depth, payload in entries:
            headers.append(struct.pack("<BBBBHHII", width, height, 0, 0, 1, depth, len(payload), position))
            payloads.append(payload)
            position += len(payload)
        container = struct.pack("<HHH", 0, 1, len(entries)) + b"".join(headers + payloads)
        self.assertEqual(icon.extract_256_png(container), second)

    def test_malformed_inputs_are_refused(self):
        valid = ico()
        corrupt_crc = bytearray(valid)
        corrupt_crc[-1] ^= 1
        wrong_type = bytearray(valid)
        struct.pack_into("<H", wrong_type, 2, 2)
        bad_offset = bytearray(valid)
        struct.pack_into("<I", bad_offset, 18, len(valid))
        bad_count = bytearray(valid)
        struct.pack_into("<H", bad_count, 4, 65)
        bad_payloads = [b"", valid[:5], valid[:21], bytes(corrupt_crc), bytes(wrong_type), bytes(bad_offset),
                        bytes(bad_count), ico(png(128, 128)), ico(b"not a PNG"), ico(png() + b"junk"),
                        ico(width=32, height=32), bytes(icon.MAX_ICO_BYTES + 1)]
        for value in bad_payloads:
            with self.subTest(size=len(value)), self.assertRaises(ValueError):
                icon.extract_256_png(value)

    def test_default_absence_and_explicit_invalid_source(self):
        self.assertIsNone(icon.default_icon_source({}))
        self.assertIsNone(icon.default_icon_source({"OPENENROTH_MM6_PATH": "/does/not/exist"}))
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            expected = root / icon.GOG_ICON_NAME
            self.assertEqual(icon.default_icon_source({"OPENENROTH_MM6_PATH": str(root)}), expected)
            with self.assertRaises(FileNotFoundError):
                icon.read_native_icon(expected)

    def test_install_changes_only_staged_mm6_resources_and_icon_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / icon.GOG_ICON_NAME
            source.write_bytes(ico())
            before = source.read_bytes()
            data, provenance = icon.read_native_icon(source)
            bundle = root / "MM6.app"
            resources = bundle / "Contents/Resources"
            resources.mkdir(parents=True)
            info = {"CFBundleIdentifier": "org.sklerosai.enrothcontinuum.mm6", "CFBundleExecutable": "MM6",
                    "CFBundleIconFile": "OpenEnroth", "CFBundleIconName": "OpenEnroth", "OtherSetting": "preserve"}
            info_path = bundle / "Contents/Info.plist"
            info_path.write_bytes(plistlib.dumps(info))
            for name in ("Assets.car", "OpenEnroth.icns", "unrelated"):
                (resources / name).write_bytes(name.encode())
            other = root / "MM7.app"
            other.mkdir()
            (other / "unchanged").write_bytes(b"MM7 sentinel")
            atlas = root / "AtlasIcon.icns"
            atlas.write_bytes(b"Atlas sentinel")
            icon.install_staged_mm6_icon(bundle, data, provenance)
            result = plistlib.loads(info_path.read_bytes())
            self.assertEqual(result.pop("CFBundleIconFile"), "MM6.icns")
            self.assertNotIn("CFBundleIconName", result)
            self.assertEqual(result, {key: value for key, value in info.items() if key not in ("CFBundleIconFile", "CFBundleIconName")})
            self.assertEqual((resources / "MM6.icns").read_bytes(), data)
            self.assertEqual(hashlib.sha256(data).hexdigest(), provenance["icns_sha256"])
            self.assertFalse((resources / "Assets.car").exists())
            self.assertFalse((resources / "OpenEnroth.icns").exists())
            self.assertEqual((resources / "unrelated").read_bytes(), b"unrelated")
            self.assertEqual(source.read_bytes(), before)
            self.assertEqual((other / "unchanged").read_bytes(), b"MM7 sentinel")
            self.assertEqual(atlas.read_bytes(), b"Atlas sentinel")
            with self.assertRaises(ValueError):
                icon.install_staged_mm6_icon(bundle, data + b"junk", provenance)
            info["CFBundleIdentifier"] = "org.sklerosai.enrothcontinuum.mm7"
            info_path.write_bytes(plistlib.dumps(info))
            with self.assertRaises(ValueError):
                icon.install_staged_mm6_icon(bundle, data, provenance)


if __name__ == "__main__":
    unittest.main()
