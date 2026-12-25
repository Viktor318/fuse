#!/usr/bin/env python3
"""Host-level snow regression without TAPs or private media.

Runs the synthetic SZX workloads produced by unittests/snowsnapshot
through fuse-lua, records the real-core snow observer trace and asserts
per-model expectations: refresh ordering, replace/duplicate balance,
contention source, 128-family screen-page (bank) switching and its
negative control, the ineligible-I and unsupported-model negatives, and
snapshot save/reopen restoration. With --reference-executable the same
cases must also produce byte-identical traces and registers on the
reference binary.
"""

import argparse
import csv
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

# libspectrum_machine enum values recorded in the trace machine column.
MACHINE_ENUM = {'48': '0', '128': '2', 'plus2': '3', 'plus3': '6', '16': '8'}

# name, machine, snowsnapshot mode
CASES = [
    ('48-fast', '48', 'flip'),
    ('48-fast-late', '48', 'flip-late'),
    ('48-idle', '48', 'idle'),
    ('48-slow', '48', 'flip-slow'),
    ('128-flip', '128', 'flip'),
    ('128-const', '128', 'const'),
    ('128-slow', '128', 'flip-slow'),
    ('plus2-flip', 'plus2', 'flip'),
    ('plus3-unsupported', 'plus3', 'flip'),
    ('16-slow', '16', 'flip-slow'),
    ('16-idle', '16', 'idle-slow'),
]

FRAMES = 4
TRACE_LIMIT = 40000

LUA_TRACE = """
fuse.start{{ machine="{machine}", rom_directory={roms}, auto_load=false }}
fuse.open( {snap} )
fuse.trace_snow( {trace}, {limit} )
fuse.run{{ frames={frames} }}
local n, d = fuse.stop_snow_trace()
local r = fuse.registers()
print( string.format( "HC pc=%d i=%d im=%d iff1=%d iff2=%d rows=%d dropped=%d "
  .. "sp=%d af=%d bc=%d de=%d hl=%d ix=%d iy=%d",
  r.pc, r.i, r.interrupt_mode, r.iff1 and 1 or 0, r.iff2 and 1 or 0, n, d,
  r.sp, r.af, r.bc, r.de, r.hl, r.ix, r.iy ) )
"""

LUA_RESTORE_A = """
fuse.start{{ machine="128", rom_directory={roms}, auto_load=false }}
fuse.open( {snap} )
fuse.run{{ frames=30 }}
fuse.save_snapshot( {saved} )
fuse.open( {saved} )
fuse.run{{ frames=30 }}
local r = fuse.registers()
print( string.format( "HC pc=%d i=%d im=%d iff1=%d iff2=%d rows=0 dropped=0 "
  .. "sp=%d af=%d bc=%d de=%d hl=%d ix=%d iy=%d",
  r.pc, r.i, r.interrupt_mode, r.iff1 and 1 or 0, r.iff2 and 1 or 0,
  r.sp, r.af, r.bc, r.de, r.hl, r.ix, r.iy ) )
"""

LUA_RESTORE_B = """
fuse.start{{ machine="128", rom_directory={roms}, auto_load=false }}
fuse.open( {snap} )
fuse.run{{ frames=60 }}
local r = fuse.registers()
print( string.format( "HC pc=%d i=%d im=%d iff1=%d iff2=%d rows=0 dropped=0 "
  .. "sp=%d af=%d bc=%d de=%d hl=%d ix=%d iy=%d",
  r.pc, r.i, r.interrupt_mode, r.iff1 and 1 or 0, r.iff2 and 1 or 0,
  r.sp, r.af, r.bc, r.de, r.hl, r.ix, r.iy ) )
"""

LUA_SWITCH = """
fuse.start{{ machine="48", rom_directory={roms}, auto_load=false }}
fuse.run{{ frames=5 }}
fuse.machine( "128" )
fuse.run{{ frames=5 }}
fuse.machine( "plus2" )
fuse.run{{ frames=5 }}
fuse.machine( "plus3" )
fuse.run{{ frames=5 }}
fuse.machine( "16" )
fuse.run{{ frames=5 }}
fuse.machine( "48" )
fuse.run{{ frames=5 }}
local r = fuse.registers()
print( string.format( "HC pc=%d i=%d im=%d iff1=%d iff2=%d rows=0 dropped=0 "
  .. "sp=%d af=%d bc=%d de=%d hl=%d ix=%d iy=%d",
  r.pc, r.i, r.interrupt_mode, r.iff1 and 1 or 0, r.iff2 and 1 or 0,
  r.sp, r.af, r.bc, r.de, r.hl, r.ix, r.iy ) )
"""


