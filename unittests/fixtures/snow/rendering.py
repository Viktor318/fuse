#!/usr/bin/env python3
"""Optional functional snow-rendering checks, not hardware pixel goldens."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--reference-executable', type=Path,
                        help='Pre-rendering fuse-lua for CPU/RAM and clean-image comparisons')
    parser.add_argument('--snapshots', type=Path, default=ROOT / 'baseline-output')
    parser.add_argument('--output', type=Path, default=ROOT / 'rendering-output')
    args = parser.parse_args()
    source = args.snapshots / 'summary.json'
    if not source.exists():
        print('SKIP optional retained baseline summary'); return
    summary = json.loads(source.read_text())
    args.output.mkdir(parents=True, exist_ok=True)
    reports = []

    def run(executable, name, body, snapshot, extra=()):
        out = args.output / name
        out.mkdir(exist_ok=True)
        script = out / 'scenario.lua'
        script.write_text('''fuse.start{machine="48",rom_directory=arg[1],capture={screen=true}}
fuse.open(arg[2])
''' + body + '\nfuse.save_snapshot(arg[3])\n')
        command = [str(executable.resolve()), '--script', str(script.resolve()),
                   '--output', str(out.resolve()), '--', str(args.roms.resolve()),
                   str(snapshot.resolve()), str((out / 'state.szx').resolve()), *map(str, extra)]
        result = subprocess.run(command, capture_output=True, timeout=90)
        (out / 'stderr.txt').write_bytes(result.stderr)
        assert result.returncode == 0, (name, result.stderr.decode())
        return out, json.loads((out / 'result.json').read_text())

    def same(a, b, image):
        assert a[1]['state'] == b[1]['state'], (a[0], b[0], 'CPU')
        assert a[1]['settings'] == b[1]['settings'], (a[0], b[0], 'settings')
        assert (a[0] / 'state.szx').read_bytes() == (b[0] / 'state.szx').read_bytes(), 'RAM/SZX'
        if image:
            assert (a[0] / 'screen.png').read_bytes() == (b[0] / 'screen.png').read_bytes(), 'PNG'

    for late in (False, True):
        name = 'snowhold-48-' + ('late' if late else 'early')
        snapshot = args.snapshots / name / 'running.szx'
        if not snapshot.exists():
            print('SKIP optional', snapshot); continue
        baseline = next(row for row in summary if row['fixture'] == 'snowhold.tap' and
                        row['late_timings'] == late)
        digest = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        if digest != baseline['performance']['snapshot_sha256']:
            raise ValueError('Snapshot checksum mismatch: ' + str(snapshot))
        plain = run(args.executable, name + '-plain', 'fuse.run{frames=5}\n', snapshot)
        trace_path = (args.output / (name + '-trace.csv')).resolve()
        traced = run(args.executable, name + '-traced', '''
fuse.run{frames=2}
fuse.trace_snow(arg[4],100000)
fuse.run{frames=1}
local n,d=fuse.stop_snow_trace()
fuse.expect(n>0 and d==0)
fuse.run{frames=2}
''', snapshot, (trace_path,))
        same(plain, traced, True)  # Stopping tracing must not disable rendering.
        leave = '''
fuse.run{frames=3}
fuse.key("space",true)
fuse.run{frames=2}
fuse.key("space",false)
fuse.run{frames=3}
fuse.expect(fuse.registers().i==0x3f,"test did not exit")
'''
        clean = run(args.executable, name + '-exit', leave, snapshot)
        reload_body = '''
fuse.run{frames=3}
fuse.open(arg[4])
fuse.run{frames=3}
'''
        restored = run(args.executable, name + '-reload', reload_body, snapshot,
                       ((clean[0] / 'state.szx').resolve(),))
        reset_body = 'fuse.run{tstates=20000}\nfuse.reset("soft")\nfuse.run{frames=3}\n'
        reset = run(args.executable, name + '-reset', reset_body, snapshot)
        switch_body = 'fuse.run{tstates=20000}\nfuse.machine("plus3")\nfuse.run{frames=3}\n'
        switched = run(args.executable, name + '-switch', switch_body, snapshot)
        if args.reference_executable:
            reference = run(args.reference_executable, name + '-before',
                            'fuse.run{frames=5}\n', snapshot)
            same(plain, reference, False)
            assert (plain[0] / 'screen.png').read_bytes() != (reference[0] / 'screen.png').read_bytes()
            same(clean, run(args.reference_executable, name + '-exit-before', leave, snapshot), True)
            same(restored, run(args.reference_executable, name + '-reload-before', reload_body,
                               snapshot, ((clean[0] / 'state.szx').resolve(),)), True)
            same(reset, run(args.reference_executable, name + '-reset-before', reset_body, snapshot), True)
            same(switched, run(args.reference_executable, name + '-switch-before', switch_body, snapshot), True)
        reports.append(dict(late_timings=late, snapshot_sha256=digest,
                            reference_compared=bool(args.reference_executable),
                            rendered_png_sha256=hashlib.sha256((plain[0] / 'screen.png').read_bytes()).hexdigest()))
        print(name, 'trace-independent PNG/CPU/SZX; lifecycle execution passed;',
              'reference image comparisons:', bool(args.reference_executable))
    (args.output / 'analysis.json').write_text(json.dumps(reports, indent=2)+'\n')


if __name__ == '__main__':
    main()
