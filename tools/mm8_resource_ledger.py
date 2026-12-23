#!/usr/bin/env python3
"""Write a private ledger of an owned MM8 installation: its archives, the tables the engine reads from them, every
media reference those tables, the maps, the event scripts and the executable make, and a disposition for every
archive entry nothing references.

The ledger is decoded game data. Write it to ENROTH_MM8_LEDGER_DIR outside Git or in the ignored local-game-data vault.
The command exits with status 1 when the ledger has unclassified findings.

The decoders here are written from the record layouts, independently of the engine's C++ readers, so that
the MM8ResourceCensus and MM8ResourceProviders tests can compare the two. Usage:

    ENROTH_MM8_LEDGER_DIR=<private directory> tools/mm8_resource_ledger.py --data <MM8 folder>
"""

import argparse
import collections
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

MM8_LOD_VERSION = 'MMVIII'
LANGUAGE_NAME_SIZE = 64
LOD_IMAGE_HEADER_SIZE = 48
LANGUAGE_HEADER_SIZE = LANGUAGE_NAME_SIZE + LOD_IMAGE_HEADER_SIZE - 16
PALETTE_SIZE = 0x300
HOUSE_MOVIES_VA = 0x4F86A0  # mm8::decodeHouseMovies, 161 records of 16 bytes.
HOUSE_MOVIE_COUNT = 161
SPRITE_FRAME_FORMAT = '<12s12s8hiihhhhhh'
SPRITE_FRAME_FIELDS = ['spriteName', 'textureName'] + [f'hardwareSpriteId{i}' for i in range(8)] + [
    'scale', 'flags', 'glowRadius', 'paletteId', 'paletteIndex', 'frameLength', 'animationLength', 'pad']

# Flag bits each engine enum names. A bit outside the mask in shipped data is reported.
KNOWN_FLAGS = {
    'dsft.bin': 0x7FF7F,  # SpriteFrameFlag, src/Engine/Graphics/SpriteEnums.h. 0x80 is the runtime "loaded" bit.
    'dtft.bin': 0x3,  # Native bit 1 is FRAME_HAS_MORE, bit 2 is remapped to FRAME_FIRST.
    'dift.bin': 0x5,
    'dpft.bin': 0x5,
    'ddeclist.bin': 0x7FF,  # DecorationDataFlag, src/Engine/Data/DecorationEnums.h.
    'dobjlist.bin': 0x7FF,  # ObjectDescFlag, src/Engine/Data/ObjectEnums.h.
    'dsounds.bin': 0x3,  # SoundFlag, src/Engine/Data/SoundEnums.h.
    'dtile.bin': 0x7F7F,  # TileFlag, src/Engine/Data/TileEnums.h. 0x4000 is generated at runtime.
}

# Binary tables: record layout (struct format after the count), record size, field names, which fields are signed in
# the engine struct (src/Engine/Snapshots/EntitySnapshots.h), the flag field and the engine reader.
BINARY_TABLES = {
    'dchest.bin': ('<32sBBh', 36, ['name', 'width', 'height', 'textureId'], 'flagsNone',
                   'src/Engine/Objects/Chest.cpp, MM6 chest layouts only. MM8 uses src/Engine/Tables/ChestTable.cpp'),
    'ddeclist.bin': ('<32s32shHhhHHhhBBBB', 84,
                     ['internalName', 'hint', 'type', 'height', 'radius', 'lightRadius', 'spriteId', 'flags',
                      'soundId', 'pad', 'lightR', 'lightG', 'lightB', 'pad2'], 'flags',
                     'src/Engine/Snapshots/TableSerialization.cpp deserialize(DecorationTable)'),
    'dift.bin': ('<12s12shhhH', 32, ['animationName', 'textureName', 'frameLength', 'animationLength', 'flags',
                                     'textureId'], 'flags',
                 'src/Engine/Snapshots/TableSerialization.cpp deserialize(IconFrameTable)'),
    'dmonlist.bin': ('<HHHhI4H64s' + '10s' * 10, 184,
                     ['height', 'radius', 'speed', 'toHitRadius', 'tint', 'sound0', 'sound1', 'sound2', 'sound3',
                      'internalName'] + ['sprite%d' % i for i in range(8)] + ['unusedSprite0', 'unusedSprite1'],
                     'flagsNone', 'src/Engine/Snapshots/TableSerialization.cpp deserialize(MonsterList, MM8)'),
    'dobjlist.bin': ('<32shhhHHhIhBBB3s', 56,
                     ['name', 'objectId', 'radius', 'height', 'flags', 'spriteId', 'lifetime', 'trailColor32',
                      'speed', 'trailR', 'trailG', 'trailB', 'pad'], 'flags',
                     'src/Engine/Snapshots/TableSerialization.cpp deserialize(ObjectTable)'),
    'doverlay.bin': ('<HHHh', 8, ['overlayId', 'overlayType', 'spriteFramesetId', 'field6'], 'flagsNone',
                     'src/Engine/Snapshots/TableSerialization.cpp deserialize(OverlayTable)'),
    'dpft.bin': ('<HHhhh', 10, ['portrait', 'textureIndex', 'frameLength', 'animationLength', 'flags'], 'flags',
                 'src/Engine/Snapshots/TableSerialization.cpp deserialize(PortraitFrameTable)'),
    'dsounds.bin': ('<64sIII17III', 152, ['name', 'soundId', 'type', 'flags'] + ['data%d' % i for i in range(17)] +
                    ['sound3dId', 'decompressed'], 'flags',
                    'src/Engine/Snapshots/TableSerialization.cpp deserialize(SoundList, MM8)'),
    'dtft.bin': ('<12shhhh', 20, ['textureName', 'textureId', 'frameLength', 'animationLength', 'flags'], 'flags',
                 'src/Engine/Snapshots/TableSerialization.cpp deserialize(TextureFrameTable)'),
    'dtile.bin': ('<16sHHHHH', 26, ['textureName', 'tileId', 'bitmapId', 'tileset', 'variant', 'flags'], 'flags',
                  'src/Engine/Snapshots/TableSerialization.cpp deserialize(TileTable), dtile2/3 via '
                  'mm8::outdoorTileTable'),
}
BINARY_TABLES['dtile2.bin'] = BINARY_TABLES['dtile.bin']
BINARY_TABLES['dtile3.bin'] = BINARY_TABLES['dtile.bin']
SIGNED_FORMATS = set('bhiq')

# Except for dsft.bin's second count/index, these are u32 counts followed by exactly that many records.
# Every consumed binary table rejects trailing or missing bytes.
BINARY_PROJECTIONS = {
    'ddeclist.bin': ('Zero-based decoration index', ['pad', 'pad2'], 'Copy u16 decoration bits'),
    'dift.bin': ('Zero-based frame index and first case-insensitive animation name match', ['textureId'],
                 'Copy frame bits, scale durations by eight ticks'),
    'dmonlist.bin': ('Exactly 198 records, monster ID is row plus one', ['unusedSprite0', 'unusedSprite1'],
                     'No flags, packed color, four sound IDs and eight sprite names'),
    'dobjlist.bin': ('Zero-based object row, lookup by object ID', ['name', 'trailColor32', 'pad'],
                     'Copy object bits, use the three RGB bytes'),
    'doverlay.bin': ('Zero-based row, lookup by overlay ID', ['field6'], 'No flags, placement type is separate'),
    'dpft.bin': ('Zero-based frame row, search by portrait ID', [], 'Copy frame bits, scale durations by eight ticks'),
    'dsft.bin': ('Two u32 counts, frames followed by zero-based u16 frame indices',
                 [f'hardwareSpriteId{i}' for i in range(8)] + ['paletteIndex', 'pad'],
                 'Copy sprite bits, lowercase names, scale 16.16 and durations by eight ticks'),
    'dsounds.bin': ('Lookup by sound ID, first physical row wins duplicates',
                    [f'data{i}' for i in range(17)] + ['sound3dId', 'decompressed'],
                    'Copy u32 type and flags'),
    'dtft.bin': ('Zero-based frame row, first case-insensitive name match', ['textureId'],
                 'Native bits 1 and 2 become engine bits 1 and 4, scale durations by eight ticks'),
    'dtile.bin': ('Zero-based physical row, first valid tileset and variant pair wins lookup',
                  ['tileId', 'bitmapId'], 'Copy u16 tile bits, keep raw terrain IDs with normalized enums'),
}
BINARY_PROJECTIONS['dtile2.bin'] = BINARY_PROJECTIONS['dtile.bin']
BINARY_PROJECTIONS['dtile3.bin'] = BINARY_PROJECTIONS['dtile.bin']

# EnglishT.lod text tables and the engine reader of each. Header rows are the lines the reader drops before data.
TEXT_TABLES = {
    '2devents.txt': ('src/Engine/Tables/HouseTable.cpp initializeHouses', 2),
    'autonote.txt': ('src/Engine/Tables/AutonoteTable.cpp initializeAutonotes', 1),
    'awards.txt': ('src/Engine/Tables/AwardTable.cpp initializeAwards', 1),
    'class.txt': ('src/Engine/Localization.cpp Localization::initialize', 1),
    'credits.txt': ('src/GUI/UI/UICredits.cpp', 0),
    'global.txt': ('src/Engine/Localization.cpp parseGlobalStrings', 2),
    'history.txt': ('src/Engine/Tables/HistoryTable.cpp', 1),
    'hostile.txt': ('src/Engine/Tables/HostilityTable.cpp', 1),
    'items.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 3),
    'mapstats.txt': ('src/Engine/Tables/MapTable.cpp MapTable::Initialize', 3),
    'merchant.txt': ('src/Engine/Tables/MerchantTable.cpp initializeMerchants', 1),
    'monsters.txt': ('src/Engine/Objects/Monsters.cpp MonsterStats::Initialize', 4),
    'npcdata.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCData', 2),
    'npcgreet.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCGreets', 1),
    'npcgroup.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCGroups', 1),
    'npcnews.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCNews', 1),
    'npctext.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCText', 1),
    'npctopic.txt': ('src/Engine/Tables/NPCTable.cpp InitializeNPCTopics', 1),
    'pcnames.txt': ('src/Engine/MM8/MM8PcNames.cpp mm8::parsePcNames', 1),
    'placemon.txt': ('src/Engine/Objects/Monsters.cpp InitializePlacements', 1),
    'potion.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 1),
    'potnotes.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 1),
    'quests.txt': ('src/Engine/Tables/QuestTable.cpp initializeQuests', 1),
    'rnditems.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 4),
    'roster.txt': ('src/Engine/MM8/MM8Roster.cpp mm8::parseRoster', 2),
    'scroll.txt': ('src/Engine/Tables/MessageScrollTable.cpp initializeMessageScrolls', 1),
    'skilldes.txt': ('src/Engine/Localization.cpp Localization::initialize', 1),
    'spcitems.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 4),
    'spells.txt': ('src/Engine/Spells/Spells.cpp SpellStats::Initialize', 2),
    'stats.txt': ('src/Engine/Localization.cpp Localization::initialize', 1),
    'stditems.txt': ('src/Engine/Tables/ItemTable.cpp ItemTable::loadTables', 4),
    'trans.txt': ('src/Engine/Tables/TransitionTable.cpp initializeTransitions', 1),
}

def text_contract(fields, rows, index, extra):
    return {'fieldsByZeroBasedColumn': fields, 'rowPolicy': rows, 'indexPolicy': index, 'tailPolicy': extra}


