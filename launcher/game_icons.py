"""Enroth Continuum's artwork icons for the Atlas and its game helpers, and local ICNS overrides.

`Icons/` holds one ICNS and its 1024px master per title. `Icons/ICON-SOURCES.json` records the artwork each one was
cut from. A staged helper gets its icon file, a matching `CFBundleIconFile` and a provenance record beside the Atlas
build records.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import plistlib
import struct

ICONS = Path(__file__).resolve().parent / "Icons"
SOURCES = ICONS / "ICON-SOURCES.json"
HELPER_IDENTITIES = {
    "MM6": "org.sklerosai.enrothcontinuum.mm6",
    "MM7": "org.sklerosai.enrothcontinuum.mm7",
    "MM8": "org.sklerosai.enrothcontinuum.mm8",
}
ARTWORK_KIND = "enroth-continuum-artwork-icon"
CUSTOM_KIND = "local-icns-file"
MAX_ICNS_BYTES = 16 * 1024 * 1024
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
# Catalogue and legacy icon files that would win over CFBundleIconFile, or that only belonged to the old icon.
COMPETING_ICONS = ("Assets.car", "OpenEnroth.icns", "AtlasIcon.icns")


def validate_icns(icns: bytes) -> list[str]:
    """Return the chunk types of a bounded, exactly sized ICNS that holds at least one PNG image."""
    if not 16 <= len(icns) <= MAX_ICNS_BYTES or icns[:4] != b"icns" or struct.unpack_from(">I", icns, 4)[0] != len(icns):
        raise ValueError("Invalid ICNS header or length")
    kinds, has_png, position = [], False, 8
    while position < len(icns):
        if len(icns) - position < 8:
            raise ValueError("Truncated ICNS chunk header")
        kind, size = struct.unpack_from(">4sI", icns, position)
        if size < 8 or position + size > len(icns):
            raise ValueError("ICNS chunk extends outside the file")
        has_png = has_png or icns[position + 8:position + 16] == PNG_SIGNATURE
        kinds.append(kind.decode("latin-1"))
        position += size
    if not has_png:
        raise ValueError("ICNS has no PNG image chunk")
    return kinds


def bundled_icon(name: str) -> tuple[bytes, dict]:
    """Return the tracked ICNS for `MM6`, `MM7`, `MM8` or `Atlas` and the provenance record for a staged bundle."""
    records = json.loads(SOURCES.read_text())
    if name not in records:
        raise ValueError(f"No tracked artwork icon for {name}")
    icns = (ICONS / f"{name}.icns").read_bytes()
    validate_icns(icns)
    record = records[name]
    if hashlib.sha256(icns).hexdigest() != record.get("icns_sha256"):
        raise ValueError(f"Tracked {name} icon differs from its recorded artwork provenance")
    return icns, {"source_kind": ARTWORK_KIND, "icon_file": f"launcher/Icons/{name}.icns", **record}


def custom_icon(path: Path) -> tuple[bytes, dict]:
    """Return a local `.icns` chosen in place of the tracked icon, with a record of its name and digest."""
    if path.suffix.lower() != ".icns":
        raise ValueError(f"Custom icon must be an .icns file: {path}")
    with path.open("rb") as stream:
        icns = stream.read(MAX_ICNS_BYTES + 1)
    validate_icns(icns)
    return icns, {"source_kind": CUSTOM_KIND, "source_name": path.name, "icns_sha256": hashlib.sha256(icns).hexdigest()}


def install_staged_icon(bundle: Path, title: str, icns: bytes, provenance: dict) -> None:
    """Write `<title>.icns` into the staged title helper, select it in Info.plist and drop competing icon files."""
    if bundle.resolve().is_relative_to(Path("/Applications")):
        raise ValueError("Icons are only installed into a staged helper")
    info_path = bundle / "Contents/Info.plist"
    info = plistlib.loads(info_path.read_bytes())
    if (title not in HELPER_IDENTITIES or bundle.name != f"{title}.app" or
            info.get("CFBundleIdentifier") != HELPER_IDENTITIES[title] or info.get("CFBundleExecutable") != title):
        raise ValueError(f"{title} icon may only modify the staged {title} helper")
    validate_icns(icns)
    if hashlib.sha256(icns).hexdigest() != provenance.get("icns_sha256"):
        raise ValueError(f"{title} icon bytes disagree with their provenance")
    resources = bundle / "Contents/Resources"
    resources.mkdir(parents=True, exist_ok=True)
    for name in COMPETING_ICONS:
        (resources / name).unlink(missing_ok=True)
    (resources / f"{title}.icns").write_bytes(icns)
    info["CFBundleIconFile"] = f"{title}.icns"
    info.pop("CFBundleIconName", None)  # A catalogue icon name overrides CFBundleIconFile on macOS 26.
    info_path.write_bytes(plistlib.dumps(info, sort_keys=False))


def verify_recorded_icon(name: str, icns: bytes, record: dict) -> None:
    """Raise ValueError unless an installed artwork or custom icon matches its `*-ICON-SOURCE.json` record."""
    kind = record.get("source_kind")
    if kind == ARTWORK_KIND:
        expected, expected_record = bundled_icon(name)
        if icns != expected or record != expected_record:
            raise ValueError(f"{name} icon differs from the tracked artwork icon")
    elif kind == CUSTOM_KIND:
        validate_icns(icns)
        if hashlib.sha256(icns).hexdigest() != record.get("icns_sha256"):
            raise ValueError(f"{name} icon differs from its recorded custom icon")
    else:
        raise ValueError(f"{name} icon record has no artwork or custom provenance")
