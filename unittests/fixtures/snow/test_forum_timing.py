#!/usr/bin/env python3
"""Synthetic parser/clock/coordinate checks, independent of external media."""
from functools import reduce
from pathlib import Path
import tempfile
import unittest

from PIL import Image

from forum_timing import audit, geometry, payload


class ForumTimingTools(unittest.TestCase):
    def test_payload_bounds_checksum_and_address(self):
        def block(body):
            body = bytes(body)
            body += bytes([reduce(int.__xor__, body)])
            return len(body).to_bytes(2, 'little') + body
        header = bytearray(18)
        header[1] = 3
        header[12:14] = (2).to_bytes(2, 'little')
        header[14:16] = (49152).to_bytes(2, 'little')
        tape = block(header) + block(b'\xff\x00\xc9')
        self.assertEqual(payload(tape), b'\x00\xc9')
        for bad in (b'', tape[:-1], tape + b'\x01', tape[:-1] + bytes([tape[-1] ^ 1])):
            with self.assertRaises(ValueError):
                payload(bad)
        header[14:16] = (32768).to_bytes(2, 'little')
        with self.assertRaises(ValueError):
            payload(block(header) + block(b'\xff\x00\xc9'))

    def test_clock_epoch_includes_observed_irq_overrun(self):
        rows = []
        for overrun in range(4):
            for time, pc in ((22+overrun, 0xfefe), (48+overrun, 49187), (95+overrun, 49202)):
                rows.append(dict(time=time, pc=pc, cycle=0, contended=0, effect=0))
        rows.append(dict(time=5, pc=0, cycle=1, contended=0, effect=0))
        checks = audit(rows, 49187, 49202, 4, 100)
        self.assertEqual([c['machine_cycle_start'] for c in checks], [99, 100, 101, 102])
        self.assertEqual([c['next_start'] for c in checks], [45, 46, 47, 48])
        rows[2]['time'] += 1
        with self.assertRaises(AssertionError):
            audit(rows, 49187, 49202, 4, 100)
        rows[2]['time'] -= 1
        rows[0]['contended'] = 1
        with self.assertRaises(AssertionError):
            audit(rows, 49187, 49202, 4, 100)

    def test_known_logical_capture_coordinates(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'screen.png'
            image = Image.new('RGB', (640, 480), (192, 192, 192))
            image.putpixel((64, 46), (192, 0, 0))
            image.putpixel((64, 48), (0, 0, 192))
            image.putpixel((66, 48), (192, 0, 0))
            for x in (100, 101):
                image.putpixel((x, 48), (0, 0, 0))
            image.save(path)
            self.assertEqual(geometry(path), dict(red_start=64, blue_start=64,
                                                 screen_red_visible=True, black_active_pixels=1))
            Image.new('RGB', (320, 240)).save(path)
            with self.assertRaises(ValueError):
                geometry(path)


if __name__ == '__main__':
    unittest.main()
