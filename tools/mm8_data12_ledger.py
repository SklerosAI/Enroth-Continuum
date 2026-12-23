#!/usr/bin/env python3
"""Inventory source candidates and summarize read-only DATA-12 comparisons.

Give the directory containing MM6, MM7 and MM8 and an absolute private output path.
The report records source locations, aggregate counts and equality results.
"""

import argparse
import collections
import json
import re
import struct
from pathlib import Path

import mm8_resource_ledger as resources
import mm8_world_ledger as world


TABLE_PROVIDERS = {"MM6": "icons.lod", "MM7": "events.lod", "MM8": "englisht.lod"}
INDEXED_TABLES = {
    "mapstats.txt": 2, "global.txt": 1, "items.txt": 2, "monsters.txt": 1,
    "2devents.txt": 2, "npcdata.txt": 1, "npctopic.txt": 1, "npctext.txt": 1,
    "quests.txt": 1, "awards.txt": 1, "scroll.txt": 1, "autonote.txt": 1,
}
IDENTITY_DOMAINS = (
    ("Engine/MapEnums.h", "MapId", "mapstats.txt", (1, 2)),
    ("Engine/Data/HouseEnums.h", "HouseId", "2devents.txt", (2, 4)),
    ("Engine/Objects/ItemEnums.h", "ItemId", "items.txt", (2, 4, 5)),
    ("Engine/Objects/MonsterEnums.h", "MonsterId", "monsters.txt", (1, 2)),
    ("Engine/LocalizationEnums.h", "LstrId", "global.txt", (1,)),
)
ENUM_REFERENCE = re.compile(
    r"\b(MAP|HOUSE|ITEM|MONSTER|NPC|QBIT|SKILL|CLASS|LSTR|SPRITE|SOUND|DECORATION|SPELL|AWARD|AUTONOTE)_[A-Z0-9][A-Z0-9_]*\b"
)
CONSTANT_ID = re.compile(r"\b(?:static_cast<(?:HouseId|ItemId|MapId|MonsterId|NpcId|QuestBit|LstrId|SpriteId|SoundId)>\s*\(\s*|"
                         r"(?:npcById|lookupNPC|GetNPCData|TestPartyQuestBit)\s*\(\s*|p(?:NPCData|NPCTopics|NPCGreetings)\[\s*)\d+")
SOURCE_ATOM = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'')
RESOURCE_CALL = re.compile(r'\b(getIcon|getLocalizedIcon|getBitmap|getSprite|LoadFont|eventsData)\(\s*"([^"]+)"')
RESOURCE_ARCHIVES = {
    "getIcon": "icons.lod", "getLocalizedIcon": "localized", "getBitmap": "bitmaps.lod",
    "getSprite": "sprites.lod", "LoadFont": "icons.lod", "eventsData": "tables",
}


def game_archive(path, name):
    return resources.Lod(world.find_file(path, name))


def indexed_rows(archive, name, *columns):
    result = {}
    for line in archive.payload(name).split(b"\r\n"):
        cells = line.split(b"\t")
        if len(cells) > max(columns) and cells[0].strip().isdigit():
            result[int(cells[0])] = tuple(cells[column].strip().strip(b'"') for column in columns)
    return result


def open_catalogs(install):
    catalogs = {}
    for title, table_provider in TABLE_PROVIDERS.items():
        root = install / title
        catalogs[title] = {name: game_archive(root, name) for name in ("icons.lod", "bitmaps.lod", "sprites.lod", "games.lod")}
        catalogs[title]["tables"] = game_archive(root, table_provider)
        catalogs[title]["localized"] = game_archive(root, "englishd.lod") if title == "MM8" else catalogs[title]["icons.lod"]
    return catalogs


def catalog_summary(archives):
    tables = archives["tables"]
    result = {}
    for name, column in INDEXED_TABLES.items():
        if tables.exists(name):
            rows = indexed_rows(tables, name, column)
            result[name] = {"indexed": len(rows), "nonblank": sum(any(value) for value in rows.values()), "last": max(rows, default=None)}
    scripts = [name for name in tables.byName if name.endswith(".evt")]
    bases = [name for name in archives["games.lod"].byName if name.endswith((".blv", ".odm"))]
    bound_scripts = {name[:-4] + ".evt" for name in bases} | {"global.evt"}
    result["eventPrograms"] = len(scripts)
    result["eventInstructions"] = 0
    result["unboundUnframedEventPrograms"] = 0
    for name in scripts:
        try:
            result["eventInstructions"] += len(resources.parse_evt(tables.payload(name)))
        except ValueError:
            if name in bound_scripts:
                raise
            result["unboundUnframedEventPrograms"] += 1
    result["archivedBaseMaps"] = len(bases)
    return result


