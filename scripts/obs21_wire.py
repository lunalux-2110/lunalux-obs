#!/usr/bin/env python3
"""OBS-21: what the OBS output's sound looks like on the wire across Send
video off -> on -> off, against a reference audio stream from a PTP-locked
device (a converter's own audio sender) captured at the same time.

    python3 scripts/obs21_wire.py capture.pcap --obs 239.21.99.21:42244 \
        --ref 239.255.128.21:16384 [--phases phases.txt]

The OBS stream is cut into runs wherever the stream restarts (a sequence
jump or a silence over 50 ms). For each run it prints the SSRC, the
sequence and timestamp it started at, the payload size, the source port, the
packet cadence, and **where its RTP timestamps sit against the reference's
clock**: the reference's timestamps, fitted against arrival, predict what a
48 kHz PTP timestamp should read when each OBS packet arrives, and the
difference is printed in milliseconds. Two runs of one sender on one clock
must read the same; a run that does not is a sender whose timestamps moved.

Standard library only, as every capture reader here is.
"""
import argparse
import statistics
import struct
import sys


def packets(path):
    """(time, src ip:port, dst ip:port, rtp bytes) for each UDP datagram."""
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
                off = 14
                ethertype = struct.unpack(">H", data[12:14])[0]
                if ethertype == 0x8100:
                    off = 18
            elif link == 0:  # BSD loopback
                off = 4
            else:
                continue
            ip = data[off:]
            if len(ip) < 20 or ip[0] >> 4 != 4 or ip[9] != 17:
                continue
            ihl = (ip[0] & 0x0F) * 4
            src = ".".join(str(b) for b in ip[12:16])
            dst = ".".join(str(b) for b in ip[16:20])
            udp = ip[ihl:]
            sport, dport, ulen = struct.unpack(">HHH", udp[:6])
            yield t, f"{src}:{sport}", f"{dst}:{dport}", ulen - 8, udp[8:]


def rtp(payload):
    if len(payload) < 12:
        return None
    b0, b1, seq, ts, ssrc = struct.unpack(">BBHII", payload[:12])
    return {"pt": b1 & 0x7F, "seq": seq, "ts": ts, "ssrc": ssrc}


def fit(points):
    """Least squares rtp = a + b * t over unwrapped timestamps."""
    n = len(points)
    mt = sum(p[0] for p in points) / n
    mr = sum(p[1] for p in points) / n
    num = sum((t - mt) * (r - mr) for t, r in points)
    den = sum((t - mt) ** 2 for t, _ in points)
    b = num / den if den else 48000.0
    return mr - b * mt, b


def unwrap(values):
    out, last, base = [], None, 0
    for v in values:
        if last is not None and v - last < -(1 << 31):
            base += 1 << 32
        out.append(v + base)
        last = v
    return out


def wrap_ms(ticks, rate):
    ticks = (ticks + (1 << 31)) % (1 << 32) - (1 << 31)
    return ticks * 1000.0 / rate


