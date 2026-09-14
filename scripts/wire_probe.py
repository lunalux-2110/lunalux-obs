#!/usr/bin/env python3
"""Make the test picture the OBS output sends, and check what came back.

`obs_probe.py` asks OBS what its *canvas* looks like. This one works on the
other side of the wire: it writes the bars an OBS scene shows, and reads the
PNG `lunalux-probe live --png-every` wrote from the stream the OBS output
sent — so the check is end to end, through the repack, the packetizer, the
network and the depacketizer, and it says which bar came back wrong.

PNG both ways, in the standard library: `zlib` and `struct` are all it
takes, and a dependency here would be a dependency in everybody's
acceptance run. The bar table and the tolerance are `obs_probe.py`'s,
imported rather than copied, because the two checks must mean the same
thing.

    python3 scripts/wire_probe.py --make-bars bars.png --size 1920x1080
    python3 scripts/wire_probe.py --check-bars received.png
    python3 scripts/wire_probe.py --make-tone tone.wav --seconds 5
"""

import argparse
import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from obs_probe import BARS, check_bars  # noqa: E402


# --------------------------------------------------------------------
# PNG, both directions
# --------------------------------------------------------------------


def write_png(path, width, height, rows):
    """8-bit RGB, one IDAT, filter 0 on every row — the simplest legal PNG."""

    def chunk(kind, payload):
        return (
            struct.pack(">I", len(payload))
            + kind
            + payload
            + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)
        )

    raw = b"".join(b"\x00" + row for row in rows)
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n")
        out.write(chunk(b"IHDR", header))
        out.write(chunk(b"IDAT", zlib.compress(raw, 6)))
        out.write(chunk(b"IEND", b""))


def read_png(path):
    """An 8-bit RGB or RGBA PNG as (width, height, rgb-getter).

    Every filter type is handled: the encoder on the other side is the
    `png` crate, which picks per row, so assuming filter 0 would work until
    the day the picture changed.
    """
    with open(path, "rb") as handle:
        raw = handle.read()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        raise RuntimeError(f"{path} is not a PNG")

    at = 8
    width = height = depth = colour = None
    data = b""
    while at + 8 <= len(raw):
        (length,) = struct.unpack(">I", raw[at : at + 4])
        kind = raw[at + 4 : at + 8]
        payload = raw[at + 8 : at + 8 + length]
        at += 12 + length
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", payload[:10])
        elif kind == b"IDAT":
            data += payload
        elif kind == b"IEND":
            break

    if width is None:
        raise RuntimeError(f"{path} has no header")
    if depth != 8 or colour not in (2, 6):
        raise RuntimeError(f"{path}: {depth}-bit colour type {colour} is not 8-bit RGB(A)")

    channels = 3 if colour == 2 else 4
    stride = width * channels
    raw_rows = zlib.decompress(data)

    out = bytearray(stride * height)
    previous = bytearray(stride)
    at = 0
    for y in range(height):
        filter_type = raw_rows[at]
        at += 1
        row = bytearray(raw_rows[at : at + stride])
        at += stride
        for x in range(stride):
            left = row[x - channels] if x >= channels else 0
            up = previous[x]
            corner = previous[x - channels] if x >= channels else 0
            if filter_type == 0:
                pass
            elif filter_type == 1:
                row[x] = (row[x] + left) & 0xFF
            elif filter_type == 2:
                row[x] = (row[x] + up) & 0xFF
            elif filter_type == 3:
                row[x] = (row[x] + (left + up) // 2) & 0xFF
            elif filter_type == 4:
                estimate = left + up - corner
                da, db, dc = (
                    abs(estimate - left),
                    abs(estimate - up),
                    abs(estimate - corner),
                )
                nearest = left if (da <= db and da <= dc) else (up if db <= dc else corner)
                row[x] = (row[x] + nearest) & 0xFF
            else:
                raise RuntimeError(f"{path}: unknown row filter {filter_type}")
        out[y * stride : (y + 1) * stride] = row
        previous = row

    def pixel(x, y):
        offset = y * stride + x * channels
        return out[offset], out[offset + 1], out[offset + 2]

    return width, height, pixel


# --------------------------------------------------------------------
# The picture the OBS scene shows
# --------------------------------------------------------------------


def bars_rows(width, height):
    """SMPTE-order 100% bars, in `obs_probe.py`'s own colours.

    The same eight the source's acceptance checks for, so a bar that comes
    back wrong means the same thing in both directions. Generated rather
    than committed as a binary, because a generated one can be any size and
    a reader can see what it is supposed to be.
    """
    row = bytearray()
    for x in range(width):
        red, green, blue = BARS[min(x * len(BARS) // width, len(BARS) - 1)][1]
        row += bytes((red, green, blue))
    return [bytes(row)] * height


def write_tone(path, seconds, hz=1000.0, rate=48000, channels=2):
    """A 16-bit PCM WAV of a steady tone, for OBS to play and this output to send.

    Written here rather than committed because a generated one can be any
    length and a reader can see what it is supposed to be — the same reason
    the bars are generated. The amplitude is deliberately short of full
    scale: a tone at 0 dBFS would sit against the clamp at the FFI boundary
    and turn a clipping counter into noise.
    """
    frames = int(seconds * rate)
    samples = bytearray()
    for index in range(frames):
        value = int(0.5 * 32767 * math.sin(2.0 * math.pi * hz * index / rate))
        for _ in range(channels):
            samples += struct.pack("<h", value)

    block_align = channels * 2
    with open(path, "wb") as out:
        out.write(b"RIFF")
        out.write(struct.pack("<I", 36 + len(samples)))
        out.write(b"WAVEfmt ")
        out.write(struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * block_align,
                              block_align, 16))
        out.write(b"data")
        out.write(struct.pack("<I", len(samples)))
        out.write(samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--make-bars", metavar="PATH", help="write the test picture here")
    parser.add_argument("--size", default="1920x1080", help="WIDTHxHEIGHT for --make-bars")
    parser.add_argument("--check-bars", metavar="PATH", help="check a received PNG")
    parser.add_argument("--make-tone", metavar="PATH", help="write the test tone here")
    parser.add_argument("--seconds", type=float, default=10.0, help="length of --make-tone")
    args = parser.parse_args()

    if args.make_bars:
        width, height = (int(part) for part in args.size.lower().split("x"))
        write_png(args.make_bars, width, height, bars_rows(width, height))
        print(f"wrote {args.make_bars} — {width}x{height} SMPTE bars")

    if args.make_tone:
        write_tone(args.make_tone, args.seconds)
        print(f"wrote {args.make_tone} — {args.seconds:g} s of a 1 kHz tone at -6 dBFS")

    if args.check_bars:
        width, height, pixel = read_png(args.check_bars)
        print(f"{args.check_bars}: {width}x{height}")
        problems = check_bars(width, height, pixel)
        if problems:
            for problem in problems:
                print(f"  - {problem}")
            return 1
        print("  the picture that came back over the wire is the picture OBS was showing")

    return 0


if __name__ == "__main__":
    sys.exit(main())
