#!/usr/bin/env python3
"""Audit original ULA128 startup and CPU timing without changing any clock/data.

This is an investigation, NOT a hardware timing oracle or a passing snow test.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import subprocess

from qualify import ROOT, ram_pages, sha, trace_summary


def program_payload(tap):
    offset, matches = 0, []
    while offset < len(tap):
        if offset + 2 > len(tap):
            raise ValueError('Truncated TAP length')
        length = int.from_bytes(tap[offset:offset+2], 'little')
        data = tap[offset+2:offset+2+length]
        offset += 2 + length
        if len(data) != length or length < 2:
            raise ValueError('Truncated TAP block')
        check = 0
        for byte in data:
            check ^= byte
        if check:
            raise ValueError('Bad TAP block checksum')
        if length == 9154 and data[0] == 255:
            matches.append(data[1:-1])
    if len(matches) != 1:
        raise ValueError('Expected one original $9c40..$bfff program block')
    return matches[0]


def next_out_refresh(time, late):
    # Published uncontended-even-port N:1,C:3 rule. Here BC=$02fe.
    # time is the second opcode M1 T4 start; M1 ends at time+1.
    sample = time + 2
    elapsed = sample - (14361 + late)
    delay = 0
    if elapsed >= 0 and elapsed // 228 < 192 and elapsed % 228 < 128:
        delay = (6, 5, 4, 3, 2, 1, 0, 0)[elapsed % 228 % 8]
    return time + 8 + delay  # Remaining M1, I/O and following M1 T1..T3.


def audit(path, code, late):
    with path.open() as source:
        rows = list(csv.DictReader(source))
    assert all((int(b['r']) - int(a['r'])) & 127 == 1
               for a, b in zip(rows, rows[1:])), 'missing or unexpected refresh increment'
    frames, frame, previous = [], [], -1
    for row in rows:
        time = int(row['time'])
        if time < previous:
            frames.append(frame); frame = []
        frame.append(row); previous = time
    if frame:
        frames.append(frame)
    reports = []
    for frame in frames:
        # The trace starts after a completed frame's IRQ service. A final IRQ
        # alone may belong to the next frame; it contains no original program.
        if not any(int(r['pc']) == 0x9c4d for r in frame):
            continue
        normal = [r for r in frame if int(r['cycle']) == 0]
        in_codes = (0x40, 0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78)
        exit_polls = 0
        for r in normal:
            pc = int(r['pc'])
            assert 0x9c40 <= pc < 0xc000 or pc in (0xfff4, 0xfff5, 0xffff), 'wrong program stage'
            if 0x9c40 <= pc < 0xc000:
                index = pc - 0x9c40
                if code[index] == 0xdb:
                    # XOR A; IN A,($fe) is the sole post-drawing exit poll,
                    # not a phase-selection UI. No keys are pressed here.
                    assert pc == 0xbfeb and code[index-1:index+2] == b'\xaf\xdb\xfe', 'unexpected IN'
                    assert int(r['time']) >= 14361 + late + 192*228, 'active-video input'
                    exit_polls += 1
                assert not (index and code[index-1] == 0xed and code[index] in in_codes), 'unexpected IN'
        assert exit_polls == 1, 'did not execute the original exit polling path'
        loop = [int(r['time']) for r in normal if int(r['pc']) == 0x9c4d]
        # IM2=19T; JR at FFFF wraps its operand into ROM address $0000's F3 (-13), then
        # EI=4T, RET=10T, LD BC,0138=10T. The five-instruction loop is 28T.
        # HALT's four-T polling cadence permits a natural 0..3T IRQ overrun.
        irq_overrun = int(normal[0]['time']) - 22
        assert 0 <= irq_overrun <= 3, 'unexpected IRQ entry latency'
        anchors = [(0xffff, 22), (0xfff4, 34), (0xfff5, 38), (0x9c4a, 48)]
        assert [(int(r['pc']), int(r['time'])) for r in normal[:4]] == [
            (pc, t + irq_overrun) for pc, t in anchors], 'IRQ handler schedule differs'
        assert loop == [58 + irq_overrun + 28*n for n in range(312)], 'delay schedule differs'
        active = []
        for r in normal:
            t = int(r['time']) - (14361 + late)
            if t >= 0 and t // 228 < 192 and t % 228 < 128:
                active.append(r)
        checks = Counter()
        outcodes = (0x41, 0x49, 0x51, 0x59, 0x61, 0x69, 0x71, 0x79)
        for a, b in zip(active, active[1:]):
            t, u = int(a['time']), int(b['time'])
            if (t-14361-late) // 228 != (u-14361-late) // 228:
                continue
            pc, following = int(a['pc']), int(b['pc'])
            assert 0x9c40 <= pc < 0xc000 and following == pc+1, 'unexpected active control flow'
            opcode = code[pc-0x9c40]
            if opcode in (0, 0xed):
                expected = t+4
                checks['nop_or_prefix'] += 1
            else:
                assert opcode in outcodes and code[pc-0x9c41] == 0xed, 'unexpected active instruction'
                expected = next_out_refresh(t, late)
                checks['out_n1_c3'] += 1
            assert u == expected, (hex(pc), t, u, expected)
        assert active and checks['out_n1_c3'], 'did not reach the original I/O test'
        assert all(int(r['i']) == 254 and int(r['refresh_page']) == 7 and int(r['contended'])
                   for r in active), 'refresh mapping changed'
        reports.append(dict(irq_overrun=irq_overrun, exit_polls=exit_polls, delay_loop_m1s=len(loop),
                            active_m1s=len(active), checks=dict(checks)))
    assert len(reports) == 4, 'expected four complete original program frames'
    return dict(frames=reports, classification=trace_summary(path, '128', late))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / 'alignment-output')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report_path = args.output / 'analysis.json'
    report_path.unlink(missing_ok=True)
    fixture = next(f for f in json.loads((ROOT / 'programs.json').read_text()) if f['file'] == 'ula128.tap')
    tap = ROOT / 'programs' / fixture['file']
    if sha(tap) != fixture['sha256']:
        raise ValueError('ULA128 TAP checksum mismatch')
    code = program_payload(tap.read_bytes())
    binary = (args.output / 'original-program.bin').resolve()
    binary.write_bytes(code)
    literal = '"' + ''.join('\\x%02x' % byte for byte in code) + '"'
    results = []
    for traps in (True, False):
        for late in (False, True):
            name = ('traps' if traps else 'rom-loader') + ('-late' if late else '-early')
            out = args.output / name
            out.mkdir(exist_ok=True)
            trace = (out / 'refresh.csv').resolve()
            snap = (out / 'state.szx').resolve()
            script = out / 'scenario.lua'
            script.write_text('''fuse.start{machine="128",rom_directory=%s,tape_traps=%s,late_timings=%s,capture={screen=true}}
local code=%s
fuse.open(%s)
local entered=false
for n=1,800 do
 fuse.run{frames=10}
 if fuse.registers().i==254 and fuse.read_memory(0x9c40,#code)==code then entered=true;break end
end
fuse.expect(entered,"original code did not finish loading")
fuse.run{frames=200}
fuse.expect(fuse.read_memory(0x9c40,#code)==code,"program was modified")
fuse.expect(fuse.registers().i==254,"wrong refresh register")
fuse.expect(fuse.read8(0x9c49)==0x76 and fuse.read8(0xffff)==0x18 and
 fuse.read8(0)==0xf3 and fuse.read8(0xfff4)==0xfb and fuse.read8(0xfff5)==0xc9,"wrong IRQ/HALT program")
fuse.trace_snow(%s,100000)
fuse.run{frames=4}
local n,d=fuse.stop_snow_trace();fuse.expect(n>0 and d==0)
fuse.expect(fuse.read_memory(0x9c40,#code)==code,"program changed during trace")
fuse.save_snapshot(%s)
''' % (json.dumps(str(args.roms.resolve())), str(traps).lower(), str(late).lower(),
       literal, json.dumps(str(tap.resolve())), json.dumps(str(trace)), json.dumps(str(snap))))
            process = subprocess.run([str(args.executable.resolve()), '--script', str(script.resolve()),
                                      '--output', str(out.resolve())], capture_output=True, timeout=120)
            (out / 'stderr.txt').write_bytes(process.stderr)
            if process.returncode:
                raise RuntimeError(name + ': ' + process.stderr.decode())
            result = json.loads((out / 'result.json').read_text())
            assert result['execution']['actual_machine'] == '128'
            assert result['settings']['late_timings'] == late and result['settings']['tape_traps'] == traps
            assert ram_pages(snap)[2][0x1c40:] == code
            report = audit(trace, code, late)
            effects = report['classification']['effects']
            assert effects.get(2, 0) > 0 and effects.get(1, 0) == 0, 'original double effect missing'
            results.append(dict(name=name, audit=report, state=result['state']))
            print(name, report, flush=True)
    report_path.write_text(json.dumps(dict(
        executable_sha256=sha(args.executable), tap_sha256=sha(tap),
        code_sha256=hashlib.sha256(code).hexdigest(), cases=results,
        status='Original ULA128 double exercised; fetch origin bound to first six-T slot, not renderer coordinate'), indent=2)+'\n')


if __name__ == '__main__':
    main()