def strip_source_atom(match, keep_strings):
    value = match.group()
    if keep_strings and value.startswith('"'):
        return value
    return re.sub(r"[^\n]", " ", value)


def source_candidates(repo, catalogs):
    provider_gaps = []
    id_sites = collections.defaultdict(set)
    for path in sorted((repo / "src").rglob("*")):
        if path.suffix not in (".cpp", ".h") or path.stem.endswith("_ut") or any(s in path.parts for s in ("Tests", "MM6", "MM7", "MM8", "Bin")):
            continue
        relative = path.relative_to(repo).as_posix()
        code = path.read_text(encoding="utf-8")
        for number, line in enumerate(SOURCE_ATOM.sub(lambda match: strip_source_atom(match, False), code).splitlines(), 1):
            for match in ENUM_REFERENCE.finditer(line):
                id_sites[match.group()].add(f"{relative}:{number}")
            if CONSTANT_ID.search(line):
                id_sites["literal IDs"].add(f"{relative}:{number}")
        for number, line in enumerate(SOURCE_ATOM.sub(lambda match: strip_source_atom(match, True), code).splitlines(), 1):
            for match in RESOURCE_CALL.finditer(line):
                method, name = match.groups()
                role = RESOURCE_ARCHIVES[method]
                if catalogs["MM7"][role].exists(name) and not catalogs["MM8"][role].exists(name):
                    provider_gaps.append({"source": f"{relative}:{number}", "call": method, "literal": name})
    return {symbol: sorted(sites) for symbol, sites in sorted(id_sites.items())}, provider_gaps


def identity_differences(repo, catalogs, sites):
    result = {}
    for path, enum, table, columns in IDENTITY_DOMAINS:
        code = (repo / "src" / path).read_text(encoding="utf-8")
        body = code.split(f"enum class {enum} ", 1)[1].split("};", 1)[0]
        old = indexed_rows(catalogs["MM7"]["tables"], table, *columns)
        new = indexed_rows(catalogs["MM8"]["tables"], table, *columns)
        changes = []
        for symbol, raw_id in re.findall(r"\b([A-Z][A-Z_0-9]+)\s*=\s*(\d+)\b", body):
            index = int(raw_id)
            references = [site for site in sites.get(symbol, []) if not site.startswith(f"src/{path}:")]
            if references and old.get(index) != new.get(index):
                changes.append({"symbol": symbol, "id": index, "mm8Blank": not any(new.get(index, ())), "sites": references})
        result[enum] = changes
    return result


