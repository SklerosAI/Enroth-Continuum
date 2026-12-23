#!/usr/bin/env python3
"""Validate a regression plan and optionally run, or reuse, its regular Google Test selections."""

import argparse
from contextlib import contextmanager
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

BASELINE = ('Prs.Pr2354', 'Prs.Pr2956', 'Issues.Issue840')
TITLES = {'mm6', 'mm7', 'mm8'}
FULL_FILTERS = {'mm6': 'MM6*.*', 'mm7': '*-MM6*.*:MM8*.*', 'mm8': 'MM8*.*'}
RECEIPT_FORMAT = 2
SETTING = re.compile(r'(?:ENROTH_(?:MM[678]|MINOTAUR|CONTROLS)|ARCOMAGE|MM[678]|EC_MM[678])_[A-Z0-9_]+')  # Variables the engine and tests read.
DATA_VARIABLE = re.compile(r'OPENENROTH_MM[678]_PATH|ENROTH_CONTINUUM_MM7_PATH')
EXACT_TEST = re.compile(r'[A-Za-z_][A-Za-z_0-9/]*\.[A-Za-z_0-9/]+')
IDENTITY_EXCLUDED = ('docs/', 'tools/test_policy.py', 'tools/tests/test_test_policy.py')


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


def runtime_identity(root):
    """
    Digest the working tree as Git would commit it, tracked and untracked, without the paths tests never read.

    @param root                         Repository root.
    @return                             Hex digest that survives commits of the same content and documentation edits.
    """
    with tempfile.TemporaryDirectory() as temp:
        index = Path(temp) / 'index'
        current = root / os.fsdecode(git(root, 'rev-parse', '--git-path', 'index').strip())
        if current.exists():
            shutil.copyfile(current, index)  # A copy keeps the stat cache, so only changed files are hashed.
        env = dict(os.environ, GIT_INDEX_FILE=str(index))
        subprocess.run(['git', '-C', str(root), 'add', '-A', '--', '.'], env=env, check=True, capture_output=True)
        listing = subprocess.check_output(['git', '-C', str(root), 'ls-files', '-s', '-z'], env=env)
    entries = [e for e in listing.split(b'\0') if e and not runtime_excluded(os.fsdecode(e.split(b'\t', 1)[1]))]
    return hashlib.sha256(b'\0'.join(entries)).hexdigest()


def runtime_excluded(path):
    return path.startswith(IDENTITY_EXCLUDED) or path.endswith('.md')


def build_tree(binary):
    """
    Find the CMake build tree a test binary lives in.

    @param binary                       Resolved test binary.
    @return                             Build directory and the entries of its CMakeCache.txt.
    """
    for directory in binary.parents:
        cache = directory / 'CMakeCache.txt'
        if cache.is_file():
            entries = dict(re.findall(r'^([A-Za-z_0-9]+):[A-Z]+=(.*)$', cache.read_text(errors='replace'), re.MULTILINE))
            return directory, entries
    raise ValueError(f'{binary} is not inside a CMake build tree, so nothing tells which source it was built from')


def ninja_tool(ninja, build, *args):
    result = subprocess.run([ninja, '-C', str(build), *args], capture_output=True)
    if result.returncode:
        raise ValueError(f'ninja {" ".join(args)} failed in {build}: {result.stderr.decode(errors="replace").strip()}')
    return result.stdout


def build_path(build, name):
    return Path(os.path.normpath(build / name))  # Relative entries are relative to the build directory.


def check_build_graph(ninja, build, binary):
    """
    Refuse a build tree that CMake would regenerate, or in which Ninja would still rebuild the binary. Directories
    that CMake globs are not rescanned.

    @param ninja                        Ninja executable of the build tree.
    @param build                        Build directory.
    @param binary                       Resolved test binary inside `build`.
    """
    manifest = build / 'build.ninja'
    if not manifest.is_file():
        raise ValueError(f'{build} has no build.ninja')
    generated = manifest.stat().st_mtime_ns
    inputs, reading = [], False
    for line in ninja_tool(ninja, build, '-t', 'query', 'build.ninja').decode(errors='surrogateescape').splitlines():
        if line.startswith('  ') and not line.startswith('    '):
            reading = line.strip().startswith('input:')
        elif reading and line.strip():
            inputs.append(build_path(build, line.strip().lstrip('|').strip()))
    configured = [path for path in inputs if not path.resolve().is_relative_to(build)]  # CMake's stamps in the build tree change on every build.
    missing = sorted(path for path in configured if not path.exists())
    if missing:
        raise ValueError(f'{build} was configured from {len(missing)} files that no longer exist, {missing[0]} among them. '
                         'Rerun CMake and build first')
    newer = sorted(path for path in configured if path.stat().st_mtime_ns > generated)
    if newer:
        raise ValueError(f'{build} is older than {len(newer)} of the files CMake generates it from, {newer[0]} among them. '
                         'Rerun CMake and build first')
    # An absolute manifest path is a different node from the build.ninja its regeneration edge writes, so the dry run
    # skips the regeneration that CMake's glob check schedules on every run.
    plan = ninja_tool(ninja, build, '-f', str(manifest), '-n', binary.relative_to(build).as_posix())
    steps = [line for line in plan.decode(errors='replace').splitlines() if line.strip() and not line.startswith('ninja: Entering directory')]
    if steps != ['ninja: no work to do.']:
        raise ValueError(f'ninja would still rebuild {binary}, starting with {steps[0] if steps else "an unnamed step"}. Build it first')


def ninja_sources(ninja, build, binary, source):
    """
    List the source files a Ninja build links into a binary, headers included.

    @param ninja                        Ninja executable of the build tree.
    @param build                        Build directory.
    @param binary                       Resolved test binary inside `build`.
    @param source                       Resolved source directory the build was configured from.
    @return                             Files under `source` that the binary is built from.
    """
    inputs = {build_path(build, os.fsdecode(name))
              for name in ninja_tool(ninja, build, '-t', 'inputs', '-0', '-E', binary.relative_to(build).as_posix()).split(b'\0') if name}
    wanted, headers = False, set()
    for line in ninja_tool(ninja, build, '-t', 'deps').decode(errors='surrogateescape').splitlines():
        if line.startswith(' '):
            if wanted:
                headers.add(line.strip())
        elif match := re.match(r'(.*): #deps [0-9]+', line):
            wanted = build_path(build, match[1]) in inputs
    files = {path.resolve() for path in inputs | {build_path(build, name) for name in headers}}
    files = {path for path in files if path.is_relative_to(source) and not path.is_relative_to(build)}
    missing = sorted(path for path in files if not path.is_file())
    if missing:
        raise ValueError(f'{binary} was built from {len(missing)} files that no longer exist, {missing[0]} among them. Build it first')
    return files


