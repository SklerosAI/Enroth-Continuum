#!/usr/bin/env python3
"""Write the authored MM8 campaign ledger beneath ENROTH_MM8_LEDGER_DIR.

Usage: mm8_campaign_ledger.py <MM8 install folder>
"""

import argparse
import json
import os
import struct
import tempfile
import zlib
from collections import defaultdict
from pathlib import Path

from mm8_campaign_coverage import QUEST_CATALOGUE, add_coverage
from mm8_campaign_map_sources import item_placements

OPCODES = {
    1: 'Exit', 2: 'SpeakInHouse', 3: 'PlaySound', 4: 'MouseOver', 5: 'LocationName', 6: 'MoveToMap', 7: 'OpenChest',
    8: 'ShowFace', 9: 'ReceiveDamage', 10: 'SetSnow', 11: 'SetTexture', 12: 'ShowMovie', 13: 'SetSprite',
    14: 'Compare', 15: 'ChangeDoorState', 16: 'Add', 17: 'Subtract', 18: 'Set', 19: 'SummonMonsters',
    21: 'CastSpell', 22: 'SpeakNPC', 23: 'SetFacesBit', 24: 'ToggleActorFlag', 25: 'RandomGoTo', 26: 'InputString',
    29: 'StatusText', 30: 'ShowMessage', 31: 'OnTimer', 32: 'ToggleIndoorLight', 33: 'PressAnyKey', 34: 'SummonItem',
    35: 'ForPartyMember', 36: 'Jmp', 37: 'OnMapReload', 38: 'OnLongTimer', 39: 'SetNPCTopic', 40: 'MoveNPC',
    41: 'GiveItem', 42: 'ChangeEvent', 43: 'CheckSkill', 44: 'OnCanShowDialogItemCmp', 45: 'EndCanShowDialogItem',
    46: 'SetCanShowDialogItem', 47: 'SetNPCGroupNews', 48: 'SetActorGroup', 49: 'NPCSetItem', 50: 'SetNPCGreeting',
    51: 'IsActorKilled', 52: 'CanShowTopic_IsActorKilled', 53: 'OnMapLeave', 54: 'ChangeGroup', 55: 'ChangeGroupAlly',
    56: 'CheckSeason', 57: 'ToggleActorGroupFlag', 58: 'ToggleChestFlag', 59: 'CharacterAnimation', 60: 'SetActorItem',
    61: 'OnDateTimer', 62: 'EnableDateTimer', 63: 'StopAnimation', 64: 'CheckItemsCount', 65: 'RemoveItems',
    66: 'SpecialJump', 67: 'IsTotalBountyHuntingAwardInRange', 68: 'IsNPCInParty',
}
VARIABLE_STEPS = ('Compare', 'OnCanShowDialogItemCmp', 'Add', 'Subtract', 'Set')

# Raw MM8 variable numbers, before the engine's MM8 dialect renumbers them.
CLASS, AWARD, QBIT, ITEM = 0x02, 0x0C, 0x10, 0x11
FIRST_SKILL, LAST_SKILL = 0x44, 0x6A
AUTONOTE, PLAYER_BIT, PLAYERS = 0xE1, 0xE9, 0x13E
GOLD, RANDOM_GOLD, EQUIPPED_ITEM = 0x15, 0x16, 0x13D
ALLIANCE_BITS = {19, 20, 21, 22, 23, 34}
ALLIANCE_RIVALS = [(19, 20), (21, 22)]
ENDING_HOUSES = (600, 601)
TOPIC_BRANCHES = {"OnCanShowDialogItemCmp", "CanShowTopic_IsActorKilled"}
TOPIC_OPS = TOPIC_BRANCHES | {"SetCanShowDialogItem", "EndCanShowDialogItem"}
HINTS = {"MouseOver", "LocationName"}
TRIGGERS = {"OnMapReload", "OnMapLeave", "OnTimer", "OnLongTimer", "OnDateTimer"}
MESSAGES = {"StatusText", "ShowMessage"}
NON_EFFECTS = HINTS | TOPIC_OPS | TRIGGERS | {"Exit", "Jmp", "RandomGoTo", "ForPartyMember"}
REWARD_VARS = {CLASS, AWARD, ITEM, GOLD, RANDOM_GOLD, PLAYERS, 0x09, 0x0D, 0xF5}
ENDING_ARRIVAL = "out02:3"
NATIVE_NPC_ROWS, NATIVE_NPC_TEXT_ROWS = 550, 1000

