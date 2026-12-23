#!/usr/bin/env python3
"""Generate the private MM8 EVT and NPC write ledger from an installed game."""

import argparse
from collections import defaultdict, deque
from dataclasses import dataclass
import json
import os
from pathlib import Path
import struct
import tempfile

from mm8_resource_ledger import Lod, decode_maybe_compressed
from mm8_world_ledger import Exe, find_file


# The executable dispatches native opcodes 1 through 68 at 0x446744.
HINTS = {4, 5}
HEADERS = {31, 37, 38, 53, 61}
TOPIC_OPS = {44, 45, 46, 52}
PARTY_ITERATION_VARIABLES = (
    {0x10, 0x15, 0x16, 0x17, 0x18, 0xE1, 0xEA, 0xF3, 0x115}
    | set(range(0x7D, 0xE1)) | set(range(0xF7, 0x115)) | set(range(0x116, 0x133)) | set(range(0x134, 0x13C))
)
VARIABLE_OPS = {14, 16, 17, 18, 44}
SELECTOR_OPS = {8, 9, 35, 59}
SELECTORS = ('slot-1', 'slot-2', 'slot-3', 'slot-4', 'slot-5', 'party', 'random', 'active')
JUMP_OFFSETS = {14: 6, 26: 12, 43: 6, 44: 6, 51: 7, 52: 7, 56: 1, 64: 6, 67: 8, 68: 4}
NPC_WRITES = {39: 'topic', 40: 'house', 47: 'news', 50: 'greeting'}

# Cross-reference EvtInstruction::parse, EvtInterpreter::executeInstruction, and Processor's date runtime.
MM6_ONLY = {20, 27, 28}
REFUSED_AT_LOAD = {48, 54, 55}
ABSENT_WITH_HANDLERS = {5, 8, 9, 10, 24, 33, 38, 43, 49, 52, 56, 58, 60, 61, 62}
EXPECTED_SHIPPED = {
    1, 2, 3, 4, 6, 7, 11, 12, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26, 29, 30, 31, 32, 34, 35, 36, 37,
    39, 40, 41, 42, 44, 45, 46, 47, 50, 51, 53, 57, 59, 63, 64, 65, 66, 67, 68,
}


@dataclass(frozen=True)
class Record:
    offset: int
    event: int
    step: int
    opcode: int
    args: bytes


def records(blob):
    at = 0
    while at < len(blob):
        end = at + 1 + blob[at]
        if end - at < 5 or end > len(blob):
            raise ValueError(f'invalid EVT frame at {at}')
        event, step, opcode = struct.unpack_from('<HBB', blob, at + 1)
        yield Record(at, event, step, opcode, blob[at + 5:end])
        at = end


def u16(blob, at):
    return struct.unpack_from('<H', blob, at)[0]


def u32(blob, at):
    return struct.unpack_from('<I', blob, at)[0]


def event_bindings(maps, name):
    blob = decode_maybe_compressed(maps.raw(name))
    result = defaultdict(set)

    def bind_face(event, flags):
        if event and flags & 0x02000000:
            result[event].add('clickable-face')
        if event and flags & 0x04000000:
            result[event].add('pressure-face')

    if name.endswith('.blv'):
        face_bytes, sector_bytes, light_bytes = struct.unpack_from('<3I', blob, 104)
        faces = 140 + 6 * u32(blob, 136)
        face_count = u32(blob, faces)
        extras = faces + 4 + face_count * (96 + 10) + face_bytes
        extra_count = u32(blob, extras)
        for face in range(faces + 4, faces + 4 + face_count * 96, 96):
            extra = u16(blob, face + 72)
            if extra >= extra_count:
                raise ValueError('invalid indoor face extra')
            bind_face(u16(blob, extras + 4 + extra * 36 + 26), u32(blob, face + 44))
        sectors = extras + 4 + extra_count * (36 + 10)
        decorations = sectors + 4 + u32(blob, sectors) * 120 + sector_bytes + light_bytes + 4
    else:
        normals = 180 + 3 * 128 * 128
        models = normals + 4 + 128 * 128 * 2 * 6 + u32(blob, normals) * 12
        model_count = u32(blob, models)
        decorations = models + 4 + 188 * model_count
        for model in range(models + 4, models + 4 + 188 * model_count, 188):
            vertex_count, face_count, node_count = (u32(blob, model + offset) for offset in (68, 76, 92))
            faces = decorations + 12 * vertex_count
            for face in range(faces, faces + 308 * face_count, 308):
                bind_face(u16(blob, face + 292), u32(blob, face + 28))
            decorations = faces + face_count * (308 + 2 + 10) + node_count * 8

    for i in range(u32(blob, decorations)):
        event = u16(blob, decorations + 4 + i * 32 + 22)
        if event:
            result[event].add('decoration')
    return result


