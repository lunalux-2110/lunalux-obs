#!/usr/bin/env python3
"""Hash the picture a raw output sends, off the wire — the raw output's bytes.

OBS-11 changed what a *compressed* output hands its codec and promised the
uncompressed output is byte-for-byte what it was. A picture comparison
cannot prove that (a PNG is 8-bit RGB of a 10-bit 4:2:2 frame), so this
reads the wire itself: a `tcpdump` capture of the video flow, each packet's
RFC 4175 sample row data placed where its SRD headers say.

A capture on this Mac cannot hold a 3 Gb/s flow whole — BPF's buffer drops
a few packets in every frame — so the picture is assembled across frames:
the output is sending a still, every segment of every row must be seen at
least once, and **a segment seen in two frames must be the same bytes both
times** (otherwise the picture is not still, and the hash would be of a
mixture). Two builds sending the same still must produce the same hash.

    python3 scripts/obs11_frame_hash.py video.pcap --width 1920 --height 1080

Prints `frames=<seen> segments=<n> repeats=<n> conflicts=<n> covered=<0|1>`,
then `hash=<sha256>` when every byte was covered with no conflict. Standard
library only, like `wire_probe.py`.
"""

import argparse
import hashlib
import struct
import sys

PGROUP_BYTES = 5
PGROUP_PIXELS = 2


def packets(path):
    """(payload of each UDP datagram) from a classic pcap, loopback or Ethernet."""
    data = open(path, "rb").read()
    if len(data) < 24:
        return
    magic = struct.unpack("<I", data[:4])[0]
    endian = "<" if magic in (0xA1B2C3D4, 0xA1B23C4D) else ">"
    linktype = struct.unpack(endian + "I", data[20:24])[0]
    at = 24
    while at + 16 <= len(data):
        _, _, incl, _ = struct.unpack(endian + "IIII", data[at : at + 16])
        frame = data[at + 16 : at + 16 + incl]
        at += 16 + incl
        if linktype == 0:  # BSD loopback: a 4-byte address family
            ip = frame[4:]
        elif linktype == 1:  # Ethernet
            ip = frame[14:]
        else:
            continue
        if len(ip) < 20 or ip[0] >> 4 != 4 or ip[9] != 17:
            continue
        header = (ip[0] & 0x0F) * 4
        yield ip[header + 8 :]


def segments(path):
    """Yield (rtp timestamp, row, pixel offset, bytes) for every SRD segment."""
    for payload in packets(path):
        if len(payload) < 14 or payload[0] >> 6 != 2:
            continue
        csrc = payload[0] & 0x0F
        timestamp = struct.unpack(">I", payload[4:8])[0]
        body = payload[12 + 4 * csrc :]
        if payload[0] & 0x10:  # an RTP header extension
            words = struct.unpack(">H", body[2:4])[0]
            body = body[4 + 4 * words :]
        # The extended sequence number, then SRD headers until one says
        # it is the last, then the sample data they describe, in order.
        at = 2
        headers = []
        while at + 6 <= len(body):
            length, row, offset = struct.unpack(">HHH", body[at : at + 6])
            at += 6
            headers.append((length, row & 0x7FFF, offset & 0x7FFF))
            if not offset & 0x8000:
                break
        for length, row, offset in headers:
            data = body[at : at + length]
            at += length
            if len(data) == length:
                yield timestamp, row, offset, data


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("pcap")
    parser.add_argument("--width", type=int, required=True)
    parser.add_argument("--height", type=int, required=True)
    args = parser.parse_args()

    row_bytes = (args.width // PGROUP_PIXELS) * PGROUP_BYTES
    seen = {}
    stamps = set()
    repeats = conflicts = 0
    for timestamp, row, offset, data in segments(args.pcap):
        stamps.add(timestamp)
        key = (row, offset)
        if key in seen:
            repeats += 1
            if seen[key] != data:
                conflicts += 1
        else:
            seen[key] = data

    picture = bytearray(row_bytes * args.height)
    covered = [0] * args.height
    for (row, offset), data in seen.items():
        if row >= args.height:
            continue
        start = row * row_bytes + (offset // PGROUP_PIXELS) * PGROUP_BYTES
        picture[start : start + len(data)] = data
        covered[row] += len(data)
    whole = all(c == row_bytes for c in covered)
    print(
        f"frames={len(stamps)} segments={len(seen)} repeats={repeats} "
        f"conflicts={conflicts} covered={int(whole)}"
    )
    if whole and not conflicts and repeats:
        print(f"hash={hashlib.sha256(picture).hexdigest()}")
        sys.exit(0)
    sys.exit(1)


if __name__ == "__main__":
    main()
