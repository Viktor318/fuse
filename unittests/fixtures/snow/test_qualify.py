#!/usr/bin/env python3
"""Tests of qualification measurements, using synthetic geometry, not goldens."""
import csv
from pathlib import Path
import tempfile
import unittest
import zlib

from PIL import Image, ImageDraw

from qualify import active, features, ram_pages, spatial, streak_coverage, trace_summary


class QualificationTools(unittest.TestCase):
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
                writer.writerow([14363 + 228 + 2, 1, 0, 1, 7])
                writer.writerow([14363 + 228 + 4, 0, 0, 0, -1])
            report = trace_summary(path, '128', True)
            self.assertEqual(report['records'], 2)
            self.assertEqual(report['active_contended_phases'], {2: 1})
            self.assertEqual(report['effect_columns'], {'1:0': 1})


if __name__ == '__main__':
    unittest.main()
