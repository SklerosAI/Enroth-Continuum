"""Owner-local MM8 executable icon packaging; no game artwork is embedded.

The shipped MM8-Rel.exe retains an RT_GROUP_ICON named MM7_ICON. Its original dragon-head icon has a native
64px 24-bit BI_RGB frame and a one-bit transparency mask. Decode only that bounded format, preserve its pixels,
and package the resulting 64px RGBA PNG in an icp6 ICNS chunk. No resizing, Pillow or external converter is used.
"""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import plistlib
import struct
import zlib

NATIVE_EXE_NAME = "MM8-Rel.exe"
GROUP_NAME = "MM7_ICON"
LANGUAGE = 1033
MAX_EXE_BYTES = 64 * 1024 * 1024
MAX_ICON_BYTES = 4 * 1024 * 1024
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
NATIVE_SIZE = 64


def default_icon_source(environment: dict[str, str] | None = None) -> Path | None:
    environment = os.environ if environment is None else environment
    root = environment.get("OPENENROTH_MM8_PATH")
    if not root:
        return None
    directory = Path(root).expanduser()
    return directory / NATIVE_EXE_NAME if directory.is_dir() else None


class _IconResources:
    """Reads only the selected icon group and its linked frames, bounded by their PE section and directory."""
    def __init__(self, data: bytes):
        self.data = data
        if not 256 <= len(data) <= MAX_EXE_BYTES or data[:2] != b"MZ":
            raise ValueError("Expected a bounded MM8 PE executable")
        pe = self.unpack("<I", 60)[0]
        if self.read(pe, 4) != b"PE\0\0":
            raise ValueError("Invalid MM8 PE signature")
        count = self.unpack("<H", pe + 6)[0]
        optional_size = self.unpack("<H", pe + 20)[0]
        optional = pe + 24
        if not 1 <= count <= 64 or optional_size < 120 or self.unpack("<H", optional)[0] != 0x10b:
            raise ValueError("Expected a bounded 32-bit MM8 PE image")
        self.read(optional, optional_size)
        if self.unpack("<I", optional + 92)[0] < 3:
            raise ValueError("Missing MM8 PE resources directory")
        self.resource_rva, self.resource_size = self.unpack("<II", optional + 112)
        self.sections = []
        for index in range(count):
            header = optional + optional_size + index * 40
            self.read(header, 40)
            _, address, raw_size, raw = self.unpack("<IIII", header + 8)
            self.read(raw, raw_size)
            self.sections.append((address, raw_size, raw))
        if not 16 <= self.resource_size <= MAX_EXE_BYTES:
            raise ValueError("Invalid MM8 PE resource directory size")
        self.resource_base = self.file_offset(self.resource_rva, self.resource_size)

    def read(self, offset: int, size: int) -> bytes:
        if offset < 0 or size < 0 or offset + size > len(self.data):
            raise ValueError("MM8 PE read exceeds the executable")
        return self.data[offset:offset + size]

    def unpack(self, pattern: str, offset: int) -> tuple:
        return struct.unpack(pattern, self.read(offset, struct.calcsize(pattern)))

    def file_offset(self, address: int, size: int) -> int:
        for start, raw_size, raw in self.sections:
            if start <= address and address + size <= start + raw_size:
                return raw + address - start
        raise ValueError("MM8 resource RVA is not wholly backed by a file section")

    def resource_read(self, offset: int, size: int) -> bytes:
        if offset < 0 or size < 0 or offset + size > self.resource_size:
            raise ValueError("MM8 resource metadata exceeds its directory")
        return self.read(self.resource_base + offset, size)

    def child(self, directory: int, wanted: int | str, expect_directory: bool) -> int:
        header = self.resource_read(directory, 16)
        named, numeric = struct.unpack_from("<HH", header, 12)
        if named + numeric > 128:
            raise ValueError("MM8 resource directory exceeds the entry limit")
        table = self.resource_read(directory + 16, (named + numeric) * 8)
        matches = []
        for index in range(named + numeric):
            name, child = struct.unpack_from("<II", table, index * 8)
            if name & 0x80000000:
                string = name & 0x7fffffff
                length = struct.unpack("<H", self.resource_read(string, 2))[0]
                if length > 128:
                    raise ValueError("MM8 resource name exceeds the length limit")
                name = self.resource_read(string + 2, length * 2).decode("utf-16le")
            if name == wanted:
                if bool(child & 0x80000000) != expect_directory:
                    raise ValueError("Unexpected MM8 icon resource tree shape")
                matches.append(child & 0x7fffffff)
        if len(matches) != 1:
            raise ValueError(f"Expected one MM8 icon resource component: {wanted}")
        return matches[0]

    def resource(self, kind: int, name: int | str) -> bytes:
        typed = self.child(0, kind, True)
        identified = self.child(typed, name, True)
        leaf = self.child(identified, LANGUAGE, False)
        address, size, _, _ = struct.unpack("<IIII", self.resource_read(leaf, 16))
        if not 1 <= size <= MAX_ICON_BYTES or address < self.resource_rva or address + size > self.resource_rva + self.resource_size:
            raise ValueError("MM8 native icon payload exceeds its resource section")
        return self.read(self.file_offset(address, size), size)


