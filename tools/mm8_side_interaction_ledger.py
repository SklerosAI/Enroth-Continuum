#!/usr/bin/env python3
"""Inventory original MM8 map and NPC interaction entry points in a private directory."""

import argparse
import json
import os
import re
import struct
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

from mm8_evt_ledger import EXPECTED_SHIPPED, HEADERS, TOPIC_OPS, VARIABLE_OPS, u16
from mm8_resource_ledger import Lod, cstr, decode_table, parse_evt, text_rows
from mm8_world_ledger import find_file


# Face and decoration record offsets from EntitySnapshots.h.
FACE_CLICK = 0x02000000
FACE_STEP = 0x04000000

# Possible global dispatches of zero-event interactive decoration types. See MM8EvtRules.cpp.
DECORATION_EVENTS = {
    192: (282,), 193: (285,), 194: range(276, 281), 195: (287,), 196: (283,), 197: (284,), 198: (289,),
    199: range(268, 276), 200: (286,), 201: range(543, 550), 202: range(550, 557),
    203: range(557, 564), 204: range(564, 571), 227: range(268, 276),
    **{row: (531 + row - 205,) for row in range(205, 217)},
}

COLLECTIBLE_BUYERS = {185, 192, 197, 199, 205, 243}
NATIVE_TOPICS = {579: "bounty", 704: "arena", 705: "seer"}

# Native variable IDs before the conversion in MM8EvtDialect.cpp.
CLASS = 0x2
AWARD = 0xC
EXPERIENCE = 0xD
QUEST_BIT = 0x10
ITEM = 0x11
FIXED_GOLD = 0x15
AUTONOTE = 0xE1
SKILL_VARIABLES = range(0x44, 0x6B)
CONDITION_VARIABLES = range(0x6B, 0x7D)
LOCAL_VARIABLES = range(0x7D, 0xE1)
HISTORY_VARIABLES = range(0x116, 0x133)


def number(blob, offset):
    return struct.unpack_from("<I", blob, offset)[0]


def indoor_bindings(blob):
    face_data, sector_data, sector_light_data = struct.unpack_from("<III", blob, 104)
    offset = 140 + 6 * number(blob, 136)
    count = number(blob, offset)
    faces = [struct.unpack_from("<I24xH", blob, offset + 4 + 96 * index + 44) for index in range(count)]
    offset += 4 + count * 106 + face_data
    count = number(blob, offset)
    extras = [struct.unpack_from("<H", blob, offset + 4 + index * 36 + 26)[0] for index in range(count)]
    event_faces = [(None, index, extras[extra], flags) for index, (flags, extra) in enumerate(faces) if extra < count]
    offset += 4 + count * 46
    offset += 8 + 120 * number(blob, offset) + sector_data + sector_light_data
    return event_faces, offset


def outdoor_bindings(blob):
    offset = 180 + 3 * 16384
    offset += 4 + 131072 + 65536 + 12 * number(blob, offset)
    count = number(blob, offset)
    models = [struct.unpack_from("<I4xI12xI", blob, offset + 4 + index * 188 + 68) for index in range(count)]
    offset += 4 + count * 188
    event_faces = []
    for model, (vertices, faces, nodes) in enumerate(models):
        offset += 12 * vertices
        for index in range(faces):
            face = offset + index * 308
            event = struct.unpack_from("<H", blob, face + 292)[0]
            event_faces.append((model, index, event, number(blob, face + 28)))
        offset += 320 * faces + 8 * nodes
    return event_faces, offset


def map_bindings(blob, indoor, decoration_ids):
    event_faces, offset = (indoor_bindings if indoor else outdoor_bindings)(blob)
    for model, index, event, flags in event_faces:
        if event:
            yield False, event, {"face": index, "model": model,
                                 "click": bool(flags & FACE_CLICK), "step": bool(flags & FACE_STEP)}
    count = number(blob, offset)
    names = offset + 4 + count * 32
    for index in range(count):
        name = cstr(blob[names + index * 32:names + (index + 1) * 32]).lower()
        decoration_id = decoration_ids.get(name)
        event = struct.unpack_from("<H", blob, offset + 4 + index * 32 + 22)[0]
        entry = {"decoration": index, "type": decoration_id}
        if event:
            yield False, event, entry
        elif decoration_id in DECORATION_EVENTS:
            for event in DECORATION_EVENTS[decoration_id]:
                yield True, event, entry