def check_binary_source(root, binary, identity):
    """
    Refuse a test binary that was not built from the source under test, that is older than a file it is built from,
    or whose build tree has build or regeneration work pending.

    @param root                         Repository root.
    @param binary                       Resolved test binary.
    @param identity                     Runtime identity of the source under test.
    """
    build, cache = build_tree(binary)
    build = build.resolve()
    source = Path(cache.get('CMAKE_HOME_DIRECTORY', ''))
    if not cache.get('CMAKE_HOME_DIRECTORY') or not source.is_dir():
        raise ValueError(f'the build tree of {binary} names no existing source directory')
    source = source.resolve()
    if source != root.resolve():
        try:
            other = runtime_identity(source)
        except (OSError, subprocess.CalledProcessError) as error:
            raise ValueError(f'{binary} was configured from {source}, whose source cannot be compared: {error}') from error
        if other != identity:
            raise ValueError(f'{binary} was configured from {source}, which holds different source than {root}')
    if cache.get('CMAKE_GENERATOR') != 'Ninja' or not cache.get('CMAKE_MAKE_PROGRAM'):
        raise ValueError(f'{binary} comes from a {cache.get("CMAKE_GENERATOR", "unknown")} build tree. Only a Ninja build '
                         'records the inputs that prove a binary is current')
    check_build_graph(cache['CMAKE_MAKE_PROGRAM'], build, binary)
    built = binary.stat().st_mtime_ns
    newer = sorted(path for path in ninja_sources(cache['CMAKE_MAKE_PROGRAM'], build, binary, source) if path.stat().st_mtime_ns > built)
    if newer:
        raise ValueError(f'{binary} is older than {len(newer)} of its source files, {newer[0]} among them. Build it first')


def manifest(value):
    """
    Digest the names, sizes and modification times under a data or setting path. Contents are not read, so a
    rewrite that keeps size and modification time goes unnoticed.

    @param value                        File or directory path.
    @return                             Hex digest of the tree's metadata.
    """
    root = Path(value).resolve()
    if not root.exists():
        raise ValueError(f'data or setting path does not exist: {value}')
    paths = [root] if not root.is_dir() else [Path(top) / name for top, dirs, names in os.walk(root, followlinks=True) for name in dirs + names]
    digest = hashlib.sha256()
    for path in sorted(paths):
        name = '.' if path == root else path.relative_to(root).as_posix()
        link = os.readlink(path) if path.is_symlink() else ''
        stat = path.stat() if path.exists() else None  # Follows links, so a replaced target changes the digest.
        detail = 'dangling' if stat is None else '' if path.is_dir() else f'{stat.st_size}:{stat.st_mtime_ns}'
        digest.update(f'{name}\0{link}\0{detail}\0'.encode())
    return digest.hexdigest()


def impact(paths):
    owners, shared = set(), []
    for path in paths:
        if not (path.startswith(('src/', 'resources/', 'test/', 'CMakeModules/', 'thirdparty/')) or Path(path).name == 'CMakeLists.txt'):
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


def settings_errors(check, label):
    errors = []
    env = check.get('env', {})
    if not isinstance(env, dict) or any(not isinstance(k, str) or not SETTING.fullmatch(k) or not isinstance(v, str) for k, v in env.items()):
        errors.append(f'{label}: env may only set string test settings named ENROTH_MM6_*, ENROTH_MM7_*, ENROTH_MM8_*, '
                      'ENROTH_MINOTAUR_*, ENROTH_CONTROLS_*, ARCOMAGE_*, MM6_*, MM7_*, MM8_* or EC_MM*_*. Data paths use --mm*-data')
    elif any(not os.path.isabs(v) and (v.startswith(('.', '~')) or '/' in v) for v in env.values()):
        errors.append(f'{label}: path-valued settings must be absolute, so their contents can be tracked')
    skips = check.get('expected_skips', [])
    if not isinstance(skips, list) or not all(isinstance(s, dict) and isinstance(s.get('test'), str) and EXACT_TEST.fullmatch(s['test'])
                                               and text_field(s, 'reason') and text_field(s, 'trigger') for s in skips):
        errors.append(f'{label}: expected_skips lists exact Suite.Case names, each with a reason and the trigger that enables it')
    elif len({s['test'] for s in skips}) != len(skips):
        errors.append(f'{label}: expected_skips names a case twice')
    elif skips and check.get('full') is not True:
        errors.append(f'{label}: focused selections cannot skip. Enable the setting with env or name only the cases that run')
    return errors


def skip_names(check):
    return {s['test'] for s in check.get('expected_skips', [])}


def selection_key(check):
    """Identity of what a selection executes. Reasons and triggers are descriptive and stay out of it."""
    value = {'kind': check['kind'], 'title': check.get('title'), 'full': check.get('full') is True,
             'filter': check.get('filter'), 'env': check.get('env', {}), 'skips': sorted(skip_names(check))}
    if 'shards' in check:
        value['shards'] = shard_count(check)
    return json.dumps(value, sort_keys=True)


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
        for sibling in TITLES - {'mm7', title} if boundary == 'batch' else ():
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
        if 'shards' in check:
            try:
                shard_count(check)
            except ValueError as error:
                errors.append(f'{label}: {error}')
            if boundary not in ('checkpoint', 'final'):
                errors.append(f'{label}: shards are allowed only at checkpoint/final boundaries')
        if problems := settings_errors(check, label):
            errors += problems
            continue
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


def repo_path(root, raw, known):
    """
    Map a source path recorded by a binary, possibly built in another checkout, to a repository path.

    @param root                         Repository root.
    @param raw                          Path as the binary recorded it, absolute or relative.
    @param known                        Tracked and changed repository paths.
    @return                             The longest suffix of `raw` that is a known repository path, or None.
    """
    try:
        return Path(raw).relative_to(root).as_posix()
    except ValueError:
        parts = Path(raw).as_posix().split('/')
        return next((c for c in ('/'.join(parts[k:]) for k in range(len(parts))) if c in known), None)


def xml_result(path, expected=(), root=Path('/'), known=frozenset(), *, allow_no_pass=False):
    """
    Judge a Google Test XML report.

    @param path                         XML report.
    @param expected                     Exact names of the cases the selection declares as conditional skips.
    @param root                         Repository root, for the repository paths of skipped cases.
    @param known                        Tracked and changed repository paths.
    @return                             Passed and skipped case names, and the source files behind each skip.
    """
    report = ET.parse(path).getroot()
    suites = list(report.iter('testsuite'))
    passed, skipped, locations = [], [], {}
    for suite in suites:
        for case in suite.findall('testcase'):
            if case.get('status') != 'run':
                continue
            name = suite.get('name') + '.' + case.get('name')
            skip = case.find('skipped')
            if skip is None and case.get('result') != 'skipped':
                passed.append(name)
                continue
            skipped.append(name)
            message = (skip.get('message') or skip.text or '') if skip is not None else ''
            raw = [case.get('file') or '', re.sub(r':[0-9]+$', '', message.split('\n', 1)[0])]
            locations[name] = sorted({p for p in (repo_path(root, r, known) for r in raw if r) if p})
            if not locations[name]:
                raise ValueError(f'{name} skipped in a source file this repository does not have')
    counts = {k: sum(int(s.get(k, '0')) for s in suites) for k in ('failures', 'errors', 'skipped')}
    for count, tag in [('failures', 'failure'), ('errors', 'error')]:
        counts[count] = max(counts[count], len(list(report.iter(tag))))
    unexpected, stale = sorted(set(skipped) - set(expected)), sorted(set(expected) - set(skipped))
    problems = {'failures': counts['failures'], 'errors': counts['errors']} if counts['failures'] or counts['errors'] else {}
    if not passed and not allow_no_pass:
        problems['passed'] = 0
    if max(counts['skipped'], len(list(report.iter('skipped')))) != len(skipped):
        problems['inconsistent skip count'] = counts['skipped']
    if unexpected:
        problems['undeclared skips'] = unexpected
    if stale:
        problems['declared skips that did not skip'] = stale
    if problems:
        raise ValueError(f'unacceptable Google Test result: {problems}')
    return {'tests': len(passed), 'executed': passed, 'skipped': sorted(skipped), 'skip_locations': locations}