# Decimal text has no wire width. Widths below describe the engine destination after parsing to int32,
# unless a parser uses another intermediate. A plain char follows the compiler's char signedness.
TEXT_CONTRACTS = {
    '2devents.txt': text_contract({
        '0': 'house ID, i32 enum', '2': 'house type label to u16, case-insensitive lookup',
        '4,18-19': 'movie ID, opening and closing hours, u16', '5-7': 'name, proprietor, proprietor title',
        '12-13': 'shop and skill price multipliers, float32', '15,20': 'stock interval and exit picture, i16',
        '21': 'exit map, u32 enum', '22': 'quest bit, u16 enum',
    }, 'All nonempty rows after two headers', 'Keyed by house ID starting at 1',
        'Pad short rows, empty numeric cells become zero, ignore unlisted columns'),
    'autonote.txt': text_contract({
        '0': 'note ID, i32', '1': 'body, literal 0 is empty', '2': 'category label, unknown becomes Misc',
    }, 'All rows with an ID after one header', 'Direct 0..300 array slot',
        'Pad short rows, ignore unnamed rows and columns above 2, reject out-of-range ID'),
    'awards.txt': text_contract({
        '0': 'award ID, i32 enum', '1': 'body', '2': 'priority, u32',
    }, 'Rows with a priority after one header', 'Direct award ID',
        'Rows with empty priority are skipped, extra columns ignored'),
    'class.txt': text_contract({'1': 'class description'}, 'First 16 nonempty rows after one header',
        'Position is native class 0..15', 'Ignore unused rows and columns'),
    'credits.txt': text_contract({'all': 'raw text, font layout handles line and control markers'},
        'Whole payload', 'No IDs', 'No table header or columns'),
    'global.txt': text_contract({'0': 'localization ID, i32', '1': 'localized text'},
        'All nonempty rows after two headers', 'Direct zero-based vector slot, grow through highest ID',
        'Ignore extra columns, negative ID refused'),
    'history.txt': text_contract({'0': 'history ID, i32', '1': 'body', '3': 'page title'},
        'All nonempty rows after one header', 'Direct 0..28 array slot',
        'Ignore notes column 2 and columns above 3, reject out-of-range ID'),
    'hostile.txt': text_contract({'1-89': 'i32 hostility enum, each target column stores relation toward row kind'},
        'At most 89 nonempty rows after one header', 'Zero-based row and column position, stored [column][row]',
        'Skip name column, each row stops at its first empty relation, cap columns and ignore extra rows'),
    'items.txt': text_contract({
        '0': 'item ID, i32 enum', '1-2': 'icon and name', '3': 'base value, i32',
        '4-5': 'case-insensitive item type and skill labels, ore maps to gem in MM8',
        '6-7': 'dice count/sides and modifier, i32, reagent uses count separately, s/m prefix clears dice',
        '8': 'case-insensitive rarity label', '9': 'identify/repair difficulty, i32',
        '10': 'unidentified name', '11': 'world sprite ID, u16 enum',
        '12-13': 'special-rarity enchantment suffix by case-insensitive match, strength via char8 with zero as one',
        '14-15': 'paperdoll anchor X/Y, i32', '16': 'description',
    }, 'All nonempty rows after three headers', 'Direct item ID, checked',
        'Ignore columns after 16, no fixed count gate'),
    'mapstats.txt': text_contract({
        '0': 'map ID, u32 enum', '1-2': 'display name and lowercased filename',
        '3-4,6': 'reset count, first visit and refill days, u32', '5,7-8': 'Perception, alert days, fine, i32',
        '9-10,12-15,18,22,26': 'trap difficulty/dice, encounter chances and three encounter tiers, char8',
        '11': 'treasure tier, i8 enum', '16,20,24': 'encounter internal names',
        '19,23,27': 'encounter count or min-max, u8 endpoints', '28': 'music ID, i32 enum',
        '29': 'EAX label to u8, unknown becomes 26',
    }, 'Rows with a nonblank ID and filename after three headers', 'Direct map ID starting at 1',
        'Ignore columns 17/21/25, columns beyond 29 and spare rows without a map'),
    'merchant.txt': text_contract({'1-4': 'buy, sell, repair and identify phrases'},
        'At most seven nonempty rows after one header', 'Position in merchant phrase enum order',
        'Ignore row label and extra rows/columns'),
    'monsters.txt': text_contract({
        '0': 'monster ID, i32 enum', '1-2': 'display and internal name',
        '3': 'level, u8', '4-6': 'HP, armor class and XP, u32, separators allowed for HP and XP',
        '7': 'percent, gold dice count/sides (u8), and treasure tier and category enums',
        '8-9': 'blood boolean from nonzero decimal, flight false for n/N prefix',
        '10-11': 'movement and AI by case-insensitive labels', '12-14': 'hostility enum, speed u32, recovery in ticks',
        '15': 'class/sex preference bitset and last 2..4 target count (u8)',
        '16': 'special attack label and optional x-level, u8', '17,21': 'damage kind labels',
        '18,22': 'damage dice/count/bonus, u8 components', '19,23': 'missile labels with optional GrayFace aliases',
        '20,24,26': 'secondary attack and both spell chances, u8',
        '25,27': 'spell label, optional mastery/rank comma, translated to spell and combined skill',
        '28-37': 'ten resistance u8s, Imm becomes 200', '38': 'shot, summon or explode with typed operands',
    }, 'All named rows after four headers', 'Direct one-based monster ID',
        'Ignore unnamed spare rows and columns above 38'),
    'npcdata.txt': text_contract({
        '0': 'NPC ID, i32', '1': 'name', '2': 'portrait ID, u32', '6': 'house, i32 enum',
        '7': 'profession, i32 enum', '8': 'greeting ID, i32', '9': 'can join, lowercase y prefix',
        '10-15': 'six dialogue event IDs, u32',
    }, 'Take first 550 nonempty rows after two headers', 'Direct one-based NPC ID, slot 0 reserved',
        'Ignore columns 3..5 and beyond 15, ignore rows after the cap'),
    'npcgreet.txt': text_contract({'0': 'greeting ID, i32', '1-2': 'first and returning greeting'},
        'Rows with ID after one header', 'Direct one-based greeting slot 1..205',
        'Skip orphan rows without ID, ignore columns after 2'),
    'npcgroup.txt': text_contract({'0': 'group index, i32', '1': 'group news ID, u16'},
        'All nonempty rows after one header', 'Direct 0..50 array slot, checked',
        'Ignore columns after 1'),
    'npcnews.txt': text_contract({'0': 'news ID, i32', '1': 'catchphrase'},
        'All nonempty rows after one header', 'Direct zero-based slot, checked',
        'Ignore columns after 1'),
    'npctext.txt': text_contract({'0': 'text ID, i32', '1': 'body'},
        'Take first 1000 nonempty rows after one header', 'One-based file ID minus one, checked',
        'Ignore extra rows and columns'),
    'npctopic.txt': text_contract({'0': 'event/topic ID, i32', '1': 'label'},
        'All nonempty rows after one header', 'Direct ID into shared topic array, checked',
        'Ignore columns after 1'),
    'pcnames.txt': text_contract({'0-7': 'eight name pools by native class family and sex'},
        'Each pool stops at first empty or case-insensitive *end', 'Zero-based column and name ordinal',
        'Ignore extra columns and rows past each individual pool end'),
    'placemon.txt': text_contract({'0': 'placement index, i32', '1': 'unique name'},
        'All nonempty rows after one header', 'Direct 0..130 array slot, checked',
        'Ignore columns after 1'),
    'potion.txt': text_contract({'0': 'item ID, i32 enum', '7-56': 'item ID, no means 0, E followed by damage level'},
        'Rows with ID after one nonempty header, only 50 real potion IDs',
        'Rows and columns are IDs 222..271, column 7 starts at 222',
        'Ignore descriptive columns, non-potion and blank-ID rows, columns above 56'),
    'potnotes.txt': text_contract({'0': 'item ID, i32 enum', '7-56': 'autonote ID, u16, no means 0'},
        'Rows with ID after one nonempty header, only 50 real potion IDs',
        'Rows and columns are IDs 222..271, column 7 starts at 222',
        'Ignore descriptive columns, non-potion and blank-ID rows, columns above 56'),
    'quests.txt': text_contract({'0': 'quest bit, u16 enum', '1': 'body, literal 0 is empty'},
        'All nonempty rows after one header', 'Direct quest bit, starts at 1 for authored rows',
        'Ignore columns after 1'),
    'rnditems.txt': text_contract({
        '0': 'item ID, i32 enum, in first section only',
        '2-7': 'i32 item weights in first section and u32 enchantment chances in second section',
    }, '802 item rows, four pad rows and a section header, then up to three chance rows',
        'Direct item IDs in section one, tiers 1..6 both sections, positional chance category in section two',
        'Ignore item label and columns after 7, ignore rows after the chances'),
    'roster.txt': text_contract({
        '0': 'physical ID, i32', '1': 'name truncated to 31 bytes', '2': 'case-insensitive class label',
        '3-5': 'birth year, face and voice, i32', '6': 'XP, i64', '7': 'level, i32, at least 1',
        '8-14': 'seven stats, i32, Speed before Accuracy', '15-20': 'six resistances, i32',
        '21': 'skill points, i32', '22-99': '39 mastery/rank pairs, G/M/E otherwise Novice, rank i32',
        '100-111': '12 school spell counts, i32 clamped 0..11', '112': 'quest bit, i32, must be 400 plus physical ID',
        '113-122': 'ten i32 item codes, quotient by 1000 is tier, remainder is ID',
        '123': 'biography truncated to 649 bytes',
    }, 'Require 50 physical rows with at least 124 cells after two headers',
        'Physical row IDs 0..49 must match position', 'Ignore extra rows and columns'),
    'scroll.txt': text_contract({'0': 'item ID, i32 enum', '1': 'message'},
        'Rows with ID after one header', 'Direct item ID',
        'Ignore blank ID rows and columns beyond 1'),
    'skilldes.txt': text_contract({'1-5': 'description and four mastery descriptions'},
        'First 39 nonempty rows after one header', 'Position is native skill 0..38',
        'Ignore name column, extra rows/columns'),
    'spcitems.txt': text_contract({
        '0-1': 'description and prefix or suffix', '2-13': 'chance by equipment type, char8',
        '14': 'i32 gold add or x/X multiplier', '15': 'i32 level from case-insensitive letter starting at a',
    }, 'Zip nonempty rows after four headers to the enchantment range',
        'One-based enchantment IDs by row order', 'Ignore columns beyond 15 and rows past the enchantment range'),
    'spells.txt': text_contract({
        '0': 'native spell ID, i32, translated', '2-9': 'name, damage label, short name, body and four mastery descriptions',
        '10': 'case-insensitive M and E flags plus C or X for quick cast',
    }, 'After two headers accept only recognized numeric spell IDs',
        'One-based native spell ID with sparse racial slots', 'Skip unused ID rows and extra columns'),
    'stats.txt': text_contract({'1': 'stat description'}, 'Up to 26 nonempty rows after one header',
        'Positional, starts with seven primary stats', 'Ignore label and rows past 26'),
    'stditems.txt': text_contract({
        'section 1, 0-1': 'attribute description and suffix', 'section 1, 2-10': 'equipment chances, u8',
        'section 2, 2-3': 'minimum and maximum bonus, i32',
    }, 'Nonempty rows after four headers, chance rows then three section rows then six bonus ranges',
        'Attribute/order and treasure tiers 1..6 by position', 'Ignore other columns and rows beyond the ranges'),
    'trans.txt': text_contract({'0': 'transition ID, i32', '1': 'description'},
        'Rows with ID after one header', 'Direct 0..500 array slot, checked',
        'Skip blank IDs, pad missing description and ignore extra columns'),
}

# Movies: GameFsmBuilder.cpp, MM8PartyDeath.cpp and UIGameOver.cpp. Sprite groups: Engine.cpp and SpellFxRenderer.cpp.
# Icon animations: MM8Hud.cpp, UIGame.cpp, CastSpellInfo.cpp and TurnBasedOverlay.cpp.
# Textures: Outdoor.cpp, OpenGLRenderer.cpp and ImageLoader.cpp.
CODE_MOVIES = ['3dologo', 'new world logo', 'jvc', 'intro', 'losegame', 'wingame']
CODE_SPRITE_GROUPS = ['spell11', 'spell84']
CODE_ICON_ANIMATIONS = ['spell21', 'spell27', 'sp109', 'spell96', 'turnhour', 'turnstart', 'turnstop']
CODE_TEXTURES = ['plansky1', 'plansky3', 'sky043', 'sky19', 'pending'] + [
    f'{liquid}{frame:03}' for liquid in ('hdwtr', 'hdlav', 'hwoil') for frame in range(7)]
