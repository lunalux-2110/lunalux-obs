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
    python3 scripts/wire_probe.py --make-tone lr.wav --hz 500 --hz-right 1000
    python3 scripts/wire_probe.py --check-embed audio.pcap --mapping every-pair
    python3 scripts/wire_probe.py --check-continuity audio.pcap --hz 500 --hz-right 1000

`--check-embed` (OBS-06) reads a capture of the audio essence and checks
what is *in* it, per wire channel — which is the check OBS-05's acceptance
did not have. That run proved the SDP said 16ch/125 µs; the 2026-09-23
bench then found the wire saying it perfectly for hours, with every sample
zero. A shape is not a sound.

`--check-continuity` (OBS-07) asks the next question: is the sound
*unbroken*? OBS makes its audio on the Mac's clock and the wire takes it on
the media clock; until OBS-07 the difference was made up by throwing whole
21 ms blocks away. A tone's waveform shows any such break, and this tests
every sample of wire channels 1 and 2 for one.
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


def write_tone(path, seconds, hz=1000.0, rate=48000, channels=2, hz_right=None):
    """A 16-bit PCM WAV of a steady tone, for OBS to play and this output to send.

    Written here rather than committed because a generated one can be any
    length and a reader can see what it is supposed to be — the same reason
    the bars are generated. The amplitude is deliberately short of full
    scale: a tone at 0 dBFS would sit against the clamp at the FFI boundary
    and turn a clipping counter into noise.
    """
    frames = int(seconds * rate)
    samples = bytearray()
    # `hz_right` (OBS-06) gives the right channel its own pitch, so a check
    # — or an ear — can tell left from right, and a swapped or duplicated
    # pair is visible rather than identical.
    pitches = [hz_right if (hz_right and ch == 1) else hz for ch in range(channels)]
    for index in range(frames):
        for pitch in pitches:
            value = int(0.5 * 32767 * math.sin(2.0 * math.pi * pitch * index / rate))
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


# --------------------------------------------------------------------
# The audio essence, off a capture (OBS-06)
# --------------------------------------------------------------------


def read_pcap(path):
    """(time, UDP payload) for every packet in a classic pcap, any link type
    tcpdump writes on macOS (Ethernet on a NIC, BSD loopback on lo0)."""
    with open(path, "rb") as handle:
        header = handle.read(24)
        magic = struct.unpack("<I", header[:4])[0]
        if magic not in (0xA1B2C3D4, 0xA1B23C4D):
            raise ValueError(f"{path}: not a little-endian pcap")
        nanos = magic == 0xA1B23C4D
        link = struct.unpack("<I", header[20:24])[0]
        while True:
            record = handle.read(16)
            if len(record) < 16:
                return
            sec, frac, captured, _ = struct.unpack("<IIII", record)
            data = handle.read(captured)
            if link == 1:  # Ethernet
                ip = data[14:]
            elif link in (0, 108):  # BSD loopback: a 4-byte family word
                ip = data[4:]
            else:
                raise ValueError(f"{path}: link type {link} is not one this reads")
            if len(ip) < 20 or ip[0] >> 4 != 4 or ip[9] != 17:
                continue
            udp = ip[(ip[0] & 15) * 4 :]
            yield sec + frac / (1e9 if nanos else 1e6), udp[8:]