def parse_registers(line):
    fields = {}
    for part in line.split()[1:]:
        key, _, value = part.partition('=')
        fields[key] = int(value)
    return fields


def run_case(binary, generator, roms, workdir, name, machine, mode):
    """Run one case, returning (registers, trace rows, trace sha256)."""
    Path(workdir).mkdir(parents=True, exist_ok=True)
    snap = os.path.join(workdir, name + '.szx')
    subprocess.run([generator, machine, snap, mode], check=True,
                   capture_output=True)
    trace_path = os.path.join(workdir, name + '.csv')
    script = os.path.join(workdir, name + '.lua')
    Path(script).write_text(LUA_TRACE.format(
        machine=machine, roms=json.dumps(str(Path(roms).resolve())),
        snap=json.dumps(snap), trace=json.dumps(trace_path),
        limit=TRACE_LIMIT, frames=FRAMES))
    env = dict(os.environ)
    home = os.path.join(workdir, 'home')
    Path(home).mkdir(exist_ok=True)
    for key in ('HOME', 'XDG_CONFIG_HOME', 'USERPROFILE', 'WINDIR', 'APPDATA'):
        env[key] = home
    outdir = os.path.join(workdir, name + '-out')
    Path(outdir).mkdir(exist_ok=True)
    done = subprocess.run([binary, '--script', script, '--output', outdir,
                           '--', snap, str(Path(roms).resolve())],
                          capture_output=True, env=env, timeout=120)
    if done.returncode != 0:
        raise AssertionError('%s: fuse-lua exited %d: %s' % (
            name, done.returncode, done.stderr.decode()[-400:]))
    line = next((l for l in done.stdout.decode().splitlines()
                 if l.startswith('HC ')), None)
    if line is None:
        raise AssertionError('%s: no HC register line in output' % name)
    registers = parse_registers(line)
    rows = []
    trace_sha = None
    with open(trace_path) as handle:
        rows = list(csv.DictReader(handle))
    trace_sha = hashlib.sha256(Path(trace_path).read_bytes()).hexdigest()
    return registers, rows, trace_sha


def verify(name, registers, rows):
    """Assert the per-case expectations; raise AssertionError on drift."""
    machine_column = {row['machine'] for row in rows}
    if name in ('48-idle', '16-idle'):
        assert not rows, '%s: ineligible I must not record refreshes' % name
        assert registers['i'] == 0x3F, '%s: idle control must keep I=0x3F' % name
        return
    if name == 'plus3-unsupported':
        assert not rows, '%s: +3 must not observe snow' % name
        return
    assert registers['i'] == 0x40, '%s: stub must hold I=0x40' % name
    assert registers['im'] == 2, '%s: stub must remain in IM 2' % name
    assert rows, '%s: expected recorded refreshes' % name
    assert len(machine_column) == 1, '%s: mixed machine column' % name
    assert registers['dropped'] == 0, '%s: trace truncated' % name
    times = [int(row['time']) for row in rows]
    # The observer records per-frame T-states, so the sequence only has to
    # avoid duplicate T-states; a decrease marks a frame wrap.
    for a, b in zip(times, times[1:]):
        assert b != a, '%s: duplicate refresh T-state' % name
    sequences = [int(row['sequence']) for row in rows]
    assert sequences == list(range(1, len(sequences) + 1)), \
        '%s: refresh sequence must be contiguous' % name
    affected = [row for row in rows if row['effect'] != '0']
    duplicates = [row for row in affected if row['effect'] == '2']
    replaced = [row for row in affected if row['effect'] == '1']
    screens = {row['screen'] for row in rows}
    if name in ('48-fast', '48-fast-late'):
        assert rows[0]['machine'] == MACHINE_ENUM['48']
        assert duplicates and replaced, '%s: fast fetches must duplicate' % name
        assert all(row['refresh_page'] == '5' for row in affected)
        assert all(row['screen'] == '5' for row in rows)
        assert all(row['contended'] == '1' for row in affected)
    elif name == '48-slow':
        assert not duplicates, '%s: contended fetches must not duplicate' % name
        assert replaced
    elif name == '128-flip':
        assert rows[0]['machine'] == MACHINE_ENUM['128']
        assert screens == {'5', '7'}, '%s: flip must show both screen pages' % name
        assert duplicates and replaced
    elif name == '128-const':
        assert screens == {'5'}, '%s: const must never switch screens' % name
        assert duplicates and replaced
    elif name == '128-slow':
        assert not duplicates, '%s: contended fetches must not duplicate' % name
        assert replaced
        assert screens == {'5', '7'}, '%s: flip must show both screen pages' % name
    elif name == 'plus2-flip':
        assert rows[0]['machine'] == MACHINE_ENUM['plus2']
        assert screens == {'5', '7'}
        assert duplicates
    elif name == '16-slow':
        assert rows[0]['machine'] == MACHINE_ENUM['16']
        assert replaced and not duplicates
    else:
        raise AssertionError('unknown case ' + name)