def shard_count(check):
    count = check.get('shards', 1)
    if 'shards' in check and (type(count) is not int or not 2 <= count <= 64 or
                              check.get('kind') != 'game' or check.get('full') is not True or check.get('title') not in TITLES):
        raise ValueError('shards requires a full game selection and an integer from 2 to 64')
    return count


def disabled_case(name):
    return any(fnmatch.fnmatchcase(part, pattern) for part in name.split('.', 1)
               for pattern in ('DISABLED_*', '*/DISABLED_*'))


def case_names(path, listing=False):
    names = []
    for suite in ET.parse(path).getroot().iter('testsuite'):
        for case in suite.findall('testcase'):
            name = suite.get('name', '') + '.' + case.get('name', '')
            if not EXACT_TEST.fullmatch(name):
                raise ValueError('invalid case in shard evidence: ' + name)
            if not listing:
                if disabled_case(name) and case.get('status') == 'notrun' and case.get('result') in (None, 'suppressed'):
                    continue  # Real GTest XML can retain disabled, nonexecuted cases in an owning shard.
                if disabled_case(name) or case.get('status') != 'run':
                    raise ValueError('unexpected disabled or nonexecuted regular case in shard evidence: ' + name)
            names.append(name)
    if len(names) != len(set(names)):
        raise ValueError('duplicate case in shard evidence')
    return names


def discovery_names(path, check):
    names = []
    positive, _, negative = effective_filter(check).partition('-')
    for name in case_names(path, listing=True):
        if not any(fnmatch.fnmatchcase(name, p) for p in positive.split(':')) or any(
                fnmatch.fnmatchcase(name, p) for p in negative.split(':') if p):
            raise ValueError('discovery returned a case outside the full title filter: ' + name)
        if not disabled_case(name):
            names.append(name)
    if len(names) < shard_count(check) or not skip_names(check).issubset(names):
        raise ValueError('discovery has too few regular cases or omits declared skips')
    return names


def shard_counts(path, check, expected, root, known):
    names = case_names(path)
    if names != expected:
        raise ValueError('shard coverage is incomplete, foreign or assigned to the wrong index')
    return xml_result(path, skip_names(check).intersection(expected), root, known, allow_no_pass=True)


def shard_log(discovery, phases):
    result = [b'### full game discovery\n', Path(discovery['log']).read_bytes()]
    for i, phase in enumerate(phases, 1):
        result += [f'\n### serial shard {i}/{len(phases)}\n'.encode(), Path(phase['log']).read_bytes()]
    return b''.join(result)


def validate_sharded(entry, check, identity, root, known):
    evidence = entry['sharding']
    count = shard_count(check)
    if type(evidence['version']) is not int or evidence['version'] != 1 or evidence['count'] != count or evidence['runtime_identity'] != identity:
        raise ValueError('incompatible full-game shard evidence')

    def phase(descriptor, kind, index):
        path = Path(descriptor['receipt'])
        if file_hash(path) != descriptor['receipt_sha256']:
            raise ValueError('immutable shard receipt changed')
        value = json.loads(path.read_text())
        expected = {'phase_receipt_format': 1, 'kind': kind, 'passed': True, 'returncode': 0,
                    'shard_index': index, 'shard_count': count, 'runtime_identity': identity,
                    'source_fingerprint': evidence['source_fingerprint'], 'binary_sha256': entry['binary_sha256'],
                    'data_metadata': entry['data_metadata'], 'gtest_filter': effective_filter(check)}
        if type(value.get('phase_receipt_format')) is not int or any(value.get(k) != v for k, v in expected.items()) or selection_key(value['selection']) != selection_key(check):
            raise ValueError('shard receipt provenance does not match its complete selection')
        if any(file_hash(Path(value[k])) != value[k + '_sha256'] for k in ('xml', 'log')):
            raise ValueError('shard XML or log changed')
        return value

    discovery = phase(evidence['discovery'], 'full-game-discovery', None)
    names = discovery_names(Path(discovery['xml']), check)
    if names != evidence['tests'] or names != discovery['tests'] or len(evidence['phases']) != count:
        raise ValueError('shard discovery or phase count changed')
    phases, passed, skipped, locations = [], set(), set(), {}
    for i, descriptor in enumerate(evidence['phases']):
        value = phase(descriptor, 'full-game-shard', i)
        expected = names[i::count]
        counts = shard_counts(Path(value['xml']), check, expected, root, known)
        if value['expected_tests'] != expected or value['counts'] != counts:
            raise ValueError('shard case assignment or result changed')
        phases.append(value)
        passed.update(counts['executed'])
        skipped.update(counts['skipped'])
        locations.update(counts['skip_locations'])
    if case_names(Path(entry['xml'])) != names or Path(entry['log']).read_bytes() != shard_log(discovery, phases):
        raise ValueError('aggregate shard XML/log does not match complete discovery and phases')
    counts = xml_result(Path(entry['xml']), skip_names(check), root, known)
    expected = {'tests': len(passed), 'executed': [n for n in names if n in passed],
                'skipped': sorted(skipped), 'skip_locations': locations}
    if counts != expected:
        raise ValueError('aggregate shard results do not match phase results')
    return counts


