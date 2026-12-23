#!/usr/bin/env python3
"""Build the private MM8 media ledger: every native movie, music track and sound, and every data source that names one.

The script reads the MM8 data folder in place and writes a JSON and a Markdown ledger to the paths given. The outputs
hold decoded game records, so keep them outside the repository. The counts the ledger prints are what
`MM8Round52Media.MediaLedgerMatchesTheRuntime` and `MM8Round52Media.SoundFamiliesMatchTheLedger` pin.

Usage: mm8_media_ledger.py --data <MM8 folder> --json <out.json> --md <out.md>
       The data folder defaults to OPENENROTH_MM8_PATH.
"""

import argparse
import json
import os
import struct
import sys
import zlib
from pathlib import Path


def find_child(folder: Path, name: str) -> Path:
    for child in folder.iterdir():
        if child.name.lower() == name.lower():
            return child
    raise FileNotFoundError(f"{name} is missing from {folder}")


def read_lod(path: Path) -> dict:
    """Returns the entries of an MM8 LOD as a lowercase name to raw bytes map."""
    data = path.read_bytes()
    if data[:4] != b"LOD\0":
        raise ValueError(f"{path} is not a LOD")
    version = data[4:84].split(b"\0")[0].decode()
    root_offset, root_size, _, items = struct.unpack_from("<IIIH", data, 256 + 16)
    entry_size = 76 if version == "MMVIII" else 32
    name_size = 64 if version == "MMVIII" else 16
    result = {}
    for i in range(items):
        base = root_offset + i * entry_size
        name = data[base:base + name_size].split(b"\0")[0].decode("latin-1")
        offset, size = struct.unpack_from("<II", data, base + name_size)
        result.setdefault(name.lower(), data[root_offset + offset:root_offset + offset + size])
    return result


def decode_maybe_compressed(blob: bytes) -> bytes:
    # MM8 language entries start with a 64-byte name followed by the rest of a pseudo image header.
    if len(blob) >= 96:
        data_size, decompressed_size = struct.unpack_from("<I", blob, 68)[0], struct.unpack_from("<I", blob, 88)[0]
        if struct.unpack_from("<I", blob, 64)[0] == 0 and len(blob) == 96 + data_size:
            payload = blob[96:]
            return zlib.decompress(payload) if decompressed_size else payload
    if len(blob) >= 16 and struct.unpack_from("<I", blob, 0)[0] == 91969 and blob[4:8] == b"mvii":
        data_size, decompressed_size = struct.unpack_from("<II", blob, 8)
        payload = blob[16:] if data_size == len(blob) else blob[16:16 + data_size]
        return zlib.decompress(payload) if decompressed_size else payload
    return blob


def read_vid(path: Path) -> list:
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 0)[0]
    entries = []
    for i in range(count):
        base = 4 + i * 44
        name = data[base:base + 40].split(b"\0")[0].decode("latin-1")
        offset = struct.unpack_from("<I", data, base + 40)[0]
        magic = data[offset:offset + 3].decode("latin-1")
        frames = struct.unpack_from("<I", data, offset + 8)[0] if magic in ("BIK", "SMK") else None
        entries.append({"name": name, "format": magic, "frames": frames})
    return entries


def records(blob: bytes, size: int):
    count = struct.unpack_from("<I", blob, 0)[0]
    for i in range(count):
        yield blob[4 + i * size:4 + (i + 1) * size]


def evt_instructions(blob: bytes):
    """Yields (event, step, opcode, payload) for each record of an MM8 evt file."""
    pos = 0
    while pos < len(blob):
        size = blob[pos] + 1
        event, step, opcode = struct.unpack_from("<HBB", blob, pos + 1)
        yield event, step, opcode, blob[pos + 5:pos + size]
        pos += size


EVENT_SPEAK_IN_HOUSE = 2
EVENT_PLAY_SOUND = 3
EVENT_MOVE_TO_MAP = 6
EVENT_SHOW_MOVIE = 12
EVENT_WRITES = (16, 17, 18)  # Add, Subtract and Set.
VAR_CLASS = 2

