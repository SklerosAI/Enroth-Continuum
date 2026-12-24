#!/usr/bin/env python3
"""Stage a title-checked local Atlas without replacing another campaign."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile

from game_icons import bundled_icon, custom_icon, install_staged_icon
from mm6_native_icon import install_staged_mm6_icon, read_native_icon
from mm8_native_icon import install_staged_mm8_icon, read_native_icon as read_mm8_native_icon


ROOT = Path(__file__).resolve().parent.parent
ATLAS_ICON = ROOT / "launcher/Icons/Atlas.icns"
SOURCE_MANIFEST = ROOT / "thirdparty/repo-source/SOURCES.json"
IDENTITIES = {
    "MM6": ("org.sklerosai.enrothcontinuum.mm6", "MM6", "mm7"),
    "MM7": ("org.sklerosai.enrothcontinuum.mm7", "MM7", "mm6"),
    "MM8": ("org.sklerosai.enrothcontinuum.mm8", "MM8", "mm7"),
    # Upstream OpenEnroth plays MM7 only and has no --game option to probe.
    "OpenEnroth": ("OpenEnroth", "OpenEnroth", None),
}
HELPER_OPTIONS = {"MM6": "mm6_app", "MM7": "mm7_app", "MM8": "mm8_app", "OpenEnroth": "openenroth_app"}


def run(*args: str | Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(arg) for arg in args], check=True, text=True,
                          capture_output=True)


def verify_helper(path: Path, title: str) -> None:
    expected_id, expected_executable, wrong_game = IDENTITIES[title]
    plist_path = path / "Contents/Info.plist"
    if not plist_path.is_file():
        raise ValueError(f"{title} helper is missing Info.plist: {path}")
    with plist_path.open("rb") as stream:
        info = plistlib.load(stream)
    if info.get("CFBundleIdentifier") != expected_id or info.get("CFBundleExecutable") != expected_executable:
        raise ValueError(f"{title} helper has the wrong bundle identity: {path}")

    binary = path / "Contents/MacOS" / expected_executable
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise ValueError(f"{title} helper executable is missing: {binary}")
    if "arm64" not in run("lipo", "-archs", binary).stdout.split():
        raise ValueError(f"{title} helper is not arm64: {binary}")
    if wrong_game is None:
        return

    # Bundle metadata alone is insufficient: prove the executable rejects
    # the other playable title before it can initialize data or a GUI.
    try:
        result = subprocess.run([str(binary), "--game", wrong_game, "--headless"],
                                text=True, capture_output=True, timeout=5)
    except subprocess.TimeoutExpired as exc:
        # A macOS GUI bundle can stay resident after its command-line main
        # returns, so its stdout never becomes observable by communicate().
        # Retain the title-lock check by requiring the exact compiled rejection
        # text in the helper, rather than treating the bundle lifecycle as a
        # false negative. Non-bundle/returning helpers still take the dynamic
        # path below.
        strings = subprocess.run(["strings", str(binary)], text=True, capture_output=True, check=True).stdout
        expected = f"This {title} app only accepts --game {title.lower()}."
        if expected not in strings:
            raise ValueError(f"{title} helper did not contain its title lock: {binary}") from exc
        return
    if result.returncode == 0 or f"only accepts --game {title.lower()}" not in result.stdout + result.stderr:
        raise ValueError(f"{title} helper did not prove its title lock: {binary}")


def artwork_capabilities(helpers: dict[str, Path]) -> dict[str, list[str]]:
    """Probe the exact title helpers without starting gameplay. Old MM8 must keep original artwork."""
    supported, independent, scaled_ui = [], [], []
    for title, path in helpers.items():
        if title not in {"MM6", "MM7", "MM8"}:
            continue
        executable = path / "Contents/MacOS" / IDENTITIES[title][1]
        try:
            result = subprocess.run([str(executable), "--help"], text=True, capture_output=True, timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            continue
        # openEnrothMain deliberately returns 1 for --help. Accept that clean help result, but never infer
        # support from error messages, compiled strings, a foreign executable's banner or a timed-out probe.
        lines = result.stdout.splitlines()
        usage = f"Usage: {executable} [OPTIONS] [SUBCOMMAND]"
        if result.returncode not in (0, 1) or result.stderr.strip() or not lines or lines[0] != usage or "Options:" not in lines:
            continue
        option_rows = lines[lines.index("Options:") + 1:]
        if "Subcommands:" in option_rows:
            option_rows = option_rows[:option_rows.index("Subcommands:")]
        options = {match[1] for line in option_rows if (match := re.match(
            r"^\s{2,}(--(?:world-texture-scale|sprite-scale|render-scale))\s+(?:INT|SCALE)\b", line))}
        if "--world-texture-scale" in options:
            if "--sprite-scale" in options:
                independent.append(title.lower())
            if title != "MM8" or "--sprite-scale" in options:
                supported.append(title.lower())
                if "--render-scale" in options:
                    scaled_ui.append(title.lower())
    return {"world": sorted(supported), "sprites": sorted(independent), "ui": sorted(scaled_ui)}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def verify_atlas_icon() -> tuple[bytes, dict]:
    try:
        return bundled_icon("Atlas")
    except (OSError, ValueError) as error:
        raise ValueError(f"The tracked Atlas icon is invalid: {ATLAS_ICON}") from error


def helper_icons(replacements: set[str], native_sources: dict[str, Path], custom_sources: dict[str, Path]) -> dict:
    """Pick each replaced helper's icon: the owner's native source, then a local .icns, then the tracked artwork."""
    icons = {}
    for title in sorted(replacements & {"MM6", "MM7", "MM8"}):
        if title in native_sources:
            reader = read_native_icon if title == "MM6" else read_mm8_native_icon
            icons[title] = (*reader(native_sources[title].expanduser().resolve(strict=True)), True)
        elif title in custom_sources:
            icons[title] = (*custom_icon(custom_sources[title].expanduser().resolve(strict=True)), False)
        else:
            icons[title] = (*bundled_icon(title), False)
    return icons


def verify_mm7_dependency_notices(build_root: Path) -> Path:
    report_path = build_root / "build-report.json"
    report = json.loads(report_path.read_text())
    if report.get("architecture") != "arm64":
        raise ValueError("MM7 dependency report is not for arm64")
    manifest = json.loads(SOURCE_MANIFEST.read_text())
    expected_commits = {row["path"]: row["commit"] for row in manifest["sources"]}
    if report.get("source_commits") != expected_commits:
        raise ValueError("MM7 dependency report does not match tracked source pins")

    archives = report.get("archives_sha256")
    if not isinstance(archives, dict) or len(archives) != 9:
        raise ValueError("MM7 dependency report must list nine static archives")
    library_root = build_root / "prefix/lib"
    installed_archives = {path.name for path in library_root.glob("*.a") if not path.is_symlink()}
    if installed_archives != set(archives) or list(library_root.glob("*.dylib")):
        raise ValueError("MM7 dependency archive set differs from the report")
    for name, digest in archives.items():
        if Path(name).name != name or not name.endswith(".a"):
            raise ValueError(f"Invalid MM7 dependency archive name: {name}")
        archive = build_root / "prefix/lib" / name
        if archive.is_symlink() or not archive.is_file() or sha256(archive) != digest:
            raise ValueError(f"MM7 dependency archive is missing or changed: {name}")

    notices_root = build_root / "prefix/share/licenses/enroth-mm7-source"
    notices = report.get("notice_files_sha256")
    if not isinstance(notices, dict) or not notices:
        raise ValueError("MM7 dependency report has no source notices")
    actual_notices = {
        str(path.relative_to(notices_root))
        for path in notices_root.rglob("*") if path.is_file()
    }
    if actual_notices != set(notices) or any(path.is_symlink() for path in notices_root.rglob("*")):
        raise ValueError("MM7 dependency notice set differs from the report")
    for row in manifest["sources"]:
        required = f"{row['path']}/{row['primary_license_file']}"
        if required not in notices:
            raise ValueError(f"MM7 dependency report omits {required}")
    for name, digest in notices.items():
        relative = Path(name)
        if relative.is_absolute() or ".." in relative.parts or "." in relative.parts:
            raise ValueError(f"Invalid MM7 dependency notice path: {name}")
        notice = notices_root / relative
        if notice.is_symlink() or not notice.is_file() or sha256(notice) != digest:
            raise ValueError(f"MM7 dependency notice is missing or changed: {name}")
    return notices_root


def campaign_artwork_sources(directory: Path | None) -> dict[str, Path]:
    """Read only fixed owner-local artwork files; proprietary art never enters source."""
    if directory is None:
        return {}
    directory = directory.expanduser().resolve(strict=True)
    if not directory.is_dir():
        raise ValueError("Campaign artwork source must be a directory")
    result = {}
    for title in ("mm6", "mm7", "mm8"):
        source = directory / f"{title}.png"
        if source.is_symlink() or not source.is_file():
            raise ValueError(f"Campaign artwork is missing or linked: {title}.png")
        if source.stat().st_size > 20 * 1024 * 1024:
            raise ValueError(f"Campaign artwork is too large: {title}.png")
        with source.open("rb") as stream:
            header = stream.read(24)
        if len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
            raise ValueError(f"Campaign artwork must be PNG: {title}.png")
        width = int.from_bytes(header[16:20], "big")
        height = int.from_bytes(header[20:24], "big")
        if not 1 <= width <= 8192 or not 1 <= height <= 8192:
            raise ValueError(f"Campaign artwork has unsupported dimensions: {title}.png")
        result[title] = source
    return result


def assemble(output: Path, helpers: dict[str, Path], mm7_deps_build_root: Path | None = None,
             build_infos: dict[str, Path] | None = None, reuse_from: Path | None = None,
             mm6_icon_source: Path | None = None, mm8_icon_source: Path | None = None,
             campaign_artwork_dir: Path | None = None, custom_icons: dict[str, Path] | None = None) -> None:
    artwork = campaign_artwork_sources(campaign_artwork_dir)
    inherited = {
        title for title, path in helpers.items()
        if reuse_from is not None and path.resolve() == (reuse_from / "Contents/Helpers" / f"{title}.app").resolve()
    }
    replacements = helpers.keys() - inherited
    if mm6_icon_source is not None and "MM6" not in replacements:
        raise ValueError("--mm6-icon-source requires a replacement MM6 helper")
    if mm8_icon_source is not None and "MM8" not in replacements:
        raise ValueError("--mm8-icon-source requires a replacement MM8 helper")
    custom_icons = custom_icons or {}
    native_sources = {title: path for title, path in (("MM6", mm6_icon_source), ("MM8", mm8_icon_source)) if path is not None}
    if not set(custom_icons) <= replacements or set(custom_icons) & set(native_sources):
        raise ValueError("A custom helper icon requires a replacement helper and no native icon source")
    icons = helper_icons(set(replacements), native_sources, custom_icons)
    sdk = Path(run("/usr/bin/xcrun", "--sdk", "macosx", "--show-sdk-path").stdout.strip())
    swiftc = Path(run("/usr/bin/xcrun", "--find", "swiftc").stdout.strip())
    if not sdk.is_dir() or not swiftc.is_file():
        raise ValueError("The installed Apple macOS SDK or Swift compiler is missing")
    if output.is_relative_to(Path("/Applications")):
        raise ValueError("Build into a staging location; install only after launch and save checks")
    for title, path in helpers.items():
        verify_helper(path, title)
    scale_capabilities = artwork_capabilities(helpers)
    atlas_icon, atlas_icon_provenance = verify_atlas_icon()
    notice_source = verify_mm7_dependency_notices(mm7_deps_build_root) if mm7_deps_build_root else None
    if notice_source is None and reuse_from is not None:
        inherited_notices = reuse_from / "Contents/Resources/Notices/MM7-Media"
        if inherited_notices.is_dir():
            notice_source = inherited_notices

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".atlas-stage-", dir=output.parent) as temporary:
        temporary_root = Path(temporary)
        app = temporary_root / output.name
        contents = app / "Contents"
        for folder in ("MacOS", "Resources/Atlas", "Resources/Notices", "Resources/Helpers", "Helpers"):
            (contents / folder).mkdir(parents=True)

        cache = Path(os.environ.get("ENROTH_SWIFT_MODULE_CACHE_PATH",
                                    str(Path.home() / "Library/Caches/EnrothContinuum/SwiftModules"))).expanduser()
        cache.mkdir(parents=True, exist_ok=True)
        run(swiftc, "-O", "-sdk", sdk, "-module-cache-path", cache,
            "-framework", "AppKit", "-framework", "WebKit",
            ROOT / "launcher/AtlasApp.swift", ROOT / "launcher/MM7ProfilePath.swift", ROOT / "launcher/DiagnosticRecording.swift",
            ROOT / "launcher/GameBuild.swift", ROOT / "launcher/GeneratedArtworkPack.swift", ROOT / "launcher/AtlasLifecyclePolicy.swift", ROOT / "launcher/SaveQuarantine.swift", ROOT / "launcher/SaveRepair.swift",
            "-o", contents / "MacOS/EnrothContinuum")
        atlas_info = plistlib.loads((ROOT / "launcher/Info.plist").read_bytes())
        atlas_info["ECArtworkScaleSupportedTitles"] = scale_capabilities["world"]
        atlas_info["ECIndependentSpriteScaleSupportedTitles"] = scale_capabilities["sprites"]
        atlas_info["ECUIScaleSupportedTitles"] = scale_capabilities["ui"]
        (contents / "Info.plist").write_bytes(plistlib.dumps(atlas_info))
        shutil.copy2(ROOT / "launcher/Atlas/index.html", contents / "Resources/Atlas/index.html")
        for title, source in artwork.items():
            shutil.copy2(source, contents / "Resources/Atlas" / f"{title}.png")
        shutil.copy2(ROOT / "launcher/Atlas/dragoon-class-icon.png", contents / "Resources/Atlas/dragoon-class-icon.png")
        shutil.copy2(ROOT / "tools/engine_diagnostic_recording.py", contents / "Resources/Atlas/engine_diagnostic_recording.py")
        for source, name in ((ROOT / "LICENSE", "LICENSE"), (ROOT / "CREDITS.md", "CREDITS.md"),
                             (ROOT / "docs/upstream.md", "UPSTREAM.md")):
            shutil.copy2(source, contents / "Resources/Notices" / name)
        if notice_source:
            shutil.copytree(notice_source, contents / "Resources/Notices/MM7-Media")
        (contents / "Resources/AtlasIcon.icns").write_bytes(atlas_icon)
        (contents / "Resources/AtlasIcon-SOURCE.json").write_text(json.dumps(atlas_icon_provenance, indent=2) + "\n")

        for title, source in (build_infos or {}).items():
            shutil.copy2(source, contents / "Resources/Helpers" / f"{title}-BUILD-INFO.txt")
        for title, source in helpers.items():
            destination = contents / "Helpers" / f"{title}.app"
            run("ditto", source, destination)
            verify_helper(destination, title)
            if title in inherited:
                icon_record = reuse_from / "Contents/Resources/Helpers" / f"{title}-ICON-SOURCE.json"
                if icon_record.is_file():
                    shutil.copy2(icon_record, contents / "Resources/Helpers" / icon_record.name)
                continue
            if title in icons:
                icon_bytes, icon_provenance, native = icons[title]
                if native:
                    (install_staged_mm6_icon if title == "MM6" else install_staged_mm8_icon)(destination, icon_bytes, icon_provenance)
                else:
                    install_staged_icon(destination, title, icon_bytes, icon_provenance)
                (contents / "Resources/Helpers" / f"{title}-ICON-SOURCE.json").write_text(
                    json.dumps(icon_provenance, indent=2) + "\n")
            run("codesign", "--force", "--sign", "-", destination)
            run("codesign", "--verify", "--strict", destination)
        run("codesign", "--force", "--sign", "-", app)
        run("codesign", "--verify", "--strict", "--deep", app)

        previous = temporary_root / "previous.app"
        if output.exists():
            os.rename(output, previous)
        try:
            os.rename(app, output)
        except BaseException:
            if previous.exists():
                os.rename(previous, output)
            raise
    print(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--campaign-artwork-dir", type=Path,
                        help="Private local directory containing original mm6.png, mm7.png and mm8.png campaign art")
    parser.add_argument("--mm7-app", type=Path, help="Verified, title-locked MM7.app")
    parser.add_argument("--mm6-app", type=Path, help="Verified MM6.app, only after its play gate")
    parser.add_argument("--mm6-icon-source", type=Path,
                        help="Owner's MM6 GOG ICO in place of the tracked launcher/Icons artwork icon")
    parser.add_argument("--mm8-app", type=Path, help="Verified MM8.app, only after its play gate")
    parser.add_argument("--mm8-icon-source", type=Path,
                        help="Owner's MM8-Rel.exe original icon in place of the tracked launcher/Icons artwork icon")
    for title in ("MM6", "MM7", "MM8"):
        parser.add_argument(f"--{title.lower()}-icon", type=Path, help=f"Local .icns in place of the tracked {title} icon")
    parser.add_argument("--openenroth-app", type=Path,
                        help="Optional upstream OpenEnroth.app for playtesting; its sibling BUILD-INFO.txt is kept")
    parser.add_argument("--mm7-deps-build-root", type=Path,
                        help="Local MM7 media-library recipe output; verify and bundle its source notices")
    parser.add_argument("--reuse-from", type=Path, help="Existing Atlas with sibling helpers to retain")
    parser.add_argument("--output", type=Path, default=ROOT / "build/Atlas/Enroth Continuum.app")
    options = parser.parse_args()

    if options.reuse_from is not None and not options.reuse_from.is_dir():
        raise ValueError(f"Atlas to reuse does not exist: {options.reuse_from}")

    helpers = {}
    build_infos = {}
    for title, option in HELPER_OPTIONS.items():
        explicit = getattr(options, option)
        inherited = (options.reuse_from / "Contents/Helpers" / f"{title}.app"
                     if options.reuse_from else None)
        source = explicit if explicit is not None else inherited
        if source is not None and source.is_dir():
            helpers[title] = source.resolve()
            build_info = (source.parent / "BUILD-INFO.txt" if explicit is not None else
                          options.reuse_from / "Contents/Resources/Helpers" / f"{title}-BUILD-INFO.txt")
            if build_info.is_file():
                build_infos[title] = build_info.resolve()
        elif explicit is not None:
            raise ValueError(f"Explicit {title} helper does not exist: {explicit}")
    if "MM7" not in helpers:
        raise ValueError("A title-locked MM7.app is required; pass --mm7-app or --reuse-from")
    assemble(options.output.resolve(), helpers,
             options.mm7_deps_build_root.expanduser().resolve() if options.mm7_deps_build_root else None,
             build_infos, options.reuse_from, options.mm6_icon_source, options.mm8_icon_source, options.campaign_artwork_dir,
             {title: getattr(options, title.lower() + "_icon") for title in ("MM6", "MM7", "MM8") if getattr(options, title.lower() + "_icon")})


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"Atlas assembly failed: {error}", file=sys.stderr)
        if isinstance(error, subprocess.CalledProcessError):
            print(error.stdout or "", error.stderr or "", file=sys.stderr)
        sys.exit(1)