OPERANDS = {
    "SpeakInHouse": ("<I", "house"),
    "SpeakNPC": ("<I", "npc"),
    "OpenChest": ("<B", "chest"),
    "Jmp": ("<B", "target"),
    "InputString": ("<IIIB", "question", "answer1", "answer2", "target"),
    "IsActorKilled": ("<BIBBB", "policy", "actor", "count", "invisible_as_dead", "target"),
    "CanShowTopic_IsActorKilled": ("<BIBBB", "policy", "actor", "count", "invisible_as_dead", "target"),
    "CheckItemsCount": ("<HHHB", "min_item", "max_item", "count", "target"),
    "RemoveItems": ("<HHH", "min_item", "max_item", "count"),
    "CheckSkill": ("<BBIB", "skill", "mastery", "rank", "target"),
    "CheckSeason": ("<BB", "season", "target"),
    "IsNPCInParty": ("<IB", "roster", "target"),
    "IsTotalBountyHuntingAwardInRange": ("<iiB", "minimum", "maximum", "target"),
    "SetCanShowDialogItem": ("<B", "show"),
    "SetNPCTopic": ("<IBI", "npc", "slot", "topic"),
    "MoveNPC": ("<II", "npc", "house"),
    "GiveItem": ("<BBI", "treasure_level", "treasure_type", "item"),
    "SummonItem": ("<I", "item"),
    "SetActorItem": ("<IIB", "actor", "item", "give"),
    "NPCSetItem": ("<IIB", "npc", "item", "give"),
    "SummonMonsters": ("<BBBiiiII", "type", "level", "count", "x", "y", "z", "group", "name_id"),
    "ChangeEvent": ("<I", "event"),
    "ForPartyMember": ("<B", "selector"),
    "ShowMessage": ("<I", "message"),
    "StatusText": ("<I", "message"),
}


class Lod:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        version = self.data[4:84].split(b'\0')[0]
        _, offset, _, _, count, _ = struct.unpack_from('<16sIIIHH', self.data, 256)
        wide = b'VIII' in version  # MM8 text archives use 64-byte names.
        self.entries = {}
        for i in range(count):
            if wide:
                name, start, size, _ = struct.unpack_from('<64sIII', self.data, offset + 76 * i)
            else:
                name, start, size, _, _, _ = struct.unpack_from('<16sIIIHH', self.data, offset + 32 * i)
            self.entries[name.split(b'\0')[0].decode('latin1').lower()] = (offset + start, size)

    def read(self, name):
        start, size = self.entries[name.lower()]
        blob = self.data[start:start + size]
        if len(blob) >= 16 and blob[4:8] == b'mvii':
            packed, unpacked = struct.unpack_from('<II', blob, 8)
            body = blob[16:16 + packed]
            return zlib.decompress(body) if unpacked else body
        if len(blob) > 96 and blob[16:64].strip(b'\0') == b'':  # MM8 language entry header.
            packed, = struct.unpack_from('<I', blob, 68)
            unpacked, = struct.unpack_from('<I', blob, 88)
            if 96 + packed == len(blob):
                body = blob[96:]
                return zlib.decompress(body) if unpacked else body
        return blob


def decode(blob):
    """Read the event records in file order using EvtInstruction.cpp's MM8 operand layout."""
    events = defaultdict(list)
    pos = 0
    while pos < len(blob):
        size = blob[pos]
        if size < 4 or pos + 1 + size > len(blob):
            raise ValueError("Invalid MM8 EVT record size")
        event, step, raw = struct.unpack_from('<HBB', blob, pos + 1)
        data = blob[pos + 5:pos + 1 + size]
        op = OPCODES.get(raw, 'op%d' % raw)
        ir = {'step': step, 'op': op, 'offset': pos}
        if op in OPERANDS:
            fmt, *fields = OPERANDS[op]
            ir.update(zip(fields, struct.unpack_from(fmt, data)))
        if op == 'ShowMovie':
            ir['movie'] = data[2:].split(b'\0')[0].decode('latin1').strip().strip('"').strip().lower()
        elif op in VARIABLE_STEPS:
            ir['var'], ir['value'] = struct.unpack_from('<HI', data, 0)
            if op in ('Compare', 'OnCanShowDialogItemCmp'):
                ir['target'] = data[6]
        elif op == 'MoveToMap':
            ir['house'], ir['exit_picture'] = struct.unpack_from('<HB', data, 24)
            ir['map'] = data[27:].split(b'\0')[0].decode('latin1').lower()
        elif op == 'RandomGoTo':
            ir['targets'] = [target for target in data[:6] if target]
        events[event].append(ir)
        pos += size + 1
    return events


