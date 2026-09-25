#!/usr/bin/env python3
"""Compare two frames of the same picture (OBS-10): what PyroWave costs.

    python3 scripts/obs10_compare.py reference.png test.png [--floor-db DB]

Both are `lunalux-probe --png-every` snapshots of the OBS output — one
with the picture sent uncompressed, one with it through PyroWave — so
everything OBS itself does to a picture (its 8-bit canvas, its colour
conversions) is in both, and what differs is the codec. Prints the PSNR
and the worst channel difference, as JSON on the last line, and exits 1
when the PSNR is under the floor.

Standard library only; the PNG reader is wire_probe.py's.
"""

import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wire_probe import read_png  # noqa: E402


def pixels(path):
    width, height, pixel = read_png(path)
    return width, height, pixel


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("reference")
    parser.add_argument("test")
    parser.add_argument("--floor-db", type=float, default=40.0)
    args = parser.parse_args()

    w1, h1, ref = pixels(args.reference)
    w2, h2, got = pixels(args.test)
    if (w1, h1) != (w2, h2):
        raise SystemExit(f"different sizes: {w1}x{h1} and {w2}x{h2}")
    squared = 0
    count = 0
    worst = 0
    # Every second pixel of every second row: 500k samples at 1080p is
    # plenty for a PSNR and keeps pure Python quick.
    for y in range(0, h1, 2):
        for x in range(0, w1, 2):
            for a, b in zip(ref(x, y), got(x, y)):
                d = abs(a - b)
                worst = max(worst, d)
                squared += d * d
                count += 1
    mse = squared / count if count else 0.0
    psnr = float("inf") if mse == 0 else 10 * math.log10(255 * 255 / mse)
    ok = psnr >= args.floor_db
    print(f"  PSNR {psnr:.2f} dB, worst difference {worst}/255, over {count} samples "
          f"(floor {args.floor_db} dB): {'ok' if ok else 'UNDER THE FLOOR'}")
    print(json.dumps({"psnr_db": None if math.isinf(psnr) else round(psnr, 2),
                      "worst": worst, "samples": count, "ok": ok}))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