def run_sharded(root, check, args, entry, identity, before, xml, log, fence, known):
    count = shard_count(check)
    evidence = {'version': 1, 'count': count, 'runtime_identity': identity, 'source_fingerprint': before, 'phases': []}
    entry['sharding'] = evidence

    def run_phase(label, kind, index, inspect):
        phase_xml = xml.with_name(xml.stem + '-' + label + '.xml')
        phase_log = log.with_name(log.stem + '-' + label + '.log')
        receipt = xml.with_name(xml.stem + '-' + label + '.json')
        if any(p.exists() for p in (phase_xml, phase_log, receipt)):
            raise ValueError('choose unused shard evidence paths')
        descriptor = {'receipt': str(receipt)}
        if index is None:
            evidence['discovery'] = descriptor
        else:
            evidence['phases'].append(descriptor)
        command = command_for(root, check, args.game_binary.resolve(), getattr(args, check['title'] + '_data'), phase_xml)
        env = child_env(args, check)  # Scrubs all inherited GTEST_* before discovery and every child.
        if index is None:
            command.append('--gtest_list_tests')
        else:
            env.update(GTEST_TOTAL_SHARDS=str(count), GTEST_SHARD_INDEX=str(index))
        value = {'phase_receipt_format': 1, 'kind': kind, 'selection': check, 'passed': False,
                 'shard_count': count, 'shard_index': index, 'runtime_identity': identity, 'source_fingerprint': before,
                 'binary_sha256': entry['binary_sha256'], 'data_metadata': entry['data_metadata'],
                 'gtest_filter': effective_filter(check), 'command': command, 'xml': str(phase_xml), 'log': str(phase_log)}
        try:
            fence()
            with phase_log.open('x') as output:
                result = subprocess.run(command, cwd=root, env=env, stdout=output, stderr=subprocess.STDOUT)
            value['returncode'] = result.returncode
            if result.returncode:
                entry['returncode'] = result.returncode
            fence()
            if result.returncode:
                raise ValueError(f'{label} failed. See {phase_log}')
            value.update(inspect(phase_xml))
            value['passed'] = True
        except (ValueError, OSError, ET.ParseError) as error:
            value['error'] = str(error)
            raise
        finally:
            for key, path in (('xml', phase_xml), ('log', phase_log)):
                if path.is_file():
                    value[key + '_sha256'] = file_hash(path)
            with receipt.open('x') as output:
                output.write(json.dumps(value, indent=2) + '\n')
            descriptor['receipt_sha256'] = file_hash(receipt)
        return value

    discovery = run_phase('discovery', 'full-game-discovery', None,
                          lambda path: {'tests': discovery_names(path, check)})
    names = evidence['tests'] = discovery['tests']
    phases = []
    for i in range(count):
        expected = names[i::count]
        phases.append(run_phase(f'shard-{i + 1}', 'full-game-shard', i,
                                lambda path, expected=expected: {'expected_tests': expected,
                                    'counts': shard_counts(path, check, expected, root, known)}))
    # Reconstruct the complete regular-case XML in the original registration order, preserving each actual testcase.
    cases = {}
    for phase in phases:
        for suite in ET.parse(phase['xml']).getroot().iter('testsuite'):
            for case in suite.findall('testcase'):
                name = suite.get('name') + '.' + case.get('name')
                if name in names:
                    cases[name] = case
    aggregate, suites = ET.Element('testsuites', tests=str(len(names)), failures='0', errors='0',
                                        skipped=str(len(skip_names(check))), disabled='0'), {}
    for name in names:
        suite_name = name.split('.', 1)[0]
        if suite_name not in suites:
            suites[suite_name] = ET.SubElement(aggregate, 'testsuite', name=suite_name)
        suites[suite_name].append(cases[name])
    for suite in aggregate:
        suite.set('tests', str(len(suite)))
        suite.set('failures', '0')
        suite.set('errors', '0')
        suite.set('skipped', str(sum(c.find('skipped') is not None or c.get('result') == 'skipped' for c in suite)))
    with xml.open('xb') as output:
        ET.ElementTree(aggregate).write(output, encoding='utf-8', xml_declaration=True)
    with log.open('xb') as output:
        output.write(shard_log(discovery, phases))
    fence()
    entry['returncode'] = 0
    return validate_sharded(entry, check, identity, root, known)