def table(archive, filename):
    for line in archive.read(filename).decode('latin1').split('\n'):
        row = line.removesuffix('\r').split('\t')
        if row[0].strip().isdigit():
            yield int(row[0]), row


def event_paths(records, start, topic=False):
    """Enumerate local paths without assuming that branch assignments are globally reachable."""
    steps = {ir["step"]: ir for ir in records if ir["op"] not in HINTS}
    stack = [(start, (), (), True)]
    while stack:
        step, branches, visited, visible = stack.pop()
        ir = steps.get(step)
        if step in visited:
            yield branches, visited, "cycle", visible
            continue
        if ir is None:
            yield branches, visited, "fallthrough", visible
            continue
        op = ir["op"]
        visited += (step,)
        if op == "Exit" or (topic and op == "EndCanShowDialogItem"):
            yield branches, visited, "exit", visible
        elif not topic and op == "Jmp":
            stack.append((ir["target"], branches, visited, visible))
        elif not topic and op == "RandomGoTo":
            for target in reversed(sorted(set(ir["targets"]))):
                stack.append((target, branches + ((step, target),), visited, visible))
        elif (op in TOPIC_BRANCHES if topic else "target" in ir and op not in TOPIC_BRANCHES):
            stack.append((ir["target"], branches + ((step, True),), visited, visible))
            stack.append((step + 1, branches + ((step, False),), visited, visible))
        else:
            if topic and op == "SetCanShowDialogItem":
                visible = bool(ir["show"])
            stack.append((step + 1, branches, visited, visible))


def variable_dependency(var):
    if var in (QBIT, AWARD, AUTONOTE, PLAYER_BIT):
        return "event", {QBIT: "quest-bit", AWARD: "award", AUTONOTE: "autonote", PLAYER_BIT: "character-bit"}[var]
    if var in (ITEM, EQUIPPED_ITEM):
        return "item", "owned-item" if var == ITEM else "equipped-item"
    if var in (CLASS, PLAYERS, 0xEA):
        return "npc", {CLASS: "class", PLAYERS: "roster", 0xEA: "hired-npc"}[var]
    if 0x7D <= var <= 0xE0:
        return "map", "local-variable"
    if var in (0x12, 0x13, 0x14, 0xF6) or 0xF7 <= var <= 0x114:
        return "event", "calendar-or-timer"
    if 0x115 <= var <= 0x133:
        return "map", "regional-state"
    if (0x03 <= var <= 0x0B or 0x14 <= var <= 0x7C or var in (0x0D, 0xF5)
            or 0x134 <= var <= 0x13C):
        return "service", "party-resource"
    return "unclassified", "unknown-variable"


PREDICATES = {
    "IsActorKilled": ("map", "actor-kill", "policy", "actor", "count", "invisible_as_dead"),
    "CanShowTopic_IsActorKilled": ("map", "actor-kill", "policy", "actor", "count", "invisible_as_dead"),
    "CheckItemsCount": ("item", "item-count", "min_item", "max_item", "count"),
    "CheckSkill": ("service", "skill-rank", "skill", "mastery", "rank"),
    "CheckSeason": ("event", "calendar", "season"),
    "IsNPCInParty": ("npc", "actable-roster-member", "roster"),
    "IsTotalBountyHuntingAwardInRange": ("service", "bounty-range", "minimum", "maximum"),
    "InputString": ("event", "answer", "question", "answer1", "answer2"),
}


def predicate(ir):
    if ir["op"] in ("Compare", "OnCanShowDialogItemCmp"):
        dependency, kind = variable_dependency(ir["var"])
        return dependency, kind, {"variable": ir["var"], "value": ir["value"]}
    dependency, kind, *fields = PREDICATES[ir["op"]]
    return dependency, kind, {field: ir[field] for field in fields}


# Main story journal IDs and the unassigned journal entries retained under the owner's ruling.
MAIN_JOURNAL = {3, 7, 9, 11, 13, 14, 15, 16, 17, 18, 25, 26, 28, 30, 31, 33, 36, 41, 42, 43, 44, 46, 48, 50, 52, 54, 85, 91, 284}
UNASSIGNED_JOURNAL = {5, 132, 172}

