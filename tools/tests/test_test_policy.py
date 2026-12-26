#!/usr/bin/env python3
"""Exercise policy refusals and receipt handling without game data or a build."""

import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('test_policy', ROOT / 'tools/test_policy.py')
policy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(policy)


def game(title, filters=None, full=False):
    result = {'kind': 'game', 'title': title, 'reason': 'Changed input path'}
    result.update({'full': True} if full else {'filter': filters or title.upper() + 'Menus.*'})
    return result


def plan():
    return {'base': 'HEAD', 'title': 'mm8', 'boundary': 'batch', 'steps': ['Route', 'Input', 'Refusal'],
            'checks': [game('mm8')]}


class SelectionTests(unittest.TestCase):
    def errors(self, value, paths=None):
        return policy.validate(value, paths or ['src/Engine/MM8/MM8Menu.cpp'])[0]

    def shared(self):
        value = plan()
        value['checks'] += [game('mm7', ':'.join(policy.BASELINE) + ':MM7KeyBindings.*'), game('mm6')]
        return value

    def test_isolated_mm8_needs_no_siblings(self):
        self.assertEqual(self.errors(plan()), [])

    def test_unrelated_sibling_rerun_is_refused(self):
        value = plan()
        value['checks'].append(game('mm6'))
        self.assertTrue(any('unrelated' in e for e in self.errors(value)))

    def test_routine_full_game_and_unit_suites_are_refused(self):
        for check in [game('mm8', full=True), {'kind': 'unit', 'full': True, 'reason': 'Everything'}]:
            value = plan()
            value['checks'] = [check]
            self.assertTrue(any('full suites' in e for e in self.errors(value)))

    def test_whole_title_filters_cannot_disguise_a_full_suite(self):
        for filters in ['*', 'MM8*.*', '*.Input', 'MM8Menus.*-MM8Menus.Refusal', '']:
            value = plan()
            value['checks'] = [game('mm8', filters)]
            value['checks'][0]['filter'] = filters
            self.assertTrue(self.errors(value), filters)

    def test_title_mismatch_is_refused(self):
        value = plan()
        value['checks'] = [game('mm8', 'MM6Menus.*')]
        self.assertTrue(any('belong' in e for e in self.errors(value)))

    def test_small_batch_needs_a_reason(self):
        value = plan()
        value['steps'] = ['Fix']
        self.assertTrue(self.errors(value))
        value['early_reason'] = 'Completed bounded one-step task'
        self.assertEqual(self.errors(value), [])

    def test_shared_requires_baseline_and_both_sibling_selections(self):
        paths = ['src/GUI/UI/UICharacter.cpp']
        self.assertTrue(self.errors(plan(), paths))
        self.assertEqual(self.errors(self.shared(), paths), [])
        value = self.shared()
        value['checks'][1]['filter'] = 'MM7KeyBindings.*'
        self.assertTrue(any('baseline' in e for e in self.errors(value, paths)))

    def test_mm6_exemption_requires_review_and_cannot_hide_mm6_edits(self):
        value = self.shared()
        value['checks'].pop()
        paths = ['src/GUI/UI/UICharacter.cpp']
        self.assertTrue(self.errors(value, paths))
        value['mm6_unaffected'] = 'Changed branch is reachable only with an MM8 resource provider'
        self.assertEqual(self.errors(value, paths), [])
        self.assertTrue(self.errors(value, paths + ['src/Engine/MM6/MM6Save.cpp']))

    def test_deleted_and_build_paths_remain_shared(self):
        owners, shared = policy.impact(['src/Utility/Deleted.h', 'CMakeLists.txt', 'resources/shaders/world.vert', 'resources/rules.txt'])
        self.assertEqual(owners, set())
        self.assertEqual(len(shared), 4)

    def test_indirect_shared_impact_can_be_declared(self):
        value = plan()
        value['shared_reason'] = 'Title-owned header changes a type consumed by shared code'
        self.assertTrue(any('baseline' in e for e in self.errors(value)))

    def test_agent_entrypoints_require_the_guard(self):
        for name in ['AGENTS.md', '.claude/CLAUDE.md', 'HACKING.md']:
            with self.subTest(entrypoint=name):
                text = (ROOT / name).read_text()
                self.assertIn('tools/test_policy.py', text)
                self.assertIn('docs/testing.md#required-regression-cadence', text)
                self.assertIn('MUST', text)
                self.assertNotIn('You *MUST* always run tests after your changes.', text)

    def test_hacking_testing_has_no_broad_run_target_instructions(self):
        text = (ROOT / 'HACKING.md').read_text()
        testing = text.split('\n## Testing\n', 1)[1].split('\n## ', 1)[0]
        self.assertNotRegex(testing, r'\bRun_(?:GameTest|UnitTest)\w*\b')

    def test_title_ownership_includes_snapshot_and_game_tests(self):
        owners, shared = policy.impact(['src/Engine/Snapshots/MM8Character.h', 'test/Bin/GameTest/GameTests_MM8Menu.cpp'])
        self.assertEqual(owners, {'mm8'})
        self.assertEqual(shared, [])

    def test_numbered_legacy_game_tests_are_mm7_owned(self):
        owners, shared = policy.impact(['test/Bin/GameTest/GameTests_2500.cpp', 'test/Data/fixture.mm7'])
        self.assertEqual(owners, {'mm7'})
        self.assertEqual(shared, [])

    def test_mm7_work_can_review_mm8_out_but_keeps_baseline(self):
        value = self.shared()
        value['title'] = 'mm7'
        value['checks'].pop(0)
        value['mm8_unaffected'] = 'Changed path is not reachable by the MM8 runtime'
        self.assertEqual(self.errors(value, ['src/GUI/UI/UICharacter.cpp']), [])

    def test_documentation_and_tooling_need_no_game_runs(self):
        value = plan()
        value['checks'] = []
        self.assertEqual(self.errors(value, ['docs/testing.md', 'tools/test_policy.py']), [])

    def test_documentation_cannot_trigger_broad_cpp_runs(self):
        value = plan()
        value.update(boundary='checkpoint', reason='Only docs changed')
        value['checks'] = [{'kind': 'unit', 'full': True, 'reason': 'Unnecessary'}]
        self.assertTrue(any('tooling-only' in e for e in self.errors(value, ['docs/testing.md'])))

    def test_checkpoint_full_run_requires_a_reason(self):
        value = plan()
        value.update(boundary='checkpoint', checks=[game('mm8', full=True)])
        self.assertTrue(self.errors(value))
        value['reason'] = 'Integrated creation and inventory milestone'
        value['checks'].append({'kind': 'unit', 'full': True, 'reason': 'Integrated source milestone'})
        self.assertEqual(self.errors(value), [])

    def test_final_requires_full_affected_suites_and_units(self):
        value = self.shared()
        value.update(boundary='final', reason='Frozen candidate')
        paths = ['src/GUI/UI/UICharacter.cpp']
        self.assertTrue(self.errors(value, paths))
        value['checks'] = [game(t, full=True) for t in sorted(policy.TITLES)]
        value['checks'].append({'kind': 'unit', 'full': True, 'reason': 'Final common build'})
        self.assertEqual(self.errors(value, paths), [])

    def test_final_and_checkpoint_ignore_unaffected_waivers(self):
        # A one-word mm6_unaffected and mm8_unaffected let a final MM7 run skip the MM6 and MM8 full suites.
        paths = ['src/Engine/Objects/Character.cpp']
        for boundary in ('checkpoint', 'final'):
            with self.subTest(boundary=boundary):
                value = {'base': 'HEAD', 'title': 'mm7', 'boundary': boundary, 'reason': 'Frozen candidate',
                         'steps': ['Fix'], 'mm6_unaffected': 'No', 'mm8_unaffected': 'No',
                         'checks': [game('mm7', full=True), {'kind': 'unit', 'full': True, 'reason': 'Final common build'}]}
                errors, affected, _ = policy.validate(value, paths)
                self.assertEqual(affected, policy.TITLES)
                self.assertIn('checkpoint/final runtime acceptance requires the full mm6 regular suite', errors)
                self.assertIn('checkpoint/final runtime acceptance requires the full mm8 regular suite', errors)
                value['checks'] += [game('mm6', full=True), game('mm8', full=True)]
                self.assertEqual(policy.validate(value, paths)[0], [])

    def test_vendored_and_build_files_are_runtime_code(self):
        # A change to thirdparty/ validated with no checks, and a full unit suite for it was refused as tooling-only.
        for path in ['thirdparty/glm/glm.hpp', 'distribution/CMakeLists.txt', 'android/openenroth/jni/CMakeLists.txt']:
            with self.subTest(path=path):
                self.assertEqual(policy.impact([path]), (set(), [path]))
                value = self.shared()
                value.update(boundary='final', reason='Frozen candidate')
                value['checks'] = [{'kind': 'unit', 'full': True, 'reason': 'Library bump'}]
                errors = self.errors(value, [path])
                self.assertFalse(any('tooling-only' in e for e in errors))
                self.assertIn('checkpoint/final runtime acceptance requires the full mm7 regular suite', errors)
        self.assertEqual(policy.impact(['thirdparty/glm/README.md', 'launcher/AtlasApp.swift']), (set(), []))

    def test_wrong_schema_is_refused(self):
        value = plan()
        value['checks'] = ['not an object']
        self.assertTrue(self.errors(value))

    def test_settings_are_limited_to_the_test_namespace(self):
        for env in [{'ENROTH_MM7_DRAGOON_CLASS': '1'}, {'ENROTH_MINOTAUR_MM8_DATA': '/data'}, {'MM8_OFFSCREEN_CAPTURE_PATH': '/x.png'}]:
            value = plan()
            value['checks'][0]['env'] = env
            self.assertEqual(self.errors(value), [], env)
        for env in [{'GTEST_FILTER': '*'}, {'OPENENROTH_MM7_PATH': '/data'}, {'DYLD_INSERT_LIBRARIES': 'x'}, {'ENROTH_MM7_DRAGOON_CLASS': 1}, ['x']]:
            value = plan()
            value['checks'][0]['env'] = env
            self.assertTrue(any('env may only' in e for e in self.errors(value)), env)
        for path in ['../mods/m', 'mods/m', './m', '~/m']:
            value = plan()
            value['checks'][0]['env'] = {'ENROTH_MM7_MOD_DIR': path}
            self.assertTrue(any('absolute' in e for e in self.errors(value)), path)

    def test_only_full_selections_declare_exact_skips(self):
        skip = {'test': 'MM8Menus.Gated', 'reason': 'Needs the option on', 'trigger': 'Option code changes'}
        value = plan()
        value['checks'][0]['expected_skips'] = [skip]
        self.assertTrue(any('focused selections cannot skip' in e for e in self.errors(value)))
        value.update(boundary='checkpoint', reason='Milestone', checks=[game('mm8', full=True), {'kind': 'unit', 'full': True, 'reason': 'Units'}])
        value['checks'][0]['expected_skips'] = [skip]
        self.assertEqual(self.errors(value), [])
        for bad in [[dict(skip, test='MM8Menus.*')], [dict(skip, trigger='')], [skip, skip], ['MM8Menus.Gated']]:
            value['checks'][0]['expected_skips'] = bad
            self.assertTrue(self.errors(value), bad)

    def test_selection_identity_ignores_prose_but_not_settings(self):
        first, second = game('mm8'), game('mm8')
        second['reason'] = 'Reworded'
        self.assertEqual(policy.selection_key(first), policy.selection_key(second))
        second['env'] = {'ENROTH_MM8_RESTORE_INDOOR': '1'}
        self.assertNotEqual(policy.selection_key(first), policy.selection_key(second))

    def test_full_command_overrides_filter_and_disables_implicit_extra_runs(self):
        command = policy.command_for(ROOT, game('mm7', full=True), Path('/binary'), ROOT, Path('/result.xml'))
        self.assertIn('--gtest_filter=*-MM6*.*:MM8*.*', command)
        self.assertIn('--gtest_repeat=1', command)
        self.assertIn('--gtest_also_run_disabled_tests=0', command)


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve() / 'repo'
        self.root.mkdir()
        subprocess.run(['git', 'init', '-q', str(self.root)], check=True)
        self.source = self.root / 'source.cpp'
        self.source.write_text('original\n')
        subprocess.run(['git', '-C', str(self.root), 'add', '.'], check=True)
        subprocess.run(['git', '-C', str(self.root), '-c', 'user.name=Policy Test', '-c', 'user.email=policy@example.invalid',
                        '-c', 'commit.gpgsign=false', 'commit', '-qm', 'fixture'], check=True)
        self.xml = Path(self.temp.name) / 'result.xml'

    def xml_text(self, status='run', skipped=0, failed=0):
        return (f'<testsuites><testsuite name="MM8Menus" tests="1" failures="{failed}" errors="0" skipped="{skipped}">'
                f'<testcase name="Input" status="{status}"/></testsuite></testsuites>')

    def gated_xml(self, skipped=('Gated',), file=None):
        file = file or str(self.root / 'test/Bin/GameTest/GameTests_MM8Menus.cpp')
        cases = ''.join(f'<testcase name="{n}" file="{file}" line="9" status="run" result="skipped"><skipped message="{file}:12&#x0A;'
                        f'Set ENROTH_MM8_GATED=1"/></testcase>' for n in skipped)
        return (f'<testsuites><testsuite name="MM8Menus" tests="{1 + len(skipped)}" failures="0" errors="0" skipped="{len(skipped)}">'
                f'<testcase name="Input" status="run" result="completed"/>{cases}</testsuite></testsuites>')

    def gated_plan(self, *extra):
        skip = {'test': 'MM8Menus.Gated', 'reason': 'Needs ENROTH_MM8_GATED', 'trigger': 'Gated option code changes'}
        value = plan()
        value.update(boundary='checkpoint', reason='Milestone', checks=[dict(game('mm8', full=True), expected_skips=[skip]), *extra])
        return value

    def fake(self, outputs, seen=None):
        real_run = subprocess.run
        queue = list(outputs)

        def run(command, **kwargs):
            if command[0] == 'git':
                return real_run(command, **kwargs)
            if seen is not None:
                seen.append(kwargs['env'])
            path = next(arg.split('xml:', 1)[1] for arg in command if arg.startswith('--gtest_output='))
            text = queue.pop(0)
            Path(path).write_text(text() if callable(text) else text)
            return subprocess.CompletedProcess(command, 0)
        return patch.object(policy.subprocess, 'run', side_effect=run)

    def test_zero_executed_and_disabled_only_runs_are_refused(self):
        for text in ['<testsuites/>', self.xml_text(status='notrun')]:
            self.xml.write_text(text)
            with self.assertRaises(ValueError):
                policy.xml_result(self.xml)

    def test_skips_and_failures_are_refused(self):
        for text in [self.xml_text(skipped=1), self.xml_text(failed=1)]:
            self.xml.write_text(text)
            with self.assertRaises(ValueError):
                policy.xml_result(self.xml)

    def test_declared_skips_must_match_exactly(self):
        self.xml.write_text(self.gated_xml())
        result = policy.xml_result(self.xml, {'MM8Menus.Gated'}, self.root, {'test/Bin/GameTest/GameTests_MM8Menus.cpp'})
        self.assertEqual((result['executed'], result['skipped']), (['MM8Menus.Input'], ['MM8Menus.Gated']))
        self.assertEqual(result['skip_locations']['MM8Menus.Gated'], ['test/Bin/GameTest/GameTests_MM8Menus.cpp'])
        for expected in [set(), {'MM8Menus.Gated', 'MM8Menus.Other'}]:
            with self.assertRaisesRegex(ValueError, 'skip'):
                policy.xml_result(self.xml, expected, self.root)
        self.xml.write_text(self.xml_text())
        with self.assertRaisesRegex(ValueError, 'did not skip'):
            policy.xml_result(self.xml, {'MM8Menus.Input'}, self.root)

    def test_skip_location_from_another_checkout_maps_to_repository_path(self):
        known = {'test/Bin/GameTest/GameTests_MM8Menus.cpp', 'src/Engine/MM8/MM8Menu.cpp'}
        for prefix in ['/elsewhere/Enroth-Continuum/', '/Users/me/src/Enroth-Continuum/', '/home/test/src/x/', '']:
            self.xml.write_text(self.gated_xml(file=prefix + 'test/Bin/GameTest/GameTests_MM8Menus.cpp'))
            result = policy.xml_result(self.xml, {'MM8Menus.Gated'}, self.root, known)
            self.assertEqual(result['skip_locations']['MM8Menus.Gated'], ['test/Bin/GameTest/GameTests_MM8Menus.cpp'], prefix)

    def test_skip_in_an_unknown_source_file_is_refused(self):
        self.xml.write_text(self.gated_xml(file='/elsewhere/Other/test/GameTests_Missing.cpp'))
        with self.assertRaisesRegex(ValueError, 'does not have'):
            policy.xml_result(self.xml, {'MM8Menus.Gated'}, self.root, {'test/Bin/GameTest/GameTests_MM8Menus.cpp'})

    def test_skipped_case_cannot_satisfy_a_named_baseline(self):
        self.xml.write_text(self.gated_xml(skipped=['Gated']))
        names = policy.xml_result(self.xml, {'MM8Menus.Gated'}, self.root, {'test/Bin/GameTest/GameTests_MM8Menus.cpp'})['executed']
        with self.assertRaisesRegex(ValueError, 'matched no passed'):
            policy.require_named(game('mm8', 'MM8Menus.Gated'), names)

    def test_real_execution_is_counted(self):
        self.xml.write_text(self.xml_text())
        self.assertEqual(policy.xml_result(self.xml)['tests'], 1)

    def test_untracked_and_unstaged_changes_are_included(self):
        self.source.write_text('changed\n')
        new = self.root / 'new.cpp'
        new.write_text('new\n')
        self.assertEqual(policy.changed_paths(self.root, 'HEAD'), ['new.cpp', 'source.cpp'])
        before = policy.fingerprint(self.root, 'HEAD')
        new.write_text('different\n')
        self.assertNotEqual(before, policy.fingerprint(self.root, 'HEAD'))

    def test_rename_cannot_hide_removed_shared_source(self):
        subprocess.run(['git', '-C', str(self.root), 'mv', 'source.cpp', 'MM8Moved.cpp'], check=True)
        self.assertEqual(policy.changed_paths(self.root, 'HEAD'), ['MM8Moved.cpp', 'source.cpp'])

    def args(self):
        binary = Path(self.temp.name) / 'fake-binary'
        if not binary.exists():
            binary.write_text('fixture binary')
        self.data = Path(self.temp.name) / 'mm8-data'
        self.data.mkdir(exist_ok=True)
        return argparse.Namespace(receipt=Path(self.temp.name) / 'receipt.json', game_binary=binary, unit_binary=binary,
                                  mm8_data=str(self.data))

    def test_full_unit_suite_needs_every_title_data(self):
        # A full unit run without --mm6-data or --mm7-data could declare the data-reading tests as skips and pass.
        for jobs in (1, 2):
            with self.subTest(jobs=jobs):
                args = self.args()
                args.jobs = jobs
                args.receipt = Path(self.temp.name) / f'unit-data-{jobs}.json'
                value = {'base': 'HEAD', 'title': 'mm8', 'boundary': 'checkpoint', 'reason': 'Integration', 'steps': ['Fix'],
                         'checks': [{'kind': 'unit', 'full': True, 'reason': 'Integration units'}]}
                with patch.object(subprocess, 'run', wraps=subprocess.run) as launched, \
                        self.assertRaisesRegex(ValueError, 'Provide --mm6-data, --mm7-data$'):
                    policy.run_checks(self.root, value, args, policy.fingerprint(self.root, 'HEAD'))
                self.assertFalse(any(str(args.unit_binary) in map(str, c.args[0]) for c in launched.call_args_list))

    def test_failed_command_never_produces_a_passing_receipt(self):
        args = self.args()
        before = policy.fingerprint(self.root, 'HEAD')
        real_run = subprocess.run

        def fail(command, **kwargs):
            return real_run(command, **kwargs) if command[0] == 'git' else subprocess.CompletedProcess(command, 1)

        with patch.object(policy.subprocess, 'run', side_effect=fail):
            with self.assertRaises(ValueError):
                policy.run_checks(self.root, plan(), args, before)
        self.assertFalse(json.loads(args.receipt.read_text())['passed'])

    def test_source_mutation_invalidates_successful_command(self):
        args = self.args()
        before = policy.fingerprint(self.root, 'HEAD')
        real_run = subprocess.run

        def mutate(command, **kwargs):
            if command[0] == 'git':
                return real_run(command, **kwargs)
            path = next(arg.split('xml:', 1)[1] for arg in command if arg.startswith('--gtest_output='))
            Path(path).write_text(self.xml_text())
            self.source.write_text('changed during tests\n')
            return subprocess.CompletedProcess(command, 0)

        with patch.object(policy.subprocess, 'run', side_effect=mutate):
            with self.assertRaisesRegex(ValueError, 'changed during'):
                policy.run_checks(self.root, plan(), args, before)
        self.assertFalse(json.loads(args.receipt.read_text())['passed'])

    def test_mutation_during_fresh_or_reused_selection_is_refused(self):
        mutations = {'source': lambda: self.source.write_text('changed during tests\n'),
                     'binary': lambda: (Path(self.temp.name) / 'fake-binary').write_text('rebuilt during tests'),
                     'data': lambda: (self.data / 'games.lod').write_text('replaced during tests\n')}
        for name, mutate in mutations.items():
            for reused in [False, True]:
                with self.subTest(mutation=name, reused=reused):
                    donor = self.donor() if reused else None
                    original = policy.reuse
                    real_run = subprocess.run
                    launches = []

                    def reuse_then_mutate(*a):
                        result = original(*a)
                        mutate()
                        return result

                    def run_then_mutate(command, **kwargs):
                        if command[0] == 'git':
                            return real_run(command, **kwargs)
                        launches.append(command)
                        path = next(arg.split('xml:', 1)[1] for arg in command if arg.startswith('--gtest_output='))
                        Path(path).write_text(self.xml_text())
                        mutate()
                        return subprocess.CompletedProcess(command, 0)

                    args = self.args()
                    args.receipt = Path(self.temp.name) / f'mutated-{name}-{reused}.json'
                    with patch.object(policy, 'reuse', side_effect=reuse_then_mutate if reused else original), \
                            patch.object(policy.subprocess, 'run', side_effect=run_then_mutate):
                        with self.assertRaisesRegex(ValueError, 'changed during'):
                            policy.run_checks(self.root, plan(), args, policy.fingerprint(self.root, 'HEAD'), (), [donor] if reused else [])
                    self.assertFalse(json.loads(args.receipt.read_text())['passed'])
                    self.assertEqual(len(launches), 0 if reused else 1)
                    subprocess.run(['git', '-C', str(self.root), 'checkout', '-q', '--', 'source.cpp'], check=True)
                    (Path(self.temp.name) / 'fake-binary').write_text('fixture binary')
                    (self.data / 'games.lod').unlink(missing_ok=True)

    def test_successful_execution_records_the_plan_and_clears_sharding(self):
        args = self.args()
        before = policy.fingerprint(self.root, 'HEAD')
        real_run = subprocess.run

        def succeed(command, **kwargs):
            if command[0] == 'git':
                return real_run(command, **kwargs)
            self.assertNotIn('GTEST_TOTAL_SHARDS', kwargs['env'])
            path = next(arg.split('xml:', 1)[1] for arg in command if arg.startswith('--gtest_output='))
            Path(path).write_text(self.xml_text())
            return subprocess.CompletedProcess(command, 0)

        with patch.dict('os.environ', {'GTEST_TOTAL_SHARDS': '8'}):
            with patch.object(policy.subprocess, 'run', side_effect=succeed):
                policy.run_checks(self.root, plan(), args, before)
        receipt = json.loads(args.receipt.read_text())
        self.assertTrue(receipt['passed'])
        self.assertEqual(receipt['source_fingerprint'], before)

    def test_runner_executes_a_standalone_stub_and_reads_its_xml(self):
        args = self.args()
        args.game_binary.write_text('#!' + sys.executable + '\n'
            'from pathlib import Path\nimport sys\n'
            'output = next(a.split("xml:", 1)[1] for a in sys.argv if a.startswith("--gtest_output="))\n'
            'Path(output).write_text(' + repr(self.xml_text()) + ')\n')
        args.game_binary.chmod(0o700)
        policy.run_checks(self.root, plan(), args, policy.fingerprint(self.root, 'HEAD'))
        self.assertTrue(json.loads(args.receipt.read_text())['passed'])

    def test_missing_named_test_cannot_hide_behind_another_pass(self):
        args = self.args()
        value = plan()
        value['checks'][0]['filter'] += ':MM8Menus.Missing'
        before = policy.fingerprint(self.root, 'HEAD')
        real_run = subprocess.run

        def partial(command, **kwargs):
            if command[0] == 'git':
                return real_run(command, **kwargs)
            path = next(arg.split('xml:', 1)[1] for arg in command if arg.startswith('--gtest_output='))
            Path(path).write_text(self.xml_text())
            return subprocess.CompletedProcess(command, 0)

        with patch.object(policy.subprocess, 'run', side_effect=partial):
            with self.assertRaisesRegex(ValueError, 'matched no passed'):
                policy.run_checks(self.root, value, args, before)
        self.assertFalse(json.loads(args.receipt.read_text())['passed'])

    def test_declared_skips_pass_with_a_distinct_verdict(self):
        args = self.args()
        with self.fake([self.gated_xml()]):
            policy.run_checks(self.root, self.gated_plan(), args, policy.fingerprint(self.root, 'HEAD'))
        receipt = json.loads(args.receipt.read_text())
        self.assertEqual((receipt['passed'], receipt['verdict']), (True, 'passed-with-declared-conditional-skips'))
        self.assertEqual([s['trigger'] for s in receipt['deferred']], ['Gated option code changes'])
        self.assertEqual(receipt['receipt_format'], policy.RECEIPT_FORMAT)

    def test_changed_gated_test_must_pass_in_an_enabled_selection(self):
        changed = ['test/Bin/GameTest/GameTests_MM8Menus.cpp']
        enabled = dict(game('mm8', 'MM8Menus.Gated'), env={'ENROTH_MM8_GATED': '1'})
        for extra, outputs in [((), [self.gated_xml()]), ((enabled,), [self.gated_xml(), self.gated_xml(skipped=[]).replace('Input', 'Gated')])]:
            args = self.args()
            args.receipt = Path(self.temp.name) / f'gated-{len(extra)}.json'
            seen = []
            with self.fake(outputs, seen):
                if extra:
                    policy.run_checks(self.root, self.gated_plan(*extra), args, policy.fingerprint(self.root, 'HEAD'), changed)
                    self.assertEqual(seen[1]['ENROTH_MM8_GATED'], '1')
                    self.assertNotIn('ENROTH_MM8_GATED', seen[0])
                else:
                    with self.assertRaisesRegex(ValueError, 'gated and changed'):
                        policy.run_checks(self.root, self.gated_plan(), args, policy.fingerprint(self.root, 'HEAD'), changed)
            receipt = json.loads(args.receipt.read_text())
            self.assertEqual(receipt['passed'], bool(extra))
            if extra:
                self.assertEqual((receipt['verdict'], receipt['deferred']), ('all-enabled-passed', []))
                self.assertEqual(receipt['declared_skips'][0]['enabled_verified_in'], 2)

    def test_changed_gated_test_is_found_through_a_build_path_with_src(self):
        changed = ['test/Bin/GameTest/GameTests_MM8Menus.cpp']
        args = self.args()
        with self.fake([self.gated_xml(file='/Users/me/src/Enroth-Continuum/' + changed[0])]):
            with self.assertRaisesRegex(ValueError, 'gated and changed'):
                policy.run_checks(self.root, self.gated_plan(), args, policy.fingerprint(self.root, 'HEAD'), changed)

    def test_ambient_settings_do_not_leak_into_a_configuration(self):
        args = self.args()
        seen = []
        value = plan()
        value['checks'][0]['env'] = {'ENROTH_MM7_DRAGOON_CLASS': '1'}
        ambient = {'ENROTH_MM6_PATCH_REFERENCE': '/ambient', 'ENROTH_MM7_CHEST_REROLL': '1', 'ARCOMAGE_PROGRESS_CAPTURE_BASE': '/x',
                   'ENROTH_CONTROLS_CAPTURE_PATH': '/y', 'ENROTH_ARTIFACT_ROOT': '/kept'}
        with patch.dict('os.environ', ambient):
            with self.fake([self.xml_text()], seen):
                policy.run_checks(self.root, value, args, policy.fingerprint(self.root, 'HEAD'))
        self.assertNotIn('ENROTH_MM6_PATCH_REFERENCE', seen[0])
        self.assertNotIn('ENROTH_MM7_CHEST_REROLL', seen[0])
        self.assertNotIn('ARCOMAGE_PROGRESS_CAPTURE_BASE', seen[0])
        self.assertNotIn('ENROTH_CONTROLS_CAPTURE_PATH', seen[0])
        self.assertEqual((seen[0]['ENROTH_MM7_DRAGOON_CLASS'], seen[0]['ENROTH_ARTIFACT_ROOT']), ('1', '/kept'))
        self.assertEqual(seen[0]['OPENENROTH_MM8_PATH'], str(self.data.resolve()))

    def donor(self, value=None, outputs=None):
        args = self.args()
        args.receipt = Path(self.temp.name) / f'donor-{len(list(Path(self.temp.name).glob("donor-*.json")))}.json'
        with self.fake(outputs or [self.xml_text()]):
            policy.run_checks(self.root, value or plan(), args, policy.fingerprint(self.root, 'HEAD'))
        return args.receipt

    def resume(self, donor, value=None, outputs=()):
        args = self.args()
        args.receipt = Path(self.temp.name) / f'resume-{len(list(Path(self.temp.name).glob("resume-*.json")))}.json'
        launches = []
        with self.fake(list(outputs) or [self.xml_text()], launches):
            policy.run_checks(self.root, value or plan(), args, policy.fingerprint(self.root, 'HEAD'), (), [donor])
        return json.loads(args.receipt.read_text()), len(launches)

    def test_unchanged_evidence_is_reused_without_launching(self):
        donor = self.donor()
        receipt, launches = self.resume(donor)
        self.assertEqual(launches, 0)
        self.assertTrue(receipt['passed'])
        self.assertEqual(receipt['checks'][0]['reused_from']['receipt'], str(donor.resolve()))

    def test_serial_interrupt_preserves_completed_selection_for_safe_resume(self):
        args = self.args()
        value = plan()
        value['checks'] = [game('mm8', 'MM8Menus.Input'), game('mm8', 'MM8Menus.Second')]
        previous = signal.getsignal(signal.SIGTERM)

        def interrupt():
            checkpoint = json.loads(args.receipt.read_text())
            self.assertEqual(checkpoint['status'], 'running')
            self.assertFalse(checkpoint['passed'])
            self.assertTrue(checkpoint['checks'][0]['passed'])
            with self.assertRaisesRegex(ValueError, 'still running'):
                policy.load_donors([args.receipt])
            signal.raise_signal(signal.SIGTERM)

        with self.fake([self.xml_text(), interrupt]):
            with self.assertRaisesRegex(InterruptedError, 'SIGTERM'):
                policy.run_checks(self.root, value, args, policy.fingerprint(self.root, 'HEAD'))
        self.assertEqual(signal.getsignal(signal.SIGTERM), previous)
        interrupted = json.loads(args.receipt.read_text())
        self.assertEqual(interrupted['status'], 'failed')
        self.assertFalse(interrupted['checks'][1]['passed'])
        resumed, launches = self.resume(args.receipt, value, [self.xml_text().replace('name="Input"', 'name="Second"')])
        self.assertTrue(resumed['passed'])
        self.assertEqual(launches, 1)
        self.assertIn('reused_from', resumed['checks'][0])
        self.assertNotIn('reused_from', resumed['checks'][1])

    def test_commits_and_documentation_keep_evidence_but_source_changes_do_not(self):
        donor = self.donor()
        (self.root / 'docs').mkdir()
        (self.root / 'docs/page.md').write_text('notes\n')
        self.assertEqual(self.resume(donor)[1], 0)
        self.source.write_text('changed\n')
        self.assertEqual(self.resume(donor)[1], 1)
        edited = self.donor()
        subprocess.run(['git', '-C', str(self.root), 'add', '.'], check=True)
        subprocess.run(['git', '-C', str(self.root), '-c', 'user.name=Policy Test', '-c', 'user.email=policy@example.invalid',
                        '-c', 'commit.gpgsign=false', 'commit', '-qm', 'edit'], check=True)
        self.assertEqual(self.resume(edited)[1], 0)

    def test_changed_settings_data_or_binary_rerun(self):
        donor = self.donor()
        changed = plan()
        changed['checks'][0]['env'] = {'ENROTH_MM8_RESTORE_INDOOR': '1'}
        self.assertEqual(self.resume(donor, changed)[1], 1)
        target = Path(self.temp.name) / 'games.lod'
        target.write_text('archive\n')
        (self.data / 'games.lod').symlink_to(target)
        self.assertEqual(self.resume(donor)[1], 1)
        donor = self.donor()
        target.write_text('replaced archive\n')
        self.assertEqual(self.resume(donor)[1], 1)
        donor = self.donor()
        (Path(self.temp.name) / 'fake-binary').write_text('rebuilt binary')
        self.assertEqual(self.resume(donor)[1], 1)

    def test_tampered_failed_or_legacy_evidence_is_never_reused(self):
        donor = self.donor()
        receipt = json.loads(donor.read_text())
        Path(receipt['checks'][0]['xml']).write_text(self.xml_text().replace('Input', 'Other'))
        self.assertEqual(self.resume(donor)[1], 1)  # Still a passing report, but not the one the run wrote.
        Path(receipt['checks'][0]['xml']).write_text(self.xml_text(failed=1))
        self.assertEqual(self.resume(donor)[1], 1)
        receipt['checks'][0]['xml_sha256'] = policy.file_hash(Path(receipt['checks'][0]['xml']))
        donor.write_text(json.dumps(receipt))
        self.assertEqual(self.resume(donor)[1], 1)  # Rehashed evidence is judged again and still fails.
        receipt['checks'][0]['passed'] = False
        donor.write_text(json.dumps(receipt))
        self.assertEqual(self.resume(donor)[1], 1)
        del receipt['receipt_format']
        donor.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, 'legacy'):
            self.resume(donor)

    def test_malformed_donor_selection_is_refused_not_crashed(self):
        donor = self.donor()
        receipt = json.loads(donor.read_text())
        for skips in [['MM8Menus.Input'], 5, [{'test': ['MM8Menus.Input']}]]:
            receipt['checks'][0]['selection']['expected_skips'] = skips
            donor.write_text(json.dumps(receipt))
            self.assertEqual(self.resume(donor)[1], 1, skips)

    def test_changed_full_suite_filter_reruns(self):
        value = plan()
        value['checks'] = [game('mm8', full=True)]
        donor = self.donor(value)
        with patch.dict(policy.FULL_FILTERS, {'mm8': 'MM8Other*.*'}):
            self.assertEqual(self.resume(donor, value)[1], 1)
        self.assertEqual(self.resume(donor, value)[1], 0)

    def test_reuse_fills_only_matching_checks_and_cannot_hide_later_ones(self):
        donor = self.donor()
        value = plan()
        value['checks'].append(game('mm8', 'MM8Menus.Input'))
        with self.assertRaisesRegex(ValueError, 'unacceptable'):
            self.resume(donor, value, [self.xml_text(failed=1)])
        receipt = json.loads(sorted(Path(self.temp.name).glob('resume-*.json'))[-1].read_text())
        self.assertFalse(receipt['passed'])
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertFalse(receipt['checks'][1]['passed'])

    def test_failed_receipt_donates_its_passed_checks(self):
        value = plan()
        value['checks'].append(game('mm8', 'MM8Menus.Input'))
        with self.assertRaises(ValueError):
            self.donor(value, [self.xml_text(), self.xml_text(failed=1)])
        donor = sorted(Path(self.temp.name).glob('donor-*.json'))[-1]
        receipt, launches = self.resume(donor, value)
        self.assertEqual(launches, 1)
        self.assertTrue(receipt['passed'])

    def test_receipts_cannot_be_written_to_public_source(self):
        args = self.args()
        args.receipt = self.root / 'receipt.json'
        with self.assertRaisesRegex(ValueError, 'ignored private'):
            policy.run_checks(self.root, plan(), args, policy.fingerprint(self.root, 'HEAD'))

    def test_existing_receipt_cannot_be_overwritten(self):
        args = self.args()
        args.receipt.write_text('retained')
        with self.assertRaisesRegex(ValueError, 'overwriting'):
            policy.run_checks(self.root, plan(), args, policy.fingerprint(self.root, 'HEAD'))
        self.assertEqual(args.receipt.read_text(), 'retained')

    def test_cli_validates_then_refuses_broad_run_before_launch(self):
        tools = self.root / 'tools'
        tools.mkdir()
        script = tools / 'test_policy.py'
        script.write_text((ROOT / 'tools/test_policy.py').read_text())
        path = Path(self.temp.name) / 'plan.json'
        value = plan()
        value['checks'] = []
        path.write_text(json.dumps(value))
        command = [sys.executable, '-B', str(script), '--plan', str(path)]
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        receipt = Path(self.temp.name) / 'never-run.json'
        value['checks'] = [{'kind': 'unit', 'full': True, 'reason': 'Routine full suite'}]
        path.write_text(json.dumps(value))
        result = subprocess.run(command + ['--run', '--receipt', str(receipt)], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('full suites are forbidden', result.stderr)
        self.assertFalse(receipt.exists())


class SerialShardTests(unittest.TestCase):
    # Reuse the ordinary temporary Git repository, not the implementation's shard helpers.
    def setUp(self):
        EvidenceTests.setUp(self)
        self.fixture_file = self.root / 'test/Bin/GameTest/GameTests_MM8SerialShardFixture.cpp'
        self.fixture_file.parent.mkdir(parents=True)
        self.fixture_file.write_text('// Independent fake-binary inventory.\n')
        subprocess.run(['git', '-C', str(self.root), 'add', '.'], check=True)
        subprocess.run(['git', '-C', str(self.root), '-c', 'user.name=Policy Test', '-c', 'user.email=policy@example.invalid',
                        '-c', 'commit.gpgsign=false', 'commit', '-qm', 'shard fixture'], check=True)
        self.args = EvidenceTests.args(self)
        self.args.mm6_data = self.args.mm7_data = str(self.data)  # The full unit suite reads every title's data.
        self.control = Path(self.temp.name) / 'stub-control.json'
        self.trace = Path(self.temp.name) / 'stub-calls.jsonl'
        self.control.write_text('{}')
        script = r'''
import json
import os
import os
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

home = Path(__file__).parent
control = json.loads((home / 'stub-control.json').read_text())
listing = '--gtest_list_tests' in sys.argv
is_game = '--game' in sys.argv
index = int(os.environ['GTEST_SHARD_INDEX']) if 'GTEST_SHARD_INDEX' in os.environ else None
count = int(os.environ['GTEST_TOTAL_SHARDS']) if 'GTEST_TOTAL_SHARDS' in os.environ else None
call = {'listing': listing, 'game': is_game, 'index': index, 'count': count,
        'gtest_env': {k: v for k, v in os.environ.items() if k.startswith('GTEST_')}, 'argv': sys.argv[1:]}
with (home / 'stub-calls.jsonl').open('a') as output:
    output.write(json.dumps(call) + '\n')
xml = Path(next(a.split('xml:', 1)[1] for a in sys.argv if a.startswith('--gtest_output=')))
mode = control.get('mode', '')
if is_game and not listing and index == 1 and mode == 'child-fails':
    sys.exit(7)
# Literal inventory and partitions are independent of policy.discovery_names/shard_counts.
regular = ['First', 'Second', 'Gated', 'Fourth', 'Fifth', 'GatedAgain']
partitions = {0: ['First', 'Fourth'], 1: ['Second', 'Fifth'], 2: ['Gated', 'GatedAgain']}
if not is_game:
    selected = ['UnitInput']
    suite_name = 'PolicyUnitFixture'
elif listing:
    selected = regular + ['DISABLED_Render/0']
    suite_name = 'MM8SerialShard'
    if mode == 'duplicate-discovery':
        selected.append('First')
else:
    if index is not None and count != 3:
        sys.exit(8)
    selected = list(regular if index is None else partitions[index])
    suite_name = 'MM8SerialShard'
    if index == 0 and mode == 'duplicate-case':
        selected.append('First')
    if index == 1 and mode == 'missing-case':
        selected.remove('Fifth')
    if index == 1 and mode == 'wrong-index':
        selected = ['First', 'Fourth']
    if index == 0 and mode == 'reordered-cases':
        selected.reverse()
# Native runtime XML can retain disabled suppressed nodes on their assigned shard.
if is_game and not listing and index in (None, 0):
    selected.append('DISABLED_Render/0')
report = ET.Element('testsuites', tests='999')  # A list XML root count includes other registered titles in real GTest.
suite = ET.SubElement(report, 'testsuite', name=suite_name, tests=str(len(selected)), failures='0', errors='0', skipped='0')
skips = 0
for name in selected:
    attrs = {'name': name, 'file': @SOURCE@, 'line': '1'}
    if not listing:
        disabled = name.startswith('DISABLED_')
        attrs.update(status='notrun' if disabled else 'run', result='suppressed' if disabled else 'completed')
        if mode == 'regular-notrun' and index == 0 and name == 'First':
            attrs.update(status='notrun', result='suppressed')
        if mode == 'disabled-runs' and disabled:
            attrs.update(status='run', result='completed')
    case = ET.SubElement(suite, 'testcase', **attrs)
    if not listing and name in ('Gated', 'GatedAgain'):
        case.set('result', 'skipped')
        ET.SubElement(case, 'skipped', message=@SOURCE@ + ':1\nNeeds fixture option')
        skips += 1
suite.set('skipped', str(skips))
if is_game and (listing or index in (None, 0)):
    other = ET.SubElement(report, 'testsuite', name='MM8SerialShard/DISABLED_Hidden', tests='1', failures='0', errors='0', skipped='0')
    attrs = {'name': 'Capture', 'file': @SOURCE@, 'line': '1'}
    if not listing:
        attrs.update(status='notrun', result='suppressed')
    ET.SubElement(other, 'testcase', **attrs)
ET.ElementTree(report).write(xml, encoding='utf-8', xml_declaration=True)
'''.replace('@SOURCE@', repr(str(self.fixture_file)))
        self.args.game_binary.write_text('#!' + sys.executable + '\n' + script)
        self.args.game_binary.chmod(0o700)
        self.regular = ['MM8SerialShard.' + n for n in ('First', 'Second', 'Gated', 'Fourth', 'Fifth', 'GatedAgain')]
        self.skips = ['MM8SerialShard.Gated', 'MM8SerialShard.GatedAgain']

    def shard_plan(self):
        value = plan()
        value.update(boundary='checkpoint', reason='Bound full regular-suite process retention', checks=[
            {'kind': 'unit', 'full': True, 'reason': 'Integration units'},
            dict(game('mm8', full=True), shards=3, expected_skips=[
                {'test': n, 'reason': 'Fixture option intentionally disabled', 'trigger': 'Enable fixture option'} for n in self.skips])])
        return value

    def calls(self):
        return [json.loads(line) for line in self.trace.read_text().splitlines()] if self.trace.exists() else []

    def run_round(self, name, value=None, donors=()):
        self.args.receipt = Path(self.temp.name) / (name + '.json')
        policy.run_checks(self.root, value or self.shard_plan(), self.args, policy.fingerprint(self.root, 'HEAD'), (), donors)
        return json.loads(self.args.receipt.read_text())

    def test_valid_full_game_sharding_is_only_a_checkpoint_or_final_option(self):
        value = self.shard_plan()
        paths = ['src/Engine/MM8/MM8Menu.cpp']
        self.assertEqual(policy.validate(value, paths)[0], [])
        value['boundary'] = 'final'
        self.assertEqual(policy.validate(value, paths)[0], [])
        bad = [True, False, 0, 1, -1, 65, 3.0, '3', None]
        for count in bad:
            with self.subTest(shards=count):
                value = self.shard_plan()
                value['checks'][1]['shards'] = count
                self.assertTrue(policy.validate(value, paths)[0])
        for case in ('focused', 'unit', 'batch'):
            with self.subTest(selection=case):
                value = self.shard_plan()
                if case == 'focused':
                    value['checks'][1].pop('full')
                    value['checks'][1].pop('expected_skips')
                    value['checks'][1]['filter'] = 'MM8SerialShard.*'
                elif case == 'unit':
                    value['checks'][0]['shards'] = 3
                else:
                    value['boundary'] = 'batch'
                self.assertTrue(policy.validate(value, paths)[0])

    def test_discovery_and_three_serial_children_cover_exact_regular_inventory(self):
        with patch.dict('os.environ', {'GTEST_TOTAL_SHARDS': '91', 'GTEST_SHARD_INDEX': '90', 'GTEST_SHUFFLE': '1',
                                     'GTEST_ALSO_RUN_DISABLED_TESTS': '1', 'GTEST_FILTER': 'Wrong.*'}):
            receipt = self.run_round('positive')
        self.assertTrue(receipt['passed'])
        self.assertEqual(receipt['verdict'], 'passed-with-declared-conditional-skips')
        entry = receipt['checks'][1]
        self.assertEqual(entry['counts']['tests'], 4)
        self.assertEqual(entry['counts']['executed'], [self.regular[i] for i in (0, 1, 3, 4)])
        self.assertEqual(entry['counts']['skipped'], self.skips)
        self.assertEqual([s['test'] for s in receipt['deferred']], self.skips)
        self.assertEqual(entry['sharding']['tests'], self.regular)
        calls = self.calls()
        self.assertEqual([(c['game'], c['listing'], c['index'], c['count']) for c in calls],
                         [(False, False, None, None), (True, True, None, None),
                          (True, False, 0, 3), (True, False, 1, 3), (True, False, 2, 3)])
        for c in calls:
            self.assertNotIn('GTEST_SHUFFLE', c['gtest_env'])
            self.assertIn('--gtest_repeat=1', c['argv'])
            self.assertIn('--gtest_also_run_disabled_tests=0', c['argv'])
        assignments = [['MM8SerialShard.First', 'MM8SerialShard.Fourth'],
                       ['MM8SerialShard.Second', 'MM8SerialShard.Fifth'], self.skips]
        for descriptor, expected in zip(entry['sharding']['phases'], assignments):
            phase = json.loads(Path(descriptor['receipt']).read_text())
            self.assertTrue(phase['passed'])
            self.assertEqual(phase['expected_tests'], expected)
        last = json.loads(Path(entry['sharding']['phases'][2]['receipt']).read_text())
        self.assertEqual(last['counts']['tests'], 0)  # All-skipped phase is valid only in this complete selection.
        self.assertEqual(last['counts']['skipped'], self.skips)

    def test_bad_discovery_or_child_output_never_accepts_partial_coverage(self):
        for mode in ('duplicate-discovery', 'duplicate-case', 'missing-case', 'wrong-index',
                     'regular-notrun', 'disabled-runs', 'child-fails', 'reordered-cases'):
            with self.subTest(mode=mode):
                self.control.write_text(json.dumps({'mode': mode}))
                with self.assertRaises(ValueError):
                    self.run_round('bad-' + mode)
                receipt = json.loads(self.args.receipt.read_text())
                self.assertFalse(receipt['passed'])
                self.assertFalse(receipt['checks'][1]['passed'])
                self.assertTrue(receipt['checks'][0]['passed'])

    def test_complete_sharded_receipt_reuses_every_phase_without_relaunch(self):
        self.run_round('donor')
        donor = self.args.receipt
        before = len(self.calls())
        receipt = self.run_round('reused', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertEqual(len(self.calls()), before)
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertIn('reused_from', receipt['checks'][1])
        self.assertEqual(receipt['checks'][1]['sharding']['tests'], self.regular)

    def test_changed_phase_proof_refuses_donation_but_keeps_unchanged_unit_evidence(self):
        self.run_round('donor')
        donor = self.args.receipt
        proof = json.loads(donor.read_text())
        descriptor = proof['checks'][1]['sharding']['phases'][0]
        phase_path = Path(descriptor['receipt'])
        phase_path.write_text(phase_path.read_text() + ' ')
        before = len(self.calls())
        receipt = self.run_round('phase-hash-changed', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertNotIn('reused_from', receipt['checks'][1])
        self.assertEqual(len(self.calls()) - before, 4)

        # Even consistently rehashed metadata must still match the independent manifest/assignment.
        phase = json.loads(phase_path.read_text())
        phase['expected_tests'] = ['MM8SerialShard.Second', 'MM8SerialShard.Fifth']
        phase_path.write_text(json.dumps(phase))
        descriptor['receipt_sha256'] = hashlib.sha256(phase_path.read_bytes()).hexdigest()
        donor.write_text(json.dumps(proof))
        before = len(self.calls())
        receipt = self.run_round('phase-assignment-changed', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertNotIn('reused_from', receipt['checks'][1])
        self.assertEqual(len(self.calls()) - before, 4)

    def test_failed_aggregate_and_standalone_phase_cannot_donate_partial_game_passes(self):
        self.control.write_text(json.dumps({'mode': 'child-fails'}))
        with self.assertRaises(ValueError):
            self.run_round('failed')
        donor = self.args.receipt
        proof = json.loads(donor.read_text())
        phase = Path(proof['checks'][1]['sharding']['phases'][0]['receipt'])
        self.control.write_text('{}')
        before = len(self.calls())
        receipt = self.run_round('restart', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertNotIn('reused_from', receipt['checks'][1])
        self.assertEqual(len(self.calls()) - before, 4)
        with self.assertRaises(ValueError):
            self.run_round('phase-only-donor', donors=[phase])

    def test_existing_unsharded_receipts_stay_reusable_without_discovery(self):
        value = self.shard_plan()
        value['checks'][1].pop('shards')
        receipt = self.run_round('unsharded-donor', value)
        donor = self.args.receipt
        self.assertNotIn('sharding', receipt['checks'][1])
        before = len(self.calls())
        receipt = self.run_round('unsharded-resume', value, [donor])
        self.assertTrue(receipt['passed'])
        self.assertEqual(len(self.calls()), before)
        self.assertIn('reused_from', receipt['checks'][1])
        self.assertFalse(any(c['listing'] for c in self.calls()))


class ParallelSchedulerTests(unittest.TestCase):
    # The executable fixture emits literal GTest inventories; no scheduler helper computes expected coverage.
    shard_plan = SerialShardTests.shard_plan
    calls = SerialShardTests.calls

    def setUp(self):
        SerialShardTests.setUp(self)
        self.args.jobs = 2
        self.timeline = Path(self.temp.name) / 'stub-timeline.jsonl'
        script = self.args.game_binary.read_text()
        script = script.replace('import json\n', 'import json\nimport time\nimport signal\n', 1)
        insertion = r'''
def timeline(event):
    with (home / 'stub-timeline.jsonl').open('a') as stream:
        stream.write(json.dumps({'event': event, 'pid': os.getpid(), 'time': time.monotonic(),
                                 'game': is_game, 'listing': listing, 'index': index,
                                 'title': sys.argv[sys.argv.index('--game') + 1] if is_game else None}) + '\n')
timeline('start')
if is_game and not listing and index == 0 and control.get('ignore_term_zero'):
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    time.sleep(10)
if is_game and control.get('receipt'):
    checkpoint = json.loads(Path(control['receipt']).read_text())
    if checkpoint['status'] != 'running' or not checkpoint['checks'][0]['passed']:
        sys.exit(19)
if is_game and not listing and index in (0, 1) and control.get('barrier'):
    (home / ('started-' + str(index))).touch()
    deadline = time.monotonic() + 3
    while not (home / ('started-' + str(1 - index))).exists():
        if time.monotonic() > deadline:
            sys.exit(17)
        time.sleep(0.01)
    if index == 0:
        while not (home / 'finished-one').exists():
            if time.monotonic() > deadline:
                sys.exit(18)
            time.sleep(0.01)
        time.sleep(0.1)
    else:
        (home / 'finished-one').touch()
elif not listing:
    time.sleep(0.1)
if is_game and not listing and index == 0 and control.get('mutation'):
    Path(control['mutation_path']).write_text('changed by real fake child\n')
'''
        script = script.replace("call = {'listing': listing", insertion + "\ncall = {'listing': listing", 1)
        # A shared-plan control supplies independent actual baseline names, regardless of scheduler selection matching.
        insertion = r'''
if is_game and sys.argv[sys.argv.index('--game') + 1] == 'mm7':
    report = ET.Element('testsuites')
    for suite_name, case_name in [('Prs', 'Pr2354'), ('Prs', 'Pr2956'), ('Issues', 'Issue840')]:
        suite = ET.SubElement(report, 'testsuite', name=suite_name, tests='1', failures='0', errors='0', skipped='0')
        ET.SubElement(suite, 'testcase', name=case_name, status='run', result='completed')
'''
        script = script.replace("ET.ElementTree(report).write(xml, encoding='utf-8', xml_declaration=True)",
                                insertion + "\nET.ElementTree(report).write(xml, encoding='utf-8', xml_declaration=True)\ntimeline('end')")
        self.args.game_binary.write_text(script)

    def events(self):
        return [json.loads(line) for line in self.timeline.read_text().splitlines()] if self.timeline.exists() else []

    def run_parallel(self, label, value=None, donors=(), memory=60, paths=()):
        self.args.receipt = Path(self.temp.name) / (label + '.json')
        control = json.loads(self.control.read_text())
        if self.args.jobs == 2:
            control['receipt'] = str(self.args.receipt)
        else:
            control.pop('receipt', None)
        self.control.write_text(json.dumps(control))
        with patch.object(policy, 'parallel_resources', return_value={'free_gib': 20, 'memory_free_percent': memory, 'pressure': 1}):
            policy.run_checks(self.root, value or self.shard_plan(), self.args, policy.fingerprint(self.root, 'HEAD'), paths, donors)
        return json.loads(self.args.receipt.read_text())

    def test_two_same_title_shards_overlap_but_units_are_exclusive_and_aggregate_stays_ordered(self):
        self.control.write_text(json.dumps({'barrier': True}))
        receipt = self.run_parallel('parallel')
        self.assertTrue(receipt['passed'])
        active, peak = {}, 0
        for event in sorted(self.events(), key=lambda e: e['time']):
            if event['event'] == 'start':
                self.assertFalse(active and (not event['game'] or any(not e['game'] for e in active.values())))
                active[event['pid']] = event
                peak = max(peak, len(active))
            else:
                active.pop(event['pid'])
        self.assertEqual(peak, 2)
        self.assertFalse(active)
        phases = receipt['checks'][1]['sharding']['phases']
        self.assertEqual([json.loads(Path(p['receipt']).read_text())['shard_index'] for p in phases], [0, 1, 2])
        self.assertEqual(receipt['checks'][1]['counts']['tests'], 4)
        self.assertEqual(receipt['checks'][1]['counts']['skipped'], self.skips)
        self.assertTrue(receipt['checks'][0]['passed'])
        self.assertEqual(receipt['status'], 'passed')

    def test_second_slot_waits_below_fifty_percent_and_completes_serially(self):
        receipt = self.run_parallel('fallback', memory=45)
        active, peak = set(), 0
        for event in sorted(self.events(), key=lambda e: e['time']):
            if event['event'] == 'start':
                active.add(event['pid'])
                peak = max(peak, len(active))
            else:
                active.remove(event['pid'])
        self.assertTrue(receipt['passed'])
        self.assertEqual(peak, 1)

    def test_full_mm7_baseline_selection_finishes_before_any_mm8_discovery(self):
        value = self.shard_plan()
        value.update(shared_reason='Explicit shared runtime dependency')
        value['checks'] += [game('mm7', full=True), dict(game('mm6', full=True), expected_skips=value['checks'][1]['expected_skips'])]
        self.assertEqual(policy.validate(value, ['src/Engine/MM8/MM8Menu.cpp'])[0], [])
        receipt = self.run_parallel('baseline', value)
        events = self.events()
        mm7_end = max(e['time'] for e in events if e['game'] and e['title'] == 'mm7' and e['event'] == 'end')
        mm8_start = min(e['time'] for e in events if e['game'] and e['title'] == 'mm8' and e['event'] == 'start')
        self.assertLess(mm7_end, mm8_start)
        self.assertEqual(receipt['scheduling']['baseline_checks'], [3])

    def test_failure_retains_completed_unit_donor_and_never_donates_partial_game(self):
        self.control.write_text(json.dumps({'mode': 'child-fails'}))
        with self.assertRaises(ValueError):
            self.run_parallel('failure')
        donor = self.args.receipt
        failed = json.loads(donor.read_text())
        self.assertFalse(failed['passed'])
        self.assertEqual(failed['status'], 'failed')
        self.assertTrue(failed['checks'][0]['passed'])
        self.assertFalse(failed['checks'][1]['passed'])
        for phase in failed['scheduling']['processes']:
            self.assertIn('returncode', phase)
        self.control.write_text('{}')
        before = len(self.calls())
        receipt = self.run_parallel('resumed', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertIn('reused_from', receipt['checks'][0])
        self.assertNotIn('reused_from', receipt['checks'][1])
        self.assertTrue(all(c['game'] for c in self.calls()[before:]))

    def test_parallel_receipt_reuses_serially_and_running_donors_are_refused(self):
        receipt = self.run_parallel('donor')
        donor = self.args.receipt
        before = len(self.calls())
        self.args.jobs = 1
        self.args.receipt = Path(self.temp.name) / 'serial-reuse.json'
        policy.run_checks(self.root, self.shard_plan(), self.args, policy.fingerprint(self.root, 'HEAD'), (), [donor])
        reused = json.loads(self.args.receipt.read_text())
        self.assertTrue(reused['passed'])
        self.assertEqual(len(self.calls()), before)
        receipt['status'] = 'running'
        changed = Path(self.temp.name) / 'running.json'
        changed.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, 'still running'):
            policy.load_donors([changed])

    def test_disk_floor_refuses_without_starting_children(self):
        self.args.receipt = Path(self.temp.name) / 'disk-refused.json'
        with patch.object(policy, 'parallel_resources', return_value={'free_gib': 10.9, 'memory_free_percent': 60, 'pressure': 1}):
            with self.assertRaisesRegex(ValueError, 'resource floor'):
                policy.run_checks(self.root, self.shard_plan(), self.args, policy.fingerprint(self.root, 'HEAD'))
        self.assertFalse(self.calls())
        self.assertFalse(json.loads(self.args.receipt.read_text())['passed'])

    def test_game_source_mutation_refuses_and_preserves_unit_only(self):
        self.control.write_text(json.dumps({'mutation': 'source', 'mutation_path': str(self.source)}))
        with self.assertRaisesRegex(ValueError, 'changed during'):
            self.run_parallel('mutated')
        receipt = json.loads(self.args.receipt.read_text())
        self.assertFalse(receipt['passed'])
        self.assertTrue(receipt['checks'][0]['passed'])
        self.assertFalse(receipt['checks'][1]['passed'])


    def test_old_serial_donor_reuses_in_parallel_without_discovery_or_new_children(self):
        self.args.jobs = 1
        self.run_parallel('serial-donor')
        donor = self.args.receipt
        self.args.jobs = 2
        before = len(self.calls())
        receipt = self.run_parallel('parallel-reuse', donors=[donor])
        self.assertTrue(receipt['passed'])
        self.assertEqual(len(self.calls()), before)
        self.assertTrue(all('reused_from' in e for e in receipt['checks']))

    def test_unknown_path_setting_serializes_all_shards_of_that_selection(self):
        output = Path(self.temp.name) / 'declared-output'
        output.mkdir()
        value = self.shard_plan()
        value['checks'][1]['env'] = {'MM8_SHARED_OUTPUT': str(output)}
        receipt = self.run_parallel('write-path-exclusive', value)
        active, peak = set(), 0
        for event in sorted(self.events(), key=lambda e: e['time']):
            if event['event'] == 'start':
                active.add(event['pid'])
                peak = max(peak, len(active))
            else:
                active.remove(event['pid'])
        self.assertTrue(receipt['passed'])
        self.assertEqual(peak, 1)

    def test_cancelled_phase_write_failure_cannot_strand_a_term_ignoring_peer(self):
        self.control.write_text(json.dumps({'mode': 'child-fails', 'ignore_term_zero': True}))
        original_hash = policy.file_hash

        def fail_cancelled_log(path):
            if str(path).endswith('-shard-1.log'):
                raise OSError('injected full-disk phase publication failure')
            return original_hash(path)

        with patch.object(policy, 'file_hash', side_effect=fail_cancelled_log):
            with self.assertRaises(ValueError):
                self.run_parallel('cancel-write-failure')
        receipt = json.loads(self.args.receipt.read_text())
        self.assertFalse(receipt['passed'])
        self.assertEqual(receipt['status'], 'failed')
        self.assertTrue(receipt['cleanup_errors'])
        for process in receipt['scheduling']['processes']:
            self.assertIn('returncode', process)
            with self.assertRaises(ProcessLookupError):
                policy.os.kill(process['pid'], 0)

    @unittest.skipUnless(policy.os.name == 'posix', 'The owner-Mac coordinator lock uses POSIX flock')
    def test_other_process_cannot_start_a_second_regular_coordinator(self):
        # Hold the real common-repository lock in another process, then call the public entry point.
        code = r"""
import fcntl
from pathlib import Path
import sys
import time
with Path(sys.argv[1]).open('a') as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    Path(sys.argv[2]).touch()
    time.sleep(10)
"""
        common = Path(policy.os.fsdecode(policy.git(self.root, 'rev-parse', '--git-common-dir').strip()))
        if not common.is_absolute():
            common = self.root / common
        ready = Path(self.temp.name) / 'coordinator-held'
        process = subprocess.Popen([sys.executable, '-c', code, str(common / 'enroth-test-policy.lock'), str(ready)])
        try:
            import time
            deadline = time.monotonic() + 3
            while not ready.exists() and time.monotonic() < deadline:
                time.sleep(0.01)
            self.assertTrue(ready.exists())
            for jobs in (1, 2):
                self.args.jobs = jobs
                with self.assertRaisesRegex(ValueError, 'another regular test coordinator'):
                    self.run_parallel('blocked-' + str(jobs))
            self.assertFalse(self.calls())
        finally:
            process.terminate()
            process.wait(timeout=3)

    def test_binary_mutation_during_game_invalidates_the_whole_round(self):
        self.control.write_text(json.dumps({'mutation': 'binary', 'mutation_path': str(self.args.game_binary)}))
        with self.assertRaisesRegex(ValueError, 'changed during'):
            self.run_parallel('binary-mutated')
        receipt = json.loads(self.args.receipt.read_text())
        self.assertFalse(receipt['passed'])
        self.assertTrue(receipt['checks'][0]['passed'])
        self.assertFalse(receipt['checks'][1]['passed'])

    def test_data_mutation_during_game_invalidates_the_whole_round(self):
        payload = self.data / 'ordinary-data.bin'
        payload.write_text('before')
        self.control.write_text(json.dumps({'mutation': 'data', 'mutation_path': str(payload)}))
        with self.assertRaisesRegex(ValueError, 'changed during'):
            self.run_parallel('data-mutated')
        receipt = json.loads(self.args.receipt.read_text())
        self.assertFalse(receipt['passed'])
        self.assertTrue(receipt['checks'][0]['passed'])
        self.assertFalse(receipt['checks'][1]['passed'])

    def test_final_verdict_output_failure_cannot_publish_a_passed_receipt(self):
        ordinary_print = print

        def fail_verdict(*args, **kwargs):
            if args and str(args[0]).startswith('verdict:'):
                raise OSError('injected verdict output failure')
            return ordinary_print(*args, **kwargs)

        with patch('builtins.print', side_effect=fail_verdict):
            with self.assertRaisesRegex(ValueError, 'injected verdict output failure'):
                self.run_parallel('verdict-output-failed')
        receipt = json.loads(self.args.receipt.read_text())
        self.assertFalse(receipt['passed'])
        self.assertEqual(receipt['status'], 'failed')

class BinarySourceTests(unittest.TestCase):
    # A fake Ninja answers -t inputs, -t deps, -t query and -n from a JSON description next to its build tree.
    NINJA = r'''
import json, sys
from pathlib import Path
build, mode, tool = Path(sys.argv[2]), sys.argv[3], sys.argv[4]
spec = json.loads((build / 'fake-ninja.json').read_text())
if mode == '-f':
    print(f'ninja: Entering directory `{build}\'')
    for step in spec['pending']:
        print(step)
    if not spec['pending']:
        print('ninja: no work to do.')
elif tool == 'query':
    print('build.ninja:')
    print('  input: RERUN_CMAKE')
    for name in spec['manifest']:
        print('    | ' + name)
    print('  outputs:')
elif tool == 'inputs':
    sys.stdout.write(''.join(name + '\0' for name in spec['inputs']))
else:
    for obj, headers in spec['deps'].items():
        print(f'{obj}: #deps {len(headers)}, deps mtime 1 (VALID)')
        for header in headers:
            print('    ' + header)
        print()
'''

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name).resolve()
        self.root = self.checkout('repo')
        self.build = self.base / 'build'
        (self.build / 'test/Bin/UnitTest').mkdir(parents=True)
        self.ninja = self.base / 'fake-ninja'
        self.ninja.write_text('#!' + sys.executable + '\n' + self.NINJA)
        self.ninja.chmod(0o700)
        self.configure(self.root)
        self.spec = {
            'inputs': ['src/CMakeFiles/a.dir/a.cpp.o', str(self.root / 'src/a.cpp'), 'lib/libvendor.a'],
            'deps': {'src/CMakeFiles/a.dir/a.cpp.o': ['../repo/src/a.h', '/usr/include/stdio.h'],
                     'src/CMakeFiles/other.dir/b.cpp.o': [str(self.root / 'src/b.h')]},
            'manifest': [str(self.root / 'CMakeLists.txt'), 'CMakeFiles/cmake.verify_globs'],
            'pending': []}
        self.write_spec()
        (self.build / 'build.ninja').write_text('generated')
        self.binary = self.build / 'test/Bin/UnitTest/OpenEnroth_UnitTest'
        self.binary.write_text('linked')
        self.age(self.root / 'src', 100)
        self.age(self.root, 100)

    def checkout(self, name):
        root = self.base / name
        (root / 'src').mkdir(parents=True)
        (root / 'CMakeLists.txt').write_text('add_executable(a src/a.cpp)\n')
        for file in ('a.cpp', 'a.h', 'b.h'):
            (root / 'src' / file).write_text(file + '\n')
        subprocess.run(['git', 'init', '-q', str(root)], check=True)
        subprocess.run(['git', '-C', str(root), 'add', '.'], check=True)
        subprocess.run(['git', '-C', str(root), '-c', 'user.name=Policy Test', '-c', 'user.email=policy@example.invalid',
                        '-c', 'commit.gpgsign=false', 'commit', '-qm', 'fixture'], check=True)
        return root

    def configure(self, source, generator='Ninja'):
        (self.build / 'CMakeCache.txt').write_text(f'CMAKE_HOME_DIRECTORY:INTERNAL={source}\n'
                                                   f'CMAKE_GENERATOR:INTERNAL={generator}\n'
                                                   f'CMAKE_MAKE_PROGRAM:FILEPATH={self.ninja}\n')

    def write_spec(self):
        (self.build / 'fake-ninja.json').write_text(json.dumps(self.spec))

    def age(self, directory, seconds):
        for path in directory.iterdir():
            stamp = path.stat().st_mtime - seconds
            os.utime(path, (stamp, stamp))

    def newer_than(self, path, reference):
        # touch() can share a timestamp with a just-written binary on a fast Linux runner.
        stamp = reference.stat().st_mtime_ns + 1_000_000_000
        os.utime(path, ns=(stamp, stamp))

    def check(self, root=None):
        root = root or self.root
        REAL_CHECK_BINARY_SOURCE(root, self.binary.resolve(), policy.runtime_identity(root))

    def test_binary_built_after_its_sources_is_accepted(self):
        self.check()

    def test_binary_older_than_a_linked_source_or_header_is_refused(self):
        # A round whose build step was skipped ran the previous binary, and the receipt said it covered the new source.
        for name in ('a.cpp', 'a.h'):
            with self.subTest(source=name):
                self.newer_than(self.root / 'src' / name, self.binary)
                with self.assertRaisesRegex(ValueError, 'older than 1 of its source files, .*' + name):
                    self.check()
                self.age(self.root / 'src', 100)
        (self.root / 'src/b.h').touch()  # Belongs to another target.
        self.check()

    def test_deleted_source_or_header_is_refused(self):
        # A source file deleted after the build was left out of the comparison, and the old binary was accepted.
        for name in ('a.cpp', 'a.h'):
            with self.subTest(source=name):
                (self.root / 'src' / name).unlink()
                with self.assertRaisesRegex(ValueError, 'built from 1 files that no longer exist, .*' + name):
                    self.check()
                (self.root / 'src' / name).write_text(name + '\n')
                self.age(self.root / 'src', 100)
        self.check()

    def test_build_tree_that_cmake_would_regenerate_is_refused(self):
        # A test registered in CMake without rerunning it was missing from the binary, and the full run never noticed.
        (self.root / 'CMakeLists.txt').write_text('add_executable(a src/a.cpp src/b.cpp)\n')
        self.newer_than(self.root / 'CMakeLists.txt', self.build / 'build.ninja')
        with self.assertRaisesRegex(ValueError, 'older than 1 of the files CMake generates it from, .*CMakeLists.txt'):
            self.check()
        (self.root / 'CMakeLists.txt').unlink()
        with self.assertRaisesRegex(ValueError, 'configured from 1 files that no longer exist, .*CMakeLists.txt'):
            self.check()

    def test_binary_that_ninja_would_rebuild_is_refused(self):
        # Ninja planned to rebuild the binary for a reason the source times did not show, and the old binary was accepted.
        self.spec['pending'] = ['[1/2] Building CXX object src/CMakeFiles/a.dir/a.cpp.o', '[2/2] Linking CXX executable']
        self.write_spec()
        with self.assertRaisesRegex(ValueError, 'ninja would still rebuild .*, starting with \\[1/2\\] Building'):
            self.check()

    def test_binary_configured_from_another_checkout_needs_the_same_source(self):
        other = self.checkout('other')
        self.age(other / 'src', 100)
        self.configure(other)
        self.check()
        (other / 'src/a.h').write_text('changed\n')
        with self.assertRaisesRegex(ValueError, 'holds different source'):
            self.check()

    def test_binary_without_a_ninja_build_tree_is_refused(self):
        self.configure(self.root, 'Unix Makefiles')
        with self.assertRaisesRegex(ValueError, 'Only a Ninja build'):
            self.check()
        (self.build / 'CMakeCache.txt').unlink()
        with self.assertRaisesRegex(ValueError, 'not inside a CMake build tree'):
            self.check()

    def test_runner_refuses_a_stale_binary_before_launching(self):
        self.newer_than(self.root / 'src/a.h', self.binary)
        args = argparse.Namespace(receipt=self.base / 'receipt.json', game_binary=self.binary, unit_binary=self.binary,
                                  mm6_data=None, mm7_data=None, mm8_data=None, jobs=1)
        value = {'base': 'HEAD', 'title': 'mm8', 'boundary': 'batch', 'steps': ['Fix'], 'early_reason': 'Short',
                 'checks': [{'kind': 'unit', 'filter': 'MM8Menus.*', 'reason': 'Changed input'}]}
        with patch.object(policy, 'check_binary_source', REAL_CHECK_BINARY_SOURCE), \
                self.assertRaisesRegex(ValueError, 'older than'):
            policy.run_checks(self.root, value, args, policy.fingerprint(self.root, 'HEAD'))
        self.assertEqual(self.binary.read_text(), 'linked')
        self.assertFalse(json.loads(args.receipt.read_text())['passed'])


REAL_CHECK_BINARY_SOURCE = policy.check_binary_source


def setUpModule():
    # Runner fixtures use stand-in binaries outside any build tree. BinarySourceTests calls the real check.
    patcher = patch.object(policy, 'check_binary_source')
    patcher.start()
    unittest.addModuleCleanup(patcher.stop)


if __name__ == '__main__':
    unittest.main()