def extract_native_icon(executable: bytes) -> tuple[bytes, int]:
    """Reconstruct a single-frame ICO from the native group's best 64px frame, without changing its DIB bytes."""
    resources = _IconResources(executable)
    group = resources.resource(14, GROUP_NAME)
    if len(group) < 6:
        raise ValueError("Truncated MM8 native icon group")
    reserved, kind, count = struct.unpack_from("<HHH", group)
    if reserved or kind != 1 or not 1 <= count <= 64 or len(group) != 6 + count * 14:
        raise ValueError("Invalid MM8 native icon group")
    candidates = []
    total = 0
    for index in range(count):
        width, height, colors, unused, planes, depth, size, icon_id = struct.unpack_from("<BBBBHHIH", group, 6 + index * 14)
        payload = resources.resource(3, icon_id)
        total += size
        if unused or planes != 1 or len(payload) != size or total > MAX_ICON_BYTES:
            raise ValueError("MM8 native icon frame size disagrees with its group")
        if (width or 256, height or 256) == (NATIVE_SIZE, NATIVE_SIZE):
            candidates.append((depth, -index, colors, payload, icon_id))
    if not candidates:
        raise ValueError("MM8 icon group has no native 64px frame")
    depth, _, colors, payload, icon_id = max(candidates, key=lambda entry: entry[:2])
    if depth != 24:
        raise ValueError("MM8 original 64px icon must use its 24-bit native DIB")
    _decode_native_dib(payload)  # Reject unsupported dimensions/compression before publishing any staged bytes.
    entry = struct.pack("<BBBBHHII", NATIVE_SIZE, NATIVE_SIZE, colors, 0, 1, depth, len(payload), 22)
    return struct.pack("<HHH", 0, 1, 1) + entry + payload, icon_id


def _decode_native_dib(dib: bytes) -> bytes:
    stride = NATIVE_SIZE * 3
    mask_stride = (NATIVE_SIZE + 31) // 32 * 4
    expected_size = 40 + (stride + mask_stride) * NATIVE_SIZE
    if len(dib) != expected_size:
        raise ValueError("MM8 native DIB must contain exactly its 64px pixels and AND mask")
    header, width, height, planes, depth, compression, _, _, _, colors, _ = struct.unpack_from("<IiiHHIIiiII", dib)
    if (header, width, height, planes, depth, compression, colors) != (40, NATIVE_SIZE, 2 * NATIVE_SIZE, 1, 24, 0, 0):
        raise ValueError("Unsupported MM8 native icon DIB format")
    rgba = bytearray()
    mask = 40 + stride * NATIVE_SIZE
    for y in range(NATIVE_SIZE):
        source_y = NATIVE_SIZE - 1 - y  # DIB pixels and mask are both bottom-up.
        row = 40 + source_y * stride
        mask_row = mask + source_y * mask_stride
        for x in range(NATIVE_SIZE):
            blue, green, red = dib[row + 3 * x:row + 3 * x + 3]
            alpha = 0 if dib[mask_row + x // 8] & (0x80 >> (x % 8)) else 255
            rgba.extend((red, green, blue, alpha))
    return bytes(rgba)


def _png_chunk(kind: bytes, payload: bytes) -> bytes:
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xffffffff)


def native_ico_to_png(ico: bytes) -> bytes:
    if len(ico) < 22 or struct.unpack_from("<HHH", ico) != (0, 1, 1):
        raise ValueError("Expected a single native MM8 ICO frame")
    width, height, _, unused, planes, depth, size, offset = struct.unpack_from("<BBBBHHII", ico, 6)
    if (width, height, unused, planes, depth, offset, size) != (64, 64, 0, 1, 24, 22, len(ico) - 22):
        raise ValueError("Unexpected native MM8 ICO frame layout")
    rgba = _decode_native_dib(ico[22:])
    row_size = NATIVE_SIZE * 4
    pixels = b"".join(b"\0" + rgba[y * row_size:(y + 1) * row_size] for y in range(NATIVE_SIZE))
    header = struct.pack(">IIBBBBB", NATIVE_SIZE, NATIVE_SIZE, 8, 6, 0, 0, 0)
    return PNG_SIGNATURE + _png_chunk(b"IHDR", header) + _png_chunk(b"IDAT", zlib.compress(pixels)) + _png_chunk(b"IEND", b"")


