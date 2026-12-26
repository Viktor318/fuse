#!/usr/bin/env python3
"""Qualify real-core Snow Hold refreshes against the supplied assembly schedule.

Requires the authenticated snowhold.tap and retained baselines from baselines.py.
No screenshot or external simulator supplies the expected CPU schedule.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent


def scan_loop(tap):
    at = 0
    blocks = []
    while at < len(tap):
        length = int.from_bytes(tap[at:at + 2], 'little')
        blocks.append(tap[at + 2:at + 2 + length])
        at += length + 2
    header, data = blocks[-2:]
    assert header[0:2] == b'\x00\x03' and data[0] == 255
    base = int.from_bytes(header[14:16], 'little')
    code = data[1:-1]
    # Match the assembly's initial R=0 and sixteen LD A,0 instructions,
    # followed by five LD IX,0, LD A,0, two LD A,R, INC A and DJNZ.
    signature = b'\x06\xc0\xaf\xed\x4f' + b'\x3e\x00' * 16
    start = code.index(signature) + 5
    waste = b'\xdd\x21\x00\x00' * 5 + b'\x3e\x00\xed\x5f\xed\x5f\x3c\x10'
    assert code[start + 32:start + 32 + len(waste)] == waste
    return base + start


def schedule(pc):
    # (start of M1 T4 relative to row start, address of fetched opcode).
    events = [(3 + n * 7, pc + n * 2) for n in range(16)]
    for n in range(5):
        events.extend([(115 + n * 14, pc + 32 + n * 4),
                       (119 + n * 14, pc + 33 + n * 4)])
    events.extend([(185, pc + 52), (192, pc + 54), (196, pc + 55),
                   (201, pc + 56), (205, pc + 57), (210, pc + 58),
                   (214, pc + 59)])
    assert len(events) == 33
    return events


def verify(rows, pc, late):
    events = schedule(pc)
    expected = Counter()
    # Source explicitly starts each row at14335+224*y and increments R33
    # times per row. Both timing variants use that same fast-RAM CPU schedule.
    for y in range(192):
        for n, (offset, address) in enumerate(events):
            expected[(14335 + y * 224 + offset, address, (y * 33 + n + 1) % 128)] = 3
    observed = Counter((r['time'], r['pc'], r['r']) for r in rows
                       if pc <= r['pc'] <= pc + 59 and
                       14335 <= r['time'] < 14335 + 192 * 224)
    assert observed == expected, ('M1 schedule mismatch', (expected-observed).most_common(5),
                                  (observed-expected).most_common(5))
    # Enumerate the independent published third/fifth-cycle fetch schedule.
    fetches = {}
    for y in range(192):
        for pair in range(16):
            origin = 14335 + late + y * 224 + pair * 8
            fetches[origin + 2] = (1, y, pair * 2)
            fetches[origin + 4] = (2, y, pair * 2 + 1)
    columns = {1: Counter(), 2: Counter()}
    for row in rows:
        assert row['i'] == 64 and row['cycle'] == 0
        assert row['refresh_page'] == 5 and row['contended'] == 1 and row['screen'] == 5
        wanted = fetches.get(row['time'], (0, 0, 0))
        assert (row['effect'], row['line'], row['column']) == wanted, row
        if row['effect']:
            columns[row['effect']][row['column']] += 1
    # The late variant is spatially compatible with the 48K photos. Their
    # actual timing/binary remains unknown; this does not classify the machines.
    assert set(columns[1]) == ({0, 14, 28} if late else {2, 16})
    assert set(columns[2]) == ({11, 25} if late else {13, 27})
    assert all(value == 576 for counts in columns.values() for value in counts.values())
    return {str(k): dict(v) for k, v in columns.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--snapshots', type=Path, default=ROOT / 'baseline-output')
    parser.add_argument('--output', type=Path, default=ROOT / 'refresh-output')
    args = parser.parse_args()
    fixture = next(f for f in json.loads((ROOT / 'programs.json').read_text())
                   if f['file'] == 'snowhold.tap')
    path = ROOT / 'programs' / fixture['file']
    if not path.exists():
        print('SKIP optional snowhold.tap'); return
    data = path.read_bytes()
    assert len(data) == fixture['bytes'] and hashlib.sha256(data).hexdigest() == fixture['sha256']
    pc = scan_loop(data)
    summary_path = args.snapshots / 'summary.json'
    if not summary_path.exists():
        print('SKIP optional retained baseline summary; run baselines.py first'); return
    summary = json.loads(summary_path.read_text())
    args.output.mkdir(parents=True, exist_ok=True)
    reports = []
    for late in (False, True):
        name = 'snowhold-48-' + ('late' if late else 'early')
        snapshot = args.snapshots / name / 'running.szx'
        if not snapshot.exists():
            print('SKIP optional', snapshot); continue
        baseline = next(r for r in summary if r['fixture'] == 'snowhold.tap' and
                        r['late_timings'] == late)
        digest = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        assert digest == baseline['performance']['snapshot_sha256'], snapshot
        out = args.output / name
        out.mkdir(exist_ok=True)
        trace = out / 'refresh.csv'
        script = out / 'scenario.lua'
        script.write_text('''fuse.start{machine="48",rom_directory=%s}
fuse.open(%s)
fuse.run{frames=2}
fuse.trace_snow(%s,100000)
fuse.run{frames=3}
local n,d=fuse.stop_snow_trace()
fuse.expect(n>0 and d==0, "trace empty or truncated")
''' % (json.dumps(str(args.roms.resolve())), json.dumps(str(snapshot.resolve())),
       json.dumps(str(trace.resolve()))))
        run = subprocess.run([str(args.executable.resolve()), '--script', str(script.resolve()),
                              '--output', str(out.resolve())], capture_output=True, timeout=90)
        (out / 'stderr.txt').write_bytes(run.stderr)
        assert run.returncode == 0, run.stderr.decode()
        result = json.loads((out / 'result.json').read_text())
        assert result['settings']['late_timings'] is late
        with trace.open() as stream:
            rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(stream)]
        columns = verify(rows, pc, late)
        reports.append(dict(late_timings=late, refreshes=len(rows), columns=columns,
                            snapshot_sha256=digest))
        print(name, len(rows), 'refreshes; schedule/R/collisions match', columns)
    (args.output / 'analysis.json').write_text(json.dumps(reports, indent=2)+'\n')


if __name__ == '__main__':
    main()