# Event-level witnesses. The ledger distinguishes these bounded cases from per-branch coverage.
INPUT_WITNESSES = {
    "d19:201": "MM8Alliances.*",
    "d22:201": "MM8Alliances.*",
    "global:103": "MM8Alliances.NecromancersGuildRefusesTheBrazierFromAnAllyOfTheSun",
    ENDING_ARRIVAL: "MM8CampaignLedger.EndingEpilogue*:MM8BorderTravel.ReturningToRavenshoreBeforeTheLastLordDoesNotPlayTheEnding",
}


def is_reward(ir):
    return ir["op"] == "GiveItem" or (
        ir["op"] in ("Add", "Set") and (ir["var"] in REWARD_VARS or FIRST_SKILL <= ir["var"] <= LAST_SKILL)
    )


def reward_controls(steps, branches, outcomes, topic_owners):
    gates = [steps[step] for step, _ in branches]
    return sorted({
        label for active, label in (
            (any(o["op"] == "Subtract" and o["var"] in (ITEM, GOLD) or o["op"] == "RemoveItems" for o in outcomes),
             "consumes-resource"),
            (any(o["op"] in ("Add", "Subtract", "Set") and "var" in g and o["var"] == g["var"]
                 and (o["var"] >= 0x7D and o["var"] <= 0xE0 or o["value"] == g["value"])
                 for g in gates for o in outcomes), "changes-tested-state"),
            (any(o["op"] == "ChangeEvent" for o in outcomes), "replaces-map-event"),
            (any(o["op"] in ("SetNPCTopic", "MoveNPC") and o["npc"] in topic_owners for o in outcomes), "changes-topic-access"),
        ) if active
    }) or ["no-local-repeat-control-identified"]


def authored_bit_blocks(bit_guards, clearers):
    """Report unset-bit guards shared by every path to a setter, with separate direction and reset evidence."""
    return [
        {"blocker": rival, "blocked": bit, "blocker_has_authored_clear": bool(clearers[rival, "clear"]),
         "reverse_guard": bit in bit_guards.get(rival, set())}
        for bit, guards in sorted(bit_guards.items())
        for rival in sorted(guards - {bit})
    ]


def has_table_text(rows, index):
    row = rows.get(index, ())
    return len(row) > 1 and bool(row[1].strip().strip('"'))


def ending_outcomes(endings, movies, events, event_index, bit_changes, unclassified):
    calls = [
        {"at": f"{name}:{event}:{ir['step']}", "house": ir["house"], "opcode": ir["op"], "offset": ir["offset"]}
        for (name, event), records in events.items() for ir in records
        if ir["op"] in ("SpeakInHouse", "MoveToMap") and ir["house"] in ENDING_HOUSES
    ]
    for path in endings:
        steps = {ir["step"]: ir for ir in event_index[path["event"]]["steps"]}
        gates = {steps[step]["value"]: taken for step, taken in path["branches"]
                 if steps[step]["op"] == "Compare" and steps[step]["var"] == QBIT}
        path["quest_bit_tests"] = gates
        if path["event"] != ENDING_ARRIVAL or set(gates) != {19, 22, 56, 228} or not gates[56] or gates[228]:
            unclassified.append({"event": path["event"], "reason": "unexpected-certificate-gates"})
            continue
        path["alliance_tests"] = [gates[22], gates[19]]
        path["required_alliance_bits"] = [22 if gates[22] else 21, 19 if gates[19] else 20, 23]
        path["npc_movements"] = [
            {"step": step, "npc": steps[step]["npc"], "house": steps[step]["house"]}
            for step in path["steps"] if steps[step]["op"] == "MoveNPC"
        ]
        path["farewell_topics"] = [
            {"step": step, "npc": steps[step]["npc"], "slot": steps[step]["slot"], "topic": steps[step]["topic"]}
            for step in path["steps"] if steps[step]["op"] == "SetNPCTopic" and steps[step]["topic"]
        ]
    variants = {tuple(path.get("alliance_tests", ())) for path in endings}
    if [(call["at"], call["house"]) for call in calls] != [("out02:3:6", 600)] or len(endings) != 4 or len(variants) != 4:
        unclassified.append({"reason": "unexpected-ending-certificate-path"})
    return {
        "certificate_calls": calls, "paths": endings, "movies": movies,
        "last_lord_setters": sorted(bit_changes[56, "set"]),
        "native_victory": {"house_dispatch": "0x4443DF", "certificate": "0x4BFA20", "movie_call": "0x4BFA95"},
        "non_victory_outcomes": [
            {"id": "before-last-lord", "source": "out02:3:1-3", "tests": [
                "MM8BorderTravel.ReturningToRavenshoreBeforeTheLastLordDoesNotPlayTheEnding"]},
            {"id": "certificate-already-shown", "source": "out02:3:1,60-62", "tests": [
                "MM8FreshCampaignProfile.DISABLED_16_VerifyEnding"]},
            {"id": "incorrect-riddle-answer", "source": "global:164-166", "tests": [
                "MM8NativeQuestions.IncorrectBlankWhitespaceAndEscapeExecuteOnlyTheAuthoredIncorrectBranch"]},
            {"id": "defeat-before-ravenshore", "source": "MM8-Rel.exe@0x4629E2-0x462D53", "quest_bit_93": False,
             "movie_call": "0x4BFA15", "continues_on": "out01", "tests": [
                 "MM8PartyDeath.SoloDefeatOnIslandUsesNativePlacementAndFullVitalsWithoutReload"]},
            {"id": "defeat-after-ravenshore", "source": "MM8-Rel.exe@0x4629E2-0x462D53", "quest_bit_93": True,
             "movie_call": "0x4BFA15", "continues_on": "out02", "tests": [
                 "MM8PartyDeath.DungeonDefeatParksBeforeWeekAndUsesRavenshoreQuest93"]},
        ],
    }


