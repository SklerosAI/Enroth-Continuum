#!/usr/bin/env python3
"""Write the MM8 catalog ledger and its disposition table to ENROTH_MM8_LEDGER_DIR."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import struct
import sys
import zlib

import mm8_campaign_ledger as campaign
import mm8_evt_ledger as evt
import mm8_resource_ledger as resource
import mm8_world_ledger as world

TEXT_MEANING = {
    '2devents.txt': 'House kind, location, animation and service characteristics',
    'autonote.txt': 'Autonote index, text and book category',
    'awards.txt': 'Award index, display text and priority',
    'class.txt': 'Class description strings',
    'credits.txt': 'Credits content and layout markup',
    'global.txt': 'Indexed interface and dialogue strings',
    'history.txt': 'History index, body and page title',
    'hostile.txt': 'Monster-family hostility matrix',
    'items.txt': 'Native item templates and inventory image bindings',
    'mapstats.txt': 'Map IDs, filenames, refill policy, encounter groups and music',
    'merchant.txt': 'Merchant dialogue by transaction result',
    'monsters.txt': 'Combat statistics, attacks, resistances and treasure rules by monster ID',
    'npcdata.txt': 'NPC identity, picture, house and dialogue event slots',
    'npcgreet.txt': 'NPC greetings by conversation state',
    'npcgroup.txt': 'Native NPC group-to-news mapping',
    'npcnews.txt': 'News text keyed by the NPC group news slot',
    'npctext.txt': 'Indexed NPC dialogue bodies',
    'npctopic.txt': 'Indexed NPC dialogue choices',
    'pcnames.txt': 'Suggested player names by class family and sex',
    'placemon.txt': 'Names used by uniquely named placed actors',
    'potion.txt': 'Potion result matrix',
    'potnotes.txt': 'Potion recipe notes and autonote indices',
    'quests.txt': 'Quest journal text indexed by quest bit',
    'rnditems.txt': 'Item generation weights by treasure tier and category',
    'roster.txt': 'Retained roster identity, stats, skills, spells and starting inventory',
    'scroll.txt': 'Message scroll text by item index',
    'skilldes.txt': 'Skill descriptions by mastery',
    'spcitems.txt': 'Special enchantment descriptions, generation weights and values',
    'spells.txt': 'Spell names, descriptions and schools',
    'stats.txt': 'Stat descriptions and help text',
    'stditems.txt': 'Standard enchantment descriptions, stat effects and generation weights',
    'trans.txt': 'Transition dialogue indexed by native destination selector',
}

EXECUTABLE_CONTRACTS = {
    'ArenaRules': (0x4BCAC3, 'Opponent draws, tiers and Arena rewards'),
    'ArcomageRules': (0x4F2228, 'Cards, venue rules and reward conditions'),
    'ArmorReduction': (0x48EA73, 'Armor and mastery damage fractions'),
    'BountyRules': (0x4BC2B3, 'Bounty selection operands and house filters'),
    'ChestRules': (0x44EC9D, 'Treasure ranges and random chest selection'),
    'ClassRules': (0x4FF9EC, 'Class vitals, starting skills and mastery caps'),
    'CombatRules': (0x4FFF94, 'Weapon recovery, condition priority, stat and age modifiers'),
    'CreationItems': (0x4960EF, 'Class creation kit and starting item grants'),
    'HouseMovies': (0x4F86A0, 'House movie identities and room sound selection'),
    'MasteryTraining': (0x4B301C, 'Teacher event domains, rank gates and price operands'),
    'Portraits': (0x4FEB88, 'Face identity, voice and portrait animation resources'),
    'Seer': (0x4B2C1D, 'Lost-item recovery operands and quest bits'),
    'ServiceRules': (0x5027A4, 'Shop, guild, rest and training policies by house'),
    'SpeechTakes': (0x4FF0B0, 'Voice and speech variant table'),
    'SpellRules': (0x4F6860, 'Spell rule rows and sound, projectile and mastery domains'),
    'TransitionRules': (0x4425C4, 'Special destination dialog index and dispatch'),
    'TravelRules': (0x502D98, 'Transport, Town Portal and foot-border destinations'),
    'WeaponSlaying': (0x437174, 'Native attack dispatch and monster-family predicates'),
}


def disposition(catalog, wire, meaning, behavior, evidence=None):
    row = {'catalog': catalog, 'sourceFormat': wire, 'decodedMeaning': meaning, 'runtime': behavior}
    if evidence:
        row['evidence'] = evidence
    return row


def executable_catalogs(executable, repo, unclassified):
    pe, = struct.unpack_from('<I', executable.data, 0x3c)
    image = (executable.data[pe:pe + 4], struct.unpack_from('<I', executable.data, pe + 8)[0],
             struct.unpack_from('<I', executable.data, pe + 24 + 56)[0])
    if image != (b'PE\0\0', 0x38A317B0, 0xC1D000):
        raise ValueError('Unsupported MM8 original PE identity')
    source = repo / 'src/Engine/MM8'
    readers = {path.stem.removeprefix('MM8') for path in source.glob('*.cpp')
               if 'const Executable &' in path.read_text() or 'const mm8::Executable &' in path.read_text()}
    for name in sorted(readers - EXECUTABLE_CONTRACTS.keys() - {'Executable'}):
        unclassified.append({'catalog': name, 'reason': 'executable reader has no disposition'})
    for name, (address, meaning) in EXECUTABLE_CONTRACTS.items():
        offset = executable.offset(address)
        path = source / f'MM8{name}.cpp'
        present = offset is not None and offset < len(executable.data)
        if not present or not path.is_file():
            unclassified.append({'catalog': name, 'reason': 'original PE anchor or source reader missing'})
        yield disposition(f'Executable / {name}', f'GOG 1.0 PE anchor {address:#x} file-backed: {present}', meaning,
                          'Runtime reader located, behavior awaits the relevant consumer witness', str(path.relative_to(repo)))


def catalog_dispositions(resources, executable, repo, unclassified):
    rows = list(resources['catalogDispositions'])
    for name, archive in resources['archives'].items():
        rows.append(disposition(name, f"{archive['version']}, {archive['directoryEntrySize']}-byte directory entries",
                                ', '.join(sorted(archive['payloadKinds'])),
                                'Strict runtime archive provider, see archive reference rows', 'MM8ResourceCensus.ArchivesOpenStrictly'))
    for name, table in resources['binaryTables'].items():
        rows.append(disposition(name, f"{table.get('recordSize')}-byte records, {table.get('trailingBytes')} trailing bytes",
                                ', '.join(table.get('fields', ())) or 'Unclassified layout',
                                table.get('runtime', 'Runtime reader located, use varies by record'), table['reader']))
    for name, table in resources['textTables'].items():
        wire = f"{table['dataRows']} rows, {table['minColumns']} to {table['maxColumns']} columns"
        if name in TEXT_MEANING and table['reader']:
            behavior = (table['fieldContract'] or {}).get('runtimeEvidence', 'Runtime reader located, action coverage is separate')
            rows.append(disposition(name, wire, TEXT_MEANING[name], behavior, table['reader']))
        elif name in resource.TEXT_BINARY_SOURCES:
            binary = resource.TEXT_BINARY_SOURCES[name]
            original = 'original literal present' if table['namedByOriginalExecutable'] else 'no original filename literal'
            rows.append(disposition(name, wire, f'Alternate source table for {binary}',
                                    f'Unused by runtime table initialization, which consumes {binary}',
                                    f"{resources['binaryTables'][binary]['reader']}, {original}"))
        else:
            rows.append(disposition(name, wire, 'Column shape observed', 'No established runtime reader'))
    rows.extend(executable_catalogs(executable, repo, unclassified))
    rows.extend([
        disposition('Placed inventory', 'MM8 base and delta pairs', 'Fixed item IDs on actors, in chests and as ground sprites',
                    'Native placement sources related to script reward and prerequisite paths', 'mm8_campaign_map_sources.item_placements'),
        disposition('Travel graph', 'Native routes, event operands and map headers', 'Destination and authored entry edges',
                    'Static reachability from the starting map', 'MM8WorldSweep.EveryMapButTheShoalsIsReachableFromDaggerWoundIsland'),
        disposition('Quest and NPC routes', 'Journal and NPC text rows cross-indexed with EVT instructions',
                    'Structural setters, gates, NPC and item references',
                    'Authored paths and unused journal dispositions, with actual actions covered separately',
                    'MM8CampaignLedger.QuestBitRoutesMatchTheLedger'),
    ])
    return rows


def generate(root, repo):
    resources = resource.build(root, repo)
    text = resource.Lod(world.find_file(root, 'EnglishT.lod'))
    maps = resource.Lod(world.find_file(root, 'games.lod'))
    original = resource.Exe(world.find_file(root, 'MM8-Rel.exe'))
    event_ledger = evt.generate(text, maps, world.Exe(world.find_file(root, 'MM8-Rel.exe')))
    campaign_ledger = campaign.build_ledger(campaign.Lod(text.path), campaign.Lod(maps.path))
    world_ledger = world.build_ledger(root)
    ledgers = {'resource': resources, 'event': event_ledger, 'campaign': campaign_ledger, 'world': world_ledger}
    unresolved = {key: ledger['unclassified'] for key, ledger in ledgers.items()}
    unresolved['catalog'] = []
    rows = catalog_dispositions(resources, original, repo, unresolved['catalog'])
    entry_counts = Counter()
    for archive in resources['entryDispositions'].values():
        entry_counts.update(archive['counts'])
    return {'schema': 'enroth.mm8.private-catalog.v1', 'catalogDispositions': rows, 'archiveEntryCounts': dict(entry_counts),
            'evidence': ledgers, 'unclassified': unresolved}


def markdown(ledger):
    lines = ['# Private MM8 catalog ledger', '', '| Catalog | Source format | Decoded meaning | Runtime | Evidence |',
             '| --- | --- | --- | --- | --- |']
    for row in ledger['catalogDispositions']:
        cells = [row.get(key, '') for key in ('catalog', 'sourceFormat', 'decodedMeaning', 'runtime', 'evidence')]
        lines.append('| ' + ' | '.join(cell.replace('|', r'\|') for cell in cells) + ' |')
    lines += ['', 'Archive entries without an enumerated reference remain unproven as unused.', '',
              'The JSON carries the source-bound archive and reachability rows. Runtime observations require the named controls.', '',
              '## Unclassified findings', '']
    lines.extend(f'- {domain}: {len(rows)}' for domain, rows in ledger['unclassified'].items())
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, default=os.environ.get('OPENENROTH_MM8_PATH'))
    args = parser.parse_args()
    target = os.environ.get('ENROTH_MM8_LEDGER_DIR')
    if not args.data or not target:
        parser.error('Set ENROTH_MM8_LEDGER_DIR and pass --data or set OPENENROTH_MM8_PATH')
    root = args.data.resolve()
    directory = Path(target).resolve()
    if directory.is_relative_to(root):
        parser.error('Use a private directory outside the installation')
    destination = directory / 'mm8-catalog-ledger.json'
    report = directory / 'mm8-catalog-ledger.md'
    for path in (destination, report):
        if path.is_symlink():
            parser.error('Private catalog output must be a regular path')
        resource.refuse_tracked_output(path)
    try:
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        if directory.stat().st_mode & 0o077:
            parser.error('Use an owner-only directory for private catalog output')
        ledger = generate(root, Path(__file__).resolve().parents[1])
        resource.write_private(destination, lambda stream: json.dump(ledger, stream, indent=1))
        resource.write_private(report, lambda stream: stream.write(markdown(ledger)))
    except (OSError, ValueError, KeyError, struct.error, zlib.error) as error:
        parser.exit(1, f'Could not generate the MM8 catalog ledger ({type(error).__name__}).\n')
    count = sum(map(len, ledger['unclassified'].values()))
    print(f'MM8 catalog ledger written with {count} unclassified findings', file=sys.stderr)
    return bool(count)


if __name__ == '__main__':
    sys.exit(main())
