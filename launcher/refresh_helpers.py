#!/usr/bin/env python3
"""Stage selected game helpers in an existing Atlas without recompiling Atlas."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import stat
import struct
import tempfile

from assemble import run, sha256, verify_helper
from game_icons import bundled_icon, custom_icon, install_staged_icon
from mm6_native_icon import install_staged_mm6_icon, read_native_icon
from mm8_native_icon import install_staged_mm8_icon, read_native_icon as read_mm8_native_icon


TITLES = {"MM6", "MM7", "MM8"}
ATLAS_BUNDLE_ID = "org.sklerosai.EnrothContinuum"
ATLAS_BINARY = "Contents/MacOS/EnrothContinuum"
ATLAS_ICON = "Contents/Resources/AtlasIcon.icns"
ATLAS_ICON_RECORD = "Contents/Resources/AtlasIcon-SOURCE.json"


def ordinary_path(path: Path, *, exists: bool = True) -> Path:
    path = path.expanduser().absolute()
    if ".." in path.parts:
        raise ValueError(f"Parent traversal is not supported: {path}")
    for parent in [*reversed(path.parents), path]:
        if parent.is_symlink():
            raise ValueError(f"Linked input or staging path: {parent}")
    return path.resolve(strict=exists)


def within(path: Path, directory: Path) -> bool:
    if path.is_relative_to(directory):
        return True
    if directory.exists():
        for ancestor in (path, *path.parents):
            if ancestor.exists() and ancestor.samefile(directory):
                return True
    return False


def manifest(root: Path) -> dict:
    result = {}
    for path in [root, *sorted(root.rglob("*"))]:
        mode = path.lstat().st_mode
        relative = path.relative_to(root).as_posix()
        if stat.S_ISDIR(mode):
            result[relative] = {"kind": "directory", "mode": stat.S_IMODE(mode)}
        elif stat.S_ISREG(mode):
            result[relative] = {"kind": "file", "mode": stat.S_IMODE(mode), "size": path.stat().st_size, "sha256": sha256(path)}
        else:
            raise ValueError(f"Bundle contains a link or special file: {relative}")
    return result


def signature_payload(binary: bytes) -> tuple[bytes, int, int]:
    if len(binary) < 32 or struct.unpack_from("<I", binary)[0] != 0xFEEDFACF:
        raise ValueError("Atlas must be a thin little-endian Mach-O64 executable")
    commands = struct.unpack_from("<I", binary, 16)[0]
    command_bytes = struct.unpack_from("<I", binary, 20)[0]
    limit = 32 + command_bytes
    if limit > len(binary):
        raise ValueError("Invalid Atlas Mach-O load commands")
    offset = 32
    signature = None
    for _ in range(commands):
        if offset + 8 > limit:
            raise ValueError("Truncated Atlas Mach-O load command")
        command, size = struct.unpack_from("<II", binary, offset)
        if size < 8 or offset + size > limit:
            raise ValueError("Invalid Atlas Mach-O load command size")
        if command == 0x1D:
            if size != 16 or signature is not None:
                raise ValueError("Invalid or duplicate Atlas code signature command")
            signature = struct.unpack_from("<II", binary, offset + 8)
        offset += size
    if offset != limit or signature is None:
        raise ValueError("Atlas has no bounded embedded code signature")
    start, size = signature
    if start < limit or size == 0 or start + size != len(binary):
        raise ValueError("Atlas code signature must be its final file payload")
    return binary[:start], start, size


def validate_delta(before: dict, after: dict, titles: set[str], icon_titles: set[str], old_binary: bytes, new_binary: bytes,
                   atlas_icon: bool = False) -> list[str]:
    if not (titles or atlas_icon) or not titles <= TITLES or not icon_titles <= titles:
        raise ValueError("Unknown or empty helper replacement selection")
    changed = sorted(name for name in before.keys() | after.keys() if before.get(name) != after.get(name))
    for name in changed:
        selected_helper = any(name == f"Contents/Helpers/{title}.app" or name.startswith(f"Contents/Helpers/{title}.app/") for title in titles)
        selected_record = name in {f"Contents/Resources/Helpers/{title}-BUILD-INFO.txt" for title in titles}
        selected_icon = name in {f"Contents/Resources/Helpers/{title}-ICON-SOURCE.json" for title in icon_titles}
        parent_signature = name == "Contents/_CodeSignature" or name.startswith("Contents/_CodeSignature/")
        selected_atlas_icon = atlas_icon and name in {ATLAS_ICON, ATLAS_ICON_RECORD}
        if not (selected_helper or selected_record or selected_icon or selected_atlas_icon or parent_signature or name == ATLAS_BINARY):
            raise ValueError(f"Unexpected Atlas or sibling-helper mutation: {name}")
    if before.get(ATLAS_BINARY, {}).get("mode") != after.get(ATLAS_BINARY, {}).get("mode"):
        raise ValueError("Atlas executable permissions changed")
    if signature_payload(old_binary) != signature_payload(new_binary):
        raise ValueError("Atlas executable changed outside its existing embedded signature")
    return changed


def build_info(path: Path, title: str) -> None:
    fields = dict(line.split(": ", 1) for line in path.read_text().splitlines() if ": " in line)
    commit = fields.get("actual_source_commit", fields.get("commit", ""))
    if fields.get("title") != title or not re.fullmatch("[0-9a-f]{40}", commit):
        raise ValueError(f"{title} needs an explicit title-matched BUILD-INFO with a full source commit")


def refresh(source: Path, output: Path, helpers: dict[str, Path], build_infos: dict[str, Path],
            icon_sources: dict[str, Path], receipt: Path, custom_icons: dict[str, Path] | None = None,
            restyled: set[str] | None = None, atlas_icon: bool = False, retain_icons: bool = False) -> dict:
    """Stage replaced helpers, and helpers restyled in place, with the tracked artwork icon unless told otherwise.

    A native source (MM6 or MM8) or a custom .icns wins over the tracked icon. `retain_icons` keeps a replaced helper's
    recorded icon, or leaves the new helper's own icon when the Atlas has no record. `atlas_icon` also installs the
    tracked Atlas icon.
    """
    custom_icons = custom_icons or {}
    restyled = set(restyled or ())
    titles = set(helpers) | restyled
    if (not titles and not atlas_icon) or not titles <= TITLES or set(build_infos) != set(helpers) or restyled & set(helpers):
        raise ValueError("Select MM6/MM7/MM8 helpers with one explicit BUILD-INFO each, or helpers to restyle in place")
    if not set(icon_sources) <= titles & {"MM6", "MM8"} or not set(custom_icons) <= titles or set(icon_sources) & set(custom_icons):
        raise ValueError("Each icon override must name one selected helper, either a native source or a custom .icns")
    source = ordinary_path(source)
    output = ordinary_path(output, exists=False)
    receipt = ordinary_path(receipt, exists=False)
    if output.suffix != ".app" or output.exists() or receipt.exists():
        raise ValueError("Staging app and receipt must be new paths")
    if any(within(path, base) for path in (output, receipt) for base in (Path("/Applications"), Path.home() / "Applications")):
        raise ValueError("Refresh writes only a staging bundle, never an installed app")
    helpers = {title: ordinary_path(path) for title, path in helpers.items()}
    helpers.update({title: source / "Contents/Helpers" / f"{title}.app" for title in restyled})
    build_infos = {title: ordinary_path(path) for title, path in build_infos.items()}
    icon_sources = {title: ordinary_path(path) for title, path in icon_sources.items()}
    custom_icons = {title: ordinary_path(path) for title, path in custom_icons.items()}
    inputs = [source, *(helpers[title] for title in titles - restyled), *build_infos.values(), *icon_sources.values(),
              *custom_icons.values()]
    inputs = [ordinary_path(path) for path in inputs]
    if any(within(output, path) or within(path, output) for path in inputs):
        raise ValueError("Staging output overlaps an input")
    if any(within(receipt, path) or within(path, receipt) for path in [*inputs, output]):
        raise ValueError("Receipt overlaps an input or staging app")
    info = plistlib.loads((source / "Contents/Info.plist").read_bytes())
    if info.get("CFBundleIdentifier") != ATLAS_BUNDLE_ID or info.get("CFBundleExecutable") != "EnrothContinuum":
        raise ValueError("Source is not the canonical Atlas bundle")
    if atlas_icon and info.get("CFBundleIconFile") not in ("AtlasIcon", "AtlasIcon.icns"):
        raise ValueError("Source Atlas does not select AtlasIcon.icns")
    if {p.name for p in (source / "Contents/Helpers").iterdir()} != {f"{t}.app" for t in TITLES}:
        raise ValueError("Source Atlas must contain exactly the three title helpers")
    before = manifest(source)
    run("codesign", "--verify", "--strict", "--deep", source)
    snapshots = {str(path): manifest(path) if path.is_dir() else sha256(path) for path in inputs}
    for title in sorted(titles):
        if title in build_infos:
            build_info(build_infos[title], title)
        manifest(helpers[title])
        verify_helper(helpers[title], title)
    icons, retained = {}, set()
    for title in sorted(titles):
        record = source / f"Contents/Resources/Helpers/{title}-ICON-SOURCE.json"
        if title in icon_sources:
            icons[title] = (read_native_icon if title == "MM6" else read_mm8_native_icon)(icon_sources[title])
        elif title in custom_icons:
            icons[title] = custom_icon(custom_icons[title])
        elif retain_icons and title not in restyled:
            if record.exists():
                icon = source / f"Contents/Helpers/{title}.app/Contents/Resources/{title}.icns"
                icons[title] = icon.read_bytes(), json.loads(record.read_text())
                retained.add(title)
        else:
            icons[title] = bundled_icon(title)
    output.parent.mkdir(parents=True, exist_ok=True)
    receipt.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".atlas-helper-refresh-", dir=output.parent) as temporary:
        stage = Path(temporary) / output.name
        shutil.copytree(source, stage)
        for title in sorted(titles):
            target = stage / "Contents/Helpers" / f"{title}.app"
            shutil.rmtree(target)
            shutil.copytree(helpers[title], target)
            if title in build_infos:
                shutil.copyfile(build_infos[title], stage / f"Contents/Resources/Helpers/{title}-BUILD-INFO.txt")
            if title in icons:
                icon, provenance = icons[title]
                if title in icon_sources:
                    (install_staged_mm6_icon if title == "MM6" else install_staged_mm8_icon)(target, icon, provenance)
                else:
                    install_staged_icon(target, title, icon, provenance)
                if title not in retained:
                    (stage / f"Contents/Resources/Helpers/{title}-ICON-SOURCE.json").write_text(json.dumps(provenance, indent=2) + "\n")
            run("codesign", "--force", "--sign", "-", target)
            run("codesign", "--verify", "--strict", target)
        if atlas_icon:
            icon, provenance = bundled_icon("Atlas")
            (stage / ATLAS_ICON).write_bytes(icon)
            (stage / ATLAS_ICON_RECORD).write_text(json.dumps(provenance, indent=2) + "\n")
        run("codesign", "--force", "--sign", "-", stage)
        run("codesign", "--verify", "--strict", "--deep", stage)
        after = manifest(stage)
        changed = validate_delta(before, after, titles, set(icons), (source / ATLAS_BINARY).read_bytes(),
                                 (stage / ATLAS_BINARY).read_bytes(), atlas_icon)
        for path in inputs:
            current = manifest(path) if path.is_dir() else sha256(path)
            if current != snapshots[str(path)]:
                raise ValueError(f"Input changed during staging: {path}")
        result = {"verified": True, "source": str(source), "output": str(output), "titles": sorted(titles),
                  "restyled": sorted(restyled), "atlas_icon": atlas_icon,
                  "icon_sha256": {title: record.get("icns_sha256") for title, (_, record) in icons.items()},
                  "before": before, "after": after, "changed": changed,
                  "atlas_code_outside_signature_unchanged": True, "inputs_unchanged": True,
                  "build_info_sha256": {title: sha256(path) for title, path in build_infos.items()}}
        staged_receipt = Path(temporary) / "receipt.json"
        staged_receipt.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
        if output.exists() or receipt.exists():
            raise ValueError("Staging destination appeared during refresh")
        os.rename(stage, output)
        created_receipt = False
        try:
            with receipt.open("x") as stream:
                created_receipt = True
                stream.write(staged_receipt.read_text())
        except BaseException:
            shutil.rmtree(output)
            if created_receipt:
                receipt.unlink()
            raise
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-atlas", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--receipt", type=Path, required=True)
    for title in sorted(TITLES):
        parser.add_argument(f"--{title.lower()}-app", type=Path)
        parser.add_argument(f"--{title.lower()}-build-info", type=Path)
    parser.add_argument("--mm6-icon-source", type=Path, help="Owner's MM6 GOG ICO in place of the tracked artwork icon")
    parser.add_argument("--mm8-icon-source", type=Path, help="Owner's MM8-Rel.exe in place of the tracked artwork icon")
    for title in sorted(TITLES):
        parser.add_argument(f"--{title.lower()}-icon", type=Path, help=f"Local .icns in place of the tracked {title} icon")
    parser.add_argument("--restyle-icons", nargs="+", choices=sorted(TITLES), default=[],
                        help="Helpers kept from --from-atlas that only receive their icon")
    parser.add_argument("--atlas-icon", action="store_true", help="Install the tracked Atlas icon")
    parser.add_argument("--retain-icons", action="store_true", help="Keep the current icons of replaced helpers")
    options = parser.parse_args()
    helpers = {t: getattr(options, t.lower() + "_app") for t in TITLES if getattr(options, t.lower() + "_app")}
    records = {t: getattr(options, t.lower() + "_build_info") for t in TITLES if getattr(options, t.lower() + "_build_info")}
    icons = {t: getattr(options, t.lower() + "_icon_source") for t in ("MM6", "MM8") if getattr(options, t.lower() + "_icon_source")}
    custom = {t: getattr(options, t.lower() + "_icon") for t in TITLES if getattr(options, t.lower() + "_icon")}
    refresh(options.from_atlas, options.output, helpers, records, icons, options.receipt, custom,
            set(options.restyle_icons), options.atlas_icon, options.retain_icons)
    print(options.output)


if __name__ == "__main__":
    main()