def clocks(path, specs):
    """Each stream's RTP timestamp read as PTP seconds (ts / rate), less the
    capture time, median over the capture. Streams honestly stamped from one
    PTP clock read alike to within their own lead; a stream that reads
    apart from the others is stamped from somewhere else. Valid while the
    grandmaster's timescale is younger than the 90 kHz wrap (13.3 h), which
    an arbitrary-timescale grandmaster since boot usually is."""
    want = {}
    for spec in specs:
        name, rest = spec.split("=", 1)
        group, port, rate = rest.split(":")
        want[f"{group}:{port}"] = (name, int(rate))
    seen = {k: [] for k in want}
    for t, _src, dst, _ulen, payload in packets(path):
        if dst in want:
            h = rtp(payload)
            if h:
                seen[dst].append(h["ts"] / want[dst][1] - t)
    base = None
    for dst, (name, rate) in want.items():
        offs = seen[dst]
        if not offs:
            print(f"  {name} ({dst}): no packets")
            continue
        med = statistics.median(offs)
        base = med if base is None else base
        print(f"  {name} ({dst}, {rate} Hz): {len(offs)} packets, timestamps "
              f"{(med - base) * 1000:+.2f} ms against {specs[0].split('=')[0]} "
              f"(spread {(min(offs) - med) * 1000:+.2f} .. {(max(offs) - med) * 1000:+.2f} ms)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pcap")
    ap.add_argument("--obs", required=True, help="group:port of the OBS audio")
    ap.add_argument("--ref", help="group:port of a PTP-locked device's 48 kHz audio")
    ap.add_argument("--phases", help="file of '<unix time> <label>' lines")
    ap.add_argument("--clock", action="append", default=[], metavar="NAME=GROUP:PORT:RATE",
                    help="also say where this stream's timestamps sit on the PTP timescale")
    a = ap.parse_args()
    if a.clock:
        clocks(a.pcap, a.clock)
        return

    obs, ref = [], []
    sizes = set()
    for t, src, dst, ulen, payload in packets(a.pcap):
        h = rtp(payload)
        if not h:
            continue
        h["t"], h["src"], h["len"] = t, src, ulen
        if dst == a.obs:
            obs.append(h)
        elif a.ref and dst == a.ref:
            ref.append(h)
    if not obs:
        sys.exit(f"no packets to {a.obs} in {a.pcap}")

    predict = None
    if ref:
        rts = unwrap([h["ts"] for h in ref])
        intercept, slope = fit([(h["t"], r) for h, r in zip(ref, rts)])
        resid = [r - (intercept + slope * h["t"]) for h, r in zip(ref, rts)]
        print(f"reference {a.ref}: {len(ref)} packets, SSRC {ref[0]['ssrc']:08x}, "
              f"{slope:.1f} ticks/s against this Mac's capture clock, "
              f"arrival scatter {statistics.pstdev(resid) * 1000 / 48000:.3f} ms")
        predict = lambda t: intercept + slope * t  # noqa: E731
    else:
        # Without a reference, this Mac's capture clock stands in for one:
        # good for whether a restart moved the timestamps, not for where
        # they sit against PTP.
        t0, ts0 = obs[0]["t"], obs[0]["ts"]
        predict = lambda t: ts0 + 48000.0 * (t - t0)  # noqa: E731
        print("no reference stream: timestamps against this Mac's capture clock, run to run")

    phases = []
    if a.phases:
        for line in open(a.phases):
            parts = line.split(None, 1)
            if len(parts) == 2:
                phases.append((float(parts[0]), parts[1].strip()))

    def phase_at(t):
        name = "-"
        for start, label in phases:
            if t >= start:
                name = label
        return name

    runs, run = [], [obs[0]]
    for prev, h in zip(obs, obs[1:]):
        if (h["seq"] - prev["seq"]) % 65536 != 1 or h["t"] - prev["t"] > 0.05 \
                or h["ssrc"] != prev["ssrc"]:
            runs.append(run)
            run = []
        run.append(h)
    runs.append(run)

    print(f"OBS audio {a.obs}: {len(obs)} packets in {len(runs)} run(s)")
    first_offset = None
    for i, r in enumerate(runs):
        gaps = [(y["t"] - x["t"]) * 1e6 for x, y in zip(r, r[1:])]
        steps = {(y["ts"] - x["ts"]) % (1 << 32) for x, y in zip(r, r[1:])}
        line = (f"  run {i + 1} [{phase_at(r[0]['t'])}]: {len(r)} packets over "
                f"{r[-1]['t'] - r[0]['t']:.2f} s from {r[0]['src']}, SSRC {r[0]['ssrc']:08x}, "
                f"PT {r[0]['pt']}, first seq {r[0]['seq']}, first ts {r[0]['ts']}, "
                f"UDP payload {sorted({h['len'] for h in r})}, ts step {sorted(steps)}")
        if gaps:
            line += (f", spacing mean {statistics.mean(gaps):.1f} us, "
                     f"max {max(gaps):.0f} us")
        print(line)
        if i:
            prev = runs[i - 1][-1]
            print(f"      silent {(r[0]['t'] - prev['t']) * 1000:.0f} ms before it; "
                  f"seq {prev['seq']} -> {r[0]['seq']}, ts {prev['ts']} -> {r[0]['ts']}")
        if predict:
            offs = [wrap_ms(h["ts"] - predict(h["t"]), 48000) for h in r]
            med = statistics.median(offs)
            first_offset = med if first_offset is None else first_offset
            print(f"      timestamps against the reference's clock: median {med:+.3f} ms "
                  f"(spread {min(offs):+.3f} .. {max(offs):+.3f}); "
                  f"{med - first_offset:+.3f} ms from run 1")


if __name__ == "__main__":
    main()