def table(archive, filename):
    rows = {}
    for line in archive.payload(filename).splitlines():
        columns = line.split(b'\t')
        if columns[0].isdigit():
            rows[int(columns[0])] = [cell.strip(b'"') for cell in columns]
    return rows


def npc_operand(record, definitions, house_events, global_events):
    opcode, args = record.opcode, record.args
    field = NPC_WRITES[opcode]
    target = u32(args, 0)
    if opcode == 47:
        value = u32(args, 4)
        valid = target in definitions['groups'] and bool(definitions['news'].get(value, [b'', b''])[1])
        return {'field': field, 'group': target, 'value': value, 'kind': 'group-phrase' if valid else 'unclassified'}

    slot = args[4] if opcode == 39 else None
    value = u32(args, 5 if slot is not None else 4)
    valid = bool(definitions['npcs'].get(target, [b'', b''])[1])
    if slot is not None:
        valid &= slot < 6
    kind = 'clear' if value == 0 else 'unclassified'
    if value and opcode == 39 and value in definitions['topics'] and definitions['topics'][value][1]:
        if value in global_events:
            kind = 'global-event'
        elif 600 <= value < 650:
            kind = 'native-recruit-topic'
    if value and opcode == 40 and value in house_events and definitions['houses'].get(value, [b''] * 6)[5]:
        kind = 'scripted-house'
    if value and opcode == 50 and value in definitions['greetings']:
        kind = 'spoken-greeting' if any(definitions['greetings'][value][1:3]) else 'silent-authored-greeting'
    row = {'field': field, 'npc': target, 'value': value, 'kind': kind if valid else 'unclassified'}
    if slot is not None:
        row['slot'] = slot
    return row


def destinations(record, mode):
    opcode, args = record.opcode, record.args
    if mode == 'topic':
        if opcode in {1, 45}:
            return ()
        return (record.step + 1, args[JUMP_OFFSETS[opcode]]) if opcode in {44, 52} else (record.step + 1,)
    if opcode == 1:
        return ()
    if opcode == 36:
        return (args[0],)
    if opcode == 25:
        return tuple(args[:sum(bool(target) for target in args[:6])])
    if opcode in JUMP_OFFSETS and opcode not in TOPIC_OPS:
        return (record.step + 1, args[JUMP_OFFSETS[opcode]])
    return (record.step + 1,)


def explicit_targets(record):
    opcode, args = record.opcode, record.args
    if opcode in JUMP_OFFSETS:
        return (args[JUMP_OFFSETS[opcode]],)
    if opcode == 36:
        return (args[0],)
    if opcode == 25:
        return tuple(target for target in args[:6] if target)
    return ()


def walk_event(event, entry_steps, topic_entry):
    # Both sides of conditions are explored. UI and state prerequisites are tested in the game.
    todo = deque((step, 'implicit', 'event') for step in sorted(entry_steps))
    if topic_entry:
        todo.append((0, 'topic-party', 'topic'))
    visited = set()
    arrivals = defaultdict(set)
    while todo:
        step, selector, mode = todo.popleft()
        state = (step, selector, mode)
        if step not in event or state in visited:
            continue
        visited.add(state)
        arrivals[step].add((mode, selector))
        record = event[step]
        if mode == 'event' and record.opcode == 35 and record.args[0] < len(SELECTORS):
            selector = SELECTORS[record.args[0]]
        todo.extend((nxt, selector, mode) for nxt in destinations(record, mode))
    return arrivals


