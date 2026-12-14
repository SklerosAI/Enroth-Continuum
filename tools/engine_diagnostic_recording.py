#!/usr/bin/env python3
"""Launch one owned helper with bounded passive diagnostics. Python3.9 stdlib only.

Atlas prepares a canonical0700 session and0600 marker before this wrapper starts.
No videos, save writes, legacy-session pruning, replay or gameplay changes.
"""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import queue
import selectors
import signal
import stat
import subprocess
import sys
import threading
import time

MARKER = b'Enroth Continuum rolling diagnostics v1\n'
CHUNK_NS = 60_000_000_000
MAX_CHUNK_BYTES = 64 * 1024 * 1024
READ_BYTES = 16 * 1024
QUEUE_RECORDS = 128


def interpretation_guide(build):
    return {
        'schema': 'enroth-diagnostic-interpretation-v1',
        'build': build,
        'read_first': ['process.json', 'status.json', 'engine-diagnostics/status.json'],
        'source_reference': 'docs/gameplay-diagnostics.md',
        'limits': 'A complete recording means no reported recording gaps, not bug-free gameplay or valid saves. '
                  'Only the last two completed minute blocks and the current block are retained. No pixels or audible output.',
        'expected_cases': [
            {'case': 'empty-native-sound-slot', 'interpretation': 'An empty native sound-table filename means no sample. '
             'MM6 sound IDs 1403, 1443 and 1453 are verified empty villager idle slots. '
             'Older builds warn "failed to load sound <id> ()". A nonempty missing filename is a real failure.'},
            {'case': 'movie-without-audio', 'interpretation': 'A movie may intentionally have no audio track. '
             'MM6 Bank is verified silent. Older builds warn "ffmpeg: unable to find audio stream". '
             'Confirm the clip has no audio before dismissing that legacy warning. Codec and required video failures remain actionable.'},
            {'case': 'hover-only-button-click', 'interpretation': 'UI message type 0 has no click action, for example on HP/MP hover areas. '
             'Older builds warn "Unhandled message type: 0". Other unhandled message types still require investigation.'}],
        'actionable': ['Nonempty sound filename missing or failing to decode', 'Required video or codec failure',
                       'Unhandled UI message other than type 0', 'Save/load refusal, exception, crash or nonzero exit',
                       'Recording incomplete, reported sequence gap, dropped records or accepted/written sequence mismatch'],
    }


def canonical(path, directory=True):
    if not path.is_absolute() or path != path.resolve(strict=True) or path.is_symlink():
        raise ValueError('Expected canonical ordinary endpoint: ' + str(path))
    if directory and not path.is_dir():
        raise ValueError('Expected directory: ' + str(path))
    return path


def private_destination(session, profile=None, app=None):
    for ancestor in (session,) + tuple(session.parents):
        git = ancestor / '.git'
        if git.exists() or git.is_symlink():
            raise ValueError('Recording session must be outside every Git worktree')
    if app is not None and (session == app or session.is_relative_to(app)):
        raise ValueError('Recording session must be outside the app')
    if profile is None:
        return
    if session == profile or session.is_relative_to(profile):
        raise ValueError('Recording session must be outside the game profile')
    profiles = next((p for p in profile.parents if p.name == 'Profiles'), None)
    support = profiles.parent if profiles is not None else profile.parent
    for name in ('Profiles', 'Game Data', 'Mods', 'Backups'):
        protected = (support / name).resolve()
        if session == protected or session.is_relative_to(protected):
            raise ValueError('Recording session must be outside protected sibling roots')


def digest(path):
    value = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            value.update(block)
    return value.hexdigest()