def file_hash(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def effective_filter(check):
    if check.get('full') is not True:
        return check['filter']
    return FULL_FILTERS[check['title']] if check['kind'] == 'game' else '*'


def command_for(root, check, binary, data, xml):
    command = [str(binary), '--gtest_output=xml:' + str(xml), '--gtest_repeat=1',
               '--gtest_also_run_disabled_tests=0', '--gtest_filter=' + effective_filter(check)]
    if check['kind'] == 'game':
        if not data or not Path(data).is_dir():
            raise ValueError(f'provide --{check["title"]}-data or the title data environment variable')
        command += ['--game', check['title'], '--headless', '--data-path', str(Path(data).resolve()), '--test-path', str(root / 'test/Data')]
    return command


def require_unit_data(plan, args):
    """
    Refuse a full unit selection that would run without a title's data, because the unit tests that read MM6, MM7 or
    MM8 data skip when OPENENROTH_MM*_PATH is unset.

    @param plan                         Validated plan.
    @param args                         Runner arguments with the --mm*-data paths.
    """
    if any(c['kind'] == 'unit' and c.get('full') is True for c in plan['checks']):
        missing = [t for t in sorted(TITLES) if not getattr(args, t + '_data', None) or not Path(getattr(args, t + '_data')).is_dir()]
        if missing:
            raise ValueError('the full unit suite reads every title\'s data. Provide ' + ', '.join(f'--{t}-data' for t in missing))


def data_paths(args):
    return {t: str(Path(getattr(args, t + '_data')).resolve()) for t in sorted(TITLES) if getattr(args, t + '_data', None)}


def data_metadata(check, args):
    """Digest every data folder the child sees and every path-valued setting it is given."""
    values = {t + '_data': p for t, p in data_paths(args).items()}
    values.update({k: v for k, v in check.get('env', {}).items() if os.path.isabs(v)})
    return {k: manifest(v) for k, v in sorted(values.items())}


def child_env(args, check):
    env = {k: v for k, v in os.environ.items() if not (k.startswith('GTEST_') or SETTING.fullmatch(k) or DATA_VARIABLE.fullmatch(k))}
    for title, path in data_paths(args).items():
        env['OPENENROTH_' + title.upper() + '_PATH'] = path
        if title == 'mm7':
            env['ENROTH_CONTINUUM_MM7_PATH'] = path
    env.update(check.get('env', {}))
    return env


def require_named(check, names):
    patterns = [] if check.get('full') is True else check['filter'].split(':')
    if check['kind'] == 'game' and check['title'] == 'mm7':
        patterns += [name for name in BASELINE if selected(check, name)]
    if any(not any(fnmatch.fnmatchcase(name, pattern) for name in names) for pattern in patterns):
        raise ValueError('a requested test filter or MM7 baseline matched no passed tests')


def load_donors(paths):
    donors = []
    for path in paths:
        data = path.read_bytes()
        receipt = json.loads(data)
        if not isinstance(receipt, dict) or receipt.get('receipt_format') != RECEIPT_FORMAT or not isinstance(receipt.get('checks'), list):
            raise ValueError(f'{path.name} is a legacy or unknown receipt. Its checks cannot be reused')
        if receipt.get('status') == 'running':
            raise ValueError(f'{path.name} is still running; use only a terminal donor receipt')
        donors.append((path.resolve(), hashlib.sha256(data).hexdigest(), receipt))
    return donors


def reuse(donors, check, binary_digest, identity, data, root, known=frozenset()):
    """
    Find earlier evidence for a selection that still applies and still passes under the current rules.

    @param donors                       Loaded earlier receipts.
    @param check                        Current selection.
    @param binary_digest                Current hash of the binary the selection runs.
    @param identity                     Current runtime identity of the source tree.
    @param data                         Current data metadata digests of the selection.
    @param root                         Repository root.
    @param known                        Tracked and changed repository paths.
    @return                             Entry fields to reuse or None, and why each candidate was refused.
    """
    refusals = []
    for source, digest, receipt in donors:
        for j, old in enumerate(receipt['checks']):
            if not isinstance(old, dict) or not isinstance(old.get('selection'), dict):
                continue
            label = f'{source.name} check {j + 1}'
            try:
                if selection_key(old['selection']) != selection_key(check):
                    continue
            except (KeyError, TypeError, AttributeError, ValueError):
                refusals.append(f'{label} has a malformed selection')
                continue
            if old.get('passed') is not True:
                refusals.append(f'{label} did not pass')
            elif receipt.get('runtime_identity') != identity:
                refusals.append(f'{label} tested different source')
            elif old.get('binary_sha256') != binary_digest:
                refusals.append(f'{label} tested a different binary')
            elif old.get('data_metadata') != data:
                refusals.append(f'{label} used different data or settings')
            elif old.get('gtest_filter') != effective_filter(check):
                refusals.append(f'{label} ran a different Google Test filter')
            else:
                try:
                    if file_hash(Path(old['xml'])) != old['xml_sha256'] or file_hash(Path(old['log'])) != old['log_sha256']:
                        raise ValueError('its XML or log changed after the run')
                    counts = xml_result(Path(old['xml']), skip_names(check), root, known)
                    if 'shards' in check:
                        if validate_sharded(old, check, identity, root, known) != counts:
                            raise ValueError('sharded aggregate counts changed')
                    elif 'sharding' in old:
                        raise ValueError('unexpected sharding in unsharded evidence')
                    require_named(check, counts['executed'])
                except (KeyError, TypeError, AttributeError, OSError, ValueError, ET.ParseError) as error:
                    refusals.append(f'{label} evidence is invalid: {error}')
                    continue
                return {'reused_from': {'receipt': str(source), 'receipt_sha256': digest, 'check': j + 1}, 'xml': old['xml'],
                        'gtest_filter': old['gtest_filter'],
                        'log': old['log'], 'xml_sha256': old['xml_sha256'], 'log_sha256': old['log_sha256'], 'counts': counts,
                        **({'sharding': old['sharding']} if 'shards' in check else {})}, refusals
    return None, refusals


def run_checks_serial(root, plan, args, before, paths=(), donor_paths=()):
    previous = {}

    def interrupted(signum, frame):
        raise InterruptedError(f'test coordinator interrupted by {signal.Signals(signum).name}')

    try:
        for signum in (signal.SIGINT, signal.SIGTERM):
            previous[signum] = signal.signal(signum, interrupted)
        return run_checks_serial_internal(root, plan, args, before, paths, donor_paths)
    finally:
        for signum, handler in previous.items():
            signal.signal(signum, handler)


def run_checks_serial_internal(root, plan, args, before, paths=(), donor_paths=()):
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
    report = {'receipt_format': RECEIPT_FORMAT, 'source_head': git(root, 'rev-parse', 'HEAD').decode().strip(),
              'source_fingerprint': before, 'runtime_identity': runtime_identity(root), 'plan': plan, 'checks': [],
              'passed': False, 'status': 'running'}
    try:
        donors = load_donors(donor_paths)
        binaries = {(args.game_binary if c['kind'] == 'game' else args.unit_binary).resolve() for c in plan['checks']}
        hashes = {binary: file_hash(binary) for binary in binaries}
        for binary in binaries:
            check_binary_source(root, binary, report['runtime_identity'])
        require_unit_data(plan, args)
        for check in plan['checks']:
            data = getattr(args, check['title'] + '_data', None) if check['kind'] == 'game' else None
            if check['kind'] == 'game' and (not data or not Path(data).is_dir()):
                raise ValueError(f'provide --{check["title"]}-data or the title data environment variable')
        metadata = [data_metadata(check, args) for check in plan['checks']]
        known = frozenset(os.fsdecode(p) for p in git(root, 'ls-files', '-z').split(b'\0') if p) | set(paths)

        def fence():
            if (fingerprint(root, plan['base']) != before or any(file_hash(path) != digest for path, digest in hashes.items())
                    or [data_metadata(check, args) for check in plan['checks']] != metadata):
                raise ValueError('source, test binary or data changed during the run. Evidence is not accepted')

        fence()
        atomic_report(receipt, report)
        for i, check in enumerate(plan['checks']):
            binary = (args.game_binary if check['kind'] == 'game' else args.unit_binary).resolve()
            digest = hashes[binary]
            data = getattr(args, check['title'] + '_data', None) if check['kind'] == 'game' else None
            entry = {'selection': check, 'binary_sha256': digest, 'data_metadata': metadata[i], 'gtest_filter': effective_filter(check), 'passed': False}
            report['checks'].append(entry)
            reused, refusals = reuse(donors, check, digest, report['runtime_identity'], entry['data_metadata'], root, known)
            for refusal in refusals:
                print(f'check {i + 1}: not reused, {refusal}')
            if reused:
                fence()
                entry.update(reused, passed=True)
                atomic_report(receipt, report)
                print(f'check {i + 1}: {entry["counts"]["tests"]} passed, reused from {Path(reused["reused_from"]["receipt"]).name}')
                continue
            xml = receipt.parent / f'{receipt.stem}-{i + 1}.xml'
            log = receipt.parent / f'{receipt.stem}-{i + 1}.log'
            if xml.exists() or log.exists():
                raise ValueError('choose unused XML/log paths for this receipt')
            command = command_for(root, check, binary, data, xml)
            entry.update(log=str(log), xml=str(xml))
            if 'shards' in check:
                if plan['boundary'] not in ('checkpoint', 'final'):
                    raise ValueError('shards are allowed only at checkpoint/final boundaries')
                entry['counts'] = run_sharded(root, check, args, entry, report['runtime_identity'], before,
                                              xml, log, fence, known)
            else:
                with log.open('x') as output:
                    result = subprocess.run(command, cwd=root, env=child_env(args, check), stdout=output, stderr=subprocess.STDOUT)
                entry['returncode'] = result.returncode
                if result.returncode:
                    raise ValueError(f'check {i + 1} failed. See {log}')
                entry['counts'] = xml_result(xml, skip_names(check), root, known)
            entry.update(xml_sha256=file_hash(xml), log_sha256=file_hash(log))
            require_named(check, entry['counts']['executed'])
            fence()
            entry['passed'] = True
            atomic_report(receipt, report)
            print(f'check {i + 1}: {entry["counts"]["tests"]} passed, {len(entry["counts"]["skipped"])} declared skips')
        passed = {name for entry in report['checks'] for name in entry['counts']['executed']}
        changed = set(paths)
        for entry in report['checks']:
            for name, files in entry['counts']['skip_locations'].items():
                if changed.intersection(files) and name not in passed:
                    raise ValueError(f'{name} is gated and changed. Enable its setting and pass it in another selection of this plan')
        passed_in = {}
        for j, entry in enumerate(report['checks']):
            for name in entry['counts']['executed']:
                passed_in.setdefault(name, j + 1)
        skips = [dict(skip, skipped_in=i + 1, **({'enabled_verified_in': passed_in[skip['test']]} if skip['test'] in passed_in else {}))
                 for i, entry in enumerate(report['checks']) for skip in entry['selection'].get('expected_skips', [])]
        fence()
        report['declared_skips'] = skips
        report['deferred'] = [skip for skip in skips if 'enabled_verified_in' not in skip]
        report['verdict'] = 'passed-with-declared-conditional-skips' if report['deferred'] else 'all-enabled-passed'
        report['passed'] = True
        print(f'verdict: {report["verdict"]}')
        for skip in skips:
            if 'enabled_verified_in' in skip:
                print(f'enabled and verified: {skip["test"]} skipped in check {skip["skipped_in"]}, passed in check {skip["enabled_verified_in"]}')
            else:
                print(f'deferred: {skip["test"]} until {skip["trigger"]}')
    except (ValueError, OSError, ET.ParseError) as error:
        report['error'] = str(error)
        raise
    finally:
        report['status'] = 'passed' if report['passed'] else 'failed'
        atomic_report(receipt, report)


def parallel_resources(root):
    """Read owner-Mac admission inputs. Tests replace this probe, never its decisions."""
    if sys.platform != 'darwin':
        raise ValueError('parallel resource admission currently requires macOS; use --jobs 1 elsewhere')
    memory = re.search(r'System-wide memory free percentage: (\d+)%',
                       subprocess.check_output(['memory_pressure'], text=True))
    if not memory:
        raise ValueError('cannot read memory admission inputs')
    return {'free_gib': shutil.disk_usage(root).free / 1024**3,
            'memory_free_percent': int(memory[1]),
            'pressure': int(subprocess.check_output(['sysctl', '-n', 'kern.memorystatus_vm_pressure_level'], text=True))}


def atomic_report(path, report):
    """A killed coordinator still leaves its last complete, explicitly nonfinal checkpoint."""
    with tempfile.NamedTemporaryFile(mode='w', dir=path.parent, prefix=path.name + '.', delete=False) as output:
        temporary = Path(output.name)
        try:
            json.dump(report, output, indent=2)
            output.write('\n')
            output.flush()
            os.fsync(output.fileno())
            os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)


