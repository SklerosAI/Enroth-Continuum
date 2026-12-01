#!/usr/bin/env python3
"""Mount the owner's development image and run a command with external scratch paths."""

import argparse
import os
from pathlib import Path
import plistlib
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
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
    scratch = root / "tmp"
    scratch.mkdir(mode=0o700, exist_ok=True)
    env = os.environ.copy()
    env.update(TMPDIR=str(scratch) + "/", TMP=str(scratch), TEMP=str(scratch),
               ENROTH_ARTIFACT_ROOT=str(root / "artifacts"), ENROTH_DEV_ROOT=str(root),
               PYTHONPYCACHEPREFIX=str(root / "artifacts/python-cache"),
               XDG_CACHE_HOME=str(root / "artifacts/cache"))
    command = args.command
    if command[:1] == ["--"]:
        command = command[1:]
    if not command:
        print(f"Development storage ready: {root}")
        return
    os.execvpe(command[0], command, env)


if __name__ == "__main__":
    main()