# MM8-Rel.exe 0x4A9C27 plays these by index. Its callers are the startup chain at 0x4BF8C7, defeat at 0x4BF9F8 and
# the winner certificate at 0x4BFA20, which houses 600 and 601 open.
ENGINE_MOVIES = [
    {"name": "3dologo", "consumer": "startup chain", "exe": "0x4BF8D4"},
    {"name": "new world logo", "consumer": "startup chain", "exe": "0x4BF8EF"},
    {"name": "jvc", "consumer": "startup chain", "exe": "0x4BF90A"},
    {"name": "Intro", "consumer": "startup chain", "exe": "0x4BF925"},
    {"name": "losegame", "consumer": "party defeat", "exe": "0x4BFA15"},
    {"name": "wingame", "consumer": "ending, before the winner certificate", "exe": "0x4BFA95"},
]

# MM8-Rel.exe plays track 14 on the title screen (0x4625E5) and 15 on the credits (0x496205). Map tracks come from
# mapstats.txt.
ENGINE_TRACKS = [{"track": 14, "consumer": "title screen"}, {"track": 15, "consumer": "credits"}]

# One 16-bit cast sound per MM8 spell number from 1. The impact sound is the next id.
SPELL_SOUNDS_VA = 0x50012E
SPELL_ROWS = 132

# Ids the engine passes to playback in MM8, by family, with the trigger that plays each. MM8 renumbers MM7's ids 120
# to 515, so a trigger without an MM8 branch passes MM7's id from that block.
ENGINE_SOUNDS = {
    "spell": [
        ("spell fizzle", 142), ("Dragon ranged attack", 18080), ("cannon cast", 3), ("cannon impact", 4),
    ],
    "interface": [
        ("gold", 133), ("start turn-based", 140), ("end turn-based", 139), ("open chest", 141), ("drink", 143),
        ("eat", 144), ("open book", 163), ("close book", 164), ("page up", 137), ("page down", 138), ("fizzle", 136),
        ("quest", 205),
    ] + [(f"Arcomage {i}", 117 + i) for i in range(13)] + [
        ("temple healing", 135), ("rest encounter", 160), ("event reward", 205),
        ("error", 27), ("button", 75), ("select member", 66), ("key map reset", 152), ("quest stat reward", 152),
        ("teleport within a map", 165),
        ("special attack curse, weak, sleep, drunk, fear", 154), ("special attack poison, disease", 155),
        ("special attack insane, paralyzed, unconscious", 157), ("special attack dead, stone, eradicated", 158),
        ("special attack aging, mana drain", 159), ("special attack break, steal", 155),
    ],
    "item": [
        ("Enchanted Amulet", 152), ("Enchanted Amulet curse", 148), ("flute, fixed", 149), ("flute, vanilla", 135),
        ("potion explosion, chest trap", 8),
        ("swing blunt", 81), ("swing sword", 84), ("swing sword 2", 85), ("swing axe", 78), ("swing axe 2", 80),
        ("shoot bow", 71), ("swing mace", 83), ("shoot blaster", 67),
        ("hit, light armor", 108), ("hit, light armor 2", 109), ("hit, light armor 3", 110), ("hit, light armor 4", 44),
        ("hit, heavy armor", 105), ("hit, heavy armor 2", 106), ("hit, heavy armor 3", 107), ("hit, heavy armor 4", 45),
    ],
    "footstep": [
        (f"{gait} {ground}", base + offset)
        for gait, base in (("run", 49), ("walk", 88))
        for ground, offset in (("badlands", 0), ("carpet", 1), ("desert", 3), ("dirt", 4), ("grass", 5), ("road", 8),
                               ("snow", 9), ("swamp", 12), ("water", 13), ("water indoors", 14), ("wood", 15))
    ] + [("landing in water", 153)],
}

WEATHER_WORDS = ("rain", "storm", "thunder", "lightning", "snow", "wind", "hail")

HOUSE_MOVIES_FILE_OFFSET_VA = 0x4F86A0
HOUSE_MOVIE_COUNT = 161


def pe_reader(exe: bytes):
    pe = struct.unpack_from("<I", exe, 0x3C)[0]
    sections = struct.unpack_from("<H", exe, pe + 6)[0]
    optional = struct.unpack_from("<H", exe, pe + 20)[0]
    image_base = struct.unpack_from("<I", exe, pe + 24 + 28)[0]
    table = []
    for i in range(sections):
        base = pe + 24 + optional + i * 40
        vsize, va, rsize, raw = struct.unpack_from("<IIII", exe, base + 8)
        table.append((image_base + va, max(vsize, rsize), raw))

    def offset(address: int) -> int:
        for start, size, raw in table:
            if start <= address < start + size:
                return address - start + raw
        raise ValueError(f"Address {address:#x} is outside the executable")

    def string(address: int) -> str:
        start = offset(address)
        return exe[start:exe.index(b"\0", start)].decode("latin-1")

    return offset, string