# loadAndPrepareODMInternal clears the snow flag before OutdoorLocation::Load picks the sky, and no MM8 script sets
# snow, so the snow sky is never asked for. sky043 is the name Release() leaves behind and nothing loads it.
UNREACHABLE_CODE_TEXTURES = ['sky19', 'sky043']

# Reachable references the shipped MM8 data leaves unresolved, by kind and lower-case name or source prefix. Each says
# what the native game and the engine do with it. A reachable unresolved reference with no entry here is a finding.
KNOWN_GAPS = {
    ('decoration', 'on'): 'out07.evt SetSprite names a decoration ddeclist.bin lacks. MM8-Rel.exe 0x446C17 and '
                          'setDecorationSprite both look it up as decoration 0 ("null") and the hide byte 0 hides it.',
    ('decoration', 'torch01'): 'd42.blv places decorations ddeclist.bin lacks. MM8-Rel.exe 0x446C9E and '
                               'unpatched MM8 resolve decoration 0. The default Arena fix supplies MM7 torches from '
                               'owned data when available. MM8Arena.WallTorchesBurnWithMM7Art observes the overlay.',
    ('movie', 'rav_nest'): 'House movie of house 215 that neither VID holds. MPlayer::tryOpenHouseMovie fails and the '
                           'house opens without a movie.',
    ('movie', 'null'): 'House movie placeholder of house 499. MPlayer::tryOpenHouseMovie fails and the house opens '
                       'without a movie.',
    ('music', 'music/1.mp3'): 'mapstats.txt gives d35 track 1, which the install does not ship. '
                              'AudioPlayer::MusicPlayTrack warns and plays nothing.',
    ('soundId', 'dmonlist.bin'): 'Monster sound slots that dsounds.bin has no record for. AudioPlayer::playSound '
                                 'warns "sound id not found" and plays nothing.',
}


def gap(item):
    for (kind, key), text in KNOWN_GAPS.items():
        if item['kind'] == kind and (item['name'].lower() == key or item['source'].startswith(key)):
            return text
    return None


# Dispositions of catalog entries the reference census can't reach by name.
ENTRY_NOTES = {
    'englisht.lod pcnames.txt': 'MM8 party creation uses the table to suggest names on entry, face change and Clear.',
    'englisht.lod declist.txt, ift.txt, monlist.txt, objlist.txt, sft.txt, sounds.txt': 'Text sources of the .bin '
        'tables. Neither the engine nor MM8-Rel.exe reads them.',
    'englisht.lod intro.txt, launcher.txt, quest.txt': 'Neither the engine nor MM8-Rel.exe names them.',
    'englisht.lod out09.str, out10.str': 'Strings of maps games.lod does not hold.',
    'englisht.lod legal.fnt, calig.fnt': 'Fonts no engine code and no MM8-Rel.exe string names.',
    'dift.bin torchA-C, wizeyeA-C': 'MM7 HUD animations. The MM8 HUD never draws the torch or the wizard eye.',
    'dsft.bin frames without images': 'Frames of sprite groups no decoration, object, overlay, monster or code '
                                      'names.',
}

TEXT_BINARY_SOURCES = {
    'declist.txt': 'ddeclist.bin', 'ift.txt': 'dift.bin', 'monlist.txt': 'dmonlist.bin',
    'objlist.txt': 'dobjlist.bin', 'sft.txt': 'dsft.bin', 'sounds.txt': 'dsounds.bin',
}


# Catalog dispositions kept apart: whether the wire format decodes, what the decoded fields mean, and what the runtime
# does with them. Each runtime cell names the test that observes it.
CATALOG_DISPOSITIONS = [
    ('LOD archives (games, bitmaps, icons, sprites)', 'LodReader, 32-byte entries, MMVI/MMVII headers',
     'entry name, offset, size', 'ResourceManager opens each role. MM8ResourceCensus.ArchivesOpenStrictly checks '
     'the reader, and MM8WorldSweep.EveryMapDrawsOnlyResourcesItsArchivesHold checks the world consumer'),
    ('Language LODs (EnglishT, EnglishD)', 'LodReader, MMVIII 76-byte entries with 64-byte names',
     'payload header: 64-byte name then the rest of the 48-byte image header, rebuilt by lod::convertLanguageEntry',
     'GameResourceArchive converts reads. MM8ResourceCensus.LanguagePayloadsDecode checks the reader, '
     'and MM8ResourceProviders.SoundIdsReachTheirSamples checks sound lookup'),
    ('VID archives', 'VidSnapshots, name, offset, size', 'Smacker or Bink by payload magic',
     'MM8ResourceProviders.HouseAndScriptMoviesResolve checks lookup. '
     'MM8Media.LairLeverMovieReturnsToTheGameWithTimeAndMusicRunning exercises playback'),
    ('Binary tables', 'count-prefixed layouts. MM8ResourceCensus.BinaryTablesRejectTrailingAndMissingBytes',
     'field widths, values and flags in binaryTables. Runtime projection in EntitySnapshots.cpp',
     'Engine::Initialize and MM8 outdoor table selection. MM8ResourceProviders checks specific media consumers'),
    ('Text tables', 'tab-separated rows with reader-specific headers and tail policies',
     'textTables reports observed column shape and locates the semantic reader. '
     'MM8Tables.OwnedTextTablesSkipBlankRows covers selected consumers',
     'MM8CreationNames and MM8BooksAndNotes cover creation and book input. Other consumers need individual evidence'),
    ('Event scripts (.evt)', 'EvtProgram size-prefixed records', 'MM8 opcode layouts in EvtInstruction.cpp',
     'EvtInterpreter. MM8Media.LairLeverMovieReturnsToTheGameWithTimeAndMusicRunning covers a movie event'),
    ('Maps (.blv, .odm)', 'MM8 BLV/ODM layouts', 'face textures, decoration names, sky field',
     'Indoor/Outdoor load. MM8WorldSweep.EveryMapDrawsOnlyResourcesItsArchivesHold'),
    ('Sprites', 'dsft.bin frames, octant naming in SpriteFrameTable::InitializeSprite',
     'palette ids select bitmaps.lod palNNN', 'ResourceManager::sprite. MM8ResourceProviders.ReachableSpritesResolve'),
    ('Icons and icon animations', 'dift.bin, icons.lod images', 'animation names MM8 code asks for',
     'IconFrameTable::animationFrame. MM8ResourceProviders.IconAnimationsAndItemPicturesResolve'),
    ('Fonts', 'FNT in icons.lod and EnglishT.lod', 'byte-identical copies',
     'ResourceManager::font reads icons.lod. MM8LanguageResources.FontsInIconsMatchTheLanguageArchive checks identity. '
     'MM8CodexBooks.PopulatedParagraphsStayOnNativePaperAcrossEveryQuestHistoryAndNotesPage observes rendering'),
    ('Sounds', 'dsounds.bin names, EnglishD.lod WAV payloads', 'sound id to name',
     'GameSoundArchive. MM8ResourceProviders.SoundIdsReachTheirSamples'),
    ('Music', 'music/<id>.mp3 files', 'mapstats.txt music column', 'AudioPlayer::MusicPlayTrack. '
     'MM8Media.WaitingUntilDawnKeepsTheIslandTrackPlaying and '
     'MM8Media.MissingOrUndecodableMapMusicLeavesTheMusicOff'),
    ('Original executable', 'PE virtual addresses mapped to file-backed sections',
     'house movie pointers and literal candidates. Other rule tables have readers under src/Engine/MM8',
     'MM8ResourceProviders.HouseAndScriptMoviesResolve checks the movie consumer'),
]

# Fonts the engine loads (src/GUI/GUIWindow.cpp, UIBooks.cpp, UISpellbook.cpp, UIRest.cpp, UICredits.cpp,
# UIPartyCreation.cpp, MM8PartyCreation.cpp, src/Application/GameOver.cpp).
CODE_FONTS = ['arrus.fnt', 'autonote.fnt', 'book.fnt', 'book2.fnt', 'cchar.fnt', 'comic.fnt', 'create.fnt',
              'endgame.fnt', 'lucida.fnt', 'quick.fnt', 'smallnum.fnt', 'spell.fnt']


def cstr(raw):
    return raw.split(b'\0', 1)[0].decode('latin-1')


class Lod:
    def __init__(self, path):
        self.path = path
        self.data = Path(path).read_bytes()
        signature, version, description, self.headerSize, self.headerUnk, self.directories = \
            struct.unpack_from('<4s80s80sIII', self.data, 0)
        if signature != b'LOD\0' or self.directories != 1:
            raise ValueError('%s is not a single-directory LOD' % path)
        self.version = cstr(version)
        self.description = cstr(description)
        root, self.rootOffset, self.rootSize, _, count, _ = struct.unpack_from('<16sIIIHH', self.data, 256)
        self.rootName = cstr(root)
        entry_size = 76 if self.version == MM8_LOD_VERSION else 32
        self.directoryInBounds = count * entry_size <= self.rootSize <= len(self.data) - self.rootOffset
        self.entries = []
        for i in range(count):
            if self.version == MM8_LOD_VERSION:
                raw, offset, size, unk = struct.unpack_from('<64sIII', self.data, self.rootOffset + i * 76)
                items = 0
            else:
                raw, offset, size, unk, items, _ = struct.unpack_from('<16sIIIHH', self.data, self.rootOffset + i * 32)
            self.entries.append({'name': cstr(raw), 'offset': self.rootOffset + offset, 'size': size, 'unk': unk,
                                 'items': items, 'inBounds': offset + size <= min(self.rootSize, len(self.data) - self.rootOffset)})
        self.byName = {}
        for entry in self.entries:
            self.byName.setdefault(entry['name'].lower(), entry)

    def exists(self, name):
        return name.lower() in self.byName

    def raw(self, name):
        return self.raw_entry(self.byName[name.lower()])

    def raw_entry(self, entry):
        return self.data[entry['offset']:entry['offset'] + entry['size']]

    def normalized(self, name):
        return self.normalize_entry(self.raw(name))

    def normalize_entry(self, blob):
        """The entry with a language header cut back to the 48-byte form, as lod::convertLanguageEntry does."""
        if self.version == MM8_LOD_VERSION:
            if len(blob) < LANGUAGE_HEADER_SIZE:
                raise ValueError('Short MM8 language payload header')
            short_name = blob[:15].split(b'\0', 1)[0].ljust(16, b'\0')
            return short_name + blob[LANGUAGE_NAME_SIZE:]
        return blob

    def payload(self, name):
        return decode_maybe_compressed(self.normalized(name))


def decode_maybe_compressed(blob):
    if len(blob) >= 16 and blob[4:8] == b'mvii':
        _, _, data_size, decompressed = struct.unpack_from('<I4sII', blob, 0)
        body = blob[16:16 + data_size]
        return zlib.decompress(body) if decompressed else body
    if is_pseudo_image(blob):
        size, data_size = struct.unpack_from('<II', blob, 16)
        decompressed = struct.unpack_from('<I', blob, 40)[0]
        body = blob[48:48 + data_size]
        return zlib.decompress(body) if decompressed else body
    return blob


def image_header(blob):
    if len(blob) < LOD_IMAGE_HEADER_SIZE:
        return None
    fields = struct.unpack_from('<16sIIHHhhhhhhII', blob, 0)
    keys = ['name', 'size', 'dataSize', 'width', 'height', 'widthLn2', 'heightLn2', 'widthMinus1', 'heightMinus1',
            'paletteId', 'anotherPaletteId', 'decompressedSize', 'flags']
    return dict(zip(keys, fields))


