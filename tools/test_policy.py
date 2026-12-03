#!/usr/bin/env python3
"""Validate a regression plan and optionally run its regular Google Test selections."""

import argparse
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

BASELINE = ('Prs.Pr2354', 'Prs.Pr2956', 'Issues.Issue840')
TITLES = {'mm6', 'mm7', 'mm8'}
FULL_FILTERS = {'mm6': 'MM6*.*', 'mm7': '*-MM6*.*:MM8*.*', 'mm8': 'MM8*.*'}


def git(root, *args):
    return subprocess.check_output(['git', '-C', str(root), *args])


def changed_paths(root, base):
    git(root, 'rev-parse', '--verify', base + '^{commit}')
    changed = git(root, 'diff', '--no-ext-diff', '--no-renames', '--name-only', '-z', base, '--')
    untracked = git(root, 'ls-files', '--others', '--exclude-standard', '-z')
    return sorted(set(os.fsdecode(p) for p in (changed + untracked).split(b'\0') if p))


def fingerprint(root, base):
    digest = hashlib.sha256(git(root, 'rev-parse', 'HEAD'))
    digest.update(git(root, 'diff', '--no-ext-diff', '--no-textconv', '--binary', base, '--'))
    for name in git(root, 'ls-files', '--others', '--exclude-standard', '-z').split(b'\0'):
        if name:
            digest.update(name + b'\0')
            path = root / os.fsdecode(name)
            digest.update(path.read_bytes() if not path.is_symlink() else os.fsencode(os.readlink(path)))
    return digest.hexdigest()


def impact(paths):
    owners, shared = set(), []
    for path in paths:
        if not (path.startswith(('src/', 'resources/', 'test/', 'CMakeModules/')) or path == 'CMakeLists.txt'):
            continue
        if path.endswith('.md'):
            continue
        match = re.search(r'(?:^|/)(?:GameTests_)?MM([678])[^/]*(?:/|$)', path)
        if match:
            owners.add('mm' + match[1])
        elif re.fullmatch(r'test/Bin/GameTest/GameTests_[0-9]+\.cpp', path) or path.endswith('.mm7'):
            owners.add('mm7')
        else:
            shared.append(path)
    return owners, shared


def text_field(obj, name):
    return isinstance(obj.get(name), str) and bool(obj[name].strip())


def selected(check, name):
    return check.get('full') is True or any(fnmatch.fnmatchcase(name, p) for p in check['filter'].split(':'))