def recipient(record, mode, selector):
    opcode, args = record.opcode, record.args
    if mode == 'topic':
        if opcode != 44:
            return None
        return 'party-roster' if u16(args, 0) == 0x13E else 'topic-party'
    if opcode in {8, 9, 59}:
        return SELECTORS[args[0]] if args[0] < len(SELECTORS) else 'unclassified'
    if opcode in VARIABLE_OPS - {44}:
        variable = u16(args, 0)
        if variable == 0x13E:
            return 'party-roster'
        if variable in PARTY_ITERATION_VARIABLES:
            return 'party-or-map-once'
        return selector
    if opcode == 43:
        return selector
    if opcode == 68:
        return 'retained-roster'
    return None


def opcode_dispositions(exe, used, structurally_used, unclassified):
    table_address, next_step = 0x446744, 0x4465AD
    if exe.u8(0x4447D5) != 67:
        raise ValueError('unrecognized MM8 event dispatcher')
    result = []
    for opcode in range(1, 69):
        address = u32(exe.data, exe.offset(table_address + 4 * (opcode - 1)))
        steps_over = address == next_step
        if steps_over != (opcode in HEADERS | TOPIC_OPS | MM6_ONLY):
            unclassified.append({'opcode': opcode, 'reason': 'native dispatcher differs'})
        if opcode in EXPECTED_SHIPPED and opcode in used:
            kind = 'shipped' if opcode in structurally_used else 'metadata-or-structurally-unreached'
        elif opcode not in used and opcode in REFUSED_AT_LOAD:
            kind = 'absent-and-refused-by-parser'
        elif opcode not in used and opcode in MM6_ONLY:
            kind = 'absent-and-mm6-only'
        elif opcode not in used and opcode in HINTS:
            kind = 'absent-native-hint-alias'
        elif opcode not in used and opcode in {61, 62}:
            kind = 'absent-native-date-bank-operation'
        elif opcode not in used and opcode in ABSENT_WITH_HANDLERS:
            kind = 'absent-with-engine-handler'
        else:
            kind = 'unclassified'
            unclassified.append({'opcode': opcode, 'reason': 'unexpected authored opcode domain'})
        result.append({'opcode': opcode, 'nativeDispatch': hex(address), 'disposition': kind})
    result.append({'opcode': 69, 'nativeDispatch': None, 'disposition': 'MM6 GrayFace only, refused in MM8'})
    for opcode in sorted(used - set(range(1, 69))):
        unclassified.append({'opcode': opcode, 'reason': 'opcode outside MM8 dispatch range'})
    return result