def is_pseudo_image(blob):
    h = image_header(blob)
    return bool(h and h['size'] == 0 and h['dataSize'] > 0 and h['width'] == 0 and h['height'] == 0 and
                h['widthLn2'] == 0 and h['heightLn2'] == 0 and h['paletteId'] == 0 and h['anotherPaletteId'] == 0
                and h['flags'] & 256 and len(blob) == LOD_IMAGE_HEADER_SIZE + h['dataSize'])


def classify_payload(blob):
    """Mirror of lod::detectImage, detectSprite, detectFont and detectCompressed* in src/Library/LodFormats."""
    h = image_header(blob)
    if h and h['size'] == 0 and h['dataSize'] == 0 and h['width'] == 0 and h['height'] == 0 and \
            h['widthLn2'] == 0 and h['heightLn2'] == 0 and h['widthMinus1'] == 0 and h['heightMinus1'] == 0 and \
            h['anotherPaletteId'] == 0 and h['decompressedSize'] == 0 and h['flags'] == 0 and \
            len(blob) == LOD_IMAGE_HEADER_SIZE + PALETTE_SIZE:
        return 'palette'
    if h and h['size'] > 0 and h['dataSize'] > 0 and h['width'] > 0 and h['height'] > 0 and \
            h['size'] == h['width'] * h['height'] and \
            (h['decompressedSize'] == 0 and h['dataSize'] >= h['size'] or
             h['decompressedSize'] > 0 and h['decompressedSize'] >= h['size']) and \
            len(blob) == LOD_IMAGE_HEADER_SIZE + h['dataSize'] + PALETTE_SIZE:
        return 'image'
    if len(blob) >= 32:
        _, data_size, width, height, palette, unk, empty_bottom, _, _ = struct.unpack_from('<12sIHHHHHHI', blob, 0)
        if data_size > 0 and width > 0 and height > 0 and palette > 0 and unk == 0 and empty_bottom <= height and \
                len(blob) == 32 + height * 8 + data_size:
            return 'sprite'
    if len(blob) >= 16 and blob[4:8] == b'mvii':
        return 'compressed'
    if is_pseudo_image(blob):
        return 'compressed'
    return 'raw'


def content_kind(name, payload):
    lower = name.lower()
    if lower.endswith('.wav'):
        return 'wav' if payload[:4] == b'RIFF' and payload[8:12] == b'WAVE' else 'wav-bad'
    if lower.endswith('.pcx'):
        return 'pcx' if payload[:1] == b'\x0a' else 'pcx-bad'
    if lower.endswith('.fnt'):
        return 'font' if len(payload) >= 32 and payload[1] == 255 and payload[2] == 8 else 'font-bad'
    if lower.endswith(('.txt', '.str')):
        return 'text'
    if lower.endswith('.evt'):
        return 'evt'
    if lower.endswith('.bin'):
        return 'table'
    return 'other'


def read_vid(path):
    data = open(path, 'rb').read()
    count = struct.unpack_from('<I', data, 0)[0]
    entries = []
    for i in range(count):
        raw, offset = struct.unpack_from('<40sI', data, 4 + i * 44)
        entries.append({'name': cstr(raw), 'offset': offset})
    for i, entry in enumerate(entries):
        end = entries[i + 1]['offset'] if i + 1 < len(entries) else len(data)
        entry['size'] = end - entry['offset']
        head = data[entry['offset']:entry['offset'] + 4]
        entry['format'] = 'bink' if head[:3] == b'BIK' else 'smacker' if head[:3] == b'SMK' else 'unknown'
    return entries, len(data)


def decode_table(name, blob):
    fmt, size, fields, flag_field, _ = BINARY_TABLES[name]
    assert struct.calcsize(fmt) == size, name
    count = struct.unpack_from('<I', blob, 0)[0]
    records = []
    for i in range(count):
        if 4 + (i + 1) * size > len(blob):
            break
        values = struct.unpack_from(fmt, blob, 4 + i * size)
        records.append({k: (cstr(v) if isinstance(v, bytes) else v) for k, v in zip(fields, values)})
    return count, records


def decode_sprite_frame_table(blob):
    frames, eframes = struct.unpack_from('<II', blob, 0)
    records = []
    for i in range(frames):
        values = struct.unpack_from(SPRITE_FRAME_FORMAT, blob, 8 + i * 60)
        records.append({k: (cstr(v) if isinstance(v, bytes) else v) for k, v in zip(SPRITE_FRAME_FIELDS, values)})
    eframe_values = struct.unpack_from('<%dH' % eframes, blob, 8 + frames * 60)
    trailing = len(blob) - (8 + frames * 60 + eframes * 2)
    return frames, eframes, records, list(eframe_values), trailing


def field_stats(fmt, fields, records):
    codes = re.findall(r'(\d*)([a-zA-Z])', fmt[1:])
    expanded = []
    for repeat, code in codes:
        if code == 's':
            expanded.append((code, int(repeat or 1)))
        else:
            expanded.extend([(code, struct.calcsize('<' + code))] * int(repeat or 1))
    stats = {}
    offset = 0
    for field, (code, width) in zip(fields, expanded, strict=True):
        stats[field] = {'offset': offset, 'widthBytes': width}
        offset += width
        if code == 's':
            lengths = [len(r[field]) for r in records]
            stats[field].update(type='bytes', maxLength=max(lengths, default=0))
            continue
        values = [r[field] for r in records]
        signed = code in SIGNED_FORMATS
        bits = struct.calcsize('<' + code) * 8
        entry = {'type': ('int' if signed else 'uint') + str(bits), 'min': min(values) if values else 0,
                 'max': max(values) if values else 0}
        if signed:
            entry['negativeCount'] = sum(1 for v in values if v < 0)
        else:
            entry['aboveSignedMaxCount'] = sum(1 for v in values if v >= 1 << (bits - 1))
        stats[field].update(entry)
    return stats


def sprite_octant_names(frame, sprites):
    """The sprites.lod names a frame draws, by SpriteFrameTable::InitializeSprite's rules for MM8."""
    texture = frame['textureName']
    flags = frame['flags']
    if texture == 'null':
        return []
    if flags & 0x10:
        return [texture]
    if flags & 0x10000:
        return [texture + '0', texture + '2', texture + '4']
    if flags & 0x40:
        stem = texture[:-3]
        return [texture + '0', texture + '1', texture + '2', stem + 'stA3', stem + 'stA4']
    names = set()
    for octant in range(8):
        if flags & (0x100 << octant):
            names.add(texture + str((8 - octant) % 8 if octant else 0))
        elif len(texture) < 7 or not sprites.exists(texture):
            names.add(texture + str(octant))
        else:
            names.add(texture)
    return sorted(names)


def text_rows(blob, header_rows):
    lines = blob.decode('latin-1').split('\r\n')
    data = [line for line in lines[header_rows:] if line != '']
    columns = [len(line.split('\t')) for line in data]
    return lines, data, columns


def text_column_stats(cells, column_count):
    result = []
    for index in range(column_count):
        present = [row[index] for row in cells if index < len(row)]
        values = [cell.strip() for cell in present if cell.strip()]
        decimals = [int(cell) for cell in values if re.fullmatch(r'-?[0-9]+', cell)]
        result.append({'rowsWithColumn': len(present), 'rowsWithValue': len(values),
                       'maxWidthBytes': max(map(len, present), default=0),
                       'decimalCells': len(decimals), 'decimalMin': min(decimals, default=None),
                       'decimalMax': max(decimals, default=None)})
    return result


def parse_evt(blob):
    """(event id, step, opcode, params) for every record. The framing matches src/Engine/Evt/EvtProgram.cpp."""
    pos = 0
    records = []
    while pos < len(blob):
        size = blob[pos] + 1
        if size < 5 or pos + size > len(blob):
            raise ValueError('corrupt evt record at %d' % pos)
        event, step, opcode = struct.unpack_from('<HBB', blob, pos + 1)
        records.append((event, step, opcode, blob[pos + 5:pos + size]))
        pos += size
    return records


def blv_references(blob):
    face_data_size, sector_data_size, sector_light_size, doors_size = struct.unpack_from('<iiii', blob, 104)
    pos = 136
    vertices = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + vertices * 6
    faces = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + faces * 0x60 + face_data_size
    textures = [cstr(blob[pos + i * 10:pos + i * 10 + 10]) for i in range(faces)]
    pos += faces * 10
    extras = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + extras * 36 + extras * 10
    sectors = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + sectors * 0x78 + sector_data_size + sector_light_size
    pos += 4  # Door count.
    decorations = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + decorations * 32
    names = [cstr(blob[pos + i * 32:pos + i * 32 + 32]) for i in range(decorations)]
    return {'faceTextures': textures, 'decorations': names, 'sky': []}


def odm_references(blob):
    sky = cstr(blob[96:128])
    tile_table = blob[95]  # Last byte of the description picks dtile.bin, dtile2.bin or dtile3.bin.
    tile_types = [struct.unpack_from('<HH', blob, 160 + i * 4) for i in range(4)]
    pos = 160 + 16 + 4  # Header, tile types and the MM8 field after them.
    pos += 3 * 128 * 128
    normals = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + 128 * 128 * 2 * 4 + 128 * 128 * 2 * 2 + normals * 12
    models = struct.unpack_from('<I', blob, pos)[0]
    pos += 4
    headers = []
    for i in range(models):
        num_vertices, = struct.unpack_from('<I', blob, pos + 68)
        num_faces, = struct.unpack_from('<I', blob, pos + 76)
        num_nodes, = struct.unpack_from('<I', blob, pos + 92)
        headers.append((num_vertices, num_faces, num_nodes))
        pos += 188
    textures = []
    for num_vertices, num_faces, num_nodes in headers:
        pos += num_vertices * 12 + num_faces * 308 + num_faces * 2 + num_nodes * 8
        textures += [cstr(blob[pos + i * 10:pos + i * 10 + 10]) for i in range(num_faces)]
        pos += num_faces * 10
    decorations = struct.unpack_from('<I', blob, pos)[0]
    pos += 4 + decorations * 32
    names = [cstr(blob[pos + i * 32:pos + i * 32 + 32]) for i in range(decorations)]
    return {'faceTextures': textures, 'decorations': names, 'sky': [sky], 'tileTable': tile_table,
            'tileTypes': tile_types}


def actor_npc_ids(delta, indoor, face_count, decoration_count):
    # LocationHeader, visible map, face flags, decoration flags, then the counted Actor_MM8 array.
    pos = 40 + (875 if indoor else 2 * 88 * 11) + 4 * face_count + 2 * decoration_count
    count, = struct.unpack_from('<I', delta, pos)
    pos += 4
    if pos + count * 0x3cc > len(delta):
        raise ValueError('Truncated MM8 actor array')
    return {struct.unpack_from('<h', delta, pos + i * 0x3cc + 32)[0] for i in range(count)} - {0}


class Exe:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        pe = struct.unpack_from('<I', self.data, 0x3C)[0]
        if (self.data[:2] != b'MZ' or self.data[pe:pe + 4] != b'PE\0\0' or
                struct.unpack_from('<H', self.data, pe + 24)[0] != 0x10B or
                struct.unpack_from('<I', self.data, pe + 8)[0] != 0x38A317B0 or
                struct.unpack_from('<I', self.data, pe + 80)[0] != 0xC1D000):
            raise ValueError('MM8 table offsets require the GOG 1.0 PE32 image')
        sections = struct.unpack_from('<H', self.data, pe + 6)[0]
        optional = struct.unpack_from('<H', self.data, pe + 20)[0]
        self.base = struct.unpack_from('<I', self.data, pe + 24 + 28)[0]
        self.sections = []
        for i in range(sections):
            _, _, va, raw_size, raw_offset = struct.unpack_from('<8sIIII', self.data, pe + 24 + optional + i * 40)
            self.sections.append((va, raw_size, raw_offset))
        self.lowerStrings = set(s.lower() for s in re.findall(rb'[\x20-\x7e]{3,}', self.data) for s in [s.decode()])

    def offset(self, va):
        for section_va, raw_size, raw_offset in self.sections:
            if self.base + section_va <= va < self.base + section_va + raw_size:
                return va - self.base - section_va + raw_offset
        return None

    def u32(self, va):
        return struct.unpack_from('<I', self.data, self.offset(va))[0]

    def string(self, va):
        offset = self.offset(va)
        return None if offset is None else cstr(self.data[offset:offset + 256])


