#!/usr/bin/env python3
"""Tests of qualification measurements, using synthetic geometry, not goldens."""
import csv
from pathlib import Path
import tempfile
import unittest
import zlib

from PIL import Image, ImageDraw

from qualify import (active, features, photographic_matches, ram_pages, spatial,
                     streak_coverage, trace_summary)
from ula128_alignment import audit, next_out_refresh, program_payload


class QualificationTools(unittest.TestCase):
    def test_either_timing_variant_satisfies_photographic_columns(self):
        rows = [dict(attachment=a, case=v, expected_gap_columns=[0, 14, 28],
                     observed=dict(dominant_gap_columns=cols))
                for a in (6190, 6191, 6192)
                for v, cols in [('early', [2, 16]), ('late', [0, 14, 28])]]
        self.assertEqual(photographic_matches(rows),
                         {6190: ['late'], 6191: ['late'], 6192: ['late']})

    def test_missing_column_match_is_not_qualified(self):
        rows = [dict(attachment=a, case='late', expected_gap_columns=[0, 14, 28],
                     observed=dict(dominant_gap_columns=[0, 14, 28] if a != 6192 else [2, 16]))
                for a in (6190, 6191, 6192)]
        with self.assertRaisesRegex(AssertionError, '6192'):
            photographic_matches(rows)

    def test_spatial_edges_and_gap_sampling(self):
        normal = Image.new('RGB', (256, 192))
        snow = normal.copy()
        snow.putpixel((0, 12), (255, 0, 0))
        snow.putpixel((255, 191), (0, 255, 0))
        metrics, mask = spatial(snow, normal)
        self.assertEqual(metrics['changed_pixels'], 2)
        self.assertEqual(metrics['changed_pixels_by_column'][0], 1)
        self.assertEqual(metrics['changed_pixels_by_column'][31], 1)
        self.assertEqual(sum(metrics['gap_changed_pixels_by_column']), 1)
        self.assertEqual(mask.getpixel((0, 12)), 255)
        self.assertEqual(mask.getpixel((1, 12)), 0)

    def test_independent_band_and_column_geometry(self):
        image = Image.new('RGB', (256, 192))
        draw = ImageDraw.Draw(image)
        for y in range(0, 192, 16):
            draw.rectangle((0, y, 255, y+7), fill=(0, 255, 0))
        for c in (0, 14, 28):
            draw.rectangle((c*8, 0, c*8+7, 191), fill=(255, 0, 255))
        self.assertEqual(features(image)['dominant_gap_columns'], [0, 14, 28])
        self.assertEqual(features(image)['coloured_band_runs'], [[y, y+8] for y in range(0, 192, 16)])
        self.assertEqual(streak_coverage(image, [0, 14, 28]), 1)
        self.assertEqual(streak_coverage(image, [12, 26]), 0)

    def test_margin_and_missing_colour(self):
        image = Image.new('RGB', (256, 192))
        self.assertIsNone(streak_coverage(image, [0]))
        ImageDraw.Draw(image).line((9, 0, 9, 191), fill=(255, 0, 0))
        self.assertEqual(streak_coverage(image, [0], margin=1), 0)
        self.assertEqual(streak_coverage(image, [0], margin=2), 1)

    def test_capture_coordinates(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'screen.png'
            image = Image.new('RGB', (640, 480))
            ImageDraw.Draw(image).rectangle((64, 48, 65, 49), fill=(255, 0, 0))
            image.save(path)
            cropped = active(path)
            self.assertEqual(cropped.size, (256, 192))
            self.assertEqual(cropped.getpixel((0, 0)), (255, 0, 0))
            self.assertEqual(cropped.getpixel((1, 0)), (0, 0, 0))
            Image.new('RGB', (320, 240)).save(path)
            with self.assertRaises(ValueError):
                active(path)

    def test_physical_ram_compression(self):
        def block(page, payload, compressed):
            body = bytes((int(compressed), 0, page)) + (zlib.compress(payload) if compressed else payload)
            return b'RAMP' + len(body).to_bytes(4, 'little') + body
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'state.szx'
            page = bytes(range(256)) * 64
            header = b'ZXST\x01\x05\x01\x00'
            path.write_bytes(header + block(5, page, False) + block(7, page[::-1], True))
            self.assertEqual(ram_pages(path), {5: page, 7: page[::-1]})
            for bad in (header, header + b'RA', header + block(5, page, True)[:-1],
                        header + block(5, b'bad', False),
                        header + block(5, page, True) + block(5, page, False)):
                path.write_bytes(bad)
                with self.assertRaises(ValueError):
                    ram_pages(path)

    def test_phase_is_relative_to_line_not_frame(self):
        # 228 is not divisible by eight: using a frame-wide modulo is wrong.
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'refresh.csv'
            with path.open('w') as output:
                writer = csv.writer(output)
                writer.writerow(['time', 'effect', 'column', 'contended', 'refresh_page'])
                writer.writerow([14362 + 228 + 2, 1, 0, 1, 7])
                writer.writerow([14362 + 228 + 4, 0, 0, 0, -1])
            report = trace_summary(path, '128', True)
            self.assertEqual(report['group_origin'], 14362)
            self.assertEqual(report['records'], 2)
            self.assertEqual(report['active_contended_phases'], {2: 1})
            self.assertEqual(report['effect_columns'], {'1:0': 1})


class AlignmentTools(unittest.TestCase):
    def test_original_block_extraction(self):
        code = bytes(9152)
        block = (9154).to_bytes(2, 'little') + b'\xff' + code + b'\xff'
        self.assertEqual(program_payload(block), code)
        for bad in (block[:-1], block[:-1] + b'\x00', block + block, b'\x01\x00\xff'):
            with self.assertRaises(ValueError):
                program_payload(bad)

    def test_uncontended_even_port_boundaries(self):
        self.assertEqual(next_out_refresh(100, False), 108)
        self.assertEqual(next_out_refresh(14358, False), 14366)
        self.assertEqual(next_out_refresh(14359, False), 14373)
        self.assertEqual(next_out_refresh(14369, False), 14381)
        self.assertEqual(next_out_refresh(14370, True), 14382)
        t = 14361 + 192*228
        self.assertEqual(next_out_refresh(t, False), t+8)

    def test_relative_irq_and_io_audit(self):
        code = bytearray(9152)
        code[0xa000-0x9c40:0xa002-0x9c40] = b'\xed\x71'
        code[0xbfea-0x9c40:0xbfed-0x9c40] = b'\xaf\xdb\xfe'
        rows = []
        for frame in range(4):
            events = [(22, 0xffff), (34, 0xfff4), (38, 0xfff5), (48, 0x9c4a)]
            events += [(58+28*n, 0x9c4d) for n in range(312)]
            events += [(14365, 0xa000), (14369, 0xa001), (14381, 0xa002), (67233, 0xbfeb)]
            for time, pc in events:
                rows.append([time, pc, 0, len(rows) % 128, 254, 7, 1, 0, 0])
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'refresh.csv'
            def save():
                with path.open('w') as output:
                    writer = csv.writer(output)
                    writer.writerow(['time', 'pc', 'cycle', 'r', 'i', 'refresh_page',
                                     'contended', 'effect', 'column'])
                    writer.writerows(rows)
            save()
            self.assertEqual(len(audit(path, code, False)['frames']), 4)
            rows[-2][0] += 1
            save()
            with self.assertRaises(AssertionError):
                audit(path, code, False)


if __name__ == '__main__':
    unittest.main()