def validate(plan, paths):
    errors = []
    title, boundary = plan.get('title'), plan.get('boundary')
    if title not in TITLES:
        errors.append('title must be mm6, mm7 or mm8')
    if boundary not in ('batch', 'checkpoint', 'final'):
        errors.append('boundary must be batch, checkpoint or final')
    steps = plan.get('steps', [])
    if not isinstance(steps, list) or not all(isinstance(s, str) and s.strip() for s in steps):
        errors.append('steps must be a list of completed implementation steps')
    elif boundary == 'batch' and not 3 <= len(steps) <= 4 and not text_field(plan, 'early_reason'):
        errors.append('routine batches need 3–4 steps. Explain a short task, failure or ABI/save check in early_reason')
    if boundary in ('checkpoint', 'final') and not text_field(plan, 'reason'):
        errors.append('checkpoint/final runs need a concrete integration, transaction, failure or candidate reason')
    owners, shared = impact(paths)
    if text_field(plan, 'shared_reason') and not shared:
        shared = ['explicit shared-runtime impact: ' + plan['shared_reason']]
    affected = owners | ({title} if title in TITLES and (owners or shared) else set())
    if shared:
        affected |= TITLES
        for sibling in TITLES - {'mm7', title}:
            if text_field(plan, sibling + '_unaffected') and sibling not in owners:
                affected.discard(sibling)
    checks = plan.get('checks', [])
    if not isinstance(checks, list):
        return ['checks must be a list'], affected, shared
    if checks and not (owners or shared):
        errors.append('documentation/tooling-only changes do not justify C++ regression suites. Use relevant tool checks')
    valid = []
    for i, check in enumerate(checks):
        label = f'check {i + 1}'
        if not isinstance(check, dict) or check.get('kind') not in ('unit', 'game'):
            errors.append(f'{label}: expected an object with kind unit or game')
            continue
        if not text_field(check, 'reason'):
            errors.append(f'{label}: explain which changed behavior this selection covers')
        game = check['kind'] == 'game'
        if game and check.get('title') not in TITLES:
            errors.append(f'{label}: game checks need an explicit title')
            continue
        if check.get('full') is True:
            if check.get('filter'):
                errors.append(f'{label}: full and filter are mutually exclusive')
            if boundary == 'batch':
                errors.append(f'{label}: full suites are forbidden at routine batch boundaries')
        else:
            filters = check.get('filter', '')
            if not isinstance(filters, str) or not filters or '-' in filters:
                errors.append(f'{label}: focused checks need a positive, nonempty Google Test filter')
                continue
            parts = filters.split(':')
            if any(not re.fullmatch(r'[A-Za-z_][A-Za-z_0-9]*\.[A-Za-z_0-9*?]+', p) for p in parts):
                errors.append(f'{label}: name exact suites. Whole-title and wildcard-suite selections require full=true')
                continue
            if game:
                for part in parts:
                    if (check['title'] in ('mm6', 'mm8') and not part.startswith(check['title'].upper())) or (check['title'] == 'mm7' and part.startswith(('MM6', 'MM8'))):
                        errors.append(f'{label}: filter does not belong to its selected title')
        if game and check['title'] not in affected:
            errors.append(f'{label}: unrelated sibling-title rerun. No changed runtime path justifies it')
        valid.append(check)
    if (owners or shared) and not checks:
        errors.append('runtime/test changes need focused checks')
    games = {t: [c for c in valid if c['kind'] == 'game' and c['title'] == t] for t in TITLES}
    if shared:
        if not all(any(selected(c, name) for c in games['mm7']) for name in BASELINE):
            errors.append('shared changes require all three MM7 baseline controls')
        for t in affected:
            if not games[t]:
                errors.append(f'shared changes require targeted {t} coverage or an eligible explicit unaffected-title review')
    for t in owners:
        if not games[t] and not any(c['kind'] == 'unit' for c in valid):
            errors.append(f'{t} changes need focused game or unit coverage')
    if boundary in ('checkpoint', 'final') and affected:
        if not any(c['kind'] == 'unit' and c.get('full') is True for c in valid):
            errors.append('checkpoint/final runtime acceptance requires the full unit suite')
        for t in affected:
            if not any(c.get('full') is True for c in games[t]):
                errors.append(f'checkpoint/final runtime acceptance requires the full {t} regular suite')
    return errors, affected, shared


def xml_result(path):
    root = ET.parse(path).getroot()
    counts = {k: sum(int(s.get(k, '0')) for s in root.iter('testsuite')) for k in ('failures', 'errors', 'skipped')}
    counts['executed'] = [s.get('name') + '.' + c.get('name') for s in root.iter('testsuite')
                          for c in s.findall('testcase') if c.get('status') == 'run']
    counts['tests'] = len(counts['executed'])
    for count, tag in [('skipped', 'skipped'), ('failures', 'failure'), ('errors', 'error')]:
        counts[count] = max(counts[count], len(list(root.iter(tag))))
    if counts['tests'] == 0 or any(counts[k] for k in ('failures', 'errors', 'skipped')):
        raise ValueError(f'unacceptable Google Test result: {counts}')
    return counts