# Fixed spans are counted by the reader rather than length-prefixed. Adjacent executable bytes are outside the table.
# Field offsets and types here are based on the native layouts, independently of the C++ reconstruction.
EXECUTABLE_TABLES = {
    'class base HP': (0x4FF9EC, 16, '<B', ('hp',)),
    'class base SP': (0x4FF9FC, 16, '<B', ('sp',)),
    'class HP growth': (0x4FFA0C, 16, '<B', ('hpPerLevel',)),
    'class SP growth': (0x4FFA1C, 16, '<B', ('spPerLevel',)),
    'class mana attribute': (0x48F6AE, 16, '<B', ('attributeSelector',)),
    'class starting stats': (0x4FFA2C, 16 * 7, '<4b', ('base', 'maximum', 'cost', 'gain')),
    'class starting skills': (0x4FFBEC, 8 * 39, '<B', ('eligibility',)),
    'class mastery caps': (0x4FFD24, 16 * 39, '<B', ('mastery',)),
    'skill creation grant targets': (0x4960EF, 39, '<I', ('instructionAddress',)),
    'skill weapon recovery': (0x4FFF94, 13, '<h', ('recovery',)),
    'condition order': (0x4FFFB0, 18, '<i', ('condition',)),
    'condition stat percentages': (0x500000, 7 * 19, '<B', ('percent',)),
    'age thresholds': (0x500088, 4, '<i', ('age',)),
    'age stat percentages': (0x500098, 7 * 4, '<B', ('percent',)),
    'stat bonus thresholds': (0x5000B4, 29, '<h', ('threshold',)),
    'stat bonuses': (0x5000F0, 29, '<b', ('bonus',)),
    'spell numeric': (0x4F6860, 133, '<8h2B2s',
                      ('normalMana', 'expertMana', 'masterMana', 'grandMana', 'normalRecovery', 'expertRecovery',
                       'masterRecovery', 'grandRecovery', 'damageAdd', 'damageSides', 'unused')),
    'spell sounds': (0x50012E, 132, '<h', ('sound',)),
    'spell objects': (0x4F6638, 137, '<h2s', ('sprite', 'unused')),
    'portrait stems': (0x4FEB88, 30, '<I', ('nameAddress',)),
    'portrait class selectors': (0x4911FB, 28, '<B', ('selector',)),
    'portrait class targets': (0x4911D7, 9, '<I', ('instructionAddress',)),
    'portrait sex targets': (0x491240, 28, '<I', ('instructionAddress',)),
    'portrait background names': (0x4FEB10, 30, '<I', ('nameAddress',)),
    'portrait body names': (0x4FEDE0, 30, '<I', ('nameAddress',)),
    'portrait free left arm names': (0x4FEC00, 30, '<I', ('nameAddress',)),
    'portrait closed left hand names': (0x4FEC78, 30, '<I', ('nameAddress',)),
    'portrait two-handed left arm names': (0x4FECF0, 30, '<I', ('nameAddress',)),
    'portrait right finger names': (0x4FEE58, 30, '<I', ('nameAddress',)),
    'portrait free right arm names': (0x4FEED0, 30, '<I', ('nameAddress',)),
    'portrait holding right arm names': (0x4FEF48, 30, '<I', ('nameAddress',)),
    'portrait body positions': (0x4F8120, 30, '<2i', ('x', 'y')),
    'speech takes': (0x4FF0B0, 48 * 30, '<B', ('takes',)),
    'house movie records': (0x4F86A0, 161, '<IB3siBB2s',
                            ('nameAddress', 'background', 'unused0', 'portrait', 'type', 'soundSet', 'unused1')),
    'house transition images': (0x4F90DC, 14, '<I', ('nameAddress',)),
    'border destination': (0x4FE960, 13 * 4, '<B', ('map',)),
    'border travel days': (0x4FE994, 13 * 4, '<B', ('days',)),
    'border arrival': (0x4FE9C8, 13 * 4, '<B', ('arrival',)),
    'transport routes': (0x502D98, 25, '<9B3s5i',
                         ('map', 'day0', 'day1', 'day2', 'day3', 'day4', 'day5', 'day6', 'duration',
                          'unused', 'x', 'y', 'z', 'yaw', 'questBit')),
    'transport choice routes': (0x5030B8, 20 * 4, '<B', ('route',)),
    'town portal destinations': (0x4FEA98, 6, '<3i3h2s', ('x', 'y', 'z', 'yaw', 'pitch', 'map', 'unused')),
    'town portal icon x': (0x503B48, 6, '<h', ('x',)),
    'town portal icon y': (0x503B54, 6, '<h', ('y',)),
    'map door sounds': (0x5024A4, 78, '<H', ('sound',)),
    'map fog chances': (0x4FE9F8, 16, '<3B1s', ('light', 'medium', 'heavy', 'unused')),
    'chest treasure ranges': (0x4F9C8C, 7 * 7, '<2B', ('minimum', 'maximum')),
    'standard weapon stock': (0x5027A4, 14, '<5h', ('tier', 'kind0', 'kind1', 'kind2', 'kind3')),
    'standard armor stock': (0x502830, 14 * 2, '<5h', ('tier', 'kind0', 'kind1', 'kind2', 'kind3')),
    'standard magic stock': (0x502948, 13, '<h', ('tier',)),
    'standard alchemist stock': (0x50294E, 12, '<h', ('tier',)),
    'special weapon stock': (0x5029D8, 14, '<5h', ('tier', 'kind0', 'kind1', 'kind2', 'kind3')),
    'special armor stock': (0x502A64, 14 * 2, '<5h', ('tier', 'kind0', 'kind1', 'kind2', 'kind3')),
    'special magic stock': (0x502B7C, 13, '<h', ('tier',)),
    'special alchemist stock': (0x502B98, 12, '<h', ('tier',)),
    'shop slot count': (0x5029D0, 5, '<B', ('slots',)),
    'guild join costs': (0x502CD0, 11, '<i', ('gold',)),
    'training limits': (0x502CFC, 13, '<H', ('level',)),
    'guild spell count': (0x5031D8, 34, '<h', ('spells',)),
    'Arcomage cards': (0x4F2228, 102, '<32si7bBi60b',
                       ('name', 'atlasSlot', 'resource', 'needQuarry', 'needMagic', 'needZoo',
                        'needBricks', 'needGems', 'needBeasts', 'discard', 'condition') +
                       tuple(f'effectAt{offset}' for offset in range(48, 108))),
    'Arcomage conditions': (0x4F4D60, 11, '<10hi',
                            ('towerToWin', 'resourcesToWin', 'startingTower', 'startingWall', 'quarry',
                             'magic', 'zoo', 'bricks', 'gems', 'beasts', 'mastery')),
    'teacher selectors': (0x4B3189, 117, '<B', ('selector',)),
    'teacher targets': (0x4B30F9, 36, '<I', ('instructionAddress',)),
    'visible weapon skills': (0x4F590C, 9, '<I', ('skill',)),
    'visible magic skills': (0x4F5960, 12, '<I', ('skill',)),
    'visible armor skills': (0x4F58F8, 5, '<I', ('skill',)),
    'visible miscellaneous skills': (0x4F5930, 12, '<I', ('skill',)),
}


def executable_tables(exe):
    tables = {}
    spans = dict(EXECUTABLE_TABLES)
    start = exe.u32(0x4B2AE8)
    stop = exe.u32(0x4B2B3C)
    if stop <= start or (stop - start) % 8:
        raise ValueError('Unrecognized Seer executable table bounds')
    spans['Seer lost item recovery'] = (start, (stop - start) // 8, '<H2si', ('questBit', 'unused', 'item'))
    for name, (address, count, fmt, fields) in spans.items():
        width = struct.calcsize(fmt)
        begin = exe.offset(address)
        end = exe.offset(address + count * width - 1)
        if begin is None or end is None or end - begin + 1 != count * width:
            raise ValueError(f'MM8 executable table is outside one file-backed span: {name}')
        records = [dict(zip(fields, values, strict=True)) for values in
                   struct.iter_unpack(fmt, exe.data[begin:end + 1])]
        for record in records:
            for field, value in record.items():
                if isinstance(value, bytes):
                    record[field] = cstr(value)
        tables[name] = {'address': hex(address), 'count': count, 'recordSize': width,
                        'tailPolicy': 'Read fixed span, adjacent bytes are ignored',
                        'fields': field_stats(fmt, fields, records)}
    return tables


def engine_name_patterns(repo):
    """Regular expressions for every string literal in src/, with fmt and printf fields widened to wildcards."""
    literal = re.compile(r'"((?:[^"\\\n]|\\.){3,64})"')
    field = re.compile(r'\{[^{}]*\}|%[-0-9]*[ds]')
    patterns = set()
    for folder, _, files in os.walk(os.path.join(repo, 'src')):
        if os.sep + 'Tests' in folder:
            continue
        for file in files:
            if not file.endswith(('.cpp', '.h')):
                continue
            with open(os.path.join(folder, file), encoding='utf-8', errors='replace') as f:
                for text in literal.findall(f.read()):
                    if ' ' in text or '/' in text:
                        continue
                    parts = field.split(text.lower())
                    if sum(len(part) for part in parts) < 3:
                        continue
                    patterns.add('[a-z0-9_]*'.join(re.escape(part) for part in parts))
    return re.compile('^(?:%s)(?:\\.[a-z0-9]{3})?$' % '|'.join(sorted(patterns)))


def interface_references(repo):
    """Yield literal localized requests, MM8 UI literals and the generated spellbook pictures."""
    src = repo / 'src'
    gui = src / 'GUI'
    calls = re.compile(r'assets->(getIcon|getLocalizedIcon)\("([^"]+)"\)')
    legacy_icons = {'ib-npcld-a', 'ib-npcrd-a', 'ib-bcu-a'}
    spellbook = None
    for path in sorted(src.rglob('*.cpp')):
        if 'Tests' in path.parts:
            continue
        source = path.read_text(encoding='utf-8')
        label = str(path.relative_to(repo))
        for method, name in calls.findall(source):
            if method == 'getIcon' and not (path.is_relative_to(gui / 'UI') and path.name.startswith('MM8')):
                continue
            provider = 'englishd.lod' if method == 'getLocalizedIcon' else 'icons.lod'
            legacy = path.name == 'MM8Hud.cpp' and name.lower() in legacy_icons
            yield label, name, provider, not legacy
        if path.name == 'MM8Spellbook.cpp':
            spellbook = source
    hud = (gui / 'MM8HudLayout.h').read_text(encoding='utf-8')
    exit_icon = re.search(r'mm8SharedExitIcon\s*=\s*"([^"]+)"', hud)[1]
    yield 'src/GUI/UI/MM8Hud.cpp', exit_icon, 'englishd.lod', True
    for group, provider in (('mm8PageArtNames', 'englishd.lod'), ('mm8TabArtNames', 'icons.lod')):
        group_row = re.search(rf'{group}\s*=\s*\{{([^}}]+)\}}', spellbook)[1]
        for page, stem in enumerate(re.findall(r'"([^"]+)"', group_row)):
            if provider == 'englishd.lod':
                yield 'MM8 spellbook page', f'sb{stem}000', provider, True
                for slot in range(1, 12 if page < 9 else 5):
                    for state in 'ab':
                        yield 'MM8 spellbook picture', f'sb{stem}{slot:02}{state}', 'icons.lod', True
            else:
                for state in 'ud':
                    yield 'MM8 spellbook tab', f'st{stem}{state}', provider, True


def refuse_tracked_output(path):
    path = path.resolve()
    folder = next(parent for parent in path.parents if parent.is_dir())
    result = subprocess.run(['git', '-C', folder, 'rev-parse', '--show-toplevel'], capture_output=True, text=True)
    if result.returncode and 'not a git repository' in result.stderr:
        return
    result.check_returncode()
    top = Path(result.stdout.strip()).resolve()
    relative = path.relative_to(top)
    if (relative.parts[0] != 'local-game-data' or
            subprocess.run(['git', '-C', top, 'check-ignore', '-q', '--', relative]).returncode):
        sys.exit('Refusing to write an MM8 ledger outside the ignored vault in a Git work tree')


def write_private(path, write):
    with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=path.parent, delete=False) as stream:
        temporary = Path(stream.name)
        try:
            write(stream)
            stream.close()
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)



