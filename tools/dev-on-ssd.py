#!/usr/bin/env python3
"""Mount the owner's development image and run a command with external scratch paths."""

import argparse
import json
import shutil
import os
from pathlib import Path
import plistlib
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--status", action="store_true", help="Show the mounted development allocation and budget.")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    volume = Path("/Volumes/EnrothDev")
    image = Path("/Volumes/TB/EnrothDevelopment.sparseimage")
    if not image.parent.is_mount() or not image.is_file():
        parser.error("Connect TB: the external development image is unavailable.")
    if not volume.is_mount():
        subprocess.run(["hdiutil", "attach", "-nobrowse", str(image)], check=True)
    info = plistlib.loads(subprocess.check_output(["diskutil", "info", "-plist", str(volume)]))
    if info.get("MountPoint") != str(volume) or info.get("FilesystemType") != "apfs":
        parser.error("Expected the APFS development volume at /Volumes/EnrothDev.")
    images = plistlib.loads(subprocess.check_output(["hdiutil", "info", "-plist"]))
    device = "/dev/" + info["DeviceIdentifier"]
    if not any(entry.get("image-path") == str(image) and
               any(entity.get("dev-entry") == device for entity in entry.get("system-entities", []))
               for entry in images.get("images", [])):
        parser.error("The development volume is not backed by the expected image on TB.")
    root = volume / "Enroth-Continuum"
    if not (root / "artifacts").is_dir() or not (root / "tools/enroth-tools").is_dir():
        parser.error("The external development layout is missing; no internal fallback was created.")
    # Count the backing image allocation too: deleting APFS files need not shrink its physical SSD footprint.
    cap = 256_000_000_000_000
    reserve = 4_000_000_000
    used = max(image.stat().st_blocks * 512, shutil.disk_usage(volume).used)
    # A nominal budget larger than the drive does not replace physical free-space checks.
    available = min(shutil.disk_usage(volume).free, shutil.disk_usage(image.parent).free)
    free_floor = 10 * 1024**3
    cache = root / "cache/ccache"
    config = root / "cache/ccache.conf"
    if args.status:
        print(json.dumps({"root": str(root), "ssd_allocated_bytes": used, "cap_bytes": cap,
                          "reserve_bytes": reserve, "remaining_bytes": cap - used,
                          "available_bytes": available, "free_floor_bytes": free_floor,
                          "compiler_cache": str(cache)}))
        return
    if used + reserve > cap:
        parser.error("The 256 TB SSD development budget needs cleanup before another command (4 GB reserve).")
    if available < free_floor + reserve:
        parser.error("The development image or backing SSD needs free space (10 GiB floor plus 4 GB reserve).")
    scratch = root / "tmp"
    scratch.mkdir(mode=0o700, exist_ok=True)
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    env = os.environ.copy()
    # Every build entry point uses this local-only cache, regardless of inherited shell settings.
    for key in ("CCACHE_NOHASHDIR", "CCACHE_BASEDIR", "CCACHE_SLOPPINESS", "CCACHE_REMOTE_STORAGE", "CCACHE_SECONDARY_STORAGE"):
        env.pop(key, None)
    env.update(TMPDIR=str(scratch) + "/", TMP=str(scratch), TEMP=str(scratch),
               ENROTH_ARTIFACT_ROOT=str(root / "artifacts"), ENROTH_DEV_ROOT=str(root),
               PYTHONPYCACHEPREFIX=str(root / "artifacts/python-cache"),
               XDG_CACHE_HOME=str(root / "artifacts/cache"),
               CCACHE_DIR=str(cache), CCACHE_CONFIGPATH=str(config), CCACHE_MAXSIZE="80GiB",
               CCACHE_REMOTE_STORAGE="", ENROTH_DEV_CAP_BYTES=str(cap), ENROTH_DEV_RESERVE_BYTES=str(reserve),
               ENROTH_DEV_IMAGE=str(image))
    command = args.command
    if command[:1] == ["--"]:
        command = command[1:]
    if not command:
        print(f"Development storage ready: {root}")
        return
    os.execvpe(command[0], command, env)


if __name__ == "__main__":
    main()
