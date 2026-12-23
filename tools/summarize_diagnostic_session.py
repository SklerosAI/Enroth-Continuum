#!/usr/bin/env python3
"""Summarize one passive recording without exporting journal payloads."""

import argparse
from collections import Counter
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import re
import stat
import statistics
import sys
import time

from engine_diagnostic_recording import CHUNK_NS, MARKER, MAX_CHUNK_BYTES


ENGINE_CHUNK_BYTES = 32 * 1024 * 1024
CHUNK_NAME = re.compile(r'chunk-(\d+)\.jsonl')
ROW_LIMIT = 1024 * 1024
COUNTED_KINDS = {'frame', 'input', 'engine_output', 'gui_message', 'gui_texts', 'state', 'log', 'runtime_stop',
                 'output', 'process-sample', 'process-exit'}


@contextmanager
def open_recording(path, limit):
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW), 'rb') as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_size > limit:
            raise ValueError('Unexpected recording file size or type')
        yield stream, info.st_size


def metadata(path, schema):
    with open_recording(path, ROW_LIMIT) as (stream, size):
        record = json.loads(stream.read(size))
    if not isinstance(record, dict) or record.get('schema') != schema:
        raise ValueError('Unsupported recording metadata')
    return record


def summarize_journal(folder, limit, observe):
    if folder.is_symlink():
        raise ValueError('Unexpected journal directory link')
    files = sorted((int(match[1]), path) for path in folder.iterdir() if (match := CHUNK_NAME.fullmatch(path.name)))
    sizes, counts, partial = [], Counter(), 0
    for _, path in files:
        with open_recording(path, limit) as (stream, remaining):
            sizes.append(remaining)
            while remaining:
                line = stream.readline(min(remaining, ROW_LIMIT))
                if not line or (not line.endswith(b'\n') and len(line) != remaining):
                    raise ValueError('Incomplete recording read or oversized row')
                remaining -= len(line)
                if not line.endswith(b'\n'):
                    partial += 1
                    continue
                row = json.loads(line)
                kind = row.get('kind')
                if kind in COUNTED_KINDS:
                    counts[kind] += 1
                observe(row)
    buckets = [bucket for bucket, _ in files]
    return dict(buckets=buckets, bytes=sum(sizes), largest_chunk_bytes=max(sizes, default=0),
                within_retention_limit=len(files) <= 3 and (not buckets or buckets[-1] - buckets[0] <= 2),
                partial_lines=partial, counts=counts)


def distribution(values):
    if not values:
        return {'samples': 0}
    values = sorted(values)
    return dict(samples=len(values), min=values[0], median=statistics.median(values),
                p95=values[math.ceil(len(values) * 0.95) - 1], max=values[-1])


def summarize(session):
    with open_recording(session / '.enroth-recording-session', len(MARKER)) as (stream, size):
        if stream.read(size) != MARKER:
            raise ValueError('Unknown recording marker')
    process = metadata(session / 'process.json', 'enroth-recorded-process-v1')
    status = metadata(session / 'status.json', 'enroth-diagnostic-supervisor-v1')
    pid = process['realgame_pid']
    start = process['started_monotonic_ns']
    final = status.get('child_exit') or {}
    end = final.get('ended_monotonic_ns', time.monotonic_ns())
    if type(pid) is not int or pid <= 0 or type(start) is not int or type(end) is not int or not 0 <= start <= end:
        raise ValueError('Invalid recorded process identity or clock')

    cpu, rss, exit_events = [], [], []

    def observe_process(row):
        kind = row.get('kind')
        if kind == 'process-sample' and row.get('pid') == pid:
            sample = row.get('cpu_rss', '').split()
            if len(sample) == 2:
                percent, kib = float(sample[0]), int(sample[1])
                if math.isfinite(percent) and percent >= 0 and kib > 0:
                    cpu.append(percent)
                    rss.append(kib)
        if kind == 'process-exit':
            exit_events.append((row.get('returncode'), row.get('signal')))

    intervals, presents = [], []

    def observe_engine(row):
        if row.get('kind') == 'frame':
            interval, present = row['data']['interval_us'], row['data']['present_us']
            if type(interval) is not int or type(present) is not int or min(interval, present) < 0:
                raise ValueError('Invalid frame durations')
            intervals.append(interval)
            presents.append(present)

    supervisor = summarize_journal(session / 'supervisor-diagnostics', MAX_CHUNK_BYTES, observe_process)
    engine_folder = session / 'engine-diagnostics'
    engine = summarize_journal(engine_folder, ENGINE_CHUNK_BYTES, observe_engine) if engine_folder.exists() else None

    returncode, signum = final.get('returncode'), final.get('signal')
    if any(value is not None and type(value) is not int for value in (returncode, signum)):
        raise ValueError('Invalid recorded exit status')
    engine_status = status.get('engine') or {}
    accepted = engine_status.get('accepted_sequence')
    source = process.get('buildsource', {}).get('commit')
    sha256 = process.get('executable_sha256')
    return dict(
        build=process['build'] if process['build'] in ('mm6', 'mm7', 'mm8') else None,
        source_commit=source if isinstance(source, str) and re.fullmatch(r'[0-9a-f]{7,40}', source) else None,
        executable_sha256=sha256 if isinstance(sha256, str) and re.fullmatch(r'[0-9a-f]{64}', sha256) else None,
        helper_pid=pid, elapsed_seconds=round((end - start) / 1e9, 3),
        finalized=status.get('state') == 'final', complete=status.get('recording_state') == 'complete',
        engine_stopped_cleanly=engine_status.get('state') == 'stopped' and engine_status.get('complete') is True
        and type(accepted) is int and accepted == engine_status.get('written_sequence')
        and engine_status.get('first_gap_sequence') == 0 and engine_status.get('queued_bytes') == 0,
        returncode=returncode, signal=signum,
        collector_exit_matches=type(returncode) is int and exit_events == [(returncode, signum)]
        and signum == (-returncode if returncode < 0 else None),
        ran_at_least_180_seconds=end - start >= 3 * CHUNK_NS,
        supervisor=supervisor, engine=engine, cpu_percent=distribution(cpu), rss_kib=distribution(rss),
        frame_interval_us=distribution(intervals), present_us=distribution(presents),
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session', type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(summarize(args.session.resolve(strict=True)), indent=2, sort_keys=True))
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        print('Cannot summarize this session. Check the recording and retry if it was rotating.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