def file_hash(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def command_for(root, check, binary, data, xml):
    filters = FULL_FILTERS[check['title']] if check['kind'] == 'game' else '*'
    command = [str(binary), '--gtest_output=xml:' + str(xml), '--gtest_repeat=1',
               '--gtest_also_run_disabled_tests=0', '--gtest_filter=' + (filters if check.get('full') is True else check['filter'])]
    if check['kind'] == 'game':
        if not data or not Path(data).is_dir():
            raise ValueError(f'provide --{check["title"]}-data or the title data environment variable')
        command += ['--game', check['title'], '--headless', '--data-path', str(Path(data).resolve()), '--test-path', str(root / 'test/Data')]
    return command


def run_checks(root, plan, args, before):
    root = root.resolve()
    receipt = args.receipt.resolve()
    try:
        inside = receipt.relative_to(root)
    except ValueError:
        inside = None
    if inside is not None and subprocess.run(['git', '-C', str(root), 'check-ignore', '-q', str(inside)]).returncode:
        raise ValueError('receipts must be outside the repository or in an ignored private directory')
    if receipt.exists():
        raise ValueError('choose a new receipt path instead of overwriting previous evidence')
    receipt.parent.mkdir(parents=True, exist_ok=True)
    report = {'source_head': git(root, 'rev-parse', 'HEAD').decode().strip(), 'source_fingerprint': before,
              'plan': plan, 'checks': [], 'passed': False}
    try:
        binaries = {(args.game_binary if c['kind'] == 'game' else args.unit_binary).resolve() for c in plan['checks']}
        hashes = {binary: file_hash(binary) for binary in binaries}
        for i, check in enumerate(plan['checks']):
            binary = (args.game_binary if check['kind'] == 'game' else args.unit_binary).resolve()
            digest = hashes[binary]
            xml = receipt.parent / f'{receipt.stem}-{i + 1}.xml'
            log = receipt.parent / f'{receipt.stem}-{i + 1}.log'
            if xml.exists() or log.exists():
                raise ValueError('choose unused XML/log paths for this receipt')
            data = getattr(args, check['title'] + '_data') if check['kind'] == 'game' else None
            command = command_for(root, check, binary, data, xml)
            entry = {'selection': check, 'binary_sha256': digest, 'log': str(log), 'xml': str(xml)}
            report['checks'].append(entry)
            env = {k: v for k, v in os.environ.items() if not k.startswith('GTEST_')}
            for title in TITLES:
                data_path = getattr(args, title + '_data', None)
                if data_path:
                    env['OPENENROTH_' + title.upper() + '_PATH'] = str(Path(data_path).resolve())
                    if title == 'mm7':
                        env['ENROTH_CONTINUUM_MM7_PATH'] = env['OPENENROTH_MM7_PATH']
            with log.open('x') as output:
                result = subprocess.run(command, cwd=root, env=env, stdout=output, stderr=subprocess.STDOUT)
            entry['returncode'] = result.returncode
            if result.returncode:
                raise ValueError(f'check {i + 1} failed. See {log}')
            entry['counts'] = xml_result(xml)
            names = entry['counts']['executed']
            patterns = [] if check.get('full') is True else check['filter'].split(':')
            if check['kind'] == 'game' and check['title'] == 'mm7':
                patterns += [name for name in BASELINE if selected(check, name)]
            if any(not any(fnmatch.fnmatchcase(name, pattern) for name in names) for pattern in patterns):
                raise ValueError('a requested test filter or MM7 baseline matched no executed tests')
            if any(file_hash(path) != digest for path, digest in hashes.items()) or fingerprint(root, plan['base']) != before:
                raise ValueError('source or test binary changed during the run. Evidence is not accepted')
            print(f'check {i + 1}: {entry["counts"]["tests"]} passed')
        report['passed'] = True
    except (ValueError, OSError, ET.ParseError) as error:
        report['error'] = str(error)
        raise
    finally:
        receipt.write_text(json.dumps(report, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plan', type=Path, required=True)
    parser.add_argument('--run', action='store_true', help='Execute validated regular unit/game selections serially')
    parser.add_argument('--receipt', type=Path)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument('--game-binary', type=Path, default=root / 'build/test/Bin/GameTest/OpenEnroth_GameTest')
    parser.add_argument('--unit-binary', type=Path, default=root / 'build/test/Bin/UnitTest/OpenEnroth_UnitTest')
    for title in sorted(TITLES):
        default = os.getenv('ENROTH_CONTINUUM_MM7_PATH') if title == 'mm7' else None
        parser.add_argument('--' + title + '-data', default=default or os.getenv('OPENENROTH_' + title.upper() + '_PATH'))
    args = parser.parse_args()
    try:
        plan = json.loads(args.plan.read_text())
        if not isinstance(plan, dict) or not text_field(plan, 'base'):
            raise ValueError('plan needs a Git base revision for the entire unaccepted batch')
        paths = changed_paths(root, plan['base'])
        errors, affected, shared = validate(plan, paths)
        if errors:
            raise ValueError('\n'.join(errors))
        print(json.dumps({'accepted': True, 'affected_titles': sorted(affected), 'shared_paths': shared}, indent=2))
        if args.run:
            if not args.receipt or not plan['checks']:
                raise ValueError('--run requires --receipt and a nonempty selection')
            run_checks(root, plan, args, fingerprint(root, plan['base']))
    except (ValueError, OSError, subprocess.CalledProcessError, ET.ParseError) as error:
        print(f'Test policy refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