def audio_channels_of(path, channels):
    """Per-channel L24 samples, plus the stream facts, from an RTP capture.

    RTCP on the neighbouring port (payload type 200-204, which reads as 72-76
    with the marker bit masked) is skipped: parsed as audio it is 56 bytes of
    full-scale noise, which is how a first look at the bench capture came to
    report a programme on every channel of a stream that was all zeros.
    """
    per_channel = [[] for _ in range(channels)]
    # Where each sample sits on the RTP timeline (its timestamp), so a
    # capture with holes in it is measured at the right instants. Glued
    # together instead, a capture that kept 60% of the packets reads a
    # 500 Hz tone as 830 Hz.
    positions = []
    breaks = []
    sizes, steps, previous = {}, {}, None
    count, first, last = 0, None, None
    for when, rtp in read_pcap(path):
        if len(rtp) < 12 or rtp[0] >> 6 != 2 or 72 <= (rtp[1] & 0x7F) <= 76:
            continue
        timestamp = struct.unpack(">I", rtp[4:8])[0]
        payload = rtp[12 + 4 * (rtp[0] & 15) :]
        sizes[len(payload)] = sizes.get(len(payload), 0) + 1
        frames_here = len(payload) // (3 * channels)
        if previous is not None:
            step = (timestamp - previous) & 0xFFFFFFFF
            steps[step] = steps.get(step, 0) + 1
            if step != previous_frames:
                breaks.append(len(per_channel[0]))
        previous, previous_frames = timestamp, frames_here
        positions.extend(timestamp + frame for frame in range(frames_here))
        count += 1
        first = when if first is None else first
        last = when
        for offset in range(0, len(payload) - 3 * channels + 1, 3 * channels):
            for channel in range(channels):
                at = offset + 3 * channel
                per_channel[channel].append(
                    int.from_bytes(payload[at : at + 3], "big", signed=True)
                )
    facts = {
        "positions": positions,
        "breaks": breaks,
        "packets": count,
        "payload": max(sizes, key=sizes.get) if sizes else 0,
        "step": max(steps, key=steps.get) if steps else 0,
        "rate": count / (last - first) if count > 1 and last > first else 0.0,
    }
    return per_channel, facts


