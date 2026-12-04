#!/usr/bin/env python3
"""Exercise policy refusals and receipt handling without game data or a build."""

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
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
            Path(path).write_text(queue.pop(0))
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
        self.control = Path(self.temp.name) / 'stub-control.json'
        self.trace = Path(self.temp.name) / 'stub-calls.jsonl'
        self.control.write_text('{}')
        script = r'''
import json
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


if __name__ == '__main__':
    unittest.main()