def house_movies(exe: bytes) -> list:
    offset, string = pe_reader(exe)
    result = []
    for i in range(HOUSE_MOVIE_COUNT):
        base = offset(HOUSE_MOVIES_FILE_OFFSET_VA + i * 16)
        name_pointer = struct.unpack_from("<I", exe, base)[0]
        result.append({"index": i, "name": string(name_pointer), "type": exe[base + 12], "soundSet": exe[base + 13]})
    return result


def tsv_rows(text: bytes) -> list:
    return [line.split("\t") for line in text.decode("latin-1").splitlines()]


def build(data_folder: Path) -> dict:
    anims = find_child(data_folder, "Anims")
    data = find_child(data_folder, "Data")
    music = find_child(data_folder, "Music")
    vids = {name: read_vid(find_child(anims, name)) for name in ("mightdod.vid", "magicdod.vid")}
    movie_names = {}
    for archive, entries in vids.items():
        for entry in entries:
            movie_names.setdefault(entry["name"].rsplit(".", 1)[0].lower(), archive)

    text_lod = read_lod(find_child(data, "EnglishT.lod"))
    sound_lod = read_lod(find_child(data, "EnglishD.lod"))
    wavs = {name[:-4] for name in sound_lod if name.endswith(".wav")}

    sounds = {}
    sound_records = list(records(decode_maybe_compressed(text_lod["dsounds.bin"]), 152))
    for record in sound_records:
        name = record[:64].split(b"\0")[0].decode("latin-1")
        sound_id, sound_type, flags = struct.unpack_from("<III", record, 64)
        if sound_id == 0:
            continue  # Unused rows, the engine never asks for sound 0.
        sounds[sound_id] = {"name": name, "type": sound_type, "flags": flags, "wav": name.lower() in wavs}

    tracks = sorted(int(path.stem) for path in music.iterdir() if path.suffix.lower() == ".mp3" and path.stem.isdigit())

    maps = []
    for row in tsv_rows(decode_maybe_compressed(text_lod["mapstats.txt"]))[3:]:
        if len(row) > 28 and row[0].strip().isdigit() and row[2].strip():
            track = int(row[28]) if row[28].strip().lstrip("-").isdigit() else 0
            maps.append({"index": int(row[0]), "file": row[2].strip().lower(), "track": track,
                         "trackFile": track in tracks})

    evt_files = sorted(name for name in text_lod if name.endswith(".evt"))
    script_movies, script_sounds, house_refs, class_writers = [], [], {}, set()
    for evt in evt_files:
        for event, step, opcode, payload in evt_instructions(decode_maybe_compressed(text_lod[evt])):
            if opcode in EVENT_WRITES and struct.unpack_from("<H", payload, 0)[0] == VAR_CLASS:
                class_writers.add(f"{evt}:{event}")
            if opcode == EVENT_SHOW_MOVIE:
                name = payload[2:].split(b"\0")[0].decode("latin-1").strip().strip('"')
                if name:
                    script_movies.append({"file": evt, "event": event, "step": step, "movie": name,
                                          "flag": payload[1], "provider": movie_names.get(name.lower())})
            elif opcode == EVENT_PLAY_SOUND:
                sound_id = struct.unpack_from("<I", payload, 0)[0]
                script_sounds.append({"file": evt, "event": event, "step": step, "sound": sound_id,
                                      "record": sound_id in sounds,
                                      "wav": sound_id in sounds and sounds[sound_id]["wav"]})
            elif opcode == EVENT_SPEAK_IN_HOUSE:
                house_refs.setdefault(struct.unpack_from("<I", payload, 0)[0], []).append(f"{evt}:{event}")
            elif opcode == EVENT_MOVE_TO_MAP and len(payload) >= 26:
                house = struct.unpack_from("<H", payload, 24)[0]
                if house:
                    house_refs.setdefault(house, []).append(f"{evt}:{event}")

    exe = find_child(data_folder, "MM8-Rel.exe").read_bytes()
    table = house_movies(exe)
    houses = []
    for row in tsv_rows(decode_maybe_compressed(text_lod["2devents.txt"]))[2:]:
        if len(row) > 5 and row[0].strip().isdigit() and row[4].strip().isdigit() and row[5].strip():
            house = int(row[0])
            picture = int(row[4])
            movie = table[picture] if picture < len(table) else None
            houses.append({"house": house, "picture": picture, "movie": movie and movie["name"],
                           "provider": movie and movie_names.get(movie["name"].lower()),
                           "soundSet": movie and movie["soundSet"], "referencedBy": house_refs.get(house, [])})

    house_sound_ids = set()
    for house in houses:
        if house["soundSet"]:
            house_sound_ids.update(30000 + 100 * house["soundSet"] + kind for kind in range(1, 5))

    monster_sounds = set()
    for record in records(decode_maybe_compressed(text_lod["dmonlist.bin"]), 184):
        monster_sounds.update(s for s in struct.unpack_from("<4H", record, 12) if s)
    decoration_sounds = set()
    for record in records(decode_maybe_compressed(text_lod["ddeclist.bin"]), 84):
        sound = struct.unpack_from("<h", record, 76)[0]
        if sound:
            decoration_sounds.add(sound)

    def resolution(ids):
        ids = sorted(ids)
        return {"ids": ids, "withoutRecord": [i for i in ids if i not in sounds],
                "withoutWav": [i for i in ids if i in sounds and not sounds[i]["wav"]]}

    offset, _ = pe_reader(exe)
    spell_sounds = [struct.unpack_from("<h", exe, offset(SPELL_SOUNDS_VA + 2 * i))[0] for i in range(SPELL_ROWS)]
    used_spells = [n for n in range(1, SPELL_ROWS + 1) if n <= 99 or (n - 100) % 11 < 4]
    families = {}
    for family, rows in ENGINE_SOUNDS.items():
        if family == "spell":
            rows = [(f"spell {n}", spell_sounds[n - 1]) for n in used_spells] + rows
        families[family] = {
            "rows": [{"trigger": trigger, "sound": sound, "record": sound in sounds,
                      "wav": sound in sounds and sounds[sound]["wav"]} for trigger, sound in rows],
            "unresolved": sorted({sound for _, sound in rows if sound not in sounds or not sounds[sound]["wav"]}),
            "distinct": len({sound for _, sound in rows}),
        }
    families["spell"]["usedSpells"] = len(used_spells)
    families["spell"]["impacts"] = sum(1 for n in used_spells if spell_sounds[n - 1] + 1 in sounds)
    families["spell"]["unusedSlotsWithRecord"] = [n for n in range(1, SPELL_ROWS + 1)
                                                  if n not in used_spells and spell_sounds[n - 1] in sounds]
    families["weather"] = {"recordsNamingWeather": sorted(i for i, s in sounds.items()
                                                          if any(w in s["name"].lower() for w in WEATHER_WORDS))}

    engine_movies = [dict(entry, provider=movie_names.get(entry["name"].lower())) for entry in ENGINE_MOVIES]
    engine_tracks = [dict(entry, trackFile=entry["track"] in tracks) for entry in ENGINE_TRACKS]
    consumed_movies = ({m["name"].lower() for m in engine_movies} | {m["movie"].lower() for m in script_movies} |
                       {h["movie"].lower() for h in houses if h["movie"]})

    return {
        "catalog": {
            "movies": vids,
            "movieCount": sum(len(entries) for entries in vids.values()),
            "tracks": tracks,
            "soundRows": len(sound_records),
            "soundRecords": len(sounds),
            "soundRecordsWithoutWav": sorted(i for i, s in sounds.items() if not s["wav"]),
            "wavEntries": len(wavs),
        },
        "triggers": {
            "engineMovies": engine_movies,
            "engineTracks": engine_tracks,
            "mapTracks": maps,
            "scriptMovies": script_movies,
            "scriptSounds": script_sounds,
            "houses": houses,
            "houseSounds": resolution(house_sound_ids),
            "housesWithoutGreeting": [h["house"] for h in houses
                                      if h["soundSet"] and 30000 + 100 * h["soundSet"] + 1 not in sounds],
            "monsterSounds": resolution(monster_sounds),
            "decorationSounds": resolution(decoration_sounds),
        },
        "soundFamilies": families,
        "classWritingEvents": sorted(class_writers),
        "classWritingEventsWithMovie": sorted(class_writers & {f"{m['file']}:{m['event']}" for m in script_movies}),
        "moviesWithoutConsumer": sorted(name for name in movie_names if name not in consumed_movies),
        "evtFiles": len(evt_files),
    }