def rendering_comparisons(install, repo, catalogs):
    archives = catalogs["MM8"]
    tables = archives["tables"]
    _, decorations = resources.decode_table("ddeclist.bin", tables.payload("ddeclist.bin"))
    by_name = {}
    for index, record in enumerate(decorations[1:], 1):
        by_name.setdefault(record["internalName"].lower(), index)
    frames = resources.decode_sprite_frame_table(tables.payload("dsft.bin"))[2]
    mm7_frames = resources.decode_sprite_frame_table(catalogs["MM7"]["tables"].payload("dsft.bin"))[2]
    seasons = (repo / "src/Engine/Seasons.cpp").read_text(encoding="utf-8").split("int spriteIdForSeason(", 1)[1]
    season_ids = {int(index) for index in re.findall(r"^[ \t]*case (\d+):", seasons, re.MULTILINE) if int(index) > 11}
    renderer = (repo / "src/Engine/Graphics/Renderer/BaseRenderer.cpp").read_text(encoding="utf-8")
    legacy_lights = renderer.split("lightEmittingDecorations = {", 1)[1].split("};", 1)[0]
    light_ids = {int(index) for index in re.findall(r"\bDECORATION_\w+_(\d+)\b", legacy_lights)}
    count = collections.Counter()
    for name in archives["games.lod"].byName:
        if not name.endswith(".odm"):
            continue
        for decoration_name, flags in world.odm(archives["games.lod"].payload(name))["decorations"]:
            count["outdoorDecorations"] += 1
            count["outdoorObeliskFlags"] += bool(flags & 0x40)
            if decoration_name not in by_name:
                continue
            index = by_name[decoration_name]
            count["seasonSpriteAliases"] += decorations[index]["spriteId"] in season_ids
            count["additionalLightCandidates"] += index in light_ids

    legacy_popup = (repo / "src/GUI/UI/UIPopup.cpp").read_text(encoding="utf-8")
    legacy_popup = legacy_popup.split("monster_popup_y_offsets = {", 1)[1].split("};", 1)[0]
    legacy_offsets = [int(offset) for offset in re.findall(r"MONSTER_TYPE_\w+,\s*(-?\d+)\}", legacy_popup)]
    exe = world.Exe(world.find_file(install / "MM8", "MM8-Rel.exe"))
    # An independent read of the operand in the original monster popup's signed byte load.
    offset_table, = struct.unpack_from("<I", exe.data, exe.offset(0x41e116))
    monsters = indexed_rows(tables, "monsters.txt", 1)
    groups = {(index - 1) // 3 for index, name in monsters.items() if any(name) and index > 0}
    count["differentPopupOffsets"] = sum(
        legacy_offsets[group] != struct.unpack_from("<b", exe.data, exe.offset(offset_table + group))[0] for group in groups
    )
    count["popupOffsetGroups"] = len(groups)
    count["differentSeasonFrameNames"] = sum(frames[index]["spriteName"] != mm7_frames[index]["spriteName"] for index in season_ids)
    old_items = indexed_rows(catalogs["MM7"]["tables"], "items.txt", 5)
    new_items = indexed_rows(tables, "items.txt", 5)
    return dict(count, item510IsMm7BowAndMm8Mace=old_items[510] == (b"Bow",) and new_items[510] == (b"Mace",))


def encounter_comparisons(install, repo, tables):
    _, descriptors = resources.decode_table("dmonlist.bin", tables.payload("dmonlist.bin"))
    descriptor_names = {row["internalName"].lower().encode("latin-1") for row in descriptors}
    stats = indexed_rows(tables, "monsters.txt", 1, 2)
    stat_names = {internal.lower() for name, internal in stats.values() if name}
    encounters = indexed_rows(tables, "mapstats.txt", 2, 16, 20, 24)
    variants = {
        stem.lower() + tier
        for file, *stems in encounters.values() if file
        for stem in stems if stem and stem != b"0"
        for tier in (b" a", b" b", b" c")
    }
    exe = world.Exe(world.find_file(install / "MM8", "MM8-Rel.exe"))
    table, = struct.unpack_from("<I", exe.data, exe.offset(0x44e1a6))
    native = struct.unpack_from("<15H", exe.data, exe.offset(table + 6))
    code = (repo / "src/Engine/Objects/Actor.cpp").read_text(encoding="utf-8")
    odds = code.split("word_4E8152 = {{", 1)[1].split("}}", 1)[0]
    return {
        "variants": len(variants),
        "unknownVariantNames": len(variants - (descriptor_names & stat_names)),
        "liveOddsMatchNative": tuple(map(int, odds.split(",")))[3:] == native,
    }


def build(install, repo):
    catalogs = open_catalogs(install)
    sites, provider_gaps = source_candidates(repo, catalogs)
    differences = identity_differences(repo, catalogs, sites)
    titles = {title: catalog_summary(archives) for title, archives in catalogs.items()}
    rendering = rendering_comparisons(install, repo, catalogs)
    encounters = encounter_comparisons(install, repo, catalogs["MM8"]["tables"])
    del catalogs
    original_world = world.build_ledger(install / "MM8")
    original_resources = resources.build(install / "MM8", repo)
    return {
        "titles": titles,
        "nativeWorld": {"maps": original_world["mapRows"],
                        **{key: len(original_world[key]) for key in ("classifiedExceptions", "danglingMoves", "unclassified")}},
        "nativeResources": {
            "unclassified": len(original_resources["unclassified"]),
            "checkedReferences": {kind: data["reachable"] for kind, data in original_resources["references"].items()},
            "binaryTableRows": {name: table["count"] for name, table in original_resources["binaryTables"].items()},
            "textTableRows": {name: table["dataRows"] for name, table in original_resources["textTables"].items()},
        },
        "renderingComparisons": rendering,
        "encounterComparisons": encounters,
        "sourceIdCandidates": sites,
        "differentSharedIdentities": differences,
        "mm7OnlyProviderCandidates": provider_gaps,
        "scope": "Source candidates include definitions and gated code. The scanner does not infer branch reachability or semantic equality.",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not args.output.is_absolute() or args.output.resolve().is_relative_to(args.install.resolve()):
        parser.error("the output must be an absolute path outside the game installation")
    resources.refuse_tracked_output(args.output.resolve())
    report = build(args.install, Path(__file__).resolve().parents[1])
    resources.write_private(args.output, lambda stream: json.dump(report, stream, indent=2))


if __name__ == "__main__":
    main()