def build(root, repo):
    def path(*parts):
        wanted = os.path.join(*parts).lower()
        for folder, _, files in os.walk(root):
            for file in files:
                full = os.path.join(folder, file)
                if os.path.relpath(full, root).lower() == wanted:
                    return full
        return None

    ledger = {'source': {'root': 'MM8 data folder given on the command line'}, 'unclassified': []}
    unclassified = ledger['unclassified']
    lods = {name: Lod(path('data', name)) for name in
            ['englisht.lod', 'englishd.lod', 'icons.lod', 'bitmaps.lod', 'sprites.lod', 'games.lod']}
    text, lang, icons, bitmaps, sprites, games = (lods[n] for n in
                                                  ['englisht.lod', 'englishd.lod', 'icons.lod', 'bitmaps.lod',
                                                   'sprites.lod', 'games.lod'])
    exe = Exe(path('mm8-rel.exe'))
    ledger['executableTables'] = executable_tables(exe)

    # Files of the installation and their runtime consumer.
    consumers = {
        'data/englisht.lod': 'tables, event scripts and map strings: GameResourceArchive TABLES_AND_EVENTS',
        'data/englishd.lod': 'sounds (GameSoundArchive) and localized interface images (localizedIcon, MM8 HUD)',
        'data/icons.lod': 'interface images, item pictures, portraits and fonts: GameResourceArchive ICONS',
        'data/bitmaps.lod': 'textures and palettes: ResourceManager::bitmap, palette',
        'data/sprites.lod': 'sprites: ResourceManager::sprite',
        'data/games.lod': 'maps and their deltas: Engine.cpp, MM8MapDecode',
        'anims/mightdod.vid': 'movies: gameMovieArchivePaths(MM8)[0]',
        'anims/magicdod.vid': 'movies: gameMovieArchivePaths(MM8)[1]',
        'mm8-rel.exe': 'rule tables: mm8::Executable',
    }
    files = []
    for folder, _, names in os.walk(root):
        for name in sorted(names):
            full = os.path.join(folder, name)
            relative = os.path.relpath(full, root).replace(os.sep, '/').lower()
            if relative.startswith('music/') and relative.endswith('.mp3'):
                consumer = 'music: AudioPlayer::MusicPlayTrack music/<id>.mp3'
            else:
                consumer = consumers.get(relative)
            files.append({'path': relative, 'size': os.path.getsize(full), 'consumer': consumer,
                          'disposition': 'provider' if consumer else 'outside enumerated engine providers'})
    ledger['files'] = files

    # Archive catalogs, wire format and payload headers.
    archives = {}
    for name, lod in lods.items():
        lower = collections.Counter(e['name'].lower() for e in lod.entries)
        truncated = collections.Counter(e['name'].lower()[:15] for e in lod.entries)
        kinds = collections.Counter()
        header_names = collections.Counter()
        decode_errors = []
        for entry in lod.entries:
            raw = lod.raw_entry(entry)
            if lod.version == MM8_LOD_VERSION:
                header_name = cstr(raw[:LANGUAGE_NAME_SIZE])
                if header_name == entry['name']:
                    header_names['matches'] += 1
                else:
                    header_names['differs only in case' if header_name.lower() == entry['name'].lower() else
                                 'differs'] += 1
            try:
                normalized = lod.normalize_entry(raw)
                kind = classify_payload(normalized)
                payload = decode_maybe_compressed(normalized) if kind == 'compressed' else normalized
                content = content_kind(entry['name'], payload) if kind in ('compressed', 'raw') else kind
            except (ValueError, zlib.error):
                content = 'decompress-error'
                decode_errors.append(entry['name'])
            kinds[content] += 1
        archives[name] = {
            'version': lod.version, 'rootName': lod.rootName, 'headerSize': lod.headerSize,
            'headerUnk': lod.headerUnk, 'entryCount': len(lod.entries),
            'directoryInBounds': lod.directoryInBounds,
            'directoryEntrySize': 76 if lod.version == MM8_LOD_VERSION else 32,
            'longestName': max(len(e['name']) for e in lod.entries),
            'namesLongerThan15': sum(1 for e in lod.entries if len(e['name']) > 15),
            'caseInsensitiveCollisions': sum(1 for v in lower.values() if v > 1),
            'collisionsIfTruncatedTo15': sum(1 for v in truncated.values() if v > 1),
            'nonZeroEntryUnk': sum(1 for e in lod.entries if e['unk']),
            'subdirectories': sum(1 for e in lod.entries if e['items']),
            'outOfBounds': sum(1 for e in lod.entries if not e['inBounds']),
            'payloadKinds': dict(kinds), 'languageHeaderNames': dict(header_names),
            'decodeErrors': decode_errors,
        }
        archive = archives[name]
        if (not archive['directoryInBounds'] or archive['caseInsensitiveCollisions'] or archive['subdirectories'] or archive['outOfBounds'] or
                archive['decodeErrors'] or header_names['differs']):
            unclassified.append({'catalog': name, 'reason': 'archive framing, naming or payload errors'})
    vids = {}
    for name in ['anims/mightdod.vid', 'anims/magicdod.vid']:
        entries, size = read_vid(path(*name.split('/')))
        lower = collections.Counter(e['name'].lower() for e in entries)
        directory_size = 4 + 44 * len(entries)
        vids[name] = {'entryCount': len(entries), 'formats': dict(collections.Counter(e['format'] for e in entries)),
                      'caseInsensitiveCollisions': sum(1 for v in lower.values() if v > 1),
                      'outOfBounds': sum(1 for e in entries if e['offset'] < directory_size or
                                         e['offset'] + e['size'] > size or e['size'] <= 0),
                      'entries': entries,
                      'names': sorted(e['name'] for e in entries)}
        if vids[name]['caseInsensitiveCollisions'] or vids[name]['outOfBounds']:
            unclassified.append({'catalog': name, 'reason': 'movie directory collisions or invalid payload spans'})
    both = set(n.lower() for n in vids['anims/mightdod.vid']['names']) & \
        set(n.lower() for n in vids['anims/magicdod.vid']['names'])
    ledger['archives'] = archives
    ledger['vids'] = {k: {kk: vv for kk, vv in v.items() if kk != 'names'} for k, v in vids.items()}
    ledger['vids']['nameInBothArchives'] = len(both)

    # Binary tables: count, trailing data, field signedness and flags.
    tables = {}
    decoded = {}
    for name in sorted(n for n in (e['name'].lower() for e in text.entries) if n.endswith('.bin')):
        blob = text.payload(name)
        if name == 'dsft.bin':
            frames, eframes, records, eframe_values, trailing = decode_sprite_frame_table(blob)
            decoded[name] = records
            sprite_frame_index = eframe_values
            flags = 0
            for r in records:
                flags |= r['flags'] & 0xFFFFFFFF
            tables[name] = {'reader': 'src/Engine/Snapshots/CompositeSnapshots.cpp deserialize(SpriteFrameTable_MM7)',
                            'recordSize': 60, 'count': frames, 'eframeCount': eframes, 'trailingBytes': trailing,
                            'fields': field_stats(SPRITE_FRAME_FORMAT, SPRITE_FRAME_FIELDS, records),
                            'flagsSeen': hex(flags), 'unknownFlags': hex(flags & ~KNOWN_FLAGS[name]),
                            'eframeIndexOutOfRange': sum(1 for v in eframe_values if v >= frames),
                            'negativePaletteIds': sum(1 for r in records if r['paletteId'] < 0)}
            if tables[name]['eframeIndexOutOfRange'] or tables[name]['negativePaletteIds']:
                unclassified.append({'catalog': name, 'reason': 'invalid sprite-frame index or palette ID'})
            continue
        if name not in BINARY_TABLES:
            tables[name] = {'reader': None}
            unclassified.append({'catalog': name, 'reason': 'no binary layout or reader disposition'})
            continue
        fmt, size, fields, flag_field, reader = BINARY_TABLES[name]
        count, records = decode_table(name, blob)
        decoded[name] = records
        entry = {'reader': reader, 'recordSize': size, 'count': count,
                 'trailingBytes': len(blob) - 4 - count * size, 'fields': field_stats(fmt, fields, records)}
        if name == 'dchest.bin':
            entry['runtime'] = 'MM8 draws the chest layouts from ChestTable.cpp. The shipped table is unused.'
        if flag_field == 'flags':
            seen = 0
            for r in records:
                seen |= r['flags'] & (0xFFFFFFFF if name == 'dsounds.bin' else 0xFFFF)
            known = KNOWN_FLAGS.get(name if not name.startswith('dtile') else 'dtile.bin', 0xFFFFFFFF)
            entry['flagsSeen'] = hex(seen)
            entry['unknownFlags'] = hex(seen & ~known)
        tables[name] = entry
    for name, table in tables.items():
        if name in BINARY_PROJECTIONS:
            index, ignored, flags = BINARY_PROJECTIONS[name]
            table.update(indexPolicy=index, flagPolicy=flags, tailPolicy='Reject trailing or missing bytes')
            for field, info in table['fields'].items():
                info['consumed'] = field not in ignored
        if table.get('trailingBytes'):
            unclassified.append({'catalog': name, 'reason': 'counted records do not exhaust the payload'})
        if int(table.get('unknownFlags', '0'), 16):
            unclassified.append({'catalog': name, 'reason': 'flag bits lack a disposition'})
    ledger['binaryTables'] = tables

    # Text tables: rows and column counts.
    text_tables = {}
    for name in sorted(n for n in (e['name'].lower() for e in text.entries) if n.endswith('.txt')):
        reader, header = TEXT_TABLES.get(name, (None, 0))
        payload = text.payload(name)
        lines, data, columns = text_rows(payload, header)
        cells = [line.split('\t') for line in data]
        text_tables[name] = {'reader': reader, 'headerRows': header, 'dataRows': len(data),
                             'minColumns': min(columns) if columns else 0, 'maxColumns': max(columns) if columns else 0,
                             'emptyLinesAfterHeader': sum(not line for line in lines[header:]),
                             'trailingLineBreak': payload.endswith(b'\r\n'), 'nulBytes': payload.count(b'\0'),
                             'columns': text_column_stats(cells, max(columns, default=0)),
                             'disposition': 'engine reader located' if reader else 'no enumerated engine reader',
                             'namedByOriginalExecutable': name in exe.lowerStrings,
                             'fieldContract': TEXT_CONTRACTS.get(name)}
    ledger['textTables'] = text_tables
    for name in sorted(TEXT_TABLES):
        if name not in text_tables or name not in TEXT_CONTRACTS:
            unclassified.append({'catalog': name, 'reason': 'missing consumed text table or contract'})
    ledger['tableOverlays'] = {
        'sourceSelection': 'GameResourceArchive maps MM8 tables to EnglishT, then converts the language header',
        'rawTables': 'Aggregates describe the owned providers before ResourceManager and parser overlays',
        'dmonlist.bin': 'Recognized original Juggernaut radius correction, MM8DataFixes.cpp',
        'dsft.bin': 'Palette aliases rewrite recognized frames, MM8MonsterPalettes.cpp',
        'ddeclist.bin and dsft.bin': 'Optional Arena torch declarations from owned MM7 data, ResourceManager.cpp',
        'items.txt': 'Native templates followed by private armor and Arcomage live overlays, ItemTable.cpp',
        'spells.txt': 'Original-only school and targeting overlays, Spells.cpp',
        'maps and scripts': 'Evt and geometry are separate wire parsers from these startup tables',
    }

    # Maps, event scripts and map strings.
    map_names = sorted(e['name'].lower() for e in games.entries if e['name'].lower().endswith(('.blv', '.odm')))
    _, stats_rows, _ = text_rows(text.payload('mapstats.txt'), 3)
    stats_maps = {}
    for row in stats_rows:
        cells = row.split('\t')
        if len(cells) > 28 and cells[2].strip():
            stats_maps[cells[2].strip().strip('"').lower()] = int(cells[28]) if cells[28].strip().lstrip('-').isdigit() else 0
    evts = sorted(e['name'].lower() for e in text.entries if e['name'].lower().endswith('.evt'))
    strs = sorted(e['name'].lower() for e in text.entries if e['name'].lower().endswith('.str'))
    stems = set(m.rsplit('.', 1)[0] for m in map_names)
    ledger['stringTables'] = {}
    for name in strs:
        payload = text.payload(name)
        ending_text = name in ('win.str', 'lose.str')
        ledger['stringTables'][name] = {
            'reader': 'Application/GameOver.cpp endingText' if ending_text else 'Engine/Engine.cpp initLevelStrings',
            'reachable': ending_text or name[:-4] in stems,
            'bytes': len(payload), 'nulBoundaries': payload.count(b'\0'),
            'terminalNul': payload.endswith(b'\0'),
            'rowPolicy': 'Whole payload with NUL as line break' if ending_text else
                         'NUL-delimited slots including empty slots between separators and a final unterminated slot',
            'indexPolicy': 'No index' if ending_text else 'Zero-based physical slot used by local events',
        }
    ledger['maps'] = {
        'mapFiles': len(map_names), 'deltaFiles': sum(1 for e in games.entries if e['name'].lower().endswith(
            ('.dlv', '.ddm'))),
        'inMapStats': sum(1 for m in map_names if m in stats_maps),
        'mapStatsWithoutFile': sorted(m for m in stats_maps if m not in map_names),
        'mapFilesWithoutMapStats': sorted(m for m in map_names if m not in stats_maps),
        'evtWithoutMap': sorted(e for e in evts if e.rsplit('.', 1)[0] not in stems),
        'strWithoutMap': sorted(s for s in strs if s.rsplit('.', 1)[0] not in stems),
        'mapsWithoutEvt': sorted(m for m in stems if m + '.evt' not in evts),
        'mapsWithoutStr': sorted(m for m in stems if m + '.str' not in strs),
    }

    # References and providers. A reference is reachable when an MM8 consumer can ask for it: a placed or scripted
    # decoration, an object, an overlay, a monster, a house, a map face or a name in MM8 code.
    refs = collections.defaultdict(list)

    def ref(kind, source, name, provider, ok, reachable=True):
        refs[kind].append({'kind': kind, 'source': source, 'name': name, 'provider': provider, 'resolved': bool(ok),
                           'reachable': reachable})

    frames = decoded['dsft.bin']
    indexed_frame = {}
    for i in sprite_frame_index:
        if i < len(frames):
            indexed_frame.setdefault(frames[i]['spriteName'].lower(), i)
    reachable_frames = {}  # First frame of a reachable sprite group, and why.
    declist = decoded['ddeclist.bin']
    for i, dec in enumerate(declist):
        reachable_frames.setdefault(dec['spriteId'], 'ddeclist.bin %d' % i)
    for i, obj in enumerate(decoded['dobjlist.bin']):
        if not obj['flags'] & 0x1:
            reachable_frames.setdefault(obj['spriteId'], 'dobjlist.bin %d' % i)
    for i, overlay in enumerate(decoded['doverlay.bin']):
        reachable_frames.setdefault(overlay['spriteFramesetId'], 'doverlay.bin %d' % i)
    for i, monster in enumerate(decoded['dmonlist.bin']):
        for k in range(8):
            group = monster['sprite%d' % k].lower()
            ok = group in indexed_frame
            ref('spriteGroup', 'dmonlist.bin %d' % (i + 1), group, 'dsft.bin', ok, bool(group))
            if ok:
                reachable_frames.setdefault(indexed_frame[group], 'dmonlist.bin %d' % (i + 1))
    for name in CODE_SPRITE_GROUPS:
        ok = name in indexed_frame
        ref('spriteGroup', 'engine code', name, 'dsft.bin', ok)
        if ok:
            reachable_frames.setdefault(indexed_frame[name], 'engine code')
    for start in sorted(reachable_frames):
        ref('spriteFrame', reachable_frames[start], str(start), 'dsft.bin', start < len(frames))
    reachable_frame_set = set()
    for start in reachable_frames:
        index = start
        while index < len(frames):
            reachable_frame_set.add(index)
            if not frames[index]['flags'] & 0x1:
                break
            index += 1
    reachable_images = set()
    for i in reachable_frame_set:
        reachable_images |= set(n.lower() for n in sprite_octant_names(frames[i], sprites))
    pins = {'reachableSpriteFrames': len(reachable_frame_set), 'reachableSpriteImages': len(reachable_images)}
    for i, frame in enumerate(frames):
        for sprite in sprite_octant_names(frame, sprites):
            ref('sprite', 'dsft.bin frame %d' % i, sprite, 'sprites.lod', sprites.exists(sprite),
                i in reachable_frame_set)
        if frame['paletteId']:
            palette = 'pal%03d' % frame['paletteId']
            ref('palette', 'dsft.bin frame %d' % i, palette, 'bitmaps.lod', bitmaps.exists(palette),
                i in reachable_frame_set)

    # Icon animations: MM8 asks for these by name, every other dift.bin animation is unreachable.
    dift = decoded['dift.bin']
    animation = None
    for i, frame in enumerate(dift):
        if frame['flags'] & 0x4 or animation is None:
            animation = frame['animationName'].lower()
        ref('icon', 'dift.bin %s frame %d' % (animation, i), frame['textureName'], 'icons.lod',
            icons.exists(frame['textureName']), animation in CODE_ICON_ANIMATIONS)
    dift_names = set(f['animationName'].lower() for f in dift)
    for name in CODE_ICON_ANIMATIONS:
        ref('iconAnimation', 'engine code', name, 'dift.bin', name in dift_names)

    # Texture animations: a map face or a script names the first frame.
    dtft = decoded['dtft.bin']
    texture_animations = set()
    for frame in dtft:
        if frame['flags'] & 0x4:
            texture_animations.add(frame['textureName'].lower())
    used_texture_animations = set()

    for table in ['dtile.bin', 'dtile2.bin', 'dtile3.bin']:
        for i, tile in enumerate(decoded[table]):
            if tile['textureName'] and tile['textureName'].lower() not in ('pending', 'null'):
                ref('texture', '%s tile %d' % (table, i), tile['textureName'], 'bitmaps.lod',
                    bitmaps.exists(tile['textureName']))
    sound_ids = set(s['soundId'] for s in decoded['dsounds.bin'])
    named_sounds = {}
    for sound in decoded['dsounds.bin']:
        named_sounds.setdefault(sound['soundId'], sound['name'])
    pins['namedSoundIds'] = sum(1 for name in named_sounds.values() if name and name.lower() != 'null')
    pins['soundIdRange'] = max(named_sounds) + 1
    for i, sound in enumerate(decoded['dsounds.bin']):
        if sound['name'] and sound['name'].lower() != 'null':
            ref('sound', 'dsounds.bin %d' % i, sound['name'] + '.wav', 'englishd.lod',
                lang.exists(sound['name'] + '.wav'))
    for i, monster in enumerate(decoded['dmonlist.bin']):
        for k in range(4):
            if monster['sound%d' % k]:
                ref('soundId', 'dmonlist.bin %d slot %d' % (i + 1, k), str(monster['sound%d' % k]), 'dsounds.bin',
                    monster['sound%d' % k] in sound_ids)
    for i, dec in enumerate(declist):
        if dec['soundId'] > 0:
            ref('soundId', 'ddeclist.bin %d' % i, str(dec['soundId']), 'dsounds.bin', dec['soundId'] in sound_ids)
    _, item_rows, _ = text_rows(text.payload('items.txt'), 3)
    for row in item_rows:
        cells = row.split('\t')
        if len(cells) > 1 and cells[0].strip().isdigit() and cells[1].strip():
            picture = cells[1].strip().strip('"')
            ref('icon', 'items.txt %s' % cells[0].strip(), picture, 'icons.lod', icons.exists(picture),
                picture.lower() != 'null')
    pins['itemPictures'] = sum(1 for i in refs['icon'] if i['source'].startswith('items.txt') and i['reachable'])
    for i in range(1, 9):
        name = f'chest{i:02}'
        ref('interface', 'initializeChests', name, 'icons.lod', icons.exists(name))
    for source, name, provider, reachable in interface_references(repo):
        ref('interface', source, name, provider, lods[provider].exists(name), reachable)
    for name in CODE_FONTS:
        identical = icons.exists(name) and text.exists(name) and icons.payload(name) == text.payload(name)
        ref('font', 'engine code reads icons.lod, MM8-Rel.exe 0x4121C9 reads EnglishD.lod then EnglishT.lod', name,
            'icons.lod', identical)
    decorations = set(d['internalName'].lower() for d in declist)
    npc_sources = collections.defaultdict(list)
    for map_name in map_names:
        blob = games.payload(map_name)
        indoor = map_name.endswith('.blv')
        found = blv_references(blob) if indoor else odm_references(blob)
        delta_name = map_name[:-4] + ('.dlv' if indoor else '.ddm')
        for npc in sorted(actor_npc_ids(games.payload(delta_name), indoor, len(found['faceTextures']), len(found['decorations']))):
            npc_sources[npc].append(delta_name + ' placed actor')
        for texture in sorted(set(found['faceTextures'])):
            if texture:
                if not bitmaps.exists(texture) and texture.lower() in texture_animations:
                    used_texture_animations.add(texture.lower())
                ok = bitmaps.exists(texture) or texture.lower() in texture_animations
                ref('texture', map_name + ' faces', texture, 'bitmaps.lod or dtft.bin', ok)
        for decoration in sorted(set(found['decorations'])):
            ref('decoration', map_name, decoration, 'ddeclist.bin', decoration.lower() in decorations)
        for sky in found['sky']:
            ref('texture', map_name + ' sky field', sky, 'bitmaps.lod', bitmaps.exists(sky), bool(sky))
        if map_name in stats_maps and stats_maps[map_name] > 0:
            track = 'music/%d.mp3' % stats_maps[map_name]
            ref('music', 'mapstats.txt ' + map_name, track, 'Music folder', path(*track.split('/')) is not None)
    for name in CODE_TEXTURES:
        ref('texture', 'engine code', name, 'bitmaps.lod', bitmaps.exists(name), name not in UNREACHABLE_CODE_TEXTURES)
    movie_names = {provider: {name.lower() for name in vid['names']} for provider, vid in vids.items()}

    def movie_ref(source, name, reachable=True):
        for provider, names in movie_names.items():
            for ext in ('.bik', '.smk'):
                if name.lower() + ext in names:
                    ref('movie', source, name, provider, True, reachable)
                    return
        ref('movie', source, name, 'MM8 movie archives', False, reachable)

    _, house_rows, _ = text_rows(text.payload('2devents.txt'), 2)
    house_movies = collections.defaultdict(list)
    for row in house_rows:
        cells = row.split('\t')
        if len(cells) > 4 and cells[0].strip().isdigit() and cells[4].strip().isdigit():
            house_movies[int(cells[4])].append(int(cells[0]))
    for i in range(HOUSE_MOVIE_COUNT):
        address = HOUSE_MOVIES_VA + i * 16
        name = exe.string(exe.u32(address))
        if name:
            movie_ref('MM8-Rel.exe house movie %d, houses %s' % (i, house_movies.get(i, [])), name, i in house_movies)
        portrait = exe.u32(address + 8)
        if portrait:
            portrait_name = 'npc%04d' % portrait
            ref('npcPortrait', 'MM8-Rel.exe house movie %d' % i, portrait_name, 'icons.lod',
                icons.exists(portrait_name), i in house_movies)
    for name in CODE_MOVIES:
        movie_ref('engine code', name)

    def texture_or_animation(name):
        if not bitmaps.exists(name) and name.lower() in texture_animations:
            used_texture_animations.add(name.lower())
        return bitmaps.exists(name) or name.lower() in texture_animations

    for evt in evts:
        for event, step, opcode, params in parse_evt(text.payload(evt)):
            source = '%s:%d step %d' % (evt, event, step)
            if opcode == 12 and len(params) >= 2:
                name = cstr(params[2:]).strip().strip('"').strip()
                movie_ref(source, name)
            elif opcode == 11 and len(params) >= 4:
                name = cstr(params[4:])
                ref('texture', source, name, 'bitmaps.lod or dtft.bin', texture_or_animation(name))
            elif opcode == 13 and len(params) >= 5:
                name = cstr(params[5:])
                if name and name != '0':
                    ref('decoration', source, name, 'ddeclist.bin', name.lower() in decorations)
            elif opcode == 3 and len(params) >= 4:
                sound = struct.unpack_from('<I', params, 0)[0]
                ref('soundId', source, str(sound), 'dsounds.bin', sound in sound_ids)
            elif opcode == 6 and len(params) >= 27:
                name = cstr(params[27:])
                if name and name != '0':
                    ref('map', source, name, 'games.lod', games.exists(name))
            elif opcode in (22, 39, 40) and len(params) >= 4:  # SpeakNPC, SetNPCTopic and MoveNPC.
                npc, = struct.unpack_from('<I', params)
                npc_sources[npc].append(source)

    authored_houses = {house for houses in house_movies.values() for house in houses}
    _, npc_rows, _ = text_rows(text.payload('npcdata.txt'), 2)
    for row in npc_rows:
        cells = row.split('\t')
        if len(cells) < 7 or not cells[0].isdigit():
            continue
        npc, portrait, house = int(cells[0]), int(cells[2] or 0), int(cells[6] or 0)
        name = 'npc%04d' % portrait
        uses = npc_sources[npc]
        if house in authored_houses:
            uses.append('authored house %d' % house)
        if not portrait and not uses:
            continue
        ref('npcPortrait', 'npcdata.txt row %d' % npc, name, 'icons.lod', icons.exists(name), bool(uses))
        refs['npcPortrait'][-1]['uses'] = uses
        if not uses:
            refs['npcPortrait'][-1]['disposition'] = 'No authored house, placed actor or script dialogue/move/topic target'

    animation = None
    for i, frame in enumerate(dtft):
        if frame['flags'] & 0x4 or animation is None:
            animation = frame['textureName'].lower()
        ref('texture', 'dtft.bin %s frame %d' % (animation, i), frame['textureName'], 'bitmaps.lod',
            bitmaps.exists(frame['textureName']), animation in used_texture_animations)

    referenced = {name: set() for name in lods}
    for kind, items in refs.items():
        for item in items:
            provider = item['provider'].split(' ')[0]
            name = item['name'].lower()
            if kind == 'texture' and bitmaps.exists(name):
                provider = 'bitmaps.lod'
            if provider in referenced and item['resolved'] and item['reachable']:
                referenced[provider].add(name)

    engine_names = engine_name_patterns(repo)
    dispositions = {}
    for archive, lod in lods.items():
        counts = collections.Counter()
        rows = []
        for entry in lod.entries:
            name = entry['name'].lower()
            stem = name.rsplit('.', 1)[0] if name.endswith(('.wav', '.pcx', '.fnt', '.txt')) else name
            if name in referenced[archive]:
                disposition = 'resolved reference from the enumerated consumers'
            elif archive == 'games.lod' and name in stats_maps:
                disposition = 'base map selected by MapTable and loaded by the world reader'
            elif archive == 'games.lod' and name.endswith(('.dlv', '.ddm')) and name.rsplit('.', 1)[0] in stems:
                disposition = 'shipped delta associated with a base map'
            elif archive == 'englisht.lod' and name == 'dchest.bin':
                disposition = tables[name]['runtime']
            elif archive == 'englisht.lod' and (name in TEXT_TABLES or name in tables):
                disposition = (text_tables[name]['disposition'] if name in text_tables else tables[name]['reader']) or 'unclassified'
            elif archive == 'englisht.lod' and name in TEXT_BINARY_SOURCES:
                disposition = f'unused by the engine. Engine initialization reads {TEXT_BINARY_SOURCES[name]}'
            elif archive == 'englisht.lod' and (name == 'global.evt' or
                    (name.endswith(('.evt', '.str')) and name.rsplit('.', 1)[0] in stems)):
                disposition = 'global script or base-map script/string resource'
            elif archive == 'englisht.lod' and name.endswith('.str'):
                disposition = 'unused by the enumerated base maps. No paired map in games.lod'
            elif archive == 'bitmaps.lod' and name.startswith('pal') and name[3:].isdigit():
                disposition = 'numbered palette candidate available to ResourceManager::palette'
            elif name in exe.lowerStrings or stem in exe.lowerStrings:
                disposition = 'original executable literal candidate'
            elif engine_names.match(name):
                disposition = 'engine literal or format-pattern candidate'
            else:
                disposition = 'no reference found in the enumerated sources'
            counts[disposition] += 1
            rows.append({'name': entry['name'], 'disposition': disposition})
        dispositions[archive] = {'counts': dict(counts), 'entries': rows}

    for items in refs.values():
        for item in items:
            if item['reachable'] and not item['resolved']:
                item['disposition'] = gap(item)
                if not item['disposition']:
                    unclassified.append(item)
    ledger['references'] = {kind: {'total': len(items), 'reachable': sum(1 for i in items if i['reachable']),
                                   'distinctNames': len(set(i['name'].lower() for i in items)),
                                   'rows': items,
                                   'reachableUnresolved': [i for i in items if i['reachable'] and not i['resolved']],
                                   'undisposed': [i for i in items if i['reachable'] and not i['resolved'] and
                                                  not i['disposition']],
                                   'unreachableUnresolved': [i for i in items
                                                             if not i['reachable'] and not i['resolved']]}
                            for kind, items in sorted(refs.items())}
    ledger['entryDispositions'] = dispositions
    ledger['pins'] = pins
    ledger['catalogDispositions'] = [{'catalog': c, 'sourceFormat': f, 'decodedMeaning': m, 'runtime': r}
                                     for c, f, m, r in CATALOG_DISPOSITIONS]
    ledger['coverageLimits'] = [
        'Static references and literal matches do not establish runtime reachability or prove that an entry is unused.',
        'Interface rows include literal localized calls, MM8-specific icon literals and generated spellbook pictures. '
        'Other shared and formatted interface callers also need runtime path coverage.',
        'Placed items, chest contents and executable rule tables outside the movie table are outside this scan.',
        'Column shape and source-reader locations do not verify every decoded text field or its tail policy.',
    ]
    return ledger


