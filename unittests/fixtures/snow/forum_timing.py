#!/usr/bin/env python3
"""Read-only zxtests-3p clock-convention investigation; not a snow/RAS oracle.

The published 1079-byte ptime is deliberately version-pinned. Its identity with
that used for the forum's corrected hardware report is NOT established.
"""
import argparse
import csv
from functools import reduce
import hashlib
import json
from pathlib import Path
import subprocess

from PIL import Image

PROGRAMS = {
    'btime': dict(sha='153991adb0a61771ee6cf753b15b03287a92d5e823548e5bf0d245066f98748f',
                  next=49187, t1=49421, framet=49374, offset=102),
    'stime': dict(sha='b4658848ab96d0fef71b998948b3d46ea4ccd595954ce99a9b77f8bec18559ca',
                  next=49202, t1=49433, framet=49386, offset=106),
    'ptime': dict(sha='b52a7e55ce47b01e3792d40050858918a022d3f4c66871bd6b74c988351cdce7',
                  next=49198, t1=49441, framet=49394, offset=124, pages=49200),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def payload(data):
    blocks, at = [], 0
    while at < len(data):
        if at + 2 > len(data):
            raise ValueError('truncated TAP length')
        size = int.from_bytes(data[at:at+2], 'little')
        block = data[at+2:at+2+size]
        if size < 2 or len(block) != size or reduce(int.__xor__, block):
            raise ValueError('invalid TAP block/checksum')
        blocks.append(block)
        at += size + 2
    if len(blocks) < 2 or blocks[-2][:2] != b'\x00\x03' or blocks[-1][0] != 255:
        raise ValueError('missing code header/data')
    code = blocks[-1][1:-1]
    header = blocks[-2]
    if int.from_bytes(header[14:16], 'little') != 49152 or int.from_bytes(header[12:14], 'little') != len(code):
        raise ValueError('unexpected code address/length')
    return code


def audit(rows, next_pc, anchor_pc, cycle_offset, setting):
    """Check pre-contention cycle entry, not the physical write strobe."""
    frames, frame, previous = [], [], -1
    for row in rows:
        time = int(row['time'])
        if time < previous:
            frames.append(frame)
            frame = []
        frame.append(row)
        previous = time
    frames.append(frame)
    checks = []
    for frame in frames:
        def times(pc):
            return [int(r['time']) for r in frame if int(r['pc']) == pc and int(r['cycle']) == 0]
        starts = times(next_pc)
        if not starts:
            continue
        handler, operation = times(0xfefe), times(anchor_pc)
        assert len(handler) == len(starts) == len(operation) == 1, 'ambiguous frame/stage'
        overrun = handler[0] - 22  # IM2 19T, handler's first M1 T4 +3.
        assert 0 <= overrun <= 3
        assert starts[0] - 3 == 45 + overrun, 'NEXT/IRQ timing mismatch'
        cycle_start = operation[0] + cycle_offset
        assert cycle_start == setting - 1 + overrun, 'test/Fuse epoch mismatch'
        checks.append(dict(irq_overrun=overrun, next_start=starts[0]-3,
                           machine_cycle_start=cycle_start))
    assert len(checks) == 4, 'expected four complete test frames'
    assert all(int(r['contended']) == 0 and int(r['effect']) == 0 for r in rows), 'unexpected snow eligibility'
    return checks


def geometry(path):
    image = Image.open(path).convert('RGB')
    if image.size != (640, 480):
        raise ValueError('requires default Double-size logical capture')
    def red(p):
        return p[0] > 100 and p[1] < 50 and p[2] < 50
    red_x = [x for x in range(640) if red(image.getpixel((x, 46)))]
    blue_x = [x for x in range(640) if image.getpixel((x, 48))[2] > 100
              and max(image.getpixel((x, 48))[:2]) < 50]
    return dict(red_start=min(red_x) if red_x else None,
                blue_start=min(blue_x) if blue_x else None,
                screen_red_visible=any(red(image.getpixel((x, 48))) for x in range(64, 80)),
                black_active_pixels=sum(image.getpixel((x, 48)) == (0, 0, 0)
                                        for x in range(64, 576)) // 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--programs', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--reference-executable', type=Path)
    parser.add_argument('--allow-paging-image-changes', action='store_true',
                        help='permit and record ptime-only PNG changes in paired clock checks')
    parser.add_argument('--paging-sweep', action='store_true',
                        help='sample all reported ptime points on 128/+2 early/late')
    args = parser.parse_args()
    if args.allow_paging_image_changes and not args.reference_executable:
        parser.error('--allow-paging-image-changes requires --reference-executable')
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    report_path = args.output / 'analysis.json'
    report_path.unlink(missing_ok=True)
    programs = {}
    for name, info in PROGRAMS.items():
        path = args.programs / (name + '.tap')
        if sha(path) != info['sha']:
            raise ValueError(name + ': different TAP version; review provenance before changing pins')
        programs[name] = payload(path.read_bytes())

    def run(executable, label, name, machine, late, delta):
        info, code = PROGRAMS[name], programs[name]
        base = (14112 if machine == '48' else 14134) if name == 'btime' else (14335 if machine == '48' else 14361)
        target = base + delta
        out = args.output / label
        out.mkdir(exist_ok=True)
        mutable = {info['t1'], info['t1']+1, info['framet'], info['framet']+1}
        if name == 'ptime':
            mutable.update((info['pages']+1, info['pages']+2))
        assertions = '\n'.join('fuse.expect(fuse.read8(%d)==%d,"program changed")' % (49152+i, byte)
                               for i, byte in enumerate(code) if 49152+i not in mutable)
        frame_time = 69888 if machine == '48' else 70908
        key = json.dumps('q' if delta > 0 else 'a')
        script = '''fuse.start{machine=%s,rom_directory=%s,late_timings=%s,capture={screen=true}}
fuse.open(%s)
fuse.run{frames=250}
for n=1,%d do
 fuse.key(%s,true);fuse.run{frames=4};fuse.key(%s,false);fuse.run{frames=60}
end
fuse.expect(fuse.read8(%d)+256*fuse.read8(%d)==%d,"unexpected BASIC T setting")
fuse.expect(fuse.read8(%d)+256*fuse.read8(%d)==%d,"wrong measured frame length")
fuse.expect(fuse.registers().i==253,"wrong stage")
fuse.expect(fuse.read_memory(0xfefe,4)=="\\x33\\x33\\xfb\\xc9","wrong IRQ handler")
%s
fuse.trace_snow(%s,100000);fuse.run{frames=4}
local n,d=fuse.stop_snow_trace();fuse.expect(n>0 and d==0)
%s
fuse.save_snapshot(%s)
''' % (json.dumps(machine), json.dumps(str(args.roms.resolve())), str(late).lower(),
       json.dumps(str((args.programs / (name+'.tap')).resolve())), abs(delta), key, key,
       info['t1'], info['t1']+1, target-info['offset'],
       info['framet'], info['framet']+1, frame_time-32768, assertions,
       json.dumps(str(out/'refresh.csv')), assertions, json.dumps(str(out/'state.szx')))
        scenario = out / 'scenario.lua'
        scenario.write_text(script)
        process = subprocess.run([str(executable.resolve()), '--script', str(scenario), '--output', str(out)],
                                 capture_output=True, timeout=120)
        (out/'stderr.txt').write_bytes(process.stderr)
        if process.returncode:
            raise RuntimeError(label + ': ' + process.stderr.decode())
        result = json.loads((out/'result.json').read_text())
        assert result['execution']['actual_machine'] == machine
        assert result['settings']['late_timings'] == late
        assert result['settings']['display']['effective_scaler'] == 'Double size'
        assert result['settings']['display']['colour_mode'] == 'colour'
        with (out/'refresh.csv').open() as source:
            rows = list(csv.DictReader(source))
        if name == 'btime':
            anchor, offset = 49152 + code.index(b'\xd3\xfe'), 4
        elif name == 'stime':
            anchor, offset = 49152 + code.index(b'\x3e\xff\x12') + 2, 1
        else:
            anchor, offset = 49152 + code.index(b'\xed\x59') + 1, 1
        checks = audit(rows, info['next'], anchor, offset, target)
        observed = geometry(out/'screen.png')
        if name == 'btime':
            assert observed['red_start'] is not None and observed['blue_start'] is not None
            assert (observed['red_start'] == observed['blue_start']) == (base+late <= target <= base+late+3)
        elif name == 'stime':
            assert observed['screen_red_visible'] == (target <= base+late)
        return dict(case=label, setting=target, audits=checks, observed=observed), result, out

    cases = [(n, m, l, d) for m in ('48', '128', 'plus2') for l in (False, True)
             for n in ('btime', 'stime') for d in ((-1, 0, 1, 3, 4, 5) if n == 'btime' else (0, 1, 2))]
    if args.paging_sweep:
        cases += [('ptime', m, l, d) for m in ('128', 'plus2')
                  for l in (False, True) for d in range(-3, 17)]
    else:
        cases += [('ptime', '128', False, d) for d in (-3, -2, -1, 0, 1, 8)]
    reports = []
    for name, machine, late, delta in cases:
        label = '%s-%s-%s-%+d' % (name, machine, 'late' if late else 'early', delta)
        current, result, out = run(args.executable, label, name, machine, late, delta)
        if args.reference_executable:
            control, other, directory = run(args.reference_executable, label+'-control', name, machine, late, delta)
            assert result['state'] == other['state'] and result['settings'] == other['settings']
            assert current['audits'] == control['audits']
            for filename in ('state.szx', 'refresh.csv'):
                assert (out/filename).read_bytes() == (directory/filename).read_bytes(), filename
            same_png = (out/'screen.png').read_bytes() == (directory/'screen.png').read_bytes()
            if name != 'ptime' or not args.allow_paging_image_changes:
                assert same_png and current['observed'] == control['observed'], 'screen.png'
            current['control_png_equal'] = same_png
        reports.append(current)
        print(label, current['observed'], flush=True)
    report_path.write_text(json.dumps(dict(
        schema=1, executable_sha256=sha(args.executable),
        paging_image_changes_allowed=args.allow_paging_image_changes,
        reference_executable_sha256=sha(args.reference_executable) if args.reference_executable else None,
        programs=PROGRAMS, cases=reports,
        limits=['CPU/test epoch check, not a physical INT/RAS capture or snow qualification',
                'Machine-cycle entries precede RAM/I/O waits; not physical write strobes',
                '1079-byte ptime identity with forum 1709-byte description unresolved',
                'ptime images are observations, not asserted hardware goldens']), indent=2)+'\n')


if __name__ == '__main__':
    main()