def tone_strength(samples, positions, hz, rate=48000, window=960):
    """How much of `samples` is a sine at `hz`, 0 (none) to ~1 (all of it).

    One DFT bin, evaluated at each sample's own RTP position — so holes in
    a capture cost precision, never correctness — in 20 ms windows whose
    results are power-weighted and averaged. Windowed because a live sender
    is allowed to slip: a ring underflow inserts silence and moves the
    content's phase against RTP time, and one slip in a two-second capture
    should not read as "this is not the tone". Normalised by the signal's
    own power: a channel carrying only this tone scores about 1, one
    carrying the other test pitch about 0, whatever the level.
    """
    step = 2.0 * math.pi * hz / rate
    bins = {}
    for value, at in zip(samples, positions):
        acc = bins.setdefault(at // window, [0.0, 0.0, 0.0, 0])
        phase = step * (at % rate)
        acc[0] += value * math.cos(phase)
        acc[1] += value * math.sin(phase)
        acc[2] += value * value
        acc[3] += 1
    score = weight = 0.0
    for real, imag, power, count in bins.values():
        if power == 0.0 or count < window // 4:
            continue  # silence, or too little of this window was captured
        # |X|^2 / (N/2 * sum x^2) is 1 for a pure sine at exactly `hz`.
        score += (real * real + imag * imag) / (count / 2.0)
        weight += power
    return score / weight if weight else 0.0


def pitch_of(samples, positions, hz_left, hz_right):
    """Which of the two test pitches a channel carries: (hz, strength)."""
    left = tone_strength(samples, positions, hz_left)
    right = tone_strength(samples, positions, hz_right)
    return (hz_left, left) if left >= right else (hz_right, right)


def check_embed(path, mapping, channels=16, hz_left=500.0, hz_right=1000.0):
    """What the embed carve put on each wire channel, against what it should.

    `first-pair`: the stereo test tone on wire 1 (left pitch) and 2 (right
    pitch), and exact silence on 3-16. `every-pair`: left's samples on every
    odd channel and right's on every even one, bit for bit.
    """
    per_channel, facts = audio_channels_of(path, channels)
    problems = []
    print(
        f"  {facts['packets']} packets, {facts['payload']} B payload, "
        f"timestamp step {facts['step']}, {facts['rate']:.0f} packets/s"
    )
    if facts["breaks"]:
        print(
            f"  {len(facts['breaks'])} gaps in the RTP timeline (packets the capture "
            f"missed or the sender skipped) — each sample is measured at its own "
            f"timestamp, so they cost precision, not correctness"
        )
    if facts["packets"] < 1000:
        problems.append(f"only {facts['packets']} audio packets captured")
    if facts["payload"] != channels * 3 * 6 or facts["step"] != 6:
        problems.append(
            f"not {channels}ch at 125 µs: {facts['payload']} B payload, step {facts['step']}"
        )

    for channel, samples in enumerate(per_channel, start=1):
        peak = max((abs(v) for v in samples), default=0)
        level = f"{20 * math.log10(peak / 8388608):6.1f} dBFS" if peak else "  silent  "
        if peak:
            hz, strength = pitch_of(samples, facts["positions"], hz_left, hz_right)
            print(f"  wire {channel:2d}: {level}  {hz:6.0f} Hz tone ({strength:.2f})")
        else:
            print(f"  wire {channel:2d}: {level}")

    where = facts["positions"]

    def carries(samples, hz):
        # Mostly this tone — which also means clearly not the other one.
        return any(samples) and tone_strength(samples, where, hz) > 0.8

    left, right = per_channel[0], per_channel[1]
    if not carries(left, hz_left):
        problems.append(f"wire 1 is not the {hz_left:g} Hz left tone")
    if not carries(right, hz_right):
        problems.append(f"wire 2 is not the {hz_right:g} Hz right tone")
    for channel in range(3, channels + 1):
        samples = per_channel[channel - 1]
        if mapping == "first-pair":
            if any(samples):
                problems.append(f"wire {channel} carries sound; it should be silent")
        else:
            twin = left if channel % 2 == 1 else right
            if samples != twin:
                problems.append(
                    f"wire {channel} is not a copy of wire {1 if channel % 2 else 2}"
                )
    return problems


def channels_in(path):
    """The essence's channel count: payload bytes over (3 bytes a sample x
    the RTP timestamp step). The step is the smallest one seen between
    neighbouring packets, not the first or the commonest: on lo0 beside a
    1080p60 flow, tcpdump can miss every other audio packet for seconds at
    a time, which doubles both and halves the count."""
    steps, payloads, previous = {}, {}, None
    for count, (_, rtp) in enumerate(read_pcap(path)):
        if count > 2000:
            break
        if len(rtp) < 12 or rtp[0] >> 6 != 2 or 72 <= (rtp[1] & 0x7F) <= 76:
            continue
        timestamp = struct.unpack(">I", rtp[4:8])[0]
        payload = len(rtp) - 12 - 4 * (rtp[0] & 15)
        payloads[payload] = payloads.get(payload, 0) + 1
        if previous is not None:
            step = (timestamp - previous) & 0xFFFFFFFF
            if 0 < step < 1000:
                steps[step] = steps.get(step, 0) + 1
        previous = timestamp
    if not steps:
        raise ValueError(f"{path}: could not tell the channel count from the capture")
    step = min(step for step, seen in steps.items() if seen >= 3 or len(steps) == 1)
    payload = max(payloads, key=payloads.get)
    if payload % (3 * step):
        raise ValueError(f"{path}: {payload} B payloads do not divide into {step}-frame packets")
    return payload // (3 * step)


def check_continuity(path, hz_left, hz_right, rate=48000, threshold=2e-3, channels=None):
    """Whether the tone on wire channels 1 and 2 is unbroken.

    A sine obeys x[n+1] + x[n-1] = 2 cos(w) x[n]. Every run of three
    samples that are consecutive on the RTP timeline (a capture's holes
    are skipped, never bridged) is tested against it, relative to the
    tone's own amplitude. A 16-bit test tone leaves a residual of about
    1e-4 and the drift correction's pitch change far less; a whole block
    dropped, a gap of silence, or even one sample dropped or repeated
    leaves 1e-2 or more. `threshold` sits between.
    """
    channels = channels or channels_in(path)
    per_channel, facts = audio_channels_of(path, channels)
    positions = facts["positions"]
    problems = []
    expected = (positions[-1] - positions[0] + 1) if len(positions) > 1 else 0
    print(
        f"  {facts['packets']} packets, {channels} channels, timestamp step {facts['step']}; "
        f"{len(positions)} of {expected} sample frames captured "
        f"({100.0 * len(positions) / expected if expected else 0:.0f}%), "
        f"{expected / rate:.1f} s"
    )
    for channel, hz in ((0, hz_left), (1, hz_right)):
        samples = per_channel[channel]
        power = sum(v * v for v in samples) / len(samples) if samples else 0.0
        amplitude = math.sqrt(2.0 * power)
        label = f"wire {channel + 1} ({hz:g} Hz)"
        if amplitude < 8388608 * 1e-3:
            problems.append(f"{label}: no tone to check (amplitude {amplitude:.0f})")
            continue
        coefficient = 2.0 * math.cos(2.0 * math.pi * hz / rate)
        checked, worst, events = 0, 0.0, []
        for i in range(1, len(samples) - 1):
            if ((positions[i] - positions[i - 1]) & 0xFFFFFFFF) != 1 or (
                (positions[i + 1] - positions[i]) & 0xFFFFFFFF
            ) != 1:
                continue
            residual = abs(samples[i + 1] + samples[i - 1] - coefficient * samples[i]) / amplitude
            checked += 1
            worst = max(worst, residual)
            if residual > threshold:
                at = positions[i] - positions[0]
                # One break disturbs the two or three triples around it;
                # anything within 10 ms is the same event.
                if events and at - events[-1][0] < rate // 100:
                    events[-1][1] = max(events[-1][1], residual)
                else:
                    events.append([at, residual])
        print(
            f"  {label}: {checked} consecutive triples checked, {len(events)} breaks, "
            f"worst residual {worst:.1e} of the tone"
        )
        for at, residual in events[:10]:
            print(f"      break at {at / rate:8.3f} s into the capture (residual {residual:.2f})")
        if len(events) > 10:
            print(f"      ... and {len(events) - 10} more")
        if checked < rate:
            problems.append(f"{label}: only {checked} triples could be checked")
        if events:
            problems.append(f"{label}: the tone breaks {len(events)} times")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--make-bars", metavar="PATH", help="write the test picture here")
    parser.add_argument("--size", default="1920x1080", help="WIDTHxHEIGHT for --make-bars")
    parser.add_argument("--check-bars", metavar="PATH", help="check a received PNG")
    parser.add_argument("--make-tone", metavar="PATH", help="write the test tone here")
    parser.add_argument("--seconds", type=float, default=10.0, help="length of --make-tone")
    parser.add_argument("--hz", type=float, default=1000.0, help="--make-tone's pitch")
    parser.add_argument("--hz-right", type=float, help="a different pitch for the right channel")
    parser.add_argument("--check-embed", metavar="PCAP", help="check a captured embed essence")
    parser.add_argument(
        "--mapping", choices=("first-pair", "every-pair"), default="first-pair",
        help="which carve --check-embed expects",
    )
    parser.add_argument(
        "--check-continuity", metavar="PCAP",
        help="check the tone on wire channels 1-2 for breaks (OBS-07)",
    )
    parser.add_argument(
        "--channels", type=int,
        help="the essence's channel count, if the capture cannot say (--check-continuity)",
    )
    args = parser.parse_args()

    if args.make_bars:
        width, height = (int(part) for part in args.size.lower().split("x"))
        write_png(args.make_bars, width, height, bars_rows(width, height))
        print(f"wrote {args.make_bars} — {width}x{height} SMPTE bars")

    if args.make_tone:
        write_tone(args.make_tone, args.seconds, hz=args.hz, hz_right=args.hz_right)
        pitch = f"{args.hz:g} Hz" + (f" left, {args.hz_right:g} Hz right" if args.hz_right else "")
        print(f"wrote {args.make_tone} — {args.seconds:g} s of {pitch} at -6 dBFS")

    if args.check_bars:
        width, height, pixel = read_png(args.check_bars)
        print(f"{args.check_bars}: {width}x{height}")
        problems = check_bars(width, height, pixel)
        if problems:
            for problem in problems:
                print(f"  - {problem}")
            return 1
        print("  the picture that came back over the wire is the picture OBS was showing")

    if args.check_embed:
        print(f"{args.check_embed}: expecting the {args.mapping} carve")
        problems = check_embed(args.check_embed, args.mapping, hz_left=args.hz,
                               hz_right=args.hz_right or args.hz)
        if problems:
            for problem in problems:
                print(f"  - {problem}")
            return 1
        print("  the programme is on the wire, where the carve says it is")

    if args.check_continuity:
        print(f"{args.check_continuity}: is the tone unbroken?")
        problems = check_continuity(args.check_continuity, args.hz, args.hz_right or args.hz,
                                    channels=args.channels)
        if problems:
            for problem in problems:
                print(f"  - {problem}")
            return 1
        print("  the tone is unbroken wherever the capture can see")

    return 0


if __name__ == "__main__":
    sys.exit(main())