def build_ledger(text, maps_archive):
    filenames = {
        row[2].strip().lower() for _, row in table(text, "mapstats.txt")
        if len(row) > 2 and row[2].strip().lower().endswith((".blv", ".odm"))
    }
    maps = {filename[:-4]: filename for filename in sorted(filenames)}
    authored_files = sorted(name for name in text.entries if name.endswith(".evt"))
    events = {
        (name[:-4], event): records
        for name in authored_files
        for event, records in decode(text.read(name)).items()
    }
    quest_rows = dict(table(text, "quests.txt"))
    journal = {bit for bit, row in quest_rows.items() if row[1].strip().strip('"') not in ("", "0")}
    topic_rows = dict(table(text, "npctopic.txt"))
    reply_rows = dict(table(text, "npctext.txt"))

    houses = {house for house, _ in table(text, "2devents.txt")}
    npc_rows = dict(table(text, "npcdata.txt"))
    npcs = {npc: row for npc, row in npc_rows.items() if 1 <= npc <= NATIVE_NPC_ROWS and len(row) >= 16}
    npc_houses, topic_links, house_maps, map_entries = (defaultdict(set) for _ in range(4))
    for npc, row in npcs.items():
        if house := int(row[6] or 0):
            npc_houses[npc].add(house)
        for slot, topic in enumerate(row[10:16]):
            if event := int(topic or 0):
                topic_links[event].add((npc, slot, "npcdata.txt"))

    item_sources, writes, bit_changes, bit_checks = (defaultdict(set) for _ in range(4))
    for stem, filename in maps.items():
        for item, kind, index, slot in item_placements(maps_archive, filename):
            item_sources[item].add(f"{stem}/{kind}/{index}/{slot}")
    bit_changes[85, "set"].add("new-game:MM8-Rel.exe@0x492461")
    writes[QBIT, 85, None].add("new-game:MM8-Rel.exe@0x492461")
    unclassified = []
    promotions, branch_paths, prerequisites, event_index = [], [], [], {}
    endings, movies = [], []
    active_events, bit_guards = {}, {}
    for (name, event), records in events.items():
        steps = {ir["step"]: ir for ir in records if ir["op"] not in HINTS}
        roots = {(ir["op"], ir["step"]) for ir in records if ir["op"] in TRIGGERS}
        if not roots or (0 in steps and steps[0]["op"] not in TRIGGERS):
            roots.add(("npc-topic" if name == "global" else "map-interaction", 0))
        paths = [(trigger, root, *path) for trigger, root in sorted(roots) for path in event_paths(records, root)]
        if name == "global":
            paths.extend(("topic-visibility", 0, *path) for path in event_paths(records, 0, topic=True)
                         if any(ir["op"] in TOPIC_OPS for ir in records))
        active_events[name, event] = (steps, paths)
        loc = f"{name}:{event}"
        reached = {step for trigger, _, _, visited, _, _ in paths if trigger != "topic-visibility" for step in visited}
        for ir in records:
            step, op = ir["step"], ir["op"]
            at = f"{loc}:{step}"
            if op not in OPCODES.values():
                unclassified.append({"at": at, "reason": "unknown-opcode"})
            if step not in reached:
                continue
            if op == "SetNPCTopic" and ir["topic"]:
                topic_links[ir["topic"]].add((ir["npc"], ir["slot"], at))
            elif op == "MoveNPC" and ir["house"]:
                npc_houses[ir["npc"]].add(ir["house"])
            elif op in ("SpeakInHouse", "MoveToMap") and ir["house"] and name != "global":
                house_maps[ir["house"]].add(name)
            if op == "MoveToMap" and ir["map"].endswith((".blv", ".odm")):
                map_entries[ir["map"][:-4]].add(at)
            if op == "ShowMovie":
                movies.append({"at": at, "movie": ir["movie"]})
            if op in ("Add", "Subtract", "Set"):
                var, value = ir["var"], ir["value"]
                if variable_dependency(var)[1] == "local-variable":
                    writes[var, None, name].add(at)
                else:
                    writes[var, value, None].add(at)
                if var == QBIT:
                    bit_changes[value, "clear" if op == "Subtract" else "set"].add(at)
                elif var == ITEM and op in ("Add", "Set") and value:
                    item_sources[value].add(at)
                elif var == CLASS and op in ("Add", "Set"):
                    promotions.append({"at": at, "class": value})
            elif op in ("GiveItem", "SummonItem", "NPCSetItem", "SetActorItem") and ir["item"] and ir.get("give", True):
                item_sources[ir["item"]].add(at)

    promotion_events = {row["at"].rsplit(":", 1)[0] for row in promotions}
    for (name, event), (steps, paths) in active_events.items():
        loc = f"{name}:{event}"
        npc_links = sorted(topic_links[event]) if name == "global" else []
        owners = {npc for npc, _, _ in npc_links}
        event_houses = sorted({house for npc in owners for house in npc_houses[npc]})
        event_maps = sorted({m for house in event_houses for m in house_maps[house]}) if name == "global" else [name]
        event_index[loc] = {
            "root_kinds": sorted({p[0] for p in paths}), "npc_topics": npc_links, "houses": event_houses,
            "maps": event_maps, "test": INPUT_WITNESSES.get(loc),
            "steps": list(steps.values()),
        }
        seen_predicates = set()
        for path_index, (trigger, root, branches, visited, terminal, visible) in enumerate(paths):
            topic = trigger == "topic-visibility"
            outcomes = [steps[step] for step in visited if not topic and steps[step]["op"] not in NON_EFFECTS and "target" not in steps[step]]
            rewards = [ir["step"] for ir in outcomes if is_reward(ir)]
            meaningful = [ir for ir in outcomes if ir["op"] not in MESSAGES | {"PlaySound", "CharacterAnimation"}]
            if topic:
                result = "topic-visible" if visible else "topic-hidden"
            elif rewards:
                result = "reward"
            elif meaningful:
                result = "event-effects"
            elif branches:
                result = "guarded-no-progress"
            else:
                result = "message-or-no-effect"
            path = {
                "event": loc, "path_index": path_index, "trigger": trigger, "entry_step": root, "branches": branches, "steps": visited,
                "terminal": terminal, "result": result,
            }
            if rewards:
                path["reward_steps"] = rewards
                path["repeat_signals"] = reward_controls(steps, branches, outcomes, owners)
            if branches or result in ("reward", "topic-hidden"):
                branch_paths.append(path)
            prior_unset = set()
            branch_choices = dict(branches)
            for step in visited if not topic else ():
                ir = steps[step]
                if ir.get("var") != QBIT:
                    continue
                bit = ir["value"]
                if ir["op"] == "Compare" and branch_choices.get(step) is False:
                    prior_unset.add(bit)
                elif ir["op"] in ("Add", "Set"):
                    if bit in bit_guards:
                        bit_guards[bit].intersection_update(prior_unset)
                    else:
                        bit_guards[bit] = prior_unset.copy()
                    prior_unset.discard(bit)
                elif ir["op"] == "Subtract":
                    prior_unset.discard(bit)
            for ir in meaningful:
                if ir["op"] == "SpeakInHouse" and ir["house"] in ENDING_HOUSES:
                    endings.append({**path, "house": ir["house"], "certificate_step": ir["step"]})
            for step, _ in branches:
                ir = steps[step]
                if ir["op"] == "RandomGoTo" or (step, topic) in seen_predicates:
                    continue
                seen_predicates.add((step, topic))
                dependency, kind, operands = predicate(ir)
                at = f"{loc}:{step}"
                if ir.get("var") == QBIT:
                    bit_checks[ir["value"]].add(at)
                row = {
                    "at": at, "phase": "visibility" if topic else "execution", "dependency": dependency,
                    "kind": kind, "operands": operands, "maps": event_maps, "npcs": sorted(owners),
                    "houses": [{"id": h, "in_table": h in houses} for h in event_houses],
                }
                if loc == ENDING_ARRIVAL and ir.get("var") == QBIT and ir["value"] in (19, 22, 56, 228):
                    row["test"] = INPUT_WITNESSES[loc]
                    row["test_disposition"] = "bounded-input-witness"
                elif ir.get("var") == CLASS and loc in promotion_events:
                    row["test"] = "MM8CampaignLedger.ClassChangesHappenOnlyInPromotionTopics"
                    row["test_disposition"] = "promotion-event-catalogue"
                else:
                    row["test_disposition"] = "ledger-only"
                sources = set()
                if kind in ("owned-item", "equipped-item"):
                    sources = item_sources[operands["value"]]
                elif kind == "item-count":
                    sources = {source for item, records in item_sources.items()
                               if operands["min_item"] <= item <= operands["max_item"] for source in records}
                elif kind == "local-variable":
                    scopes = event_maps if name == "global" else [name]
                    sources = {source for m in scopes for source in writes[operands["variable"], None, m]}
                elif kind == "quest-bit":
                    sources = bit_changes[operands["value"], "set"] | bit_changes[operands["value"], "clear"]
                elif "variable" in operands:
                    sources = writes[operands["variable"], operands["value"], None]
                row["authored_sources"] = sorted(sources)
                if dependency == "item" and not sources:
                    row["source_disposition"] = "no-fixed-source-found"
                elif sources:
                    row["source_disposition"] = "authored-sources-listed"
                else:
                    row["source_disposition"] = {
                        "event": "event-or-party-state", "map": "loaded-map-state", "npc": "party-creation-or-roster",
                        "service": "party-progress-or-service", "unclassified": "unclassified",
                    }[dependency]
                if dependency == "unclassified":
                    unclassified.append({"at": at, "reason": "unknown-prerequisite"})
                prerequisites.append(row)

    promotion_bits = {bit for bit, checks in bit_checks.items() if any(check.rsplit(":", 1)[0] in promotion_events for check in checks)}
    journal_routes = []
    for bit in sorted(journal):
        setters, clearers = bit_changes[bit, "set"], bit_changes[bit, "clear"]
        regions = {m for site in setters | clearers if site.rsplit(":", 1)[0] in event_index
                   for m in event_index[site.rsplit(":", 1)[0]]["maps"]}
        if bit in UNASSIGNED_JOURNAL and not setters:
            category = "authored-unused"
        elif bit in UNASSIGNED_JOURNAL or not setters:
            category = "unclassified"
            unclassified.append({"bit": bit, "reason": "unexpected-journal-setters"})
        elif bit in MAIN_JOURNAL:
            category = "main"
        elif bit in promotion_bits or {site.rsplit(":", 1)[0] for site in clearers} & promotion_events:
            category = "promotion"
        elif bit == 173:
            category = "special"
        else:
            category = "regional" if len(regions) <= 1 else "side"
        journal_routes.append({"bit": bit, "category": category, "setters": sorted(setters), "clearers": sorted(clearers),
                               "checks": sorted(bit_checks[bit]), "maps": sorted(regions), "catalogue": QUEST_CATALOGUE})

    reward_paths = []
    for path in branch_paths:
        if path["result"] != "reward":
            continue
        steps = {ir["step"]: ir for ir in event_index[path["event"]]["steps"]}
        journal_bits = sorted({steps[step]["value"] for step in path["steps"]
                               if steps[step].get("var") == QBIT and steps[step]["value"] in journal})
        path["journal_bits"] = journal_bits
        if not journal_bits and path["event"] not in promotion_events:
            reward_paths.append(path)

    ledger = {
        "routes": {
            "journal": journal_routes, "promotions": promotions,
            "nonjournal_rewards": reward_paths,
            "nonjournal_state_routes": [
                {"bit": bit, "setters": sorted(bit_changes[bit, "set"]), "clearers": sorted(bit_changes[bit, "clear"]),
                 "checks": sorted(bit_checks[bit])}
                for bit in sorted({bit for bit, _ in bit_changes} | set(bit_checks)) if bit not in journal
            ],
            "native_special": [
                {"id": "arcomage-venue-wins", "quest_bits": [173, 174, 175], "handin": "global:597",
                 "runtime": "src/Engine/MM8/MM8ArcomageRules.cpp",
                 "tests": ["MM8Arcomage.EveryInnPlaysByItsOwnRulesPaysOnceAndLeadsToTheRing",
                           "MM8Arcomage.TonkHandsInOnlyAfterThePlayedLastInnWin"]},
                {"id": "bounty-hunt", "runtime": "src/Engine/MM8/MM8Bounty.cpp",
                 "tests": ["MM8Bounties.OriginalHostileActorDiesThroughAttackBeforeOneNativeClaim",
                           "MM8Bounties.RankTopicPromotesEveryMemberOnceAsTheBountyTotalGrows"]},
                {"id": "obelisk-reward", "quest_bits": list(range(186, 196)),
                 "tests": ["MM8EnvironmentEvents.ObeliskGivesItsClueOnce",
                           "MM8EnvironmentEvents.OtherObelisksRecordDistinctCluesOnlyOnce",
                           "MM8EnvironmentEvents.UnicornKingWaitsForTheLastObelisk",
                           "MM8EnvironmentEvents.LootedUnicornKingStaysGone"]},
            ],
        },
        "choices": {
            "alliance_bits": {bit: {"setters": sorted(bit_changes[bit, "set"]), "checks": sorted(bit_checks[bit])}
                              for bit in sorted(ALLIANCE_BITS)},
            "rival_pairs": [{"bits": pair, "authored_door_guards": ["d19:201", "d22:201"] if pair == (19, 20) else []}
                            for pair in ALLIANCE_RIVALS],
            "authored_bit_blocks": authored_bit_blocks(bit_guards, bit_changes),
            "failure_bits": sorted(bit for bit, row in quest_rows.items()
                                   if len(row) > 2 and any(marker in row[2].lower() for marker in ("pissed", "mad at", "lost it"))),
            "paths": branch_paths,
        },
        "ending": ending_outcomes(endings, movies, events, event_index, bit_changes, unclassified),
        "topic_index": {
            topic: {"owners": sorted(topic_links[topic]), "has_label": has_table_text(topic_rows, topic),
                    "message_rows": {ir["message"]: 1 <= ir["message"] <= NATIVE_NPC_TEXT_ROWS and has_table_text(reply_rows, ir["message"])
                                     for ir in events.get(("global", topic), ()) if ir["op"] == "ShowMessage"},
                    "has_event": ("global", topic) in events}
            for topic in sorted(set(topic_links) | set(topic_rows) | {event for name, event in events if name == "global"})
        },
        "prerequisites": prerequisites,
        "item_sources": {item: sorted(sources) for item, sources in sorted(item_sources.items())},
        "event_index": event_index,
        "script_files": authored_files,
        "table_row_counts": {"quests.txt": len(quest_rows), "npctopic.txt": len(topic_rows), "npctext.txt": len(reply_rows),
                             "npcdata.txt": len(npc_rows), "native_npcs": len(npcs), "2devents.txt": len(houses)},
        "map_index": {stem: {"file": filename, "entry_events": sorted(map_entries[stem]),
                             "script": f"{stem}.evt" if f"{stem}.evt" in text.entries else None}
                      for stem, filename in maps.items()},
        "unclassified": unclassified,
    }
    add_coverage(ledger)
    return ledger


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path)
    args = parser.parse_args()
    if not (directory := os.environ.get("ENROTH_MM8_LEDGER_DIR")):
        parser.error("Set ENROTH_MM8_LEDGER_DIR to a private output directory")
    destination = Path(directory).resolve()
    repo = Path(__file__).resolve().parents[1]
    if destination.is_relative_to(repo) and not destination.is_relative_to(repo / "local-game-data" / "mm8"):
        parser.error("Use an output directory outside the repository or under local-game-data/mm8")
    data = args.install / "Data"
    try:
        ledger = build_ledger(Lod(data / "EnglishT.lod"), Lod(data / "games.lod"))
        destination.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(mode="w", dir=destination, delete=False) as output:
            pending = Path(output.name)
            try:
                json.dump(ledger, output, indent=1)
                output.write("\n")
                output.close()
                pending.replace(destination / "mm8-campaign-ledger.json")
            finally:
                pending.unlink(missing_ok=True)
    except (OSError, ValueError, KeyError, struct.error, zlib.error) as error:
        parser.exit(1, f"Could not generate MM8 campaign ledger ({type(error).__name__})\n")
    if ledger["unclassified"]:
        parser.exit(1, "MM8 campaign ledger has unclassified rows. Review it in the private directory.\n")


if __name__ == "__main__":
    main()
