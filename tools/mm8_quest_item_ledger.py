#!/usr/bin/env python3
"""Audit MM8 quest-item operands and placements in situ and emit only identifiers."""

import argparse
import json
import struct
from collections import defaultdict
from pathlib import Path

from mm8_campaign_ledger import ITEM, QBIT, Lod, decode, table
from mm8_campaign_map_sources import item_placements
from mm8_world_ledger import Exe, find_file


def native_recoveries(exe):
    def u32(address):
        return struct.unpack_from("<I", exe.data, exe.offset(address))[0]

    first = u32(0x4B2AE8)
    end = u32(0x4B2B3C)
    if end <= first or (end - first) % 8 or end - first > 64 * 8:
        raise ValueError("Invalid native Seer table bounds")
    return {u32(address): exe.i16(address - 4) for address in range(first, end, 8)}


def scan(install):
    text = Lod(install / "Data" / "EnglishT.lod")
    maps = Lod(install / "Data" / "games.lod")
    seer = native_recoveries(Exe(find_file(install, "mm8-rel.exe")))
    catalog = dict(table(text, "items.txt"))
    candidates = set(seer) | {516, 519, 732}
    candidates.update(item for item, row in catalog.items()
                      if 600 <= item <= 662 and row[11] != "1" and row[3] == "0")
    sources, uses, consumers, bit_setters, bit_clearers = (defaultdict(set) for _ in range(5))
    files = {row[2].strip().lower() for _, row in table(text, "mapstats.txt")
             if len(row) > 2 and row[2].strip().lower().endswith((".blv", ".odm"))}
    for filename in sorted(files):
        for item, kind, index, slot in item_placements(maps, filename):
            if item in candidates:
                sources[item].add(f"{filename[:-4]}/{kind}/{index}/{slot}")
    events = sorted(name for name in text.entries if name.endswith(".evt"))
    for filename in events:
        for event, steps in decode(text.read(filename)).items():
            for action in steps:
                at = f"{filename[:-4]}:{event}.{action['step']}"
                op = action["op"]
                if action.get("var") == ITEM and action["value"] in candidates:
                    dest = sources if op in ("Add", "Set") else consumers if op == "Subtract" else uses
                    dest[action["value"]].add(at)
                if action.get("var") == QBIT:
                    if op in ("Add", "Set"):
                        bit_setters[action["value"]].add(at)
                    if op == "Subtract":
                        bit_clearers[action["value"]].add(at)
                if "item" in action and action["item"] in candidates:
                    dest = sources if action.get("give", True) else consumers
                    dest[action["item"]].add(at)
                if op in ("CheckItemsCount", "RemoveItems"):
                    dest = uses if op == "CheckItemsCount" else consumers
                    for item in candidates.intersection(range(action["min_item"], action["max_item"] + 1)):
                        dest[item].add(at)
    return {
        "maps": len(files), "evt_files": len(events),
        "items": [{
            "id": item,
            "value": int(catalog[item][3]),
            "sources": sorted(sources[item]),
            "consumers": sorted(consumers[item]),
            "checks": sorted(uses[item]),
            "native_seer_bit": seer.get(item),
            "native_seer_setters": sorted(bit_setters[seer.get(item)]),
            "native_seer_clearers": sorted(bit_clearers[seer.get(item)]),
        } for item in sorted(candidates)],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path)
    args = parser.parse_args()
    print(json.dumps(scan(args.install), indent=2))


if __name__ == "__main__":
    main()
