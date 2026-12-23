#!/usr/bin/env python3
"""Optional snow fixture qualification; requires an automation Lua build."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / 'baseline-output')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    records = []
    for fixture in json.loads((ROOT / 'programs.json').read_text()):
        path = ROOT / 'programs' / fixture['file']
        if not path.exists():
            print('SKIP optional fixture:', path.name)
            continue
        data = path.read_bytes()
        if len(data) != fixture['bytes'] or hashlib.sha256(data).hexdigest() != fixture['sha256']:
            raise ValueError('Fixture checksum mismatch: ' + str(path))
        for machine in fixture['machines']:
            for late in (False, True):
                output = args.output / (path.stem + '-' + machine + ('-late' if late else '-early'))
                output.mkdir(exist_ok=True)
                script = output / 'scenario.lua'
                script.write_text('''fuse.start {machine=%s, rom_directory=%s,
 late_timings=%s, capture={screen=true}}
fuse.open(%s)
local entered = false
for n=1,200 do
  fuse.run{frames=10}
  local r = fuse.registers()
  if r.pc >= 0x4000 and ((r.i >= 0x40 and r.i < 0x80) or
      (r.i >= 0xc0 and %s == "128")) then
    entered = true
    break
  end
end
fuse.expect(entered, "no executing RAM test with contended I within 2000 frames")
fuse.run{frames=20}
fuse.expect(fuse.registers().pc >= 0x4000, "test left RAM")
fuse.save_snapshot(%s)
fuse.run{frames=500}
''' % (json.dumps(machine), json.dumps(str(args.roms.resolve())),
       str(late).lower(), json.dumps(str(path)), json.dumps(machine),
       json.dumps(str((output / 'running.szx').resolve()))))
                started = time.monotonic()
                run = subprocess.run([str(args.executable.resolve()), '--script', str(script.resolve()),
                                      '--output', str(output.resolve())], capture_output=True, timeout=90)
                (output / 'stderr.txt').write_bytes(run.stderr)
                result = json.loads((output / 'result.json').read_text())
                if run.returncode == 0:
                    cpu = result['state']['cpu']
                    if cpu['i'] >= 0xc0:
                        assert machine == '128' and result['state']['machine']['paging']['ram_page'] & 1
                records.append(dict(fixture=fixture['file'], machine=machine, late_timings=late,
                                    elapsed_seconds=time.monotonic()-started, exit_status=run.returncode,
                                    termination=result['execution']['termination']))
                print(output.name, records[-1]['termination'])
                if run.returncode == 0:
                    perf = output / 'performance'
                    perf.mkdir(exist_ok=True)
                    source = perf / 'scenario.lua'
                    snapshot = output / 'running.szx'
                    source.write_text('fuse.start{machine=%s, rom_directory=%s}\n'
                                      'fuse.open(%s)\nfuse.run{frames=500}\n' %
                                      (json.dumps(machine), json.dumps(str(args.roms.resolve())),
                                       json.dumps(str(snapshot.resolve()))))
                    started = time.monotonic()
                    measured = subprocess.run([str(args.executable.resolve()), '--script',
                                               str(source.resolve()), '--output', str(perf.resolve())],
                                              capture_output=True, timeout=90)
                    records[-1]['performance'] = dict(
                        frames=500, process_seconds=time.monotonic()-started,
                        snapshot_sha256=hashlib.sha256(snapshot.read_bytes()).hexdigest(),
                        exit_status=measured.returncode)
                    if measured.returncode:
                        raise RuntimeError(measured.stderr.decode())
    (args.output / 'summary.json').write_text(json.dumps(records, indent=2)+'\n')
    if any(r['exit_status'] for r in records):
        raise SystemExit('Some scenarios failed; inspect retained evidence, do not accept as baselines')


if __name__ == '__main__':
    main()