def generate(text, maps, executable):
    scripts = {}
    unclassified = []
    for filename in sorted(name for name in text.byName if name.endswith('.evt')):
        try:
            scripts[filename] = list(records(text.payload(filename)))
        except ValueError:
            unclassified.append({'script': filename, 'reason': 'invalid EVT frame'})

    map_files = {Path(name).stem + '.evt': name for name in maps.byName if name.endswith(('.blv', '.odm'))}
    for name in sorted(set(map_files) ^ (scripts.keys() - {'global.evt'})):
        unclassified.append({'script': name, 'reason': 'script and map archive disagree'})
    definitions = {key: table(text, name + '.txt') for key, name in {
        'npcs': 'npcdata', 'greetings': 'npcgreet', 'topics': 'npctopic', 'groups': 'npcgroup', 'news': 'npcnews', 'houses': '2devents',
    }.items()}
    all_records = [record for script in scripts.values() for record in script]
    global_events = {record.event for record in scripts.get('global.evt', ()) if record.opcode not in HINTS}
    topics = {u32(record.args, 5) for record in all_records if record.opcode == 39}
    topics.update(int(cell) for row in definitions['npcs'].values() for cell in row[10:16] if cell.isdigit())
    decoration_events = {u32(record.args, 0) for record in all_records if record.opcode == 42}

    used = set()
    structurally_used = set()
    ledger = []
    house_events = set()
    npc_writes = []
    for filename, script in scripts.items():
        events = defaultdict(dict)
        for record in script:
            if record.opcode not in HINTS:
                steps = events[record.event]
                if record.step != len(steps):
                    unclassified.append({'script': filename, 'byte': record.offset, 'reason': 'step out of source order'})
                steps[record.step] = record
        bindings = event_bindings(maps, map_files[filename]) if filename in map_files else {}
        for event_id, steps in events.items():
            headers = {step for step, record in steps.items() if record.opcode in HEADERS}
            visibility = any(record.opcode in TOPIC_OPS for record in steps.values()) and filename == 'global.evt'
            arrivals = walk_event(steps, {0} | {step + 1 for step in headers}, visibility)
            entry_sources = set(bindings.get(event_id, ()))
            if filename == 'global.evt' and event_id in topics:
                entry_sources.add('npc-topic')
            if filename == 'global.evt' and event_id in decoration_events:
                entry_sources.add('decoration-rebind')
            if headers:
                entry_sources.add('trigger')
            for step, record in steps.items():
                row = {'script': filename, 'event': event_id, 'step': step, 'byte': record.offset, 'opcode': record.opcode,
                       'entrySources': sorted(entry_sources), 'reach': 'structural' if step in arrivals else 'no path from entry'}
                used.add(record.opcode)
                if step in arrivals:
                    structurally_used.add(record.opcode)
                if record.opcode == 2 and entry_sources and any(mode == 'event' for mode, _ in arrivals[step]):
                    house_events.add(u32(record.args, 0))
                if record.opcode in VARIABLE_OPS:
                    row['nativeVariable'] = u16(record.args, 0)
                    if not 0 < row['nativeVariable'] <= 0x13E:
                        unclassified.append({**row, 'reason': 'variable outside MM8 dialect'})
                if record.opcode in SELECTOR_OPS:
                    row['nativeSelector'] = record.args[0]
                    if record.args[0] >= len(SELECTORS):
                        unclassified.append({**row, 'reason': 'selector outside MM8 dialect'})
                if any(target not in steps for target in explicit_targets(record)):
                    unclassified.append({**row, 'reason': 'branch targets a missing step'})
                row['recipients'] = sorted({owner for mode, selector in arrivals[step] if (owner := recipient(record, mode, selector))})
                ledger.append(row)
                if record.opcode in NPC_WRITES:
                    npc_writes.append((row, record))
        for record in script:
            if record.opcode in HINTS:
                used.add(record.opcode)
                ledger.append({'script': filename, 'event': record.event, 'byte': record.offset,
                               'opcode': record.opcode, 'reach': 'hint metadata'})
    npc_ledger = []
    for row, record in npc_writes:
        domain = npc_operand(record, definitions, house_events, global_events)
        npc_ledger.append({**row, **domain})
        if domain['kind'] == 'unclassified':
            unclassified.append(npc_ledger[-1])
    dispositions = opcode_dispositions(executable, used, structurally_used, unclassified)
    return {'evtRecords': sorted(ledger, key=lambda row: (row['script'], row['byte'])),
            'opcodeDispositions': dispositions, 'npcWrites': npc_ledger, 'unclassified': unclassified}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='MM8 installation directory containing Data and MM8-Rel.exe')
    args = parser.parse_args()
    target = os.environ.get('ENROTH_MM8_LEDGER_DIR')
    if not target:
        parser.error('set ENROTH_MM8_LEDGER_DIR to a private output directory')
    directory = Path(target).resolve()
    if any((path / '.git').exists() for path in (directory, *directory.parents)):
        parser.error('choose a private directory outside any Git worktree')
    text = Lod(find_file(args.install, 'EnglishT.lod'))
    maps = Lod(find_file(args.install, 'games.lod'))
    exe = Exe(find_file(args.install, 'MM8-Rel.exe'))
    result = generate(text, maps, exe)
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode='w', dir=directory, delete=False) as output:
        try:
            json.dump(result, output, indent=2)
            output.write('\n')
            output.close()
            os.replace(output.name, directory / 'mm8-evt-ledger.json')
        finally:
            Path(output.name).unlink(missing_ok=True)
    count = len(result['unclassified'])
    print(f'MM8 EVT ledger written with {count} unclassified rows')
    return bool(count)


if __name__ == '__main__':
    raise SystemExit(main())