def summary(ledger):
    out = ['# Private MM8 resource ledger summary', '']
    out.append('## Archives')
    for name, a in ledger['archives'].items():
        out.append('- %s: %s, %d entries, %d-byte directory entries, longest name %d, %d names over 15, '
                   '%d case-insensitive collisions, %d collisions if cut to 15, payloads %s' %
                   (name, a['version'], a['entryCount'], a['directoryEntrySize'], a['longestName'],
                    a['namesLongerThan15'], a['caseInsensitiveCollisions'], a['collisionsIfTruncatedTo15'],
                    a['payloadKinds']))
    for name, v in ledger['vids'].items():
        out.append('- %s: %s' % (name, v))
    out.append('')
    out.append('## Binary tables')
    for name, t in ledger['binaryTables'].items():
        out.append('- %s: count %s, record %s, trailing %s, unknown flags %s' %
                   (name, t.get('count'), t.get('recordSize'), t.get('trailingBytes'), t.get('unknownFlags')))
    out.append('')
    out.append('## Text tables')
    for name, t in ledger['textTables'].items():
        out.append('- %s: %s rows, columns %s..%s, %s' % (name, t['dataRows'], t['minColumns'], t['maxColumns'],
                                                         t['disposition']))
    out.append('')
    out.append('## Maps')
    out.append('- %s' % ledger['maps'])
    out.append('')
    out.append('## References')
    for kind, r in ledger['references'].items():
        out.append('- %s: %d references (%d reachable), %d distinct, %d reachable unresolved (%d undisposed), %d '
                   'unreachable unresolved' % (kind, r['total'], r['reachable'], r['distinctNames'],
                                               len(r['reachableUnresolved']), len(r['undisposed']),
                                               len(r['unreachableUnresolved'])))
    out.append('')
    out.append('## Pins the census tests hold')
    out.append('- %s' % ledger['pins'])
    out.append('')
    out.append('## Entry notes')
    for key, text in ENTRY_NOTES.items():
        out.append('- %s: %s' % (key, text))
    out.append('')
    out.append('## Known gaps')
    for (kind, key), text in KNOWN_GAPS.items():
        out.append('- %s %s: %s' % (kind, key, text))
    out.append('')
    out.append('## Catalog dispositions')
    out.append('| Catalog | Source format | Decoded meaning | Runtime |')
    out.append('|---|---|---|---|')
    for c in ledger['catalogDispositions']:
        out.append('| %s | %s | %s | %s |' % (c['catalog'], c['sourceFormat'], c['decodedMeaning'], c['runtime']))
    out.append('')
    out.append('## Entry dispositions')
    for archive, d in ledger['entryDispositions'].items():
        out.append('- %s: %s' % (archive, d['counts']))
    out.extend(['', '## Unclassified findings', '', '- %d' % len(ledger['unclassified']), '', '## Coverage limits', ''])
    out.extend('- ' + limit for limit in ledger['coverageLimits'])
    return '\n'.join(out) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--data', default=os.environ.get('OPENENROTH_MM8_PATH'), help='MM8 data folder')
    args = parser.parse_args()
    if not args.data:
        parser.error('pass --data or set OPENENROTH_MM8_PATH')
    if not os.environ.get('ENROTH_MM8_LEDGER_DIR'):
        parser.error('set ENROTH_MM8_LEDGER_DIR to a private output directory')
    root = Path(args.data).resolve()
    directory = Path(os.environ['ENROTH_MM8_LEDGER_DIR']).resolve()
    if directory.is_relative_to(root):
        parser.error('the output directory must be outside the game installation')
    output = directory / 'mm8-resource-ledger.json'
    report = directory / 'mm8-resource-ledger.md'
    for path in (output, report):
        refuse_tracked_output(path)
    directory.mkdir(parents=True, exist_ok=True)
    ledger = build(root, Path(__file__).resolve().parents[1])
    write_private(output, lambda stream: json.dump(ledger, stream, indent=1, sort_keys=True))
    write_private(report, lambda stream: stream.write(summary(ledger)))
    print(f"{len(ledger['unclassified'])} unclassified MM8 resource ledger findings", file=sys.stderr)
    return int(bool(ledger['unclassified']))


if __name__ == '__main__':
    sys.exit(main())
