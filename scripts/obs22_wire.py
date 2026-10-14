#!/usr/bin/env python3
"""OBS-22: every flow of the OBS output, and its PyroWave twin, across the
restarts and toggles of one run — read off a capture.

    python3 scripts/obs22_wire.py capture.pcap \
        --flow picture=127.0.0.1:41000 --flow sound=127.0.0.1:41002 \
        --flow twin=127.0.0.1:41004 --phases phases.txt [--keep picture,twin]

Each flow is cut into runs wherever it goes quiet for longer than a restart
can hide in (`--gap-ms`, 60 by default: a 30 fps picture's frames are 33 ms
apart). At each cut it prints how long the flow was quiet, the sequence
number before and after, and the source port before and after. **A cut the
sequence runs on through (+1) from the same port is a restart a receiver
counts no loss across** (OBS-21 found the sequence starting again at the
same value, from a new port, at every restart).

`--keep NAME,...` names the flows that must have no cut at all inside the
phases `--keep-phases` names (default: those with "twin" in their name) —
the picture must run straight through the twin starting and stopping.

Exits non-zero if any cut breaks the sequence or changes the port, if a
kept flow was cut where it must not be, or if a flow sent nothing.

Standard library only, as every capture reader here is.
"""
import argparse
import struct
import sys


def datagrams(path):
    """(time, src port, dst ip:port, rtp bytes) for each UDP datagram."""
    with open(path, "rb") as f:
        head = f.read(24)
        magic = struct.unpack("<I", head[:4])[0]
        if magic in (0xA1B2C3D4, 0xA1B23C4D):
            endian = "<"
        else:
            endian = ">"
            magic = struct.unpack(">I", head[:4])[0]
        nano = magic == 0xA1B23C4D
        link = struct.unpack(endian + "I", head[20:24])[0]
        while True:
            rec = f.read(16)
            if len(rec) < 16:
                return
            sec, frac, incl, _orig = struct.unpack(endian + "IIII", rec)
            data = f.read(incl)
            t = sec + frac / (1e9 if nano else 1e6)
            if link == 1:  # Ethernet
                off = 18 if struct.unpack(">H", data[12:14])[0] == 0x8100 else 14
            elif link in (0, 108):  # BSD loopback, OpenBSD loopback
                off = 4
            else:
                continue
            ip = data[off:]
            if len(ip) < 20 or ip[0] >> 4 != 4 or ip[9] != 17:
                continue
            ihl = (ip[0] & 0x0F) * 4
            dst = ".".join(str(b) for b in ip[16:20])
            udp = ip[ihl:]
            if len(udp) < 8 + 12:
                continue
            sport, dport = struct.unpack(">HH", udp[:4])
            seq = struct.unpack(">H", udp[8 + 2 : 8 + 4])[0]
            yield t, sport, f"{dst}:{dport}", seq


def phase_at(phases, t):
    name = "before"
    for start, label in phases:
        if t >= start:
            name = label
    return name


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pcap")
    ap.add_argument("--flow", action="append", required=True, help="NAME=ip:port")
    ap.add_argument("--phases", help="lines of '<unix time> <label>'")
    ap.add_argument("--gap-ms", type=float, default=60.0)
    ap.add_argument("--keep", default="", help="flows that must not be cut in the kept phases")
    ap.add_argument("--keep-phases", default="twin", help="a word in the kept phases' labels")
    args = ap.parse_args()

    flows = {}
    for spec in args.flow:
        name, _, where = spec.partition("=")
        flows[where] = name
    phases = []
    if args.phases:
        for line in open(args.phases):
            stamp, _, label = line.strip().partition(" ")
            if stamp:
                phases.append((float(stamp), label))

    seen = {name: [] for name in flows.values()}
    for t, sport, dst, seq in datagrams(args.pcap):
        name = flows.get(dst)
        if name:
            seen[name].append((t, sport, seq))

    keep = {k for k in args.keep.split(",") if k}
    failures = 0
    for name, packets in seen.items():
        print(f"{name}: {len(packets)} packets")
        if not packets:
            print(f"  FAIL: {name} sent nothing")
            failures += 1
            continue
        lost = 0
        cuts = 0
        for (t0, p0, s0), (t1, p1, s1) in zip(packets, packets[1:]):
            step = (s1 - s0) % 65536
            quiet_ms = (t1 - t0) * 1000.0
            if quiet_ms < args.gap_ms:
                if step != 1:
                    # Inside a run: a capture that missed packets, or a
                    # reorder. Counted, and not a restart's to answer for.
                    lost += (step - 1) if step else 0
                continue
            cuts += 1
            phase = phase_at(phases, t1)
            ok = step == 1 and p0 == p1
            verdict = "runs on" if ok else "BROKEN"
            print(
                f"  cut {cuts} in '{phase}': quiet {quiet_ms:.0f} ms, sequence {s0} -> {s1} "
                f"({'+1' if step == 1 else f'+{step}'}), port {p0} -> {p1}: {verdict}"
            )
            if not ok:
                failures += 1
            if name in keep and args.keep_phases in phase:
                print(f"  FAIL: {name} was cut in '{phase}', which must not touch it")
                failures += 1
        print(
            f"  {cuts} cut(s); first sequence {packets[0][2]} from port {packets[0][1]}, "
            f"last {packets[-1][2]} from port {packets[-1][1]}; "
            f"{lost} missing inside runs (the capture's, not a restart's)"
        )
        if phases:
            counts = {}
            for t, _, _ in packets:
                counts[phase_at(phases, t)] = counts.get(phase_at(phases, t), 0) + 1
            print("  per phase: " + ", ".join(f"{p} {n}" for p, n in counts.items()))
    print("obs22_wire: " + ("PASS" if failures == 0 else f"FAIL ({failures})"))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
