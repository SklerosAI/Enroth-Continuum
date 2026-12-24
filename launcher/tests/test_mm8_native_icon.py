"""Synthetic PE, DIB and staging fixtures; no proprietary executable, artwork or installation is required."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import plistlib
import shutil
import struct
import sys
import tempfile
import unittest
from unittest import mock
import zlib

LAUNCHER = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("mm8_native_icon", LAUNCHER / "mm8_native_icon.py")
icon = importlib.util.module_from_spec(spec)
spec.loader.exec_module(icon)
with mock.patch.object(sys, "path", [str(LAUNCHER)] + sys.path):
    from game_icons import bundled_icon


def dib(size=64):
    stride = ((size * 24 + 31) // 32) * 4
    mask_stride = ((size + 31) // 32) * 4
    pixels, mask = bytearray(), bytearray()
    for source_y in range(size):
        y = size - 1 - source_y
        row = b"".join(bytes((127, y, x)) for x in range(size))
        pixels.extend(row + bytes(stride - len(row)))
        bits = bytearray(mask_stride)
        for x in range(size):
            if (x, y) in ((0, 0), (size - 1, size - 1)):
                bits[x // 8] |= 0x80 >> (x % 8)
        mask.extend(bits)
    return struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 24, 0, len(pixels) + len(mask), 0, 0, 0, 0) + pixels + mask


def pe(large=None, group_override=None):
    small = dib(32)
    large = dib() if large is None else large
    group = struct.pack("<HHH", 0, 1, 2)
    for size, payload, identity in ((32, small, 1), (64, large, 2)):
        group += struct.pack("<BBBBHHIH", size, size, 0, 0, 1, 24, len(payload), identity)
    resources = {3: {1: {1033: small}, 2: {1033: large}}, 14: {"MM7_ICON": {1033: group if group_override is None else group_override}}}
    data = bytearray()

    def allocate(size):
        while len(data) % 4:
            data.append(0)
        offset = len(data)
        data.extend(bytes(size))
        return offset

    def directory(tree):
        keys = sorted(tree, key=lambda value: (not isinstance(value, str), str(value)))
        offset = allocate(16 + 8 * len(keys))
        named = sum(isinstance(key, str) for key in keys)
        struct.pack_into("<HH", data, offset + 12, named, len(keys) - named)
        for index, key in enumerate(keys):
            name = key
            if isinstance(key, str):
                value = key.encode("utf-16le")
                address = allocate(2 + len(value))
                data[address:address + 2 + len(value)] = struct.pack("<H", len(key)) + value
                name = address | 0x80000000
            child = tree[key]
            if isinstance(child, dict):
                address = directory(child) | 0x80000000
            else:
                address = allocate(16)
                payload = allocate(len(child))
                data[payload:payload + len(child)] = child
                struct.pack_into("<IIII", data, address, 0x1000 + payload, len(child), 0, 0)
            struct.pack_into("<II", data, offset + 16 + index * 8, name, address)
        return offset

    assert directory(resources) == 0
    raw_size = (len(data) + 511) // 512 * 512
    header = bytearray(512)
    header[:2] = b"MZ"
    struct.pack_into("<I", header, 60, 0x80)
    header[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", header, 0x84, 0x14c, 1, 0, 0, 0, 224, 0x102)
    optional = 0x98
    struct.pack_into("<H", header, optional, 0x10b)
    struct.pack_into("<I", header, optional + 92, 16)
    struct.pack_into("<II", header, optional + 112, 0x1000, len(data))
    section = optional + 224
    header[section:section + 8] = b".rsrc\0\0\0"
    struct.pack_into("<IIII", header, section + 8, len(data), 0x1000, raw_size, 512)
    return bytes(header + data + bytes(raw_size - len(data)))


def rgba_from_generated_png(png):
    offset, compressed = 8, bytearray()
    while offset < len(png):
        size, kind = struct.unpack_from(">I4s", png, offset)
        if kind == b"IDAT":
            compressed.extend(png[offset + 8:offset + 8 + size])
        offset += size + 12
    raw = zlib.decompress(compressed)
    return b"".join(raw[y * 257 + 1:(y + 1) * 257] for y in range(64))


def make_bundle(root, title):
    bundle = root / f"{title}.app"
    resources = bundle / "Contents/Resources"
    resources.mkdir(parents=True)
    info = {"CFBundleIdentifier": f"org.sklerosai.enrothcontinuum.{title.lower()}", "CFBundleExecutable": title,
            "CFBundleIconFile": "AtlasIcon", "CFBundleIconName": "OpenEnroth", "OtherSetting": "preserve"}
    (bundle / "Contents/Info.plist").write_bytes(plistlib.dumps(info))
    for name in ("Assets.car", "OpenEnroth.icns", "AtlasIcon.icns", "unrelated"):
        (resources / name).write_bytes(name.encode())
    return bundle


class NativeMM8Icon(unittest.TestCase):
    def test_native_group_selects_best_64_frame_without_changing_its_payload(self):
        ico, identity = icon.extract_native_icon(pe())
        self.assertEqual(identity, 2)
        self.assertEqual(struct.unpack_from("<HHH", ico), (0, 1, 1))
        self.assertEqual(struct.unpack_from("<BBBBHHII", ico, 6), (64, 64, 0, 0, 1, 24, len(dib()), 22))
        self.assertEqual(ico[22:], dib())

    def test_rgb_orientation_and_transparency_mask_are_preserved_exactly(self):
        ico, _ = icon.extract_native_icon(pe())
        png = icon.native_ico_to_png(ico)
        rgba = rgba_from_generated_png(png)
        for y in range(64):
            for x in range(64):
                offset = 4 * (y * 64 + x)
                self.assertEqual(rgba[offset:offset + 4], bytes((x, y, 127, 0 if (x, y) in ((0, 0), (63, 63)) else 255)))
        icns = icon.wrap_icns(png)
        self.assertEqual(icns[:4], b"icns")
        self.assertEqual(struct.unpack_from(">I", icns, 4)[0], len(icns))
        self.assertEqual(icns[8:12], b"icp6")
        self.assertEqual(struct.unpack_from(">I", icns, 12)[0], len(png) + 8)
        self.assertEqual(icns[16:], png)

    def test_malformed_pe_group_and_unsupported_dib_are_refused(self):
        cases = [b"", pe()[:250], pe(group_override=b"bad"), pe(group_override=struct.pack("<HHH", 0, 1, 65))]
        for offset, pattern, value in ((60, "<I", 0xffffffff), (0x86, "<H", 65), (0x98, "<H", 0x20b),
                                       (0x98 + 112, "<I", 0xffff0000), (512 + 12, "<H", 129), (512 + 24, "<I", 14)):
            value_bytes = bytearray(pe())
            struct.pack_into(pattern, value_bytes, offset, value)
            cases.append(bytes(value_bytes))
        for offset, value in ((0, 108), (4, 32), (8, 64), (16, 1), (32, 1)):
            value_bytes = bytearray(dib())
            struct.pack_into("<I", value_bytes, offset, value)
            cases.append(pe(large=bytes(value_bytes)))
        cases.append(pe(large=dib()[:-1]))
        for value in cases:
            with self.subTest(size=len(value)), self.assertRaises(ValueError):
                icon.extract_native_icon(value)

    def test_invalid_ico_png_and_icns_are_refused(self):
        ico, _ = icon.extract_native_icon(pe())
        for candidate in (b"", ico + b"junk", ico[:21], bytes(22)):
            with self.assertRaises(ValueError):
                icon.native_ico_to_png(candidate)
        png = icon.native_ico_to_png(ico)
        corrupt = bytearray(png)
        corrupt[-1] ^= 1
        header = struct.pack(">IIBBBBB", 64, 64, 8, 6, 0, 0, 0)
        compressed_payloads = (b"not zlib", zlib.compress(bytes(1000000)))
        malformed_pixels = [icon.PNG_SIGNATURE + icon._png_chunk(b"IHDR", header) + icon._png_chunk(b"IDAT", payload) + icon._png_chunk(b"IEND", b"")
                            for payload in compressed_payloads]
        for candidate in (b"", png + b"junk", png[:30], bytes(corrupt), *malformed_pixels):
            with self.assertRaises(ValueError):
                icon.wrap_icns(candidate)

    def test_absence_and_explicit_source_are_bounded_and_owner_local(self):
        self.assertIsNone(icon.default_icon_source({}))
        self.assertIsNone(icon.default_icon_source({"OPENENROTH_MM8_PATH": "/does/not/exist"}))
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / icon.NATIVE_EXE_NAME
            self.assertEqual(icon.default_icon_source({"OPENENROTH_MM8_PATH": str(root)}), source)
            with self.assertRaises(FileNotFoundError):
                icon.read_native_icon(source)
            with self.assertRaises(ValueError):
                icon.read_native_icon(root / "MM7.exe")
            source.write_bytes(pe())
            before = source.read_bytes()
            icns, provenance = icon.read_native_icon(source)
            self.assertEqual(source.read_bytes(), before)
            self.assertEqual(provenance["source_sha256"], hashlib.sha256(before).hexdigest())
            self.assertEqual(provenance["native_dimensions"], [64, 64])
            self.assertFalse(provenance["resampled"])
            self.assertEqual(provenance["icns_sha256"], hashlib.sha256(icns).hexdigest())

    def test_install_changes_only_the_staged_mm8_icon_and_plist_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / icon.NATIVE_EXE_NAME
            source.write_bytes(pe())
            icns, provenance = icon.read_native_icon(source)
            bundle = make_bundle(root, "MM8")
            siblings = [make_bundle(root, title) for title in ("MM6", "MM7")]
            before = {str(path): path.read_bytes() for sibling in siblings for path in sibling.rglob("*") if path.is_file()}
            atlas = root / "AtlasIcon.icns"
            atlas.write_bytes(b"Atlas sentinel")
            icon.install_staged_mm8_icon(bundle, icns, provenance)
            result = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
            self.assertEqual(result, {"CFBundleIdentifier": "org.sklerosai.enrothcontinuum.mm8", "CFBundleExecutable": "MM8",
                                      "CFBundleIconFile": "MM8.icns", "OtherSetting": "preserve"})
            resources = bundle / "Contents/Resources"
            self.assertEqual((resources / "MM8.icns").read_bytes(), icns)
            self.assertEqual((resources / "unrelated").read_bytes(), b"unrelated")
            for name in ("Assets.car", "OpenEnroth.icns", "AtlasIcon.icns"):
                self.assertFalse((resources / name).exists())
            for path, content in before.items():
                self.assertEqual(Path(path).read_bytes(), content)
            self.assertEqual(atlas.read_bytes(), b"Atlas sentinel")
            with self.assertRaises(ValueError):
                icon.install_staged_mm8_icon(siblings[0], icns, provenance)
            with self.assertRaises(ValueError):
                icon.install_staged_mm8_icon(Path("/Applications/MM8.app"), icns, provenance)
            with self.assertRaises(ValueError):
                icon.install_staged_mm8_icon(bundle, icns + b"junk", provenance)
            with self.assertRaises(ValueError):
                icon.install_staged_mm8_icon(bundle, icns, {**provenance, "png_sha256": "wrong"})


class AssemblerMM8Icon(unittest.TestCase):
    def test_mm8_replacement_retains_sibling_signatures_and_icon_records(self):
        with mock.patch.dict(sys.modules), mock.patch.object(sys, "path", [str(LAUNCHER)] + sys.path):
            import assemble
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            baseline = root / "installed/Enroth Continuum.app"
            helpers = {title: make_bundle(baseline / "Contents/Helpers", title) for title in ("MM6", "MM7")}
            helpers["MM8"] = make_bundle(root / "build", "MM8")
            records = baseline / "Contents/Resources/Helpers"
            records.mkdir(parents=True)
            record = records / "MM6-ICON-SOURCE.json"
            record.write_text("{}\n")
            signatures = []
            sdk, swiftc = root / "sdk", root / "swiftc"
            sdk.mkdir()
            swiftc.touch()

            def run(*args):
                if args[0] == "/usr/bin/xcrun":
                    return mock.Mock(stdout=str(sdk if args[-1] == "--show-sdk-path" else swiftc))
                if args[0] == "ditto":
                    shutil.copytree(args[1], args[2])
                if args[:2] == ("codesign", "--force"):
                    signatures.append(args[-1].name)
                return mock.Mock(stdout="")

            output = root / "staged/Enroth Continuum.app"
            with mock.patch.object(assemble, "run", side_effect=run), mock.patch.object(assemble, "verify_helper"), \
                    mock.patch.object(Path, "home", return_value=root), mock.patch.dict(os.environ, {}, clear=True), \
                    mock.patch.object(assemble, "read_native_icon") as mm6_icon_source:
                assemble.assemble(output, helpers, reuse_from=baseline)
            mm6_icon_source.assert_not_called()
            self.assertEqual(signatures, ["MM8.app", "Enroth Continuum.app"])
            self.assertEqual((output / record.relative_to(baseline)).read_bytes(), record.read_bytes())

    def test_staging_wires_only_mm8_icon_before_signing_and_writes_provenance(self):
        with mock.patch.dict(sys.modules), mock.patch.object(sys, "path", [str(LAUNCHER)] + sys.path):
            import assemble
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = root / "sources"
            helpers = {title: make_bundle(sources, title) for title in ("MM7", "MM8")}
            native_source = root / icon.NATIVE_EXE_NAME
            native_source.write_bytes(pe())
            sdk, swiftc = root / "sdk", root / "swiftc"
            sdk.mkdir()
            swiftc.touch()
            signed = []
            verified = []

            def run(*args):
                args = list(map(str, args))
                result = mock.Mock(stdout="")
                if args[:1] == ["/usr/bin/xcrun"]:
                    result.stdout = str(sdk if args[-1] == "--show-sdk-path" else swiftc)
                elif args[0] == str(swiftc):
                    Path(args[args.index("-o") + 1]).write_bytes(b"synthetic launcher; no compiler executed")
                elif args[0] == "ditto":
                    shutil.copytree(args[1], args[2])
                elif args[0] == "codesign" and "--force" in args:
                    helper = Path(args[-1])
                    if helper.name == "MM8.app":
                        info = plistlib.loads((helper / "Contents/Info.plist").read_bytes())
                        self.assertEqual(info["CFBundleIconFile"], "MM8.icns")
                        self.assertTrue((helper / "Contents/Resources/MM8.icns").is_file())
                    signed.append(helper.name)
                elif args[:2] == ["codesign", "--verify"]:
                    bundle = Path(args[-1]).name
                    self.assertIn("--strict", args)
                    self.assertIn(bundle, signed)
                    verified.append(bundle)
                return result

            output = root / "stage/Enroth Continuum.app"
            with mock.patch.object(assemble, "run", side_effect=run), mock.patch.object(assemble, "verify_helper"), \
                    mock.patch.object(Path, "home", return_value=root), mock.patch.dict(os.environ, {}, clear=True):
                assemble.assemble(output, helpers, mm8_icon_source=native_source)
            contents = output / "Contents"
            metadata = json.loads((contents / "Resources/Helpers/MM8-ICON-SOURCE.json").read_text())
            icns = (contents / "Helpers/MM8.app/Contents/Resources/MM8.icns").read_bytes()
            self.assertEqual(metadata["icns_sha256"], hashlib.sha256(icns).hexdigest())
            self.assertEqual((contents / "Helpers/MM7.app/Contents/Resources/MM7.icns").read_bytes(), bundled_icon("MM7")[0])
            self.assertFalse((contents / "Helpers/MM7.app/Contents/Resources/AtlasIcon.icns").exists())
            self.assertEqual((contents / "Resources/AtlasIcon.icns").read_bytes(), assemble.ATLAS_ICON.read_bytes())
            self.assertEqual(json.loads((contents / "Resources/AtlasIcon-SOURCE.json").read_text()), bundled_icon("Atlas")[1])
            self.assertEqual(signed, ["MM7.app", "MM8.app", "Enroth Continuum.app"])
            self.assertEqual(verified, signed)
            with self.assertRaises(ValueError):
                assemble.assemble(output, {"MM7": helpers["MM7"]}, mm8_icon_source=native_source)
            artwork_output = root / "artwork/Enroth Continuum.app"
            with mock.patch.object(assemble, "run", side_effect=run), mock.patch.object(assemble, "verify_helper"), \
                    mock.patch.object(Path, "home", return_value=root), mock.patch.dict(os.environ, {}, clear=True):
                assemble.assemble(artwork_output, helpers)
            artwork_icon, artwork_record = bundled_icon("MM8")
            self.assertEqual((artwork_output / "Contents/Helpers/MM8.app/Contents/Resources/MM8.icns").read_bytes(), artwork_icon)
            self.assertEqual(json.loads((artwork_output / "Contents/Resources/Helpers/MM8-ICON-SOURCE.json").read_text()), artwork_record)
            self.assertFalse((artwork_output / "Contents/Helpers/MM8.app/Contents/Resources/AtlasIcon.icns").exists())
            before_failure = {str(path): path.read_bytes() for path in output.rglob("*") if path.is_file()}
            native_source.write_bytes(b"invalid executable")
            with self.assertRaises(ValueError):
                assemble.assemble(output, helpers, mm8_icon_source=native_source)
            for path, content in before_failure.items():
                self.assertEqual(Path(path).read_bytes(), content)


if __name__ == "__main__":
    unittest.main()