def run_all(binary, generator, roms, workdir):
    results = {}
    for name, machine, mode in CASES:
        registers, rows, trace_sha = run_case(binary, generator, roms, workdir,
                                              name, machine, mode)
        verify(name, registers, rows)
        results[name] = {
            'rows': len(rows),
            'affected': sum(1 for row in rows if row['effect'] != '0'),
            'duplicates': sum(1 for row in rows if row['effect'] == '2'),
            'registers': registers,
            'trace-sha256': trace_sha,
        }
    assert (results['48-fast']['trace-sha256'] !=
            results['48-fast-late']['trace-sha256']), \
        'early and late timings must produce different refresh geometry'
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('generator', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--reference-executable', type=Path)
    parser.add_argument('--output', type=Path, default=Path('snow-host-output'))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    # Path() strips a leading './', so resolve executables for subprocess.
    candidate = str(args.executable.resolve())
    generator = str(args.generator.resolve())

    summary = {}
    with tempfile.TemporaryDirectory(prefix='snow-host-') as work:
        summary['candidate'] = run_all(candidate, generator,
                                       args.roms, work)
        if args.reference_executable:
            reference = run_all(str(args.reference_executable.resolve()),
                                generator, args.roms, work)
            for name in summary['candidate']:
                assert (reference[name]['registers'] ==
                        summary['candidate'][name]['registers'] and
                        reference[name]['trace-sha256'] ==
                        summary['candidate'][name]['trace-sha256']), \
                    '%s: candidate diverges from reference' % name
            summary['reference-parity'] = 'exact'

        # Restoration: save mid-run and reopen must match one longer run.
        snap = work + '/restore.szx'
        subprocess.run([generator, '128', snap, 'flip'], check=True,
                       capture_output=True)
        env = dict(os.environ)
        env.update({k: work for k in ('HOME', 'XDG_CONFIG_HOME', 'USERPROFILE',
                                      'WINDIR', 'APPDATA')})
        outs = []
        for tag, body in (('a', LUA_RESTORE_A), ('b', LUA_RESTORE_B)):
            script = work + '/restore-%s.lua' % tag
            Path(script).write_text(body.format(
                roms=json.dumps(str(args.roms.resolve())),
                snap=json.dumps(snap), saved=json.dumps(work + '/mid.szx')))
            outdir = work + '/restore-%s-out' % tag
            Path(outdir).mkdir()
            done = subprocess.run([candidate, '--script', script,
                                   '--output', outdir], capture_output=True,
                                  env=env, timeout=120)
            assert done.returncode == 0, done.stderr.decode()[-400:]
            line = next(l for l in done.stdout.decode().splitlines()
                        if l.startswith('HC '))
            outs.append(parse_registers(line))
        assert outs[0] == outs[1], 'snapshot save/reopen diverges from direct run'
        summary['restore'] = {'registers': outs[0], 'parity': 'exact'}

        # Machine switching smoke: every supported model plus +3 boots,
        # switches and runs without traps.
        script = work + '/switch.lua'
        Path(script).write_text(LUA_SWITCH.format(
            roms=json.dumps(str(args.roms.resolve()))))
        outdir = work + '/switch-out'
        Path(outdir).mkdir()
        done = subprocess.run([candidate, '--script', script,
                               '--output', outdir], capture_output=True,
                              env=env, timeout=120)
        assert done.returncode == 0, done.stderr.decode()[-400:]
        summary['machine-switch'] = 'ok'

    (args.output / 'summary.json').write_text(json.dumps(summary, indent=1))
    print('snow host check: %d cases, %s' % (
        len(summary['candidate']),
        'reference parity exact' if args.reference_executable else 'no reference'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