def family(source, event, records, hint, entries):
    opcodes = {opcode for _, opcode, _ in records}
    if opcodes - EXPECTED_SHIPPED:
        return "unclassified"
    topic = any("npc" in entry for entry in entries)
    if source == "global.evt":
        if topic and event in NATIVE_TOPICS:
            return NATIVE_TOPICS[event]
        if topic and 300 <= event <= 416:
            return "mastery teacher"
        if topic and 600 <= event < 650:
            return "recruitment"
        if topic and event in COLLECTIBLE_BUYERS:
            return "collectible buyer"
        if topic and 250 <= event <= 267:
            return "cargo sale" if event % 2 else "cargo purchase"
        if topic and (290 <= event <= 295 or 571 <= event <= 576):
            return "delivery"
        if any("decoration" in entry for entry in entries):
            if 543 <= event <= 570:
                return "beacon challenge"
            if 531 <= event <= 542:
                return "spell pedestal"
            if 268 <= event <= 289:
                return "consumable decoration"
    if not records:
        if topic or any("decoration" in entry for entry in entries):
            return "unclassified"
        if any(entry["click"] or entry["step"] for entry in entries):
            return "face trigger without a local program"
        return "unflagged face reference without a local program"
    if source in {"d20.evt", "d35.evt"} and event == 451:
        return "well"
    if hint:
        return hint
    if opcodes and opcodes <= {1, 4, 5}:
        return "hint only"
    if 43 in opcodes:
        return "skill challenge"
    if 2 in opcodes and opcodes <= {1, 2, 4, 5}:
        return "house entrance"
    if 6 in opcodes and opcodes <= {1, 4, 5, 6}:
        return "map passage"
    if 7 in opcodes and opcodes <= {1, 4, 5, 7}:
        return "chest"
    if 15 in opcodes and opcodes <= {1, 3, 4, 5, 15, 36}:
        return "mechanical switch"
    if topic and opcodes <= {1, 29, 30, 44, 45, 46}:
        return "dialogue only"
    variables = {(opcode, u16(payload, 0)) for _, opcode, payload in records if opcode in VARIABLE_OPS}
    writes = {variable for opcode, variable in variables if opcode in {16, 17, 18}}
    if (17, ITEM) in variables or 65 in opcodes:
        if (16, FIXED_GOLD) in variables:
            return "item for gold"
        if (16, ITEM) in variables or 41 in opcodes or 34 in opcodes:
            return "item exchange"
        return "item hand-in"
    if topic:
        if 26 in opcodes:
            return "question and answer"
        if CLASS in writes:
            return "class promotion"
        if 40 in opcodes:
            return "quest dialogue with NPC relocation"
        if writes == {AUTONOTE}:
            return "autonote dialogue"
        if writes & {AWARD, EXPERIENCE, FIXED_GOLD}:
            return "quest reward dialogue"
        if writes & {QUEST_BIT, ITEM} or any(variable in HISTORY_VARIABLES for variable in writes):
            return "quest progression dialogue"
        if opcodes & {39, 50}:
            return "dialogue state update"
        if opcodes <= {1, 14, 29, 30, 35, 36} | TOPIC_OPS:
            return "conditional dialogue"
    if 2 in opcodes:
        return "scripted house entrance"
    if 6 in opcodes:
        return "scripted passage"
    if 7 in opcodes:
        return "scripted chest"
    if 21 in opcodes:
        return "scripted spell hazard"
    if any(variable in CONDITION_VARIABLES for variable in writes):
        return "condition trigger"
    if opcodes & {12, 63}:
        return "cinematic interaction"
    if any(opcode == 14 and variable in SKILL_VARIABLES for opcode, variable in variables):
        return "skill challenge"
    if opcodes & {34, 41} or ITEM in writes:
        return "item award"
    if opcodes & {15, 23}:
        return "scripted door or face mechanism"
    if 22 in opcodes:
        return "scripted NPC encounter"
    if opcodes & {19, 57}:
        return "monster encounter trigger"
    if opcodes & {11, 13, 32, 42} or any(variable in LOCAL_VARIABLES for variable in writes):
        return "map state mechanism"
    if 40 in opcodes:
        return "NPC relocation trigger"
    if writes & {QUEST_BIT, AUTONOTE} or any(variable in HISTORY_VARIABLES for variable in writes):
        return "quest or journal trigger"
    if opcodes & HEADERS and opcodes <= {1, 4, 5} | HEADERS:
        return "callback header with no effect"
    if opcodes <= {1, 3, 4, 5, 14, 29, 30, 35, 36, 59}:
        return "interaction feedback"
    return "unclassified"


