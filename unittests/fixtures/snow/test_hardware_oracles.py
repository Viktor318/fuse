"""Synthetic tests for photographic extraction; no private fixtures required."""

import contextlib
import hashlib
import io
import json
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image, ImageDraw

import hardware_oracles as oracle


class HardwareOracleTest(unittest.TestCase):
    def test_identity_rectification(self):
        image = Image.new("RGB", (256, 192))
        image.putdata([(x, y, (x + y) % 256)
                       for y in range(192) for x in range(256)])
        result = oracle.rectify(image, [(0, 0), (256, 0), (256, 192), (0, 192)])
        for xy in [(20, 30), (150, 100), (240, 180)]:
            for actual, expected in zip(result.getpixel(xy), image.getpixel(xy)):
                self.assertLessEqual(abs(actual - expected), 1)

    def test_perspective_corner_mapping(self):
        quad = [(10, 20), (290, 5), (270, 230), (30, 210)]
        image = Image.new("RGB", (320, 240))
        colours = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)]
        draw = ImageDraw.Draw(image)
        for (x, y), colour in zip(quad, colours):
            draw.rectangle((x - 4, y - 4, x + 4, y + 4), fill=colour)
        result = oracle.rectify(image, quad)
        self.assertEqual(result.size, (256, 192))
        for xy, colour in zip([(0, 0), (255, 0), (255, 191), (0, 191)], colours):
            self.assertEqual(result.getpixel(xy), colour)

    def test_degenerate_geometry_rejected(self):
        with self.assertRaises(ValueError):
            oracle.rectify(Image.new("RGB", (20, 20)), [(0, 0)] * 4)

    def test_gap_measurement(self):
        image = Image.new("RGB", (256, 192))
        for y in range(192):
            for x in range(112, 120):
                image.putpixel((x, y), (0, 255, 255))
        measurement = oracle.measurements(image)
        fractions = measurement["gap_colour_fraction_by_column"]
        self.assertEqual(fractions[14], 1)
        self.assertEqual(sum(fractions), 1)
        self.assertEqual(len(measurement["colour_fraction_by_row"]), 192)

    def test_extraction_and_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = Image.new("RGB", (256, 192), "cyan")
            buffer = io.BytesIO()
            image.save(buffer, format="PNG")
            data = buffer.getvalue()
            entry = dict(attachment=1, filename="test.png", url="https://example.test/1",
                         sha256=hashlib.sha256(data).hexdigest(), bytes=len(data),
                         dimensions=[256, 192], role="synthetic",
                         active_quad_tl_tr_br_bl=[(0, 0), (256, 0), (256, 192), (0, 192)])
            (root / "hardware-oracles.json").write_text(json.dumps({"photographs": [entry]}))
            archive = root / "test.webarchive"
            archive.write_bytes(plistlib.dumps({"WebSubresources": [
                {"WebResourceURL": entry["url"], "WebResourceData": data}]}))
            output = root / "output"
            args = ["hardware_oracles.py", str(archive), "--output", str(output)]
            with patch.object(oracle, "ROOT", root), patch.object(sys, "argv", args):
                with contextlib.redirect_stdout(io.StringIO()):
                    oracle.main()
                self.assertEqual((output / "test.png").read_bytes(), data)
                self.assertTrue((output / "1-256x192.png").exists())
                report = json.loads((output / "measurements.json").read_text())
                self.assertEqual(report["references"][0]["attachment"], 1)
                # A checksum failure must not even create its output directory.
                entry["sha256"] = "0" * 64
                (root / "hardware-oracles.json").write_text(json.dumps({"photographs": [entry]}))
                args[-1] = str(root / "bad-output")
                with self.assertRaisesRegex(ValueError, "Checksum mismatch"):
                    oracle.main()
                self.assertFalse((root / "bad-output").exists())
                # Reject a missing resource before writing anything, too.
                entry["url"] = "https://example.test/missing"
                (root / "hardware-oracles.json").write_text(json.dumps({"photographs": [entry]}))
                with self.assertRaisesRegex(ValueError, "Missing or duplicate"):
                    oracle.main()


if __name__ == "__main__":
    unittest.main()