def markdown(ledger: dict) -> str:
    catalog, triggers = ledger["catalog"], ledger["triggers"]
    lines = ["# Private MM8 media ledger", "", "Generated by tools/mm8_media_ledger.py from the MM8 data folder.", ""]
    lines += ["## Catalog", "",
              f"- Movies: {catalog['movieCount']} entries " +
              ", ".join(f"({archive} {len(entries)})" for archive, entries in catalog["movies"].items()),
              f"- Music files: {len(catalog['tracks'])}, tracks {catalog['tracks']}",
              f"- Sound rows: {catalog['soundRows']}, records with an id {catalog['soundRecords']}, "
              f"WAV entries {catalog['wavEntries']}, records without a "
              f"WAV {catalog['soundRecordsWithoutWav']}",
              f"- Evt files scanned: {ledger['evtFiles']}",
              f"- Events that write a class: {len(ledger['classWritingEvents'])}, of them with a movie: "
              f"{ledger['classWritingEventsWithMovie']}",
              f"- Movies no engine call, script or house names: {ledger['moviesWithoutConsumer']}", ""]
    lines += ["## Engine movies", "", "| Movie | Consumer | Exe call | Provider |", "|---|---|---|---|"]
    lines += [f"| {m['name']} | {m['consumer']} | {m['exe']} | {m['provider']} |" for m in triggers["engineMovies"]]
    lines += ["", "## Engine tracks", "", "| Track | Consumer | File |", "|---|---|---|"]
    lines += [f"| {t['track']} | {t['consumer']} | {t['trackFile']} |" for t in triggers["engineTracks"]]
    lines += ["", "## Map tracks", "", "| Map | Track | File |", "|---|---|---|"]
    lines += [f"| {m['file']} | {m['track']} | {m['trackFile']} |" for m in triggers["mapTracks"]]
    lines += ["", "## Script movies", "", "| Evt | Event | Step | Movie | Flag | Provider |",
              "|---|---|---|---|---|---|"]
    lines += [f"| {m['file']} | {m['event']} | {m['step']} | {m['movie']} | {m['flag']} | {m['provider']} |"
              for m in triggers["scriptMovies"]]
    lines += ["", "## Script sounds", "", "| Evt | Event | Step | Sound | Record | WAV |", "|---|---|---|---|---|---|"]
    lines += [f"| {s['file']} | {s['event']} | {s['step']} | {s['sound']} | {s['record']} | {s['wav']} |"
              for s in triggers["scriptSounds"]]
    lines += ["", "## Houses", "", "| House | Picture | Movie | Provider | Sound set | Referenced by |",
              "|---|---|---|---|---|---|"]
    lines += [f"| {h['house']} | {h['picture']} | {h['movie']} | {h['provider']} | {h['soundSet']} | "
              f"{', '.join(h['referencedBy'][:4])}{' ...' if len(h['referencedBy']) > 4 else ''} |"
              for h in triggers["houses"]]
    for key, title in (("houseSounds", "House sounds"), ("monsterSounds", "Monster sounds"),
                       ("decorationSounds", "Decoration sounds")):
        part = triggers[key]
        lines += ["", f"## {title}", "", f"- Ids: {len(part['ids'])}",
                  f"- Without a sound record: {part['withoutRecord']}", f"- Without a WAV: {part['withoutWav']}"]
    lines += ["", f"Houses whose sound set has no greeting: {triggers['housesWithoutGreeting']}"]
    for family, part in ledger["soundFamilies"].items():
        lines += ["", f"## {family.capitalize()} sounds", ""]
        if "rows" not in part:
            lines += [f"- Records whose name names weather: {part['recordsNamingWeather']}"]
            continue
        lines += [f"- Triggers: {len(part['rows'])}, distinct ids {part['distinct']}, unresolved {part['unresolved']}"]
        lines += [f"- {key}: {value}" for key, value in part.items() if key not in ("rows", "unresolved", "distinct")]
        lines += ["", "| Trigger | Sound | Record | WAV |", "|---|---|---|---|"]
        lines += [f"| {r['trigger']} | {r['sound']} | {r['record']} | {r['wav']} |" for r in part["rows"]]
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", default=os.environ.get("OPENENROTH_MM8_PATH"))
    parser.add_argument("--json", required=True)
    parser.add_argument("--md", required=True)
    args = parser.parse_args()
    if not args.data:
        parser.error("Pass --data or set OPENENROTH_MM8_PATH")
    ledger = build(Path(args.data))
    Path(args.json).write_text(json.dumps(ledger, indent=1))
    Path(args.md).write_text(markdown(ledger))
    return 0


if __name__ == "__main__":
    sys.exit(main())