def aggregate_parallel_shards(state, root, identity, fence, known):
    entry, check = state['entry'], state['check']
    evidence = entry['sharding']
    phases = state['phases']
    names = evidence['tests']
    cases = {}
    for phase in phases:
        for suite in ET.parse(phase['xml']).getroot().iter('testsuite'):
            for case in suite.findall('testcase'):
                name = suite.get('name') + '.' + case.get('name')
                if name in names:
                    cases[name] = case
    aggregate, suites = ET.Element('testsuites', tests=str(len(names)), failures='0', errors='0',
                                   skipped=str(len(skip_names(check))), disabled='0'), {}
    for name in names:
        suite_name = name.split('.', 1)[0]
        if suite_name not in suites:
            suites[suite_name] = ET.SubElement(aggregate, 'testsuite', name=suite_name)
        suites[suite_name].append(cases[name])
    for suite in aggregate:
        suite.set('tests', str(len(suite)))
        suite.set('failures', '0')
        suite.set('errors', '0')
        suite.set('skipped', str(sum(c.find('skipped') is not None or c.get('result') == 'skipped' for c in suite)))
    with Path(entry['xml']).open('xb') as output:
        ET.ElementTree(aggregate).write(output, encoding='utf-8', xml_declaration=True)
    with Path(entry['log']).open('xb') as output:
        output.write(shard_log(state['discovery'], phases))
    fence()
    entry['returncode'] = 0
    entry['counts'] = validate_sharded(entry, check, identity, root, known)


