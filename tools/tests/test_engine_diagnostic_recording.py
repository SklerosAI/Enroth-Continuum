#!/usr/bin/env python3
"""Synthetic supervisor checks; no game, screen recorder or proprietary data."""
import base64
import contextlib
import io
import importlib.util
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from types import SimpleNamespace
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[1] / 'engine_diagnostic_recording.py'
spec = importlib.util.spec_from_file_location('diagnostics', SCRIPT)
recording = importlib.util.module_from_spec(spec)
spec.loader.exec_module(recording)


class SupervisorTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='engine-supervisor-test-')
        self.root = Path(self.temp.name).resolve()
        self.session = self.root / 'session'
        self.session.mkdir(mode=0o700)
        marker = self.session / '.enroth-recording-session'
        marker.write_bytes(recording.MARKER)
        marker.chmod(0o600)
        self.profile = self.root / 'profile'
        self.profile.mkdir()
        (self.profile / 'owner-save.ec6').write_bytes(b'unchanged owner bytes')
        self.app = self.root / 'Atlas.app'
        self.helper = self.app / 'Contents/Helpers/MM6.app/Contents/MacOS/MM6'
        self.helper.parent.mkdir(parents=True)
        self.process = None
        self.owned_child = None
        self.original_signals = {sig: signal.getsignal(sig) for sig in (signal.SIGPIPE, signal.SIGTERM, signal.SIGINT)}

    def tearDown(self):
        if self.process and self.process.poll() is None:
            self.process.kill()
            self.process.wait(timeout=5)
        if self.owned_child:
            pid = self.owned_child['realgame_pid']
            command = subprocess.run(['/bin/ps', '-p', str(pid), '-o', 'command='], capture_output=True, text=True)
            identity = recording.process_identity(pid)
            expected_start = self.owned_child['startidentity'].get('lstart')
            # Only this test's exact unique helper, never a PID chosen without identity evidence.
            if str(self.helper) in command.stdout and (not expected_start or identity.get('lstart') == expected_start):
                try:
                    os.kill(pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
        for sig, handler in self.original_signals.items():
            signal.signal(sig, handler)
        self.temp.cleanup()

    def helper_source(self, text):
        self.helper.parent.mkdir(parents=True, exist_ok=True)
        self.helper.write_text('#!' + sys.executable + '\n' + text)
        self.helper.chmod(0o700)

    def command(self, *arguments):
        return [sys.executable, '-B', str(SCRIPT), 'run', '--session', str(self.session),
                '--build', getattr(self, 'build', 'mm6'), '--profile', str(self.profile), '--app', str(self.app),
                '--helper', str(self.helper), '--min-free-mib', '128',
                '--expected-volume-id', str(self.session.stat().st_dev), '--', *arguments]

    def run_helper(self, text, *arguments):
        self.helper_source(text)
        result = subprocess.run(self.command(*arguments), capture_output=True, timeout=10)
        self.assertEqual((self.profile / 'owner-save.ec6').read_bytes(), b'unchanged owner bytes')
        return result

    def records(self):
        return [json.loads(line) for p in sorted((self.session / 'supervisor-diagnostics').glob('*.jsonl'))
                for line in p.read_text().splitlines()]

    def test_first_output_both_streams_binary_and_environment(self):
        result = self.run_helper("""import os, pathlib, json
p=pathlib.Path(os.environ['ENROTH_RECORDING_PATH'])
assert json.loads((p/'status.json').read_text())['state']=='active'
assert json.loads((p/'diagnostic-guide.json').read_text())['build']=='mm6'
os.write(1,b'first\\x00\\xffstdout')
os.write(2,b'first stderr')
e=p/'engine-diagnostics';e.mkdir()
(e/'status.json').write_text(json.dumps({'schema':'enroth-rolling-diagnostics-v1','state':'stopped','complete':True,'error':'','first_gap_sequence':0,'accepted_sequence':3,'written_sequence':3,'queued_bytes':0}))
""", 'literal argument')
        self.assertEqual(result.returncode, 0, result.stderr)
        records = self.records()
        for stream, expected in [('stdout', b'first\x00\xffstdout'), ('stderr', b'first stderr')]:
            actual = b''.join(base64.b64decode(r['data_base64']) for r in records
                              if r['kind'] == 'output' and r['stream'] == stream)
            self.assertEqual(actual, expected)
        process = json.loads((self.session / 'process.json').read_text())
        self.assertNotEqual(process['realgame_pid'], os.getpid())
        self.assertEqual(process['argv'][-1], 'literal argument')
        self.assertEqual(process['executable_sha256'], recording.digest(self.helper))
        guide = json.loads((self.session / process['interpretation']).read_text())
        self.assertEqual(guide['schema'], 'enroth-diagnostic-interpretation-v1')
        self.assertEqual({case['case'] for case in guide['expected_cases']},
                         {'empty-native-sound-slot', 'movie-without-audio', 'hover-only-button-click'})
        self.assertIn('not bug-free gameplay', guide['limits'])
        status = json.loads((self.session / 'status.json').read_text())
        self.assertEqual((status['state'], status['recording_state'], status['gaps']), ('final', 'complete', []))
        for path in self.session.rglob('*'):
            self.assertNotEqual(path.suffix, '.mov')
            if path.is_file() and path.parent.name != 'engine-diagnostics':
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)

    def test_missing_engine_never_claims_complete(self):
        result = self.run_helper('print("old helper without instrumentation")\n')
        self.assertEqual(result.returncode, 0)
        status = json.loads((self.session / 'status.json').read_text())
        self.assertEqual(status['recording_state'], 'incomplete')
        self.assertIn('engine-journal-missing-or-invalid', status['gaps'])

    def test_engine_reports_coverage_gap(self):
        self.run_helper("""import os,json,pathlib
p=pathlib.Path(os.environ['ENROTH_RECORDING_PATH'])/'engine-diagnostics';p.mkdir()
(p/'status.json').write_text(json.dumps({'state':'stopped','incomplete':True,'gaps':['overflow']}))
""")
        status = json.loads((self.session / 'status.json').read_text())
        self.assertIn('engine-journal-incomplete', status['gaps'])

    def test_child_failure_and_signal_status(self):
        result = self.run_helper('import os\nos._exit(7)\n')
        self.assertEqual(result.returncode, 7)
        status = json.loads((self.session / 'status.json').read_text())
        self.assertEqual(status['child_exit']['returncode'], 7)

    def test_child_signal_status(self):
        result = self.run_helper('import os,signal\nos.kill(os.getpid(),signal.SIGTERM)\n')
        self.assertEqual(result.returncode, 128 + signal.SIGTERM)
        status = json.loads((self.session / 'status.json').read_text())
        self.assertEqual(status['child_exit']['signal'], signal.SIGTERM)

    def test_volume_replacement_stops_writes_but_child_continues(self):
        self.helper_source("""import os,time,pathlib
p=pathlib.Path(os.environ['ENROTH_RECORDING_PATH'])
os.write(1,b'begin')
deadline=time.monotonic()+5
while not (p.parent/'change-now').exists() and time.monotonic()<deadline: time.sleep(.02)
(p.parent/'still-running').write_text('yes')
for i in range(50):os.write(1,b'x'*16384)
(p.parent/'child-done').write_text('yes')
""")
        self.process = subprocess.Popen(self.command(), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        deadline = time.monotonic() + 5
        while not (self.session / 'process.json').exists():
            self.assertLess(time.monotonic(), deadline)
            time.sleep(.02)
        self.owned_child = json.loads((self.session / 'process.json').read_text())
        original = self.root / 'original'
        self.session.rename(original)
        self.session.mkdir(mode=0o700)
        (self.root / 'change-now').write_text('yes')
        _, error = self.process.communicate(timeout=10)
        self.assertEqual(self.process.returncode, 0)
        self.assertTrue((self.root / 'child-done').exists())
        self.assertEqual(list(self.session.iterdir()), [])
        self.assertIn(b'EC_RECORDING_ERROR=', error)

    def test_marker_symlink_or_wrong_volume_refused_before_launch(self):
        self.helper_source("raise RuntimeError('must not launch')")
        marker = self.session / '.enroth-recording-session'
        target = self.root / 'outside-marker'
        marker.rename(target)
        marker.symlink_to(target)
        result = subprocess.run(self.command(), capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((self.session / 'process.json').exists())
        marker.unlink(); target.rename(marker)
        command = self.command()
        command[command.index('--expected-volume-id') + 1] = str(self.session.stat().st_dev + 1)
        result = subprocess.run(command, capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)

    def test_legacy_records_and_other_runtime_files_untouched(self):
        legacy = self.root / 'mm7-playtest-old'
        legacy.mkdir()
        (legacy / '.ec-mm7-playtest-session').write_text('EnrothContinuum-MM7-playtest-v1\n')
        (legacy / 'video.mov').write_bytes(b'old private video')
        runtime = self.session / 'engine-diagnostics'
        runtime.mkdir()
        (runtime / 'sentinel').write_bytes(b'owned by engine')
        self.run_helper('print("new output")\n')
        self.assertEqual((legacy / 'video.mov').read_bytes(), b'old private video')
        self.assertEqual((runtime / 'sentinel').read_bytes(), b'owned by engine')

    def test_reused_or_redirected_output_refused(self):
        outside = self.root / 'outside'
        outside.mkdir()
        (self.session / 'supervisor-diagnostics').symlink_to(outside, target_is_directory=True)
        with self.assertRaises(ValueError):
            recording.Destination(self.session, minimum=128)
        self.assertEqual(list(outside.iterdir()), [])

    def test_title_locked_helpers_for_all_three_games(self):
        for build in ('mm7', 'mm8'):
            with self.subTest(build=build):
                self.build = build
                self.session = self.root / ('session-' + build)
                self.session.mkdir(mode=0o700)
                marker = self.session / '.enroth-recording-session'
                marker.write_bytes(recording.MARKER)
                marker.chmod(0o600)
                title = build.upper()
                self.helper = self.app / ('Contents/Helpers/' + title + '.app/Contents/MacOS/' + title)
                result = self.run_helper('print("title evidence")\n')
                self.assertEqual(result.returncode, 0, result.stderr)
                metadata = json.loads((self.session / 'process.json').read_text())
                self.assertEqual(metadata['build'], build)
                self.assertEqual(metadata['executable'], str(self.helper))

    def test_replaced_active_chunk_never_follows_link(self):
        destination = recording.Destination(self.session, minimum=128)
        ring = recording.Ring(destination, started=0)
        try:
            ring.append(dict(monotonic_ns=0, kind='before'))
            chunk = self.session / 'supervisor-diagnostics' / ring.rows[0]['name']
            chunk.unlink()
            outside = self.root / 'outside-file'
            outside.write_bytes(b'untouched')
            chunk.symlink_to(outside)
            with self.assertRaises(OSError):
                ring.append(dict(monotonic_ns=1, kind='must-not-write'))
            self.assertEqual(outside.read_bytes(), b'untouched')
        finally:
            ring.close(); destination.close()

    def test_metadata_probe_failure_is_nonfatal(self):
        with mock.patch.object(recording.subprocess, 'run', side_effect=OSError('metadata denied')):
            identity = recording.process_identity(123)
        self.assertEqual(identity['pid'], 123)
        self.assertIsNone(identity['lstart'])
        self.assertIn('denied', identity['error'])

    def test_git_directory_and_worktree_file_boundaries(self):
        for kind in ('directory', 'file'):
            with self.subTest(kind=kind):
                worktree = self.root / ('checkout-' + kind)
                worktree.mkdir()
                git = worktree / '.git'
                if kind == 'directory':
                    git.mkdir()
                else:
                    git.write_text('gitdir: /not-a-real-repository')
                self.session = worktree / 'ignored-artifacts' / 'session'
                self.session.mkdir(parents=True, mode=0o700)
                (self.session / '.enroth-recording-session').write_bytes(recording.MARKER)
                (self.session / '.enroth-recording-session').chmod(0o600)
                result = self.run_helper('raise RuntimeError("must not launch")')
                self.assertEqual(result.returncode, 2)
                self.assertIn(b'outside every Git worktree', result.stderr)
                self.assertFalse((self.session / 'supervisor-diagnostics').exists())

    def test_protected_profile_sibling_roots_including_redirect(self):
        support = self.root / 'support'
        self.profile = support / 'Profiles/MM6-Atlas'
        self.profile.mkdir(parents=True)
        (self.profile / 'owner-save.ec6').write_bytes(b'unchanged owner bytes')
        for name in ('Profiles', 'Game Data', 'Mods', 'Backups'):
            with self.subTest(name=name):
                self.session = support / name / 'session'
                self.session.mkdir(parents=True, mode=0o700)
                (self.session / '.enroth-recording-session').write_bytes(recording.MARKER)
                (self.session / '.enroth-recording-session').chmod(0o600)
                result = self.run_helper('raise RuntimeError("must not launch")')
                self.assertEqual(result.returncode, 2)
                self.assertIn(b'protected sibling roots', result.stderr)
                self.assertFalse((self.session / 'supervisor-diagnostics').exists())
        redirected = self.root / 'external-mods'
        redirected.mkdir()
        # Replace the already tested empty Mods/session tree with a logical Mods link.
        (support / 'Mods/session/.enroth-recording-session').unlink()
        (support / 'Mods/session').rmdir()
        (support / 'Mods').rmdir()
        (support / 'Mods').symlink_to(redirected, target_is_directory=True)
        self.session = redirected / 'session'
        self.session.mkdir(mode=0o700)
        (self.session / '.enroth-recording-session').write_bytes(recording.MARKER)
        (self.session / '.enroth-recording-session').chmod(0o600)
        result = self.run_helper('raise RuntimeError("must not launch")')
        self.assertEqual(result.returncode, 2)
        self.assertIn(b'protected sibling roots', result.stderr)

    def test_helper_must_be_ordinary_expected_file(self):
        self.helper.mkdir()
        result = subprocess.run(self.command(), capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((self.session / 'supervisor-diagnostics').exists())
        self.helper.rmdir()
        outside = self.root / 'outside-helper'
        outside.write_text('#!/bin/sh\nexit 99\n')
        outside.chmod(0o700)
        self.helper.symlink_to(outside)
        result = subprocess.run(self.command(), capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((self.session / 'supervisor-diagnostics').exists())

    def test_buildsource_commit_uses_packaged_commit_colon(self):
        info = self.app / 'Contents/Resources/Helpers/MM6-BUILD-INFO.txt'
        info.parent.mkdir(parents=True)
        info.write_text('commit: b3c1528de45c4ccaa9864e0d371a73b860d3526f\n'
                        'accepted_title_ref: another-title-ref\n')
        result = self.run_helper('print("metadata")')
        self.assertEqual(result.returncode, 0, result.stderr)
        source = json.loads((self.session / 'process.json').read_text())['buildsource']
        self.assertEqual(source['commit'], 'b3c1528de45c4ccaa9864e0d371a73b860d3526f')
        self.assertEqual(source['build_info_sha256'], recording.digest(info))

    def shell_pipe_helper(self):
        self.helper.write_text("""#!/bin/sh
if [ "${2:-}" = probe ]; then
    kill -PIPE "$$"
    printf ignored > "$1/pipe-disposition"
fi
printf 'startup output\n'
printf ready > "$1/child-ready"
count=0
while [ ! -e "$1/write-after-parent" ] && [ "$count" -lt 250 ]; do
    /bin/sleep .02
    count=$((count+1))
done
printf 'after parent died\n' 2>/dev/null
printf '%s' "$?" > "$1/write-result"
printf alive > "$1/child-alive"
exit 0
""")
        self.helper.chmod(0o700)

    def wait_for_file(self, path, seconds=5):
        deadline = time.monotonic() + seconds
        while not path.exists():
            self.assertLess(time.monotonic(), deadline, str(path))
            time.sleep(.02)

    def test_killed_supervisor_cannot_sigpipe_its_helper(self):
        self.shell_pipe_helper()
        self.process = subprocess.Popen(self.command(str(self.root), 'probe'), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.wait_for_file(self.root / 'child-ready')
        self.wait_for_file(self.session / 'process.json')
        self.owned_child = json.loads((self.session / 'process.json').read_text())
        disposition = (self.root / 'pipe-disposition').read_text()
        self.assertEqual(disposition, 'ignored')
        self.process.kill()  # Exact owned wrapper only: emulate unexpected SIGKILL, not a polite stop.
        self.process.communicate(timeout=5)
        (self.root / 'write-after-parent').write_text('go')
        self.wait_for_file(self.root / 'child-alive')
        self.assertNotEqual((self.root / 'write-result').read_text(), '0')  # Closed pipe returned EPIPE.
        self.assertEqual((self.root / 'child-alive').read_text(), 'alive')

    def test_default_sigpipe_negative_control_dies_on_closed_reader(self):
        self.shell_pipe_helper()
        child = subprocess.Popen([str(self.helper), str(self.root)], stdout=subprocess.PIPE,
                                 stderr=subprocess.DEVNULL, restore_signals=True)
        try:
            self.wait_for_file(self.root / 'child-ready')
            child.stdout.close()
            (self.root / 'write-after-parent').write_text('go')
            self.assertEqual(child.wait(timeout=5), -signal.SIGPIPE)
            self.assertFalse((self.root / 'child-alive').exists())
        finally:
            if child.poll() is None:
                child.terminate()  # Exact owned negative-control child only.
                child.wait(timeout=5)

    def test_selector_setup_failure_still_owns_child_until_exit(self):
        self.helper_source("""import pathlib,time,os
path=pathlib.Path(os.environ['ENROTH_RECORDING_PATH']).parent/'child-completed'
time.sleep(.1)
path.write_text('yes')
os._exit(7)
""")
        args = SimpleNamespace(session=self.session, build='mm6', profile=self.profile, app=self.app,
                               helper=self.helper, min_free_mib=128, expected_volume_id=self.session.stat().st_dev,
                               arguments=[])
        error = io.StringIO()
        with mock.patch.object(recording.selectors, 'DefaultSelector', side_effect=OSError('injected selector failure')):
            with contextlib.redirect_stderr(error):
                result = recording.run(args)
        self.assertEqual(result, 7)
        self.assertTrue((self.root / 'child-completed').exists())
        self.assertIn('Pipe collection failed', error.getvalue())
        status = json.loads((self.session / 'status.json').read_text())
        self.assertEqual(status['state'], 'final')
        self.assertIn('pipe-collection-failed', status['gaps'])
        self.assertEqual(status['child_exit']['returncode'], 7)

    def test_video_option_refused(self):
        self.helper_source('print("must not launch")')
        command = self.command()
        command.insert(command.index('--'), '--video')
        result = subprocess.run(command, capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((self.session / 'process.json').exists())

    def test_ring_covers_two_previous_minutes_and_active(self):
        destination = recording.Destination(self.session, minimum=128)
        ring = recording.Ring(destination, started=0)
        try:
            for second in (0, 59, 60, 119, 120, 179, 180, 239):
                ring.append(dict(monotonic_ns=second * 1_000_000_000, seq=second, kind='witness'))
                self.assertLessEqual(len(list((self.session/'supervisor-diagnostics').iterdir())), 3)
            rows = ring.summary()
            self.assertEqual(rows['retained_start_ns'], 60_000_000_000)
            self.assertEqual(rows['retained_end_ns'], 239_000_000_000)
            self.assertEqual(sorted(ring.rows), [1, 2, 3])
        finally:
            ring.close(); destination.close()

    def test_byte_cap_discloses_loss_and_later_bucket_recovers(self):
        destination = recording.Destination(self.session, minimum=128)
        ring = recording.Ring(destination, started=0, maximum=150)
        try:
            ring.append(dict(monotonic_ns=0, kind='too-large', data='x'*200))
            ring.append(dict(monotonic_ns=60_000_000_000, kind='small'))
            self.assertEqual(ring.dropped_records, 1)
            self.assertGreater(ring.dropped_bytes, 150)
            self.assertEqual(ring.rows[1]['last_ns'], 60_000_000_000)
        finally:
            ring.close(); destination.close()

    def test_low_space_stops_without_creating_output(self):
        empty = os.statvfs(self.session)
        fake = mock.Mock(f_bavail=0, f_frsize=empty.f_frsize)
        with mock.patch.object(recording.os, 'fstatvfs', return_value=fake):
            with self.assertRaises(OSError):
                recording.Destination(self.session, minimum=128)
        self.assertFalse((self.session / 'supervisor-diagnostics').exists())

    def test_bounded_queue_discloses_drop(self):
        destination = recording.Destination(self.session, minimum=128)
        collector = recording.Collector(destination, 0)
        try:
            for _ in range(recording.QUEUE_RECORDS + 5):
                collector.emit('output', byte_count=3, data_base64='eHh4')
            self.assertEqual(collector.queue.qsize(), recording.QUEUE_RECORDS)
            self.assertEqual(collector.queue_dropped, 5)
            self.assertIn('output-queue-overflow', collector.status('active')['gaps'])
        finally:
            destination.close()


if __name__ == '__main__':
    unittest.main()