class Destination:
    """Pinned dirfds prevent writes to replacement mounts, paths or links."""
    def __init__(self, session, minimum=2048, expected_device=None):
        self.path = canonical(session)
        private_destination(self.path)
        self.minimum = minimum * 1024 * 1024
        self.fd = os.open(session, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        self.identity = os.fstat(self.fd)
        if stat.S_IMODE(self.identity.st_mode) != 0o700 or self.identity.st_uid != os.getuid():
            raise ValueError('Session must be owned by this user with mode0700')
        if expected_device is not None and self.identity.st_dev != expected_device:
            raise ValueError('Prepared destination volume differs')
        marker = os.stat('.enroth-recording-session', dir_fd=self.fd, follow_symlinks=False)
        if not stat.S_ISREG(marker.st_mode) or marker.st_uid != os.getuid() or stat.S_IMODE(marker.st_mode) != 0o600:
            raise ValueError('Expected private ordinary recording marker')
        self.marker = (marker.st_dev, marker.st_ino, marker.st_size, marker.st_mtime_ns, marker.st_ctime_ns)
        with os.fdopen(os.open('.enroth-recording-session', os.O_RDONLY | os.O_NOFOLLOW, dir_fd=self.fd), 'rb') as stream:
            if stream.read(256) != MARKER:
                raise ValueError('Unknown recording marker')
        self.check()
        for name in ('process.json', 'status.json', 'diagnostic-guide.json', 'supervisor-diagnostics'):
            try:
                os.stat(name, dir_fd=self.fd, follow_symlinks=False)
            except FileNotFoundError:
                continue
            raise ValueError('Prepared session already has supervisor output')
        os.mkdir('supervisor-diagnostics', 0o700, dir_fd=self.fd)
        self.output = os.open('supervisor-diagnostics', os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=self.fd)
        self.output_identity = os.fstat(self.output)

    def check(self):
        current = os.stat(self.path, follow_symlinks=False)
        if ((current.st_dev, current.st_ino) != (self.identity.st_dev, self.identity.st_ino)
                or self.path != self.path.resolve(strict=True)
                or stat.S_IMODE(current.st_mode) != 0o700 or current.st_uid != os.getuid()):
            raise OSError('Recording destination changed')
        marker = os.stat('.enroth-recording-session', dir_fd=self.fd, follow_symlinks=False)
        if ((marker.st_dev, marker.st_ino, marker.st_size, marker.st_mtime_ns, marker.st_ctime_ns) != self.marker
                or not stat.S_ISREG(marker.st_mode) or stat.S_IMODE(marker.st_mode) != 0o600):
            raise OSError('Recording marker changed')
        if hasattr(self, 'output'):
            output = os.stat('supervisor-diagnostics', dir_fd=self.fd, follow_symlinks=False)
            if ((output.st_dev, output.st_ino) != (self.output_identity.st_dev, self.output_identity.st_ino)
                    or not stat.S_ISDIR(output.st_mode)):
                raise OSError('Supervisor directory changed')
        available = os.fstatvfs(self.fd)
        if available.f_bavail * available.f_frsize < self.minimum:
            raise OSError('Recording free-space floor reached')

    def atomic(self, name, value):
        self.check()
        temporary = '.' + name + '.incoming'
        fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=self.fd)
        with os.fdopen(fd, 'wb') as stream:
            stream.write(json.dumps(value, sort_keys=True).encode() + b'\n')
            stream.flush()
            os.fsync(stream.fileno())
        self.check()
        os.replace(temporary, name, src_dir_fd=self.fd, dst_dir_fd=self.fd)
        os.fsync(self.fd)

    def engine_status(self):
        self.check()
        folder = os.open('engine-diagnostics', os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=self.fd)
        try:
            fd = os.open('status.json', os.O_RDONLY | os.O_NOFOLLOW, dir_fd=folder)
            with os.fdopen(fd, 'rb') as stream:
                info = os.fstat(stream.fileno())
                if not stat.S_ISREG(info.st_mode) or info.st_size > 1024 * 1024 or info.st_dev != self.identity.st_dev:
                    raise ValueError('Invalid engine status endpoint')
                return json.loads(stream.read(1024 * 1024))
        finally:
            os.close(folder)

    def close(self):
        for name in ('output', 'fd'):
            if hasattr(self, name):
                os.close(getattr(self, name))
                delattr(self, name)


