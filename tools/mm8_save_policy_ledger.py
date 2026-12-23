#!/usr/bin/env python3
"""Audit MM8's live save-boundary predicates against the refusal and retry tests."""

import argparse
from collections import defaultdict
import json
import os
from pathlib import Path
import re
import struct


ROOT = Path(__file__).resolve().parents[1]
BOUNDARY_SOURCE = ROOT / "src/Engine/MM8/MM8SessionPersistence.cpp"
PROFILE_TEST = ROOT / "test/Bin/GameTest/GameTests_MM8Round52Save.cpp"
WRITER = "MM8SaveStateProfile.DISABLED_WriteProfile"

OTHER_WITNESSES = {
    "!engine": "Startup invariant: no engine",
    "engine->gameTitle() != GameTitle::MM8": "Title invariant: foreign runtime",
    "!engine->_mm8SessionResources": "Startup invariant: missing MM8 resources",
    "engine->_mm8SessionRestore": "Restore in progress, covered by MM8SaveBoundaries restore fault tests",
    "!pParty": "Startup invariant: no party",
    "!gameTimer": "Startup invariant: no game timer",
    "!pPartyActionQueue": "Startup invariant: no party action queue",
    "!pTurnEngine": "Startup invariant: no turn engine",
    "!engine->_messageQueue": "Startup invariant: no UI message queue",
    "engine->_currentLoadedMapId == MAP_INVALID": "No loaded map",
    "(uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR)": "No loaded level",
    "isCurrentMapArena()": "Native restriction, covered by MM8Arena.DISABLED_NativeProfileRefusal and DISABLED_LeavingSaysNothingAboutSaving",
    "!gameTimer->isPaused()": "Idle Save menu invariant, covered by MM8SaveBoundaries.DISABLED_WriteProfile",
    "current_screen_type != SCREEN_SAVEGAME": "Save menu screen invariant, covered by MM8SaveBoundaries.DISABLED_WriteProfile",
    "!pGUIWindow_CurrentMenu": "Save menu owner invariant, covered by MM8SaveBoundaries.DISABLED_WriteProfile",
    "pGUIWindow_CurrentMenu->eWindowType != WINDOW_SAVE": "Save menu owner type invariant, covered by MM8SaveBoundaries.DISABLED_WriteProfile",
    "pGUIWindow_CurrentMenu->keyboard_input_status != WINDOW_INPUT_NONE": "Save title entry invariant, covered by MM8SaveBoundaries.DISABLED_WriteProfile",
    "boundary != mm8::SessionSaveBoundary::BeforeTransition": "Unknown boundary enum, internal caller invariant",
}


def check_native_image(data_path):
    candidates = [path for path in data_path.iterdir() if path.name.lower() == "mm8-rel.exe"]
    if len(candidates) != 1:
        raise ValueError("Expected one MM8-Rel.exe in the MM8 data directory")
    with candidates[0].open("rb") as exe:
        header = exe.read(64)
        if len(header) != 64 or header[:2] != b"MZ":
            raise ValueError("Expected a DOS header in MM8-Rel.exe")
        exe.seek(struct.unpack_from("<I", header, 0x3C)[0])
        pe = exe.read(84)
        if len(pe) != 84 or pe[:4] != b"PE\0\0" or struct.unpack_from("<H", pe, 24)[0] != 0x10B:
            raise ValueError("Expected a PE32 header in MM8-Rel.exe")
        # Match the GOG 1.0 executable recognized by Engine/MM8/MM8Executable.cpp.
        if struct.unpack_from("<I", pe, 8)[0] != 0x38A317B0 or struct.unpack_from("<I", pe, 80)[0] != 0xC1D000:
            raise ValueError("The save policy offsets require GOG MM8 1.0")


def split_alternatives(condition):
    depth = start = 0
    for index, character in enumerate(condition):
        depth += (character == "(") - (character == ")")
        if depth == 0 and condition.startswith("||", index):
            yield condition[start:index].strip()
            start = index + 2
    yield condition[start:].strip()


def source_guards(source):
    body = source.split("static void requireSessionBoundary(", 1)[1].split("\n}\n", 1)[0]
    guards = re.findall(r"\bif \(([^{};]+?)\)\s*\{?\s*throw ([^\n;]+);", body)
    if not guards or len(guards) != len(re.findall(r"\bthrow\b", body)):
        raise ValueError("Unrecognized requireSessionBoundary guard layout")
    for condition, refusal in guards:
        kind = "UNSETTLED"
        if "mm8::turnBasedSaveRefusal" in refusal:
            kind = "TURN_BASED"
        elif "mm8::unfinishedActionSaveRefusal" in refusal:
            kind = "UNFINISHED_ACTION"
        for predicate in split_alternatives(" ".join(condition.split())):
            yield predicate, kind


def audit(source, tests):
    witnesses = defaultdict(list)
    for predicate, kind in re.findall(r'\{"([^"]+)", Refusal::(\w+),', tests):
        witnesses[predicate].append(kind)

    rows = []
    seen = set()
    for predicate, kind in source_guards(source):
        expected = {"predicate": predicate, "refusal": kind}
        if predicate in seen:
            rows.append(expected | {"classification": "unclassified", "witness": "Repeated source predicate"})
        elif predicate in witnesses and all(value == kind for value in witnesses[predicate]):
            rows.append(expected | {"classification": "retry-covered", "witness": WRITER})
        elif predicate in OTHER_WITNESSES and predicate not in witnesses:
            rows.append(expected | {"classification": "disposition", "witness": OTHER_WITNESSES[predicate]})
        else:
            rows.append(expected | {"classification": "unclassified", "witness": "Missing or mismatched refusal case"})
        seen.add(predicate)

    for predicate in sorted((witnesses.keys() | OTHER_WITNESSES.keys()) - seen):
        rows.append({"predicate": predicate, "classification": "unclassified", "witness": "Stale coverage entry"})
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-path", type=Path, required=True)
    args = parser.parse_args()
    directory = os.environ.get("ENROTH_MM8_LEDGER_DIR")
    if not directory:
        parser.error("Set ENROTH_MM8_LEDGER_DIR to a private output directory outside Git")

    try:
        output = Path(directory).resolve(strict=True)
        if any((parent / ".git").exists() for parent in (output, *output.parents)):
            raise ValueError("The ledger must be written outside Git")
        check_native_image(args.data_path)
        rows = audit(BOUNDARY_SOURCE.read_text(), PROFILE_TEST.read_text())
        ledger = {
            "native_policy_reference": "docs/mm8-data-and-rules.md#native-save-policy",
            "native_image": "MM8-Rel.exe GOG 1.0",
            "rows": rows,
        }
        fd = os.open(output / "mm8-save-policy.json", os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(ledger, stream, indent=2)
            stream.write("\n")
    except (OSError, ValueError, IndexError) as error:
        parser.error(str(error))

    unclassified = sum(row["classification"] == "unclassified" for row in rows)
    print(f"MM8 save policy: {unclassified} unclassified rows")
    return int(unclassified != 0)


if __name__ == "__main__":
    raise SystemExit(main())
