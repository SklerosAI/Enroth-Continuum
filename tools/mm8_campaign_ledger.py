#!/usr/bin/env python3
"""Writes a private ledger of the MM8 campaign's quest routes, choices, ending, movies and promotions.

The script reads an MM8 install in place and never copies game files. The ledger it writes quotes quest notes from
the shipped data, so it belongs in a private folder, never in Git. `MM8CampaignLedger.*` game tests check the same
facts against the running engine, and `--cpp` prints the tables they pin.

Usage: mm8_campaign_ledger.py <MM8 install folder> <output .json> [--cpp]
"""

import json
import os
import struct
import sys
import zlib
from collections import defaultdict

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
VALUE_RANGES = {QBIT: (1, 512), ITEM: (1, 799), AWARD: (1, 512), AUTONOTE: (1, 300), PLAYER_BIT: (1, 512)}
BRANCH_BITS = [19, 20, 21, 22, 23, 27, 34, 56, 228, 229, 230, 231, 232, 233, 234]  # Alliances, the ending, grudges.
ALLIANCE_RIVALS = [(21, 22), (22, 21), (19, 20), (20, 19)]
ENDING_HOUSES = (600, 601)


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
    """Returns `{event: [step dict]}` in file order, with the operands the ledger reads."""
    events = defaultdict(list)
    pos = 0
    while pos < len(blob):
        size = blob[pos]
        event, step, raw = struct.unpack_from('<HBB', blob, pos + 1)
        data = blob[pos + 5:pos + 1 + size]
        op = OPCODES.get(raw, 'op%d' % raw)
        ir = {'step': step, 'op': op}
        if op == 'SpeakInHouse':
            ir['house'] = struct.unpack_from('<I', data, 0)[0]
        elif op == 'ShowMovie':
            ir['movie'] = data[2:].split(b'\0')[0].decode('latin1').strip().strip('"').strip().lower()
        elif op in VARIABLE_STEPS:
            ir['var'], ir['value'] = struct.unpack_from('<HI', data, 0)
        events[event].append(ir)
        pos += size + 1
    return events


def rows(text):
    return [line.split('\t') for line in text.decode('latin1').split('\r\n')[1:] if line]


def value_handled(ir):
    var, value = ir['var'], ir['value']
    if var in (CLASS, PLAYERS):
        return True
    if FIRST_SKILL <= var <= LAST_SKILL:
        return value <= (63 if ir['op'] == 'Subtract' else 0x1FF)
    low, high = VALUE_RANGES.get(var, (value, value))
    return low <= value <= high


def ordered(locations):
    return ' '.join('%s:%d' % at for at in sorted(locations, key=lambda at: (at[0] != 'global', at[0], at[1])))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    text = Lod(os.path.join(sys.argv[1], 'Data', 'EnglishT.lod'))
    maps = [row[2].strip().lower()[:-4] for row in rows(text.read('mapstats.txt'))[1:]
            if len(row) > 2 and row[0].strip().isdigit() and row[2].strip().lower().endswith(('.odm', '.blv'))]
    scripts = {name: decode(text.read(name + '.evt')) for name in ['global'] + maps if name + '.evt' in text.entries}

    journal, notes = [], {}
    for row in rows(text.read('quests.txt')):
        if row and row[0].strip().isdigit():
            body = row[1].strip().strip('"') if len(row) > 1 else ''
            if body not in ('', '0'):
                journal.append(int(row[0]))
            notes[int(row[0])] = row[2].strip().strip('"') if len(row) > 2 else ''

    setters, clearers, checks = defaultdict(set), defaultdict(set), defaultdict(set)
    promotions, endings, movies, skipped, opcodes = defaultdict(list), [], [], [], set()
    for name, events in scripts.items():
        for event, steps in events.items():
            for ir in steps:
                opcodes.add(ir['op'])
                if ir['op'] == 'SpeakInHouse' and ir['house'] in ENDING_HOUSES:
                    endings.append('%s:%d:%d %d' % (name, event, ir['step'], ir['house']))
                if ir['op'] == 'ShowMovie':
                    movies.append('%s:%d %s' % (name, event, ir['movie']))
                if ir['op'] not in VARIABLE_STEPS:
                    continue
                if not value_handled(ir):
                    skipped.append('%s:%d:%d' % (name, event, ir['step']))
                if ir['var'] == QBIT and ir['op'] in ('Add', 'Set'):
                    setters[ir['value']].add((name, event))
                if ir['var'] == QBIT and ir['op'] == 'Subtract':
                    clearers[ir['value']].add((name, event))
                if ir['var'] == QBIT and ir['op'] == 'Compare':
                    checks[ir['value']].add((name, event))
                if ir['var'] == CLASS and ir['op'] in ('Add', 'Set'):
                    promotions['%s:%d' % (name, event)].append(ir['value'])

    bits = sorted(set(journal) | set(BRANCH_BITS))
    ledger = {
        'scripts': len(scripts),
        'quest_bits': [{'bit': bit, 'journal': bit in journal, 'notes': notes.get(bit, ''),
                        'setters': ordered(setters[bit]), 'clearers': ordered(clearers[bit])} for bit in bits],
        'alliance_guards': [{'alliance': alliance, 'rival': rival, 'setters': ordered(setters[alliance]),
                             'checked': all(at in checks[rival] for at in setters[alliance])}
                            for alliance, rival in ALLIANCE_RIVALS],
        'endings': endings,
        'movies': sorted(movies),
        'promotions': [{'at': at, 'native_class': sorted(set(classes)), 'steps': len(classes)}
                       for at, classes in sorted(promotions.items(), key=lambda kv: (kv[0].split(':')[0], int(kv[0].split(':')[1])))],
        'skipped_steps': skipped,
        'opcodes': sorted(opcodes),
    }
    with open(sys.argv[2], 'w') as f:
        json.dump(ledger, f, indent=1)

    if '--cpp' in sys.argv:
        for route in ledger['quest_bits']:
            print('    QuestBitRoute{%d, %s, "%s", "%s"},' % (route['bit'], str(route['journal']).lower(),
                                                              route['setters'], route['clearers']))
        for promotion in ledger['promotions']:
            print('    PromotionEvent{"%s", %d, %d},' % (promotion['at'], promotion['native_class'][0], promotion['steps']))


if __name__ == '__main__':
    main()