def run_checks_parallel(root, plan, args, before, paths=(), donor_paths=()):
    """One coordinator, at most two regular GAME children; UNIT children remain exclusive."""
    root, receipt = root.resolve(), args.receipt.resolve()
    try:
        inside = receipt.relative_to(root)
    except ValueError:
        inside = None
    if inside is not None and subprocess.run(['git', '-C', str(root), 'check-ignore', '-q', str(inside)]).returncode:
        raise ValueError('receipts must be outside the repository or in an ignored private directory')
    if receipt.exists():
        raise ValueError('choose a new receipt path instead of overwriting previous evidence')
    receipt.parent.mkdir(parents=True, exist_ok=True)
    identity = runtime_identity(root)
    report = {'receipt_format': RECEIPT_FORMAT, 'source_head': git(root, 'rev-parse', 'HEAD').decode().strip(),
              'source_fingerprint': before, 'runtime_identity': identity, 'plan': plan, 'checks': [],
              'passed': False, 'status': 'running',
              'scheduling': {'version': 1, 'jobs': 2, 'unit_exclusive': True,
                             'baseline_checks': [], 'processes': [], 'resource_samples': []}}
    active, states, failed = [], [], None
    previous_signals = {}

    def checkpoint():
        atomic_report(receipt, report)

    def interrupt(signum, frame):
        raise InterruptedError(f'coordinator interrupted by signal {signum}')

    try:
        donors = load_donors(donor_paths)
        binaries = {(args.game_binary if c['kind'] == 'game' else args.unit_binary).resolve() for c in plan['checks']}
        hashes = {binary: file_hash(binary) for binary in binaries}
        for binary in binaries:
            check_binary_source(root, binary, identity)
        require_unit_data(plan, args)
        metadata = [data_metadata(check, args) for check in plan['checks']]
        known = frozenset(os.fsdecode(p) for p in git(root, 'ls-files', '-z').split(b'\0') if p) | set(paths)

        def fence():
            if (fingerprint(root, plan['base']) != before or any(file_hash(path) != digest for path, digest in hashes.items())
                    or [data_metadata(check, args) for check in plan['checks']] != metadata):
                raise ValueError('source, test binary or data changed during the run. Evidence is not accepted')

        def resource_sample():
            value = parallel_resources(root)
            value['monotonic'] = time.monotonic()
            report['scheduling']['resource_samples'].append(value)
            if value['free_gib'] < 11 or value['pressure'] == 4 or value['memory_free_percent'] < 30:
                raise ValueError('parallel resource floor reached; no coverage is accepted for cancelled children')
            return value

        def task(state, label=None, index=None, expected=None):
            entry, check = state['entry'], state['check']
            xml, log = Path(entry['xml']), Path(entry['log'])
            phase = label is not None
            if phase:
                xml = xml.with_name(xml.stem + '-' + label + '.xml')
                log = log.with_name(log.stem + '-' + label + '.log')
            phase_receipt = xml.with_suffix('.json') if phase else None
            if any(p.exists() for p in [xml, log] + ([phase_receipt] if phase else [])):
                raise ValueError('choose unused XML/log/phase receipt paths')
            binary = (args.game_binary if check['kind'] == 'game' else args.unit_binary).resolve()
            data = getattr(args, check['title'] + '_data', None) if check['kind'] == 'game' else None
            command, env = command_for(root, check, binary, data, xml), child_env(args, check)
            value = {'state': state, 'xml': xml, 'log': log, 'command': command, 'env': env,
                     'phase_receipt': phase_receipt, 'index': index, 'expected': expected}
            if phase:
                if index is None:
                    command.append('--gtest_list_tests')
                else:
                    env.update(GTEST_TOTAL_SHARDS=str(shard_count(check)), GTEST_SHARD_INDEX=str(index))
                descriptor = {'receipt': str(phase_receipt)}
                value['descriptor'] = descriptor
                if index is None:
                    entry['sharding']['discovery'] = descriptor
                else:
                    entry['sharding']['phases'][index] = descriptor
                value['proof'] = {'phase_receipt_format': 1,
                                  'kind': 'full-game-discovery' if index is None else 'full-game-shard',
                                  'selection': check, 'passed': False, 'shard_count': shard_count(check),
                                  'shard_index': index, 'runtime_identity': identity, 'source_fingerprint': before,
                                  'binary_sha256': entry['binary_sha256'], 'data_metadata': entry['data_metadata'],
                                  'gtest_filter': effective_filter(check), 'command': command,
                                  'xml': str(xml), 'log': str(log)}
            return value

        fence()
        for i, check in enumerate(plan['checks']):
            binary = (args.game_binary if check['kind'] == 'game' else args.unit_binary).resolve()
            entry = {'selection': check, 'binary_sha256': hashes[binary], 'data_metadata': metadata[i],
                     'gtest_filter': effective_filter(check), 'passed': False}
            report['checks'].append(entry)
            state = {'entry': entry, 'check': check, 'index': i, 'ready': [], 'running': 0}
            states.append(state)
            reused, refusals = reuse(donors, check, hashes[binary], identity, metadata[i], root, known)
            for refusal in refusals:
                print(f'check {i + 1}: not reused, {refusal}')
            if reused:
                fence()
                entry.update(reused, passed=True)
                continue
            entry.update(xml=str(receipt.parent / f'{receipt.stem}-{i + 1}.xml'),
                         log=str(receipt.parent / f'{receipt.stem}-{i + 1}.log'))
            if Path(entry['xml']).exists() or Path(entry['log']).exists():
                raise ValueError('choose unused XML/log paths for this receipt')
            if 'shards' in check:
                entry['sharding'] = {'version': 1, 'count': shard_count(check), 'runtime_identity': identity,
                                     'source_fingerprint': before, 'phases': [None] * shard_count(check)}
                state['phases'] = [None] * shard_count(check)
                state['ready'].append(task(state, 'discovery'))
            else:
                state['ready'].append(task(state))
        # Use complete existing MM7 selections as dependencies; never invent or weaken a baseline probe.
        if validate(plan, paths)[2]:
            baseline_indices = {next(i for i, s in enumerate(states) if s['check']['kind'] == 'game' and
                                     s['check']['title'] == 'mm7' and selected(s['check'], name)) for name in BASELINE}
        else:
            baseline_indices = set()
        report['scheduling']['baseline_checks'] = sorted(i + 1 for i in baseline_indices)
        checkpoint()
        for signum in (signal.SIGTERM, signal.SIGINT):
            previous_signals[signum] = signal.signal(signum, interrupt)

        def finish(value, code):
            state, entry = value['state'], value['state']['entry']
            state['running'] -= 1
            value['output'].close()
            value['process_record'].update(returncode=code, finished_monotonic=time.monotonic())
            proof = value.get('proof')
            try:
                fence()
                if code:
                    raise ValueError(f'check {state["index"] + 1} child failed; see {value["log"]}')
                if proof is not None:
                    if value['index'] is None:
                        proof['tests'] = discovery_names(value['xml'], state['check'])
                    else:
                        proof['expected_tests'] = value['expected']
                        proof['counts'] = shard_counts(value['xml'], state['check'], value['expected'], root, known)
                    proof.update(returncode=code, passed=True)
                else:
                    entry['returncode'] = code
                    entry['counts'] = xml_result(value['xml'], skip_names(state['check']), root, known)
            except (ValueError, OSError, ET.ParseError) as error:
                entry['error'] = str(error)
                if proof is not None:
                    proof.update(returncode=code, error=str(error))
                raise
            finally:
                if proof is not None:
                    for key in ('xml', 'log'):
                        if value[key].is_file():
                            proof[key + '_sha256'] = file_hash(value[key])
                    with value['phase_receipt'].open('x') as output:
                        output.write(json.dumps(proof, indent=2) + '\n')
                    value['descriptor']['receipt_sha256'] = file_hash(value['phase_receipt'])
            if proof is not None:
                if value['index'] is None:
                    state['discovery'] = proof
                    names = entry['sharding']['tests'] = proof['tests']
                    state['ready'] += [task(state, f'shard-{i + 1}', i, names[i::shard_count(state['check'])])
                                       for i in range(shard_count(state['check']))]
                    checkpoint()
                    return
                state['phases'][value['index']] = proof
                if any(p is None for p in state['phases']):
                    checkpoint()
                    return
                aggregate_parallel_shards(state, root, identity, fence, known)
            require_named(state['check'], entry['counts']['executed'])
            entry.update(xml_sha256=file_hash(Path(entry['xml'])), log_sha256=file_hash(Path(entry['log'])))
            fence()
            entry['passed'] = True
            print(f'check {state["index"] + 1}: {entry["counts"]["tests"]} passed, '
                  f'{len(entry["counts"]["skipped"])} declared skips', flush=True)
            checkpoint()

        cursor = 0
        while not all(s['entry']['passed'] for s in states):
            # Poll and validate completed children before launching more. Publication is coordinator-only.
            completion_errors = []
            for value in list(active):
                code = value['process'].poll()
                if code is not None:
                    active.remove(value)
                    try:
                        finish(value, code)
                    except (ValueError, OSError, ET.ParseError) as error:
                        completion_errors.append(error)
            if completion_errors:
                raise completion_errors[0]
            sample = resource_sample()
            while len(active) < 2:
                chosen = None
                for offset in range(len(states)):
                    state = states[(cursor + offset) % len(states)]
                    if not state['ready'] or state['entry']['passed']:
                        continue
                    unit = state['check']['kind'] == 'unit'
                    if active and (unit or any(v['state']['check']['kind'] == 'unit' for v in active)):
                        continue
                    if not unit and state['index'] not in baseline_indices and not all(states[i]['entry']['passed'] for i in baseline_indices):
                        continue
                    # Unknown path-valued test settings may name writable shared roots. Keep those selections exclusive.
                    read_only_paths = {'ENROTH_MM6_PATCH_REFERENCE', 'ENROTH_MM6_ARCOMAGE_MM7_DATA',
                                       'ENROTH_MM7_MINOTAUR_ICONS', 'ENROTH_MINOTAUR_MM8_DATA', 'ENROTH_MM8_MM7_DATA',
                                       'ENROTH_MM8_NATIVE_SAVE_DIR', 'ENROTH_MM7_NATIVE_SAVE_DIR'}
                    def exclusive(s):
                        return any(os.path.isabs(v) and k not in read_only_paths for k, v in s['check'].get('env', {}).items())
                    if active and (exclusive(state) or any(exclusive(v['state']) for v in active)):
                        continue
                    if sample['pressure'] != 1 or sample['memory_free_percent'] < (50 if active else 35):
                        continue
                    chosen = state
                    cursor = (state['index'] + 1) % len(states)
                    break
                if chosen is None:
                    if not active and any(s['ready'] for s in states):
                        raise ValueError('no child admitted by parallel resources/dependencies')
                    break
                value = chosen['ready'].pop(0)
                fence()
                value['output'] = value['log'].open('x')
                try:
                    # Inherit the guard PGID: parent wrapper pause/terminate must still reach every child.
                    value['process'] = subprocess.Popen(value['command'], cwd=root, env=value['env'],
                                                        stdout=value['output'], stderr=subprocess.STDOUT)
                except BaseException:
                    value['output'].close()
                    raise
                chosen['running'] += 1
                value['process_record'] = {'check': chosen['index'] + 1, 'shard_index': value['index'],
                                           'pid': value['process'].pid, 'started_monotonic': time.monotonic(),
                                           'resources_at_launch': dict(sample)}
                report['scheduling']['processes'].append(value['process_record'])
                active.append(value)
                checkpoint()
                sample = resource_sample()
            if active:
                time.sleep(0.2)
        # Same aggregate coverage/changed-gate closure as the serial path, after every planned selection passed.
        passed = {name for entry in report['checks'] for name in entry['counts']['executed']}
        for entry in report['checks']:
            for name, files in entry['counts']['skip_locations'].items():
                if set(paths).intersection(files) and name not in passed:
                    raise ValueError(f'{name} is gated and changed. Enable its setting and pass it in another selection of this plan')
        passed_in = {}
        for i, entry in enumerate(report['checks'], 1):
            for name in entry['counts']['executed']:
                passed_in.setdefault(name, i)
        report['declared_skips'] = [dict(skip, skipped_in=i,
                                       **({'enabled_verified_in': passed_in[skip['test']]} if skip['test'] in passed_in else {}))
                                    for i, entry in enumerate(report['checks'], 1)
                                    for skip in entry['selection'].get('expected_skips', [])]
        report['deferred'] = [s for s in report['declared_skips'] if 'enabled_verified_in' not in s]
        fence()
        report.update(passed=True, status='passed', verdict='passed-with-declared-conditional-skips' if report['deferred'] else 'all-enabled-passed')
        print(f'verdict: {report["verdict"]}', flush=True)
        for skip in report['declared_skips']:
            print(('enabled and verified: ' if 'enabled_verified_in' in skip else 'deferred: ') + skip['test'], flush=True)
    except (ValueError, OSError, ET.ParseError, subprocess.CalledProcessError, KeyboardInterrupt) as error:
        failed = error
        report.update(passed=False, error=str(error) or type(error).__name__, status='failed')
    finally:
        # Reap every peer before doing fallible evidence I/O. A full disk must not strand a child.
        cleanup_errors = []
        for signum in previous_signals:
            signal.signal(signum, signal.SIG_IGN)
        for value in active:
            try:
                if value['process'].poll() is None:
                    value['process'].terminate()
            except ProcessLookupError:
                pass
        deadline = time.monotonic() + 5
        for value in active:
            try:
                try:
                    code = value['process'].wait(timeout=max(0.01, deadline - time.monotonic()))
                except subprocess.TimeoutExpired:
                    value['process'].kill()
                    code = value['process'].wait()
                value['process_record'].update(returncode=code, cancelled=True, finished_monotonic=time.monotonic())
            finally:
                try:
                    value['output'].close()
                except OSError as error:
                    cleanup_errors.append(str(error))
        for value in active:
            if 'proof' not in value:
                continue
            try:
                proof = value['proof']
                proof.update(returncode=value['process_record']['returncode'],
                             error='cancelled after coordinator or peer failure')
                for key in ('xml', 'log'):
                    if value[key].is_file():
                        proof[key + '_sha256'] = file_hash(value[key])
                with value['phase_receipt'].open('x') as output:
                    output.write(json.dumps(proof, indent=2) + '\n')
                value['descriptor']['receipt_sha256'] = file_hash(value['phase_receipt'])
            except OSError as error:
                cleanup_errors.append(str(error))
        if cleanup_errors:
            report.update(passed=False, status='failed', cleanup_errors=cleanup_errors)
            if failed is None:
                failed = OSError('; '.join(cleanup_errors))
        try:
            checkpoint()
        finally:
            for signum, handler in previous_signals.items():
                signal.signal(signum, handler)
    if failed is not None:
        raise ValueError(str(failed))


