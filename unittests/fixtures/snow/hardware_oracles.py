#!/usr/bin/env python3
"""Extract private hardware references and make reproducible inspection aids.

Requires Pillow. Never downloads images or uses emulator output. See README.md.
"""

import argparse
import hashlib
import io
import json
from pathlib import Path
import plistlib

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parent


def solve(matrix, values):
    """Solve the eight projective coefficients without a numpy dependency."""
    rows = [list(row) + [value] for row, value in zip(matrix, values)]
    for col in range(len(rows)):
        pivot = max(range(col, len(rows)), key=lambda row: abs(rows[row][col]))
        rows[col], rows[pivot] = rows[pivot], rows[col]
        divisor = rows[col][col]
        if abs(divisor) < 1e-12:
            raise ValueError("Degenerate photographic quadrilateral")
        rows[col] = [value / divisor for value in rows[col]]
        for row in range(len(rows)):
            if row != col:
                factor = rows[row][col]
                rows[row] = [a - factor * b
                             for a, b in zip(rows[row], rows[col])]
    return [row[-1] for row in rows]


def rectify(image, quad):
    matrix, values = [], []
    for (x, y), (u, v) in zip([(0, 0), (256, 0), (256, 192), (0, 192)], quad):
        matrix.extend([[x, y, 1, 0, 0, 0, -u * x, -u * y],
                       [0, 0, 0, x, y, 1, -v * x, -v * y]])
        values.extend([u, v])
    coefficients = solve(matrix, values)
    return image.transform((256, 192), Image.Transform.PERSPECTIVE,
                           coefficients, Image.Resampling.BICUBIC)


def bright_colour(pixel):
    # Reproducible inspection threshold, NOT a Spectrum colour decoder.
    return max(pixel) >= 100 and max(pixel) - min(pixel) >= 45


def measurements(image):
    # Omit the first/final gap because crop uncertainty and the 128K transient
    # make those especially ambiguous. Use only the middle four gap lines.
    gap_rows = [y for y in range(12, 176) if y % 16 in range(10, 14)]
    return {
        "threshold": "max(R,G,B)>=100 and max-min>=45, sRGB photograph",
        "gap_rows": gap_rows,
        "gap_colour_fraction_by_column": [
            round(sum(bright_colour(image.getpixel((x, y)))
                      for y in gap_rows for x in range(col * 8, col * 8 + 8)) /
                  (len(gap_rows) * 8), 4) for col in range(32)],
        "colour_fraction_by_row": [
            round(sum(bright_colour(image.getpixel((x, y)))
                      for x in range(256)) / 256, 4) for y in range(192)],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("webarchive", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "hardware-output")
    args = parser.parse_args()
    manifest = json.loads((ROOT / "hardware-oracles.json").read_text())
    with args.webarchive.open("rb") as source:
        archive = plistlib.load(source)
    resources = archive["WebSubresources"]
    verified = []
    # Authenticate all four resources before writing anything.
    for entry in manifest["photographs"]:
        candidates = [r for r in resources if r["WebResourceURL"] == entry["url"]]
        if len(candidates) != 1:
            raise ValueError("Missing or duplicate attachment %s" % entry["attachment"])
        data = candidates[0]["WebResourceData"]
        if len(data) != entry["bytes"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise ValueError("Checksum mismatch for %s" % entry["filename"])
        image = Image.open(io.BytesIO(data)).convert("RGB")
        if list(image.size) != entry["dimensions"]:
            raise ValueError("Dimensions mismatch for %s" % entry["filename"])
        verified.append((entry, data, image))
    args.output.mkdir(parents=True, exist_ok=True)
    report = {"schema": 1, "references": []}
    for entry, data, image in verified:
        stem = str(entry["attachment"])
        (args.output / entry["filename"]).write_bytes(data)
        record = {"attachment": entry["attachment"], "sha256": entry["sha256"],
                  "role": entry["role"]}
        quad = entry["active_quad_tl_tr_br_bl"]
        if quad is not None:
            corrected = rectify(image, quad)
            corrected.save(args.output / (stem + "-256x192.png"))
            record.update(measurements(corrected))
            enlarged = corrected.resize((1024, 768), Image.Resampling.NEAREST)
            grid = enlarged.copy()
            draw = ImageDraw.Draw(grid)
            for x in range(0, 1024, 32):
                draw.line((x, 0, x, 767), fill=(100, 100, 100))
            for y in range(0, 768, 32):
                draw.line((0, y, 1023, y), fill=(100, 100, 100))
            enlarged.save(args.output / (stem + "-enlarged.png"))
            grid.save(args.output / (stem + "-grid.png"))
            annotated = image.copy()
            ImageDraw.Draw(annotated).line(quad + [quad[0]], fill=(255, 255, 0), width=2)
            annotated.save(args.output / (stem + "-crop-boundary.png"))
        else:
            record["exclusion"] = "Unknown test version and unestablished active boundary"
        report["references"].append(record)
    (args.output / "measurements.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Verified %d photographs; rectified %d. Evidence: %s" %
          (len(verified), sum(e["active_quad_tl_tr_br_bl"] is not None
                              for e, _, _ in verified), args.output))


if __name__ == "__main__":
    main()
