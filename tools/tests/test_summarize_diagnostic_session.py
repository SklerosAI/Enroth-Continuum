import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import summarize_diagnostic_session as summary


class DiagnosticSessionSummaryTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='diagnostic-summary-test-')
        self.addCleanup(temp.cleanup)
        self.session = Path(temp.name)
        (self.session / '.enroth-recording-session').write_bytes(summary.MARKER)
        (self.session / 'engine-diagnostics').mkdir()
        (self.session / 'supervisor-diagnostics').mkdir()
        self.write_json('process.json', schema='enroth-recorded-process-v1', realgame_pid=1234, build='mm8',
                        started_monotonic_ns=100 * 10**9, executable_sha256='a' * 64,
                        buildsource={'commit': 'b' * 40}, profile='private-profile')

    def write_json(self, file, **fields):
        (self.session / file).write_text(json.dumps(fields))

    def write_final(self, returncode, signum, complete):
        self.write_json('status.json', schema='enroth-diagnostic-supervisor-v1', state='final',
                        recording_state='complete' if complete else 'incomplete',
                        engine=dict(state='stopped' if complete else 'active', complete=complete,
                                    accepted_sequence=10, written_sequence=10, first_gap_sequence=0, queued_bytes=0),
                        child_exit={'returncode': returncode, 'signal': signum, 'ended_monotonic_ns': 301 * 10**9})

    def write_chunk(self, journal, index, rows):
        name = f'chunk-{index:012d}.jsonl' if journal == 'supervisor' else f'chunk-{index}.jsonl'
        path = self.session / f'{journal}-diagnostics' / name
        path.write_text(''.join(json.dumps(row) + '\n' for row in rows))
        return path

    def test_aggregates_retained_rows_and_matches_clean_exit(self):
        self.write_final(0, None, complete=True)
        for bucket in (8, 9, 10):
            self.write_chunk('engine', bucket, [
                {'schema': 'enroth-rolling-diagnostics-v1', 'bucket': bucket},
                {'kind': 'frame', 'data': {'interval_us': 1000 * bucket, 'present_us': 100 * bucket}},
                {'kind': 'gui_texts', 'data': {'texts': ['private text']}},
                {'kind': 'baseline', 'source': {'kind': 'frame', 'data': {'interval_us': 1, 'present_us': 1}}},
            ])
        self.write_chunk('supervisor', 1, [
            {'kind': 'process-sample', 'pid': 1234, 'cpu_rss': '17.5 5120'},
            {'kind': 'process-sample', 'pid': 2345, 'cpu_rss': '99.0 30000'},
        ])
        self.write_chunk('supervisor', 2, [
            {'kind': 'process-sample', 'pid': 1234, 'cpu_rss': '28.5 8192'},
            {'kind': 'process-sample', 'pid': 1234, 'cpu_rss': ''},
        ])
        self.write_chunk('supervisor', 3, [{'kind': 'process-exit', 'returncode': 0, 'signal': None}])

        result = summary.summarize(self.session)
        self.assertTrue(result['collector_exit_matches'])
        self.assertTrue(result['complete'])
        self.assertTrue(result['engine_stopped_cleanly'])
        self.assertTrue(result['ran_at_least_180_seconds'])
        self.assertEqual(result['engine']['buckets'], [8, 9, 10])
        self.assertTrue(result['engine']['within_retention_limit'])
        self.assertTrue(result['supervisor']['within_retention_limit'])
        self.assertEqual(result['frame_interval_us'], dict(samples=3, min=8000, median=9000, p95=10000, max=10000))
        self.assertEqual(result['present_us']['p95'], 1000)
        self.assertEqual(result['rss_kib'], dict(samples=2, min=5120, median=6656, p95=8192, max=8192))
        self.assertEqual(result['cpu_percent']['median'], 23.0)
        self.assertEqual(result['engine']['counts']['gui_texts'], 3)
        self.assertNotIn('private', json.dumps(result))

    def test_fatal_exit_with_partial_line_and_overretention_stays_visible(self):
        self.write_final(-6, 6, complete=False)
        for index in range(4):
            self.write_chunk('supervisor', index, [])
        self.write_chunk('supervisor', 3, [{'kind': 'process-exit', 'returncode': -6, 'signal': 6}])
        chunk = self.write_chunk('engine', 0, [])
        chunk.write_bytes(b'{"unfinished"')

        result = summary.summarize(self.session)
        self.assertTrue(result['finalized'])
        self.assertFalse(result['complete'])
        self.assertFalse(result['engine_stopped_cleanly'])
        self.assertTrue(result['collector_exit_matches'])
        self.assertEqual(result['signal'], 6)
        self.assertFalse(result['supervisor']['within_retention_limit'])
        self.assertEqual(result['engine']['partial_lines'], 1)
        self.assertEqual(result['frame_interval_us']['samples'], 0)

        self.write_chunk('supervisor', 3, [{'kind': 'process-exit', 'returncode': 0, 'signal': None}])
        self.assertFalse(summary.summarize(self.session)['collector_exit_matches'])

    def test_active_session_has_no_exit_and_missing_engine_is_explicit(self):
        self.write_json('status.json', schema='enroth-diagnostic-supervisor-v1', state='active',
                        recording_state='active', child_exit=None)
        (self.session / 'engine-diagnostics').rmdir()
        self.write_chunk('supervisor', 0, [])
        result = summary.summarize(self.session)
        self.assertFalse(result['finalized'])
        self.assertFalse(result['collector_exit_matches'])
        self.assertIsNone(result['engine'])


if __name__ == '__main__':
    unittest.main()