@contextmanager
def coordinator_lock(root):
    """Share one nonblocking regular-run lock across worktrees, for serial and parallel runs alike."""
    try:
        import fcntl
    except ImportError:
        # Preserve the previous serial-only behavior on non-POSIX hosts. Parallel admission requires macOS.
        yield
        return
    common = Path(os.fsdecode(git(root, 'rev-parse', '--git-common-dir').strip()))
    if not common.is_absolute():
        common = root / common
    with (common.resolve() / 'enroth-test-policy.lock').open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise ValueError('another regular test coordinator owns this repository') from error
        yield


def run_checks(root, plan, args, before, paths=(), donor_paths=()):
    with coordinator_lock(root):
        if getattr(args, 'jobs', 1) == 1:
            return run_checks_serial(root, plan, args, before, paths, donor_paths)
        return run_checks_parallel(root, plan, args, before, paths, donor_paths)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plan', type=Path, required=True)
    parser.add_argument('--run', action='store_true', help='Execute validated regular unit/game selections')
    parser.add_argument('--jobs', type=int, choices=(1, 2), default=2 if sys.platform == 'darwin' else 1,
                        help='Global process budget; units exclusive (default: macOS 2, other hosts 1)')
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--reuse', type=Path, action='append', default=[],
                        help='Earlier receipt whose passing checks may stand in for identical ones, when still applicable')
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
        if args.reuse and not args.run:
            raise ValueError('--reuse only applies with --run')
        if args.run:
            if not args.receipt or not plan['checks']:
                raise ValueError('--run requires --receipt and a nonempty selection')
            run_checks(root, plan, args, fingerprint(root, plan['base']), paths, args.reuse)
    except (ValueError, OSError, subprocess.CalledProcessError, ET.ParseError) as error:
        print(f'Test policy refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