def _validate_native_png(png: bytes) -> None:
    if not png.startswith(PNG_SIGNATURE) or len(png) > MAX_ICON_BYTES:
        raise ValueError("Expected a bounded native MM8 RGBA PNG")
    position = len(PNG_SIGNATURE)
    expected = struct.pack(">IIBBBBB", NATIVE_SIZE, NATIVE_SIZE, 8, 6, 0, 0, 0)
    chunks = []
    while position < len(png):
        if len(chunks) >= 3 or len(png) - position < 12:
            raise ValueError("Invalid MM8 PNG chunk table")
        size, kind = struct.unpack_from(">I4s", png, position)
        end = position + 12 + size
        if end > len(png):
            raise ValueError("MM8 PNG chunk exceeds the payload")
        payload = png[position + 8:position + 8 + size]
        if struct.unpack_from(">I", png, end - 4)[0] != zlib.crc32(kind + payload) & 0xffffffff:
            raise ValueError("MM8 PNG checksum failed")
        chunks.append((kind, payload))
        position = end
    if len(chunks) != 3 or chunks[0] != (b"IHDR", expected) or chunks[1][0] != b"IDAT" or chunks[2] != (b"IEND", b""):
        raise ValueError("Unexpected native MM8 PNG format")
    row_size = 1 + 4 * NATIVE_SIZE
    decoder = zlib.decompressobj()
    try:
        raw = decoder.decompress(chunks[1][1], row_size * NATIVE_SIZE + 1)
    except zlib.error as error:
        raise ValueError("Invalid native MM8 PNG compression") from error
    if len(raw) != row_size * NATIVE_SIZE or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail or any(raw[y * row_size] for y in range(NATIVE_SIZE)):
        raise ValueError("Invalid native MM8 PNG pixel data")


def wrap_icns(png: bytes) -> bytes:
    _validate_native_png(png)
    chunk = b"icp6" + struct.pack(">I", len(png) + 8) + png
    return b"icns" + struct.pack(">I", len(chunk) + 8) + chunk


def read_native_icon(source: Path) -> tuple[bytes, dict]:
    if source.name.lower() != NATIVE_EXE_NAME.lower():
        raise ValueError("Original MM8 icon source must be the owner's MM8-Rel.exe")
    with source.open("rb") as stream:
        executable = stream.read(MAX_EXE_BYTES + 1)
    ico, icon_id = extract_native_icon(executable)
    png = native_ico_to_png(ico)
    icns = wrap_icns(png)
    provenance = {"source_kind": "owner-installed-mm8-executable-icon", "source_name": source.name,
                  "source_sha256": hashlib.sha256(executable).hexdigest(), "resource_group": GROUP_NAME,
                  "resource_language": LANGUAGE, "resource_icon_id": icon_id,
                  "ico_sha256": hashlib.sha256(ico).hexdigest(), "png_sha256": hashlib.sha256(png).hexdigest(),
                  "icns_sha256": hashlib.sha256(icns).hexdigest(), "native_dimensions": [64, 64],
                  "resampled": False, "icns_chunk_type": "icp6"}
    return icns, provenance


def install_staged_mm8_icon(bundle: Path, icns: bytes, provenance: dict) -> None:
    if bundle.resolve().is_relative_to(Path("/Applications")):
        raise ValueError("Native MM8 icon installation requires a staged helper")
    info_path = bundle / "Contents/Info.plist"
    info = plistlib.loads(info_path.read_bytes())
    if bundle.name != "MM8.app" or info.get("CFBundleIdentifier") != "org.sklerosai.enrothcontinuum.mm8" or info.get("CFBundleExecutable") != "MM8":
        raise ValueError("Native MM8 icon may only modify the staged MM8 helper")
    png = icns[16:]
    if icns != wrap_icns(png) or hashlib.sha256(icns).hexdigest() != provenance.get("icns_sha256") or hashlib.sha256(png).hexdigest() != provenance.get("png_sha256"):
        raise ValueError("MM8 icon bytes disagree with their format or provenance")
    resources = bundle / "Contents/Resources"
    resources.mkdir(parents=True, exist_ok=True)
    (resources / "MM8.icns").write_bytes(icns)
    info["CFBundleIconFile"] = "MM8.icns"
    info.pop("CFBundleIconName", None)
    info_path.write_bytes(plistlib.dumps(info, sort_keys=False))
    for name in ("Assets.car", "OpenEnroth.icns", "AtlasIcon.icns"):
        (resources / name).unlink(missing_ok=True)
