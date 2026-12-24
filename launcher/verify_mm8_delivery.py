#!/usr/bin/env python3
"""Verify a signed MM8 Atlas candidate or compare the installed app to its receipt."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import stat
import subprocess
import sys

from assemble import IDENTITIES, ROOT, run, sha256, verify_mm7_dependency_notices
from game_icons import verify_recorded_icon
from mm8_native_icon import read_native_icon


HELPERS = Path("Contents/Helpers")
RECORDS = Path("Contents/Resources/Helpers")
NOTICES = Path("Contents/Resources/Notices")


def tree_digest(root: Path) -> str:
    entries = {}
    for path in sorted(root.rglob("*")):
        mode = path.lstat().st_mode
        name = path.relative_to(root).as_posix()
        if stat.S_ISDIR(mode):
            entries[name] = ["directory"]
        elif stat.S_ISREG(mode):
            entries[name] = ["file", stat.S_IMODE(mode), sha256(path)]
        elif stat.S_ISLNK(mode):
            entries[name] = ["symlink", os.readlink(path)]
        else:
            raise ValueError(f"Unexpected bundle entry: {name}")
    return hashlib.sha256(json.dumps(entries, sort_keys=True).encode()).hexdigest()


def plist(path: Path) -> dict:
    return plistlib.loads(path.read_bytes())


def verify_atlas(app: Path) -> None:
    info = plist(app / "Contents/Info.plist")
    if (info.get("CFBundleIdentifier"), info.get("CFBundleExecutable"), info.get("CFBundlePackageType")) != (
            "org.sklerosai.EnrothContinuum", "EnrothContinuum", "APPL"):
        raise ValueError("Incorrect Atlas bundle identity")
    run("/usr/bin/codesign", "--verify", "--strict", "--deep", app)


def verify_siblings(app: Path, baseline: Path) -> dict:
    digests = {}
    for title in ("MM6", "MM7", "OpenEnroth"):
        name = f"{title}.app"
        previous = baseline / HELPERS / name
        candidate = app / HELPERS / name
        if title == "OpenEnroth" and not previous.exists() and not candidate.exists():
            continue
        if not previous.is_dir() or not candidate.is_dir():
            raise ValueError(f"Missing or unexpected sibling helper: {name}")
        digests[title] = tree_digest(candidate)
        if digests[title] != tree_digest(previous):
            raise ValueError(f"Sibling helper changed: {name}")
        for suffix in ("-BUILD-INFO.txt", "-ICON-SOURCE.json"):
            record = RECORDS / (title + suffix)
            before, after = baseline / record, app / record
            if before.is_file() != after.is_file() or (before.is_file() and sha256(before) != sha256(after)):
                raise ValueError(f"Sibling helper record changed: {record.name}")
    return digests


def frozen_build(build: Path, dependencies: Path) -> dict:
    def git(*args: str) -> str:
        return run("git", "-C", ROOT, *args).stdout.strip()

    if git("status", "--porcelain", "--untracked-files=normal"):
        raise ValueError("Release verification requires a clean source checkout")
    cache = build / "CMakeCache.txt"
    values = dict(line.split("=", 1) for line in cache.read_text().splitlines()
                  if line and not line.startswith(("#", "//")) and "=" in line)
    required = {
        "CMAKE_HOME_DIRECTORY:INTERNAL": str(ROOT),
        "CMAKE_BUILD_TYPE:STRING": "Release",
        "CMAKE_OSX_ARCHITECTURES:STRING": "arm64",
        "CMAKE_OSX_DEPLOYMENT_TARGET:STRING": "11.0",
        "EC_LOCAL_ONLY_CONFIGURE:BOOL": "ON",
        "EC_MM7_MAC_ICONV_ADAPTER:BOOL": "ON",
        "OE_USE_PREBUILT_DEPENDENCIES:BOOL": "OFF",
    }
    for key, expected in required.items():
        if values.get(key) != expected:
            raise ValueError(f"Unexpected frozen build setting: {key}")
    prefix = values.get("EC_LOCAL_DEPS_PREFIX:PATH", "")
    if not prefix or Path(prefix).resolve() != dependencies / "prefix":
        raise ValueError("Frozen build uses a different dependency prefix")
    return {
        "commit": git("rev-parse", "HEAD"),
        "tree": git("rev-parse", "HEAD^{tree}"),
        "version": git("describe", "--always", "--tags", "HEAD"),
        "architecture": "arm64",
        "cmake-cache-sha256": sha256(cache),
        "dependency-report-sha256": sha256(dependencies / "build-report.json"),
    }


def verify_mm8(app: Path, expected: dict, icon_source: Path | None) -> dict:
    """Check the staged MM8 helper. Without `icon_source` its icon must match its artwork or custom icon record."""
    helper = app / HELPERS / "MM8.app"
    info = plist(helper / "Contents/Info.plist")
    bundle_id, executable, _ = IDENTITIES["MM8"]
    fields = {
        "CFBundleIdentifier": bundle_id,
        "CFBundleExecutable": executable,
        "CFBundlePackageType": "APPL",
        "CFBundleName": "Enroth Continuum MM8",
        "CFBundleShortVersionString": expected["version"],
        "CFBundleVersion": expected["version"],
        "CFBundleLongVersionString": expected["version"],
        "CFBundleIconFile": "MM8.icns",
        "NSHumanReadableCopyright": "OpenEnroth and Enroth Continuum contributors (LGPL-3.0-or-later)",
    }
    for key, value in fields.items():
        if info.get(key) != value:
            raise ValueError(f"Incorrect MM8 helper metadata: {key}")
    if "CFBundleIconName" in info or (helper / "Contents/Resources/Assets.car").exists():
        raise ValueError("The MM8 icon must have no competing asset catalogue")
    binary = helper / "Contents/MacOS" / executable
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise ValueError("MM8 helper executable is missing")
    if run("/usr/bin/lipo", "-archs", binary).stdout.split() != ["arm64"]:
        raise ValueError("MM8 must be a thin arm64 helper")
    links = [line.strip().split(" (", 1)[0] for line in run("/usr/bin/otool", "-L", binary).stdout.splitlines()[1:] if line.strip()]
    if any(not library.startswith(("/usr/lib/", "/System/Library/")) for library in links):
        raise ValueError("MM8 links a non-system dynamic library")
    if not any(library.startswith("/System/Library/Frameworks/OpenGL.framework/") for library in links):
        raise ValueError("MM8 is missing Apple's OpenGL linkage")
    record = app / RECORDS / "MM8-BUILD-INFO.txt"
    provenance = dict(line.split(": ", 1) for line in record.read_text().splitlines() if ": " in line)
    for key, value in expected.items():
        if provenance.get(key) != value:
            raise ValueError(f"MM8 build record disagrees with the frozen build: {key}")
    installed_icon = (helper / "Contents/Resources/MM8.icns").read_bytes()
    installed_record = json.loads((app / RECORDS / "MM8-ICON-SOURCE.json").read_text())
    if icon_source is None:
        verify_recorded_icon("MM8", installed_icon, installed_record)
    else:
        icon, icon_record = read_native_icon(icon_source)
        if installed_icon != icon:
            raise ValueError("MM8 icon differs from the original executable's icon")
        if installed_record != icon_record:
            raise ValueError("MM8 icon provenance differs from the original executable")
    return {"metadata": fields, "links": links, "executable_sha256": sha256(binary)}


def verify_notices(app: Path, dependencies: Path) -> None:
    for source, name in (("LICENSE", "LICENSE"), ("CREDITS.md", "CREDITS.md"), ("docs/upstream.md", "UPSTREAM.md")):
        if sha256(ROOT / source) != sha256(app / NOTICES / name):
            raise ValueError(f"Bundled notice differs from tracked source: {name}")
    original = verify_mm7_dependency_notices(dependencies)
    bundled = app / NOTICES / "MM7-Media"
    if not bundled.is_dir() or tree_digest(bundled) != tree_digest(original):
        raise ValueError("Bundled media notices differ from the frozen dependencies")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    candidate = commands.add_parser("candidate", help="write a static verification receipt to stdout")
    candidate.add_argument("app", type=Path)
    candidate.add_argument("--siblings-from", type=Path, required=True)
    candidate.add_argument("--icon-source", type=Path,
                           help="Owner's MM8-Rel.exe when the candidate carries its native icon")
    candidate.add_argument("--build", type=Path, required=True)
    candidate.add_argument("--dependencies", type=Path, required=True)
    installed = commands.add_parser("installed", help="compare every bundled entry with the verified staged app")
    installed.add_argument("app", type=Path)
    installed.add_argument("receipt", type=Path)
    args = parser.parse_args()
    app = args.app.resolve(strict=True)
    verify_atlas(app)
    if args.command == "candidate":
        baseline = args.siblings_from.resolve(strict=True)
        if app == baseline:
            raise ValueError("The candidate and sibling baseline must be separate apps")
        verify_atlas(baseline)
        dependencies = args.dependencies.resolve(strict=True)
        build = frozen_build(args.build.resolve(strict=True), dependencies)
        verify_notices(app, dependencies)
        helper = verify_mm8(app, build, args.icon_source)
        siblings = verify_siblings(app, baseline)
        print(json.dumps({"format": 1, "atlas_sha256": tree_digest(app), "build": build,
                          "mm8": helper, "siblings": siblings}, indent=2, sort_keys=True))
    else:
        receipt = json.loads(args.receipt.read_text())
        if receipt.get("format") != 1 or receipt.get("atlas_sha256") != tree_digest(app):
            raise ValueError("Installed Atlas differs from the verified staged candidate")
        print("Installed Atlas matches the verified staged candidate")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        print(error.stderr or str(error), file=sys.stderr)
        sys.exit(1)
    except (OSError, ValueError, plistlib.InvalidFileException) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
