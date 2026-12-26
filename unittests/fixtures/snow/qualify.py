#!/usr/bin/env python3
"""Private Lua/PNG snow qualification against independent photo observations.

Requires Pillow, local authenticated TAPs/photos and a pre-rendering fuse-lua.
Never replaces photographic expectations or makes emulator pixel goldens.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import subprocess
import zlib

from PIL import Image, ImageChops, ImageDraw

from hardware_oracles import bright_colour, measurements, rectify

ROOT = Path(__file__).resolve().parent


def photographic_matches(comparisons):
    """Require the independent byte-column pattern in either timing variant."""
    result = {}
    for attachment in (6190, 6191, 6192):
        matches = [r['case'] for r in comparisons if r['attachment'] == attachment
                   and r['observed']['dominant_gap_columns'] == r['expected_gap_columns']]
        if not matches:
            raise AssertionError('No timing variant matches photograph %d columns' % attachment)
        result[attachment] = matches
    return result


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def active(path):
    image = Image.open(path).convert('RGB')
    if image.size != (640, 480):
        raise ValueError('Expected default Double-size logical capture: ' + str(path))
    return image.crop((64, 48, 576, 432)).resize((256, 192), Image.Resampling.NEAREST)


def ram_pages(path):
    data = path.read_bytes()
    if data[:4] != b'ZXST':
        raise ValueError('Not an SZX: ' + str(path))
    offset, pages = 8, {}
    while offset < len(data):
        if offset + 8 > len(data):
            raise ValueError('Truncated SZX block header')
        tag = data[offset:offset+4]
        length = int.from_bytes(data[offset+4:offset+8], 'little')
        body = data[offset+8:offset+8+length]
        if len(body) != length:
            raise ValueError('Truncated SZX')
        if tag == b'RAMP':
            if len(body) < 3:
                raise ValueError('Truncated RAM header')
            flags = int.from_bytes(body[:2], 'little')
            page = zlib.decompress(body[3:]) if flags & 1 else body[3:]
            if len(page) != 16384 or body[2] in pages:
                raise ValueError('Invalid RAM page')
            pages[body[2]] = page
        offset += 8 + length
    if not pages:
        raise ValueError('SZX contains no RAM pages')
    return pages


def spatial(image, reference):
    difference = ImageChops.difference(image, reference).convert('RGB')
    changed = [[max(difference.getpixel((x, y))) != 0 for x in range(256)]
               for y in range(192)]
    mask = Image.new('L', (256, 192))
    mask.putdata([255 if p else 0 for row in changed for p in row])
    gaps = measurements(image)['gap_rows']
    return dict(changed_pixels=sum(map(sum, changed)),
                changed_pixels_by_column=[sum(changed[y][x] for y in range(192)
                                              for x in range(c*8, c*8+8)) for c in range(32)],
                gap_changed_pixels_by_column=[sum(changed[y][x] for y in gaps
                                                  for x in range(c*8, c*8+8)) for c in range(32)]), mask


def features(image):
    m = measurements(image)
    runs, start = [], None
    for y, fraction in enumerate(m['colour_fraction_by_row'] + [0]):
        if fraction >= .35 and start is None:
            start = y
        elif fraction < .35 and start is not None:
            if y - start >= 3:
                runs.append([start, y])
            start = None
    return dict(dominant_gap_columns=[c for c, v in enumerate(m['gap_colour_fraction_by_column'])
                                     if v >= .25], coloured_band_runs=runs)


def streak_coverage(image, columns, margin=2):
    gaps = measurements(image)['gap_rows']
    inside = total = 0
    for y in gaps:
        for x in range(256):
            if bright_colour(image.getpixel((x, y))):
                total += 1
                inside += any(c*8-margin <= x < c*8+8+margin for c in columns)
    return inside / total if total else None


def trace_summary(path, machine, late):
    origin, length = (14335, 224) if machine == '48' else (14361, 228)
    origin += late
    effects, columns, phases = Counter(), Counter(), Counter()
    records = 0
    with path.open() as source:
        for row in csv.DictReader(source):
            records += 1
            effect = int(row['effect'])
            effects[effect] += 1
            if effect:
                columns[str(effect) + ':' + row['column']] += 1
            elapsed = int(row['time']) - origin
            if (elapsed >= 0 and elapsed // length < 192 and elapsed % length < 128
                    and int(row['contended']) and int(row['refresh_page']) >= 0):
                phases[elapsed % length % 8] += 1
    return dict(group_origin=origin, records=records, effects=dict(effects),
                effect_columns=dict(columns), active_contended_phases=dict(phases))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('roms', type=Path)
    parser.add_argument('--reference-executable', type=Path, required=True)
    parser.add_argument('--snapshots', type=Path, default=ROOT / 'baseline-output')
    parser.add_argument('--photos', type=Path, default=ROOT / 'hardware-output')
    parser.add_argument('--output', type=Path, default=ROOT / 'qualification-output')
    parser.add_argument('--frames', type=int, default=8)
    args = parser.parse_args()
    if not 2 <= args.frames <= 32:
        parser.error('--frames must be 2..32')
    args.output.mkdir(parents=True, exist_ok=True)
    fixtures = json.loads((ROOT / 'programs.json').read_text())
    baselines = json.loads((args.snapshots / 'summary.json').read_text())
    expectations = json.loads((ROOT / 'expectations.json').read_text())
    photos = json.loads((ROOT / 'hardware-oracles.json').read_text())
    photo_images, photo_report = {}, []
    for photo in photos['photographs']:
        path = args.photos / photo['filename']
        if sha(path) != photo['sha256']:
            raise ValueError('Photo checksum mismatch: ' + str(path))
        if photo['active_quad_tl_tr_br_bl'] is None:
            continue  # Attachment6268 is explicitly excluded, not a pixel oracle.
        image = rectify(Image.open(path).convert('RGB'), photo['active_quad_tl_tr_br_bl'])
        photo_images[photo['attachment']] = image
        m = measurements(image)
        photo_report.append(dict(attachment=photo['attachment'], sha256=sha(path),
                                 features=features(image), measurements=m))

    def run(executable, name, source, machine, late, body):
        out = args.output / name
        out.mkdir(exist_ok=True)
        script = out / 'scenario.lua'
        script.write_text('fuse.start{machine=%s,rom_directory=%s,late_timings=%s,capture={screen=true}}\n'
                          'fuse.open(%s)\n%s\nfuse.save_snapshot(%s)\n' %
                          (json.dumps(machine), json.dumps(str(args.roms.resolve())),
                           str(late).lower(), json.dumps(str(source.resolve())), body,
                           json.dumps(str((out / 'state.szx').resolve()))))
        process = subprocess.run([str(executable.resolve()), '--script', str(script.resolve()),
                                  '--output', str(out.resolve())], capture_output=True, timeout=90)
        (out / 'stderr.txt').write_bytes(process.stderr)
        if process.returncode:
            raise RuntimeError(name + ': ' + process.stderr.decode())
        result = json.loads((out / 'result.json').read_text())
        assert result['settings']['late_timings'] == late, name
        assert result['execution']['actual_machine'] == machine, name
        return out, result

    def compare(current, control, clean=False):
        assert current[1]['state'] == control[1]['state'], (current[0], 'CPU/machine state')
        assert current[1]['settings'] == control[1]['settings'], (current[0], 'settings')
        assert ram_pages(current[0] / 'state.szx') == ram_pages(control[0] / 'state.szx'), 'RAM contamination'
        assert (current[0] / 'state.szx').read_bytes() == (control[0] / 'state.szx').read_bytes(), 'SZX state'
        if clean:
            assert (current[0] / 'screen.png').read_bytes() == (control[0] / 'screen.png').read_bytes(), 'stale pixels'

    cases = []
    for fixture in fixtures:
        tap = ROOT / 'programs' / fixture['file']
        if len(tap.read_bytes()) != fixture['bytes'] or sha(tap) != fixture['sha256']:
            raise ValueError('TAP checksum mismatch: ' + str(tap))
        machines = fixture['machines'] + (['128'] if fixture['file'] == 'snowhold.tap' else [])
        for machine in machines:
            for late in (False, True):
                name = tap.stem + '-' + machine + ('-late' if late else '-early')
                source = args.snapshots / name / 'running.szx'
                if fixture['file'] == 'snowhold.tap' and machine == '128':
                    boot = '''local entered=false
for n=1,200 do
 fuse.run{frames=10}
 local r=fuse.registers()
 if r.i==0x40 and r.pc>=0xc350 and r.pc<0xc500 then entered=true;break end
end
fuse.expect(entered,"Snow Hold did not enter its known RAM routine")
fuse.run{frames=20}
'''
                    initial = run(args.executable, name + '-entry', tap, machine, late, boot)
                    source = initial[0] / 'state.szx'
                else:
                    entry = next(b for b in baselines if b['fixture'] == fixture['file'] and
                                 b['machine'] == machine and b['late_timings'] == late)
                    if sha(source) != entry['performance']['snapshot_sha256']:
                        raise ValueError('Snapshot checksum mismatch: ' + str(source))
                original = ram_pages(source)
                samples = []
                for frame in range(1, args.frames + 1):
                    label = name + '-%02d' % frame
                    trace = (args.output / label / 'refresh.csv').resolve()
                    before = 'fuse.run{frames=%d}\n' % (frame-1) if frame > 1 else ''
                    body = before + 'fuse.trace_snow(%s,100000)\nfuse.run{frames=1}\n' \
                        'local n,d=fuse.stop_snow_trace()\nfuse.expect(n>0 and d==0)\n' % json.dumps(str(trace))
                    current = run(args.executable, label, source, machine, late, body)
                    control = run(args.reference_executable, label + '-control', source, machine, late,
                                  before + 'fuse.run{frames=1}')
                    compare(current, control)
                    if frame == 1:
                        first = current
                    image, normal = active(current[0] / 'screen.png'), active(control[0] / 'screen.png')
                    diff, mask = spatial(image, normal)
                    image.save(current[0] / 'active.png')
                    mask.save(current[0] / 'difference.png')
                    m = measurements(image)
                    pages = ram_pages(current[0] / 'state.szx')
                    samples.append(dict(frame=frame, png_sha256=sha(current[0] / 'screen.png'),
                                        active_sha256=hashlib.sha256(image.tobytes()).hexdigest(),
                                        normal_png_sha256=sha(control[0] / 'screen.png'),
                                        spatial=diff, features=features(image), measurements=m,
                                        trace=trace_summary(trace, machine, late),
                                        screen_ram_unchanged={str(p): pages[p][:6912] == original[p][:6912]
                                                              for p in (5, 7) if p in pages and p in original}))
                repeated = run(args.executable, name + '-repeat', source, machine, late, 'fuse.run{frames=1}')
                compare(repeated, first, clean=True)  # Fresh process, tracing disabled.
                # Space is an authenticated source-level exit only for Snow Hold.
                if fixture['file'] == 'snowhold.tap':
                    leave = 'fuse.run{frames=8}\nfuse.key("space",true)\nfuse.run{frames=2}\n' \
                            'fuse.key("space",false)\nfuse.run{frames=3}\n' \
                            'fuse.expect(fuse.registers().i==0x3f,"Space did not exit")'
                    restoration = 'Space exit'
                else:
                    leave = 'fuse.run{frames=8}\nfuse.reset("soft")\nfuse.run{frames=3}'
                    restoration = 'soft reset; software exit protocol not qualified'
                current = run(args.executable, name + '-restore', source, machine, late, leave)
                control = run(args.reference_executable, name + '-restore-control', source, machine, late, leave)
                compare(current, control, clean=True)
                cases.append(dict(name=name, fixture=fixture['file'], tap_sha256=fixture['sha256'],
                                  machine=machine, late_timings=late, source_sha256=sha(source),
                                  distinct_images=len({s['active_sha256'] for s in samples}),
                                  cpu_settings_ram_equal_to_control=True, fresh_untraced_repeat_equal=True,
                                  clean_restoration=restoration,
                                  samples=samples))
                print(name, 'distinct PNGs', cases[-1]['distinct_images'],
                      'effect counts', [s['trace']['effects'] for s in samples], flush=True)
    comparisons = []
    for attachment in (6190, 6191, 6192):
        expected = next(r for r in expectations['references'] if r['attachment'] == attachment)
        model = '128' if attachment == 6192 else '48'
        for variant in ('early', 'late'):
            image = active(args.output / ('snowhold-' + model + '-' + variant + '-01') / 'screen.png')
            comparisons.append(dict(attachment=attachment, case='snowhold-' + model + '-' + variant,
                                    expected_gap_columns=expected['gap_corruption_columns'],
                                    observed=features(image),
                                    colour_gap_energy_in_expected_intervals=streak_coverage(
                                        image, expected['gap_corruption_columns']),
                                    photo_colour_gap_energy_in_expected_intervals=streak_coverage(
                                        photo_images[attachment], expected['gap_corruption_columns'])))
    accepted = photographic_matches(comparisons)
    for attachment in (6190, 6191, 6192):
        model = '128' if attachment == 6192 else '48'
        sheet = Image.new('RGB', (1536, 420), 'white')
        draw = ImageDraw.Draw(sheet)
        images = [photo_images[attachment]] + [active(args.output / ('snowhold-' + model + '-' + variant + '-01') / 'screen.png')
                                              for variant in ('early', 'late')]
        for col, (image, title) in enumerate(zip(images, ['Photo %d (Snow Hold confirmed; phase unknown)' % attachment,
                                                        'Supplied TAP, early', 'Supplied TAP, late'])):
            sheet.paste(image.resize((512, 384), Image.Resampling.NEAREST), (col*512, 28))
            draw.text((col*512+4, 6), title, fill='black')
        sheet.save(args.output / ('comparison-%d.png' % attachment))
    report = dict(schema=1, executable_sha256=sha(args.executable),
                  reference_executable_sha256=sha(args.reference_executable),
                  hardware_expectations_sha256=sha(ROOT / 'expectations.json'),
                  frames=args.frames, photo_measurements=photo_report, cases=cases,
                  photographic_comparisons=comparisons,
                  photographic_acceptance=accepted,
                  limits=expectations['uncertainties'])
    (args.output / 'analysis.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    main()