class Ring:
    def __init__(self, destination, started, chunk_ns=CHUNK_NS, maximum=MAX_CHUNK_BYTES):
        self.destination, self.started = destination, started
        self.chunk_ns, self.maximum = chunk_ns, maximum
        self.fd, self.index = None, None
        self.rows = {}
        self.dropped_records, self.dropped_bytes = 0, 0

    def append(self, record):
        self.destination.check()
        index = max(0, (record['monotonic_ns'] - self.started) // self.chunk_ns)
        if index != self.index:
            self.close()
            name = 'chunk-{:012d}.jsonl'.format(index)
            self.fd = os.open(name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                              0o600, dir_fd=self.destination.output)
            self.index = index
            self.rows[index] = dict(name=name, bytes=0, first_ns=None, last_ns=None)
            for old in list(self.rows):
                if old < index - 2:
                    self.destination.check()
                    os.unlink(self.rows[old]['name'], dir_fd=self.destination.output)
                    del self.rows[old]
        data = json.dumps(record, sort_keys=True, separators=(',', ':')).encode() + b'\n'
        row = self.rows[index]
        current = os.stat(row['name'], dir_fd=self.destination.output, follow_symlinks=False)
        opened = os.fstat(self.fd)
        if not stat.S_ISREG(current.st_mode) or (current.st_dev, current.st_ino) != (opened.st_dev, opened.st_ino):
            raise OSError('Active journal file changed')
        if row['bytes'] + len(data) > self.maximum:
            self.dropped_records += 1
            self.dropped_bytes += len(data)
            return
        view = memoryview(data)
        while view:
            count = os.write(self.fd, view)
            if not count:
                raise OSError('Short journal write')
            view = view[count:]
        row['bytes'] += len(data)
        if row['first_ns'] is None:
            row['first_ns'] = record['monotonic_ns']
        row['last_ns'] = record['monotonic_ns']

    def summary(self):
        times = [row[key] for row in self.rows.values() for key in ('first_ns', 'last_ns') if row[key] is not None]
        return dict(chunks=list(self.rows.values()), retained_start_ns=min(times) if times else None,
                    retained_end_ns=max(times) if times else None,
                    retained_seconds=(max(times) - min(times)) / 1e9 if times else 0,
                    chunk_seconds=self.chunk_ns / 1e9, window_seconds=120, max_chunk_bytes=self.maximum,
                    dropped_records=self.dropped_records, dropped_bytes=self.dropped_bytes)

    def flush(self):
        if self.fd is not None:
            self.destination.check()
            os.fsync(self.fd)

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None


def process_identity(pid):
    try:
        result = subprocess.run(['/bin/ps', '-p', str(pid), '-o', 'lstart='], capture_output=True,
                                text=True, timeout=2, check=False)
        return dict(pid=pid, lstart=result.stdout.strip() or None)
    except (OSError, subprocess.TimeoutExpired) as error:
        return dict(pid=pid, lstart=None, error=str(error))


def build_source(app, build):
    path = app / ('Contents/Resources/Helpers/' + build.upper() + '-BUILD-INFO.txt')
    if not path.is_file() or path.is_symlink() or path.stat().st_size > 1024 * 1024:
        return dict(commit=None, build_info_sha256=None)
    lines = path.read_text(errors='replace').splitlines()
    commit = next((line.partition(':')[2].strip() for line in lines if line.startswith('commit:')), None)
    return dict(commit=commit, build_info_sha256=digest(path))


class Collector:
    def __init__(self, destination, started):
        self.destination = destination
        self.ring = Ring(destination, started)
        self.queue = queue.Queue(maxsize=QUEUE_RECORDS)
        self.sequence, self.queue_dropped, self.queue_dropped_bytes = 0, 0, 0
        self.error, self.final = None, None
        self.coverage_gaps = []
        self.engine = None
        self.emit_lock = threading.Lock()
        self.thread = threading.Thread(target=self.work, daemon=True)

    def gaps(self):
        gaps = list(self.coverage_gaps)
        if self.queue_dropped:
            gaps.append('output-queue-overflow')
        if self.ring.dropped_records:
            gaps.append('journal-byte-cap')
        if self.error:
            gaps.append('recorder-io-failure')
        return gaps

    def status(self, state):
        gaps = self.gaps()
        recording = 'incomplete' if gaps else ('complete' if state == 'final' else 'active')
        return dict(schema='enroth-diagnostic-supervisor-v1', state=state, recording_state=recording,
                    video=False, gaps=gaps, error=self.error, journal=self.ring.summary(), engine=self.engine,
                    queue_dropped_records=self.queue_dropped, queue_dropped_bytes=self.queue_dropped_bytes,
                    child_exit=self.final)

    def start(self):
        self.destination.atomic('status.json', self.status('active'))
        self.thread.start()

    def emit(self, kind, **fields):
        with self.emit_lock:
            self.sequence += 1
            record = dict(seq=self.sequence, monotonic_ns=time.monotonic_ns(), wall_time_ns=time.time_ns(), kind=kind, **fields)
            if self.error:
                return
            try:
                self.queue.put_nowait(record)
            except queue.Full:
                self.queue_dropped += 1
                self.queue_dropped_bytes += fields.get('byte_count', 0)

    def fail(self, message):
        if not self.error:
            self.error = message
            print('EC_RECORDING_ERROR=' + message, file=sys.stderr, flush=True)

    def work(self):
        updated = 0
        try:
            while True:
                record = self.queue.get()
                if self.error:
                    return
                if record is None:
                    break
                self.ring.append(record)
                if record['monotonic_ns'] - updated >= 1_000_000_000:
                    self.ring.flush()
                    self.destination.atomic('status.json', self.status('finalizing' if self.final is not None else 'active'))
                    updated = record['monotonic_ns']
            self.ring.flush()
            self.destination.atomic('status.json', self.status('final'))
        except Exception as error:
            self.fail(type(error).__name__ + ': ' + str(error))
        finally:
            self.ring.close()

    def finish(self, result):
        self.final = result
        try:
            self.engine = self.destination.engine_status()
            accepted = self.engine.get('accepted_sequence')
            written = self.engine.get('written_sequence')
            healthy = (self.engine.get('schema') == 'enroth-rolling-diagnostics-v1'
                       and self.engine.get('state') == 'stopped' and self.engine.get('complete') is True
                       and self.engine.get('error') == '' and self.engine.get('first_gap_sequence') == 0
                       and self.engine.get('queued_bytes') == 0 and type(accepted) is int
                       and type(written) is int and accepted >= 0 and accepted == written)
            if not healthy:
                self.coverage_gaps.append('engine-journal-incomplete')
        except (OSError, ValueError) as error:
            self.coverage_gaps.append('engine-journal-missing-or-invalid')
            self.engine = dict(error=str(error))
        if not self.thread.is_alive():
            return
        try:
            self.queue.put(None, timeout=2)
        except queue.Full:
            self.fail('Recorder did not drain its bounded queue')
        self.thread.join(timeout=3)
        if self.thread.is_alive():
            self.fail('Recorder writer did not finish within deadline')


def run(args):
    session, profile, app = canonical(args.session), canonical(args.profile), canonical(args.app)
    helper = canonical(args.helper, directory=False)
    expected = app / ('Contents/Helpers/' + args.build.upper() + '.app/Contents/MacOS/' + args.build.upper())
    if helper != expected or not stat.S_ISREG(helper.stat().st_mode) or not os.access(helper, os.X_OK):
        raise ValueError('Helper must be the exact bundled title executable')
    private_destination(session, profile=profile, app=app)
    helper_sha, source = digest(helper), build_source(app, args.build)
    destination = Destination(session, args.min_free_mib, args.expected_volume_id)
    collector = Collector(destination, time.monotonic_ns())
    collector.start()
    try:
        destination.atomic('diagnostic-guide.json', interpretation_guide(args.build))
    except Exception as error:
        collector.fail('Cannot publish diagnostic interpretation guide: ' + str(error))
    arguments = args.arguments[1:] if args.arguments[:1] == ['--'] else args.arguments
    environment = dict(os.environ, ENROTH_RECORDING_PATH=str(session))
    # The handler cannot acquire emit_lock: a signal can interrupt that same main-thread lock.
    pending_signals = set()
    def interrupted(signum, _frame):
        pending_signals.add(signum)
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, interrupted)
    # Preserve ignored SIGPIPE across exec: a recorder crash/closed reader must yield EPIPE, not kill the helper.
    signal.signal(signal.SIGPIPE, signal.SIG_IGN)
    started = time.monotonic_ns()
    try:
        child = subprocess.Popen([str(helper), *arguments], env=environment, stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, bufsize=0, restore_signals=False)
    except Exception:
        collector.emit('launch-failed')
        collector.finish(dict(launch_failed=True))
        destination.close()
        raise
    metadata = dict(schema='enroth-recorded-process-v1', realgame_pid=child.pid,
                    startidentity=dict(pid=child.pid, lstart=None, owned_child=True, launch_monotonic_ns=started),
                    started_monotonic_ns=started,
                    executable=str(helper), executable_sha256=helper_sha, build=args.build,
                    buildsource=source, profile=str(profile), session=str(session), argv=[str(helper)] + arguments,
                    interpretation='diagnostic-guide.json')
    try:
        destination.atomic('process.json', metadata)
    except Exception as error:
        collector.fail('Cannot publish process identity: ' + str(error))
    # Sampling and identity enrichment never block stdout/stderr draining.
    monitor_stop = threading.Event()
    def monitor():
        identity = process_identity(child.pid)
        metadata['startidentity'].update(identity)
        if not collector.error:
            try:
                destination.atomic('process.json', metadata)
            except Exception as error:
                collector.fail('Cannot enrich process identity: ' + str(error))
        while not monitor_stop.is_set():
            try:
                sample = subprocess.run(['/bin/ps', '-p', str(child.pid), '-o', '%cpu=', '-o', 'rss='],
                                        capture_output=True, text=True, timeout=2, check=False)
                collector.emit('process-sample', pid=child.pid, cpu_rss=sample.stdout.strip())
            except (OSError, subprocess.TimeoutExpired):
                if 'process-sample-unavailable' not in collector.coverage_gaps:
                    collector.coverage_gaps.append('process-sample-unavailable')
            monitor_stop.wait(5)
    monitor_thread = threading.Thread(target=monitor, daemon=True)
    monitor_thread.start()
    selector = None
    streams = (child.stdout, child.stderr)
    collector.emit('process-start', pid=child.pid)
    try:
        try:
            selector = selectors.DefaultSelector()
            for stream, name in zip(streams, ('stdout', 'stderr')):
                os.set_blocking(stream.fileno(), False)
                selector.register(stream, selectors.EVENT_READ, name)
            exited_at = None
            while selector.get_map() or child.poll() is None:
                for key, _ in selector.select(timeout=0.2):
                    try:
                        payload = os.read(key.fileobj.fileno(), READ_BYTES)
                    except (BlockingIOError, InterruptedError):
                        continue
                    if payload:
                        collector.emit('output', stream=key.data, byte_count=len(payload),
                                       data_base64=base64.b64encode(payload).decode('ascii'))
                    else:
                        selector.unregister(key.fileobj)
                        key.fileobj.close()
                now = time.monotonic()
                while pending_signals:
                    collector.emit('supervisor-signal', signal=pending_signals.pop())
                collector.emit('heartbeat')
                if child.poll() is not None:
                    if exited_at is None:
                        exited_at = now
                    if now - exited_at >= 2 and selector.get_map():
                        collector.coverage_gaps.append('inherited-pipe-drain-incomplete')
                        break
        except Exception as error:
            # Keep lifecycle ownership even if pipe/selector collection fails. SIGPIPE stays ignored in the helper.
            collector.coverage_gaps.append('pipe-collection-failed')
            print('EC_RECORDING_ERROR=Pipe collection failed: ' + str(error), file=sys.stderr, flush=True)
            for stream in streams:
                try:
                    stream.close()
                except OSError:
                    pass
            while child.poll() is None:
                while pending_signals:
                    collector.emit('supervisor-signal', signal=pending_signals.pop())
                collector.emit('heartbeat')
                time.sleep(0.2)
        result = child.wait()
        monitor_stop.set()
        monitor_thread.join(timeout=2.5)
        if monitor_thread.is_alive():
            collector.coverage_gaps.append('process-monitor-incomplete')
        collector.emit('process-exit', returncode=result, signal=-result if result < 0 else None)
        collector.finish(dict(returncode=result, signal=-result if result < 0 else None,
                              ended_monotonic_ns=time.monotonic_ns()))
        return result if result >= 0 else 128 - result
    finally:
        monitor_stop.set()
        for stream in streams:
            try:
                stream.close()
            except OSError:
                pass
        if selector is not None:
            try:
                selector.close()
            except OSError:
                pass
        if not collector.thread.is_alive() and not monitor_thread.is_alive():
            destination.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    command = commands.add_parser('run')
    for name in ('session', 'profile', 'app', 'helper'):
        command.add_argument('--' + name, type=Path, required=True)
    command.add_argument('--build', choices=('mm6', 'mm7', 'mm8'), required=True)
    command.add_argument('--min-free-mib', type=int, default=2048)
    command.add_argument('--expected-volume-id', type=int)
    command.add_argument('arguments', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.min_free_mib < 128:
        parser.error('Minimum free space must be at least128MiB')
    try:
        return run(args)
    except (OSError, ValueError) as error:
        print('EC_RECORDING_ERROR=' + str(error), file=sys.stderr)
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