def generate(data):
    text = Lod(find_file(data, "englisht.lod"))
    games = Lod(find_file(data, "games.lod"))
    _, stats, _ = text_rows(text.payload("mapstats.txt"), 0)
    maps = sorted({row[2].strip().lower() for line in stats if len(row := line.split("\t")) > 2
                   and row[0].strip().isdigit() and row[2].strip().lower().endswith((".odm", ".blv"))})
    if not maps:
        raise ValueError("MapStats has no MM8 maps")
    _, decorations = decode_table("ddeclist.bin", text.payload("ddeclist.bin"))
    decoration_ids = {}
    for index, decoration in enumerate(decorations):
        decoration_ids.setdefault(decoration["internalName"].lower(), index)
    bindings = defaultdict(list)
    scripts = defaultdict(list)
    hints = {}
    for map_name in maps:
        local = map_name[:-3] + "evt"
        for global_event, event, entry in map_bindings(games.payload(map_name), map_name.endswith(".blv"), decoration_ids):
            bindings["global.evt" if global_event else local, event].append({"map": map_name, **entry})
    _, npcs, _ = text_rows(text.payload("npcdata.txt"), 0)
    for line in npcs:
        row = line.split("\t")
        if not row[0].strip().isdigit():
            continue
        for slot, topic in enumerate(row[10:16]):
            if topic.strip().isdigit() and int(topic):
                bindings["global.evt", int(topic)].append({"npc": int(row[0]), "slot": slot, "initial_house": int(row[6] or 0)})
    for source in ("global.evt", *(map_name[:-3] + "evt" for map_name in maps)):
        string_file = source[:-3] + "str"
        strings = text.payload(string_file).split(b"\0") if text.exists(string_file) else []
        for event, step, opcode, payload in parse_evt(text.payload(source)):
            scripts[source, event].append((step, opcode, payload))
            if opcode == 4 and payload[0] < len(strings):
                match = re.search(rb"\b(well|fountain|shrine|altar|obelisk)\b", strings[payload[0]], re.IGNORECASE)
                if match:
                    hints[source, event] = match[1].decode("ascii").lower()
            if opcode == 39:
                npc, slot, topic = struct.unpack_from("<IBI", payload)
                if topic:
                    bindings["global.evt", topic].append({"npc": npc, "slot": slot, "assigned_by": [source, event, step]})
    for source, event in sorted(scripts.keys() | bindings.keys()):
        key = source, event
        records, entries = scripts[key], bindings[key]
        if not entries and key not in hints:
            continue
        yield {"source": source, "event": event, "family": family(source, event, records, hints.get(key), entries),
               "opcodes": sorted({opcode for _, opcode, _ in records}), "direct_binding": bool(entries), "bindings": entries}


def output_dir():
    setting = os.environ.get("ENROTH_MM8_LEDGER_DIR")
    if not setting or not Path(setting).is_absolute():
        raise ValueError("Set ENROTH_MM8_LEDGER_DIR to an absolute owner-only directory outside Git")
    directory = Path(setting).resolve(strict=True)
    info = directory.stat()
    if not directory.is_dir() or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError("The ledger directory must be owner-only")
    result = subprocess.run(["git", "-C", str(directory), "rev-parse", "--is-inside-work-tree"], capture_output=True, text=True)
    if result.returncode == 0:
        raise ValueError("The ledger directory must be outside Git")
    return directory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", required=True, type=Path, help="Installed MM8 data root")
    args = parser.parse_args()
    try:
        directory = output_dir()
        rows = list(generate(args.data.resolve(strict=True)))
        unknown = sum(row["family"] == "unclassified" for row in rows)
        with open(
            directory / "book-09.json",
            "x", encoding="utf-8", opener=lambda path, flags: os.open(path, flags, 0o600)
        ) as out:
            json.dump({"unclassified": unknown, "interactions": rows}, out, indent=2)
            out.write("\n")
    except (OSError, ValueError, KeyError, struct.error) as exc:
        parser.exit(2, f"BOOK-09 ledger failed: {exc}\n")
    if unknown:
        sys.exit("BOOK-09 ledger has unclassified rows. Review the private ledger.")
    print("BOOK-09 ledger written with 0 unclassified rows")


if __name__ == "__main__":
    main()
