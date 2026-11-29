"""Local packaging of an owner's native MM6 icon; contains no game artwork.

The 256px PNG is copied verbatim from the installed GOG ICO into an ic08 ICNS chunk.
Only staged MM6 helpers are changed. Public builders without owned MM6 data keep their existing icon.
"""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import plistlib
import struct
import zlib

GOG_ICON_NAME = "goggame-1207661253.ico"
MAX_ICO_BYTES = 4 * 1024 * 1024
MAX_ICON_ENTRIES = 64
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def default_icon_source(environment: dict[str, str] | None = None) -> Path | None:
    environment = os.environ if environment is None else environment
    root = environment.get("OPENENROTH_MM6_PATH")
    if not root:
        return None
    directory = Path(root).expanduser()
    return directory / GOG_ICON_NAME if directory.is_dir() else None


def _png_dimensions(data: bytes) -> tuple[int, int]:
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("MM6 256px ICO entry must contain a PNG")
    position = len(PNG_SIGNATURE)
    dimensions = None
    saw_data = False
    chunks = 0
    while position < len(data):
        chunks += 1
        if chunks > 128 or len(data) - position < 12:
            raise ValueError("Invalid or oversized MM6 PNG chunk table")
        size, kind = struct.unpack_from(">I4s", data, position)
        end = position + 12 + size
        if end > len(data):
            raise ValueError("MM6 PNG chunk extends beyond its ICO entry")
        payload = data[position + 8:position + 8 + size]
        expected_crc = struct.unpack_from(">I", data, end - 4)[0]
        if zlib.crc32(kind + payload) & 0xffffffff != expected_crc:
            raise ValueError("MM6 PNG chunk checksum failed")
        if dimensions is None:
            if kind != b"IHDR" or size != 13:
                raise ValueError("MM6 PNG must begin with a 13-byte IHDR")
            width, height, depth, color, compression, filtering, interlace = struct.unpack(">IIBBBBB", payload)
            if compression != 0 or filtering != 0 or interlace not in (0, 1):
                raise ValueError("Invalid MM6 PNG format")
            valid_depths = {0: (1, 2, 4, 8, 16), 2: (8, 16), 3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}
            if depth not in valid_depths.get(color, ()):
                raise ValueError("Invalid MM6 PNG color format")
            dimensions = width, height
        elif kind == b"IHDR":
            raise ValueError("MM6 PNG contains multiple headers")
        if kind == b"IDAT":
            saw_data = True
        if kind == b"IEND":
            if size or end != len(data) or not saw_data:
                raise ValueError("Invalid MM6 PNG end/data chunks")
            return dimensions
        position = end
    raise ValueError("MM6 PNG has no IEND")


def extract_256_png(ico: bytes) -> bytes:
    if len(ico) < 6 or len(ico) > MAX_ICO_BYTES:
        raise ValueError("MM6 ICO must be between 6 bytes and 4 MiB")
    reserved, kind, count = struct.unpack_from("<HHH", ico)
    directory_end = 6 + count * 16
    if reserved or kind != 1 or not 1 <= count <= MAX_ICON_ENTRIES or directory_end > len(ico):
        raise ValueError("Invalid MM6 ICO header/directory")
    candidates = []
    for index in range(count):
        width, height, colors, entry_reserved, planes, depth, size, offset = struct.unpack_from("<BBBBHHII", ico, 6 + index * 16)
        if entry_reserved or not size or offset < directory_end or offset + size > len(ico):
            raise ValueError("MM6 ICO entry extends outside its payload")
        if (width or 256, height or 256) == (256, 256):
            png = ico[offset:offset + size]
            if not png.startswith(PNG_SIGNATURE):
                continue  # An ICO may also carry a legacy 256px DIB beside its native PNG.
            if _png_dimensions(png) != (256, 256):
                raise ValueError("MM6 ICO directory and PNG dimensions disagree")
            candidates.append((depth, index, png))
    if not candidates:
        raise ValueError("MM6 ICO has no native 256px PNG entry")
    return max(candidates, key=lambda candidate: (candidate[0], -candidate[1]))[2]


def wrap_icns(png: bytes) -> bytes:
    if len(png) > MAX_ICO_BYTES or _png_dimensions(png) != (256, 256):
        raise ValueError("MM6 ICNS requires a bounded native 256px PNG")
    chunk = b"ic08" + struct.pack(">I", 8 + len(png)) + png
    return b"icns" + struct.pack(">I", 8 + len(chunk)) + chunk


def read_native_icon(source: Path) -> tuple[bytes, dict]:
    with source.open("rb") as stream:
        ico = stream.read(MAX_ICO_BYTES + 1)
    png = extract_256_png(ico)
    icns = wrap_icns(png)
    provenance = {"source_kind": "owner-installed-mm6-gog-icon", "source_name": source.name,
                  "source_sha256": hashlib.sha256(ico).hexdigest(), "png_sha256": hashlib.sha256(png).hexdigest(),
                  "icns_sha256": hashlib.sha256(icns).hexdigest(), "native_dimensions": [256, 256],
                  "png_copied_verbatim": True, "icns_chunk_type": "ic08"}
    return icns, provenance


def install_staged_mm6_icon(bundle: Path, icns: bytes, provenance: dict) -> None:
    info_path = bundle / "Contents/Info.plist"
    info = plistlib.loads(info_path.read_bytes())
    if bundle.name != "MM6.app" or info.get("CFBundleIdentifier") != "org.sklerosai.enrothcontinuum.mm6" or info.get("CFBundleExecutable") != "MM6":
        raise ValueError("Native MM6 icon may only modify the staged MM6 helper")
    if icns[:4] != b"icns" or len(icns) < 16 or struct.unpack_from(">I", icns, 4)[0] != len(icns):
        raise ValueError("Invalid generated MM6 ICNS")
    if hashlib.sha256(icns).hexdigest() != provenance.get("icns_sha256"):
        raise ValueError("MM6 icon provenance differs from generated bytes")
    resources = bundle / "Contents/Resources"
    resources.mkdir(parents=True, exist_ok=True)
    (resources / "MM6.icns").write_bytes(icns)
    info["CFBundleIconFile"] = "MM6.icns"
    info.pop("CFBundleIconName", None)
    info_path.write_bytes(plistlib.dumps(info, sort_keys=False))
    # Tahoe's compiled catalog overrides legacy .icns selection. Remove only this staged helper's old artwork.
    for name in ("Assets.car", "OpenEnroth.icns"):
        (resources / name).unlink(missing_ok=True)
