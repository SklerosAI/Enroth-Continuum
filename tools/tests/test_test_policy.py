#!/usr/bin/env python3
"""Exercise policy refusals and receipt handling without game data or a build."""

import argparse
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
        for name in ['AGENTS.md', '.claude/CLAUDE.md']:
            text = (ROOT / name).read_text()
            self.assertIn('tools/test_policy.py', text)
            self.assertIn('MUST', text)
            self.assertNotIn('You *MUST* always run tests after your changes.', text)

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
        binary.write_text('fixture binary')
        return argparse.Namespace(receipt=Path(self.temp.name) / 'receipt.json', game_binary=binary, unit_binary=binary,
                                  mm8_data=str(self.root))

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
            with self.assertRaisesRegex(ValueError, 'matched no executed'):
                policy.run_checks(self.root, value, args, before)
        self.assertFalse(json.loads(args.receipt.read_text())['passed'])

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


if __name__ == '__main__':
    unittest.main()
