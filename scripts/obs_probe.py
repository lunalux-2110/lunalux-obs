#!/usr/bin/env python3
"""Ask a running OBS what its LunaLux source looks like, and check it.

This is the O-02 acceptance criterion turned into something that either
passes or prints why it did not: *"add a LunaLux source, paste an SDP, and
the stream appears in the OBS canvas, correct colour and geometry."*
Looking at the canvas proves it once, on one machine, to one person; this
proves it every time, and says which bar was the wrong colour.

It talks obs-websocket 5.x over a hand-rolled RFC 6455 client and asks for
the screenshot as a **BMP**, because a BMP is a header and a block of BGR
bytes that thirty lines of Python can read, and every alternative needs a
dependency this repo does not want. Nothing here is shipped in the plugin;
it is test equipment.

    python3 scripts/obs_probe.py --source "LunaLux 2110" --expect bars
"""

import argparse
import base64
import json
import os
import re
import socket
import struct
import sys

# --------------------------------------------------------------------
# A WebSocket client, as small as the job allows
# --------------------------------------------------------------------


class WebSocket:
    """Enough of RFC 6455 to talk to obs-websocket: text frames, one peer."""

    def __init__(self, host, port, timeout=20.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        self.buffer = b""
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall(
            (
                f"GET / HTTP/1.1\r\n"
                f"Host: {host}:{port}\r\n"
                f"Upgrade: websocket\r\n"
                f"Connection: Upgrade\r\n"
                f"Sec-WebSocket-Key: {key}\r\n"
                f"Sec-WebSocket-Version: 13\r\n"
                f"\r\n"
            ).encode()
        )
        header = self._read_until(b"\r\n\r\n")
        if b"101" not in header.split(b"\r\n")[0]:
            raise RuntimeError(f"handshake refused: {header.splitlines()[0]!r}")

    def _read_until(self, marker):
        while marker not in self.buffer:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("connection closed during handshake")
            self.buffer += chunk
        head, _, self.buffer = self.buffer.partition(marker)
        return head + marker

    def _read_exactly(self, count):
        while len(self.buffer) < count:
            chunk = self.sock.recv(max(65536, count - len(self.buffer)))
            if not chunk:
                raise RuntimeError("connection closed mid-frame")
            self.buffer += chunk
        taken, self.buffer = self.buffer[:count], self.buffer[count:]
        return taken

    def send(self, payload):
        data = json.dumps(payload).encode()
        header = bytearray([0x81])  # FIN + text
        length = len(data)
        if length < 126:
            header.append(0x80 | length)
        elif length < 65536:
            header.append(0x80 | 126)
            header += struct.pack(">H", length)
        else:
            header.append(0x80 | 127)
            header += struct.pack(">Q", length)
        # A client MUST mask (RFC 6455 §5.3); obs-websocket drops us if not.
        mask = os.urandom(4)
        header += mask
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        self.sock.sendall(bytes(header) + masked)

    def receive(self):
        """The next JSON message, reassembling continuation frames."""
        payload = b""
        while True:
            first, second = self._read_exactly(2)
            fin = first & 0x80
            opcode = first & 0x0F
            length = second & 0x7F
            if length == 126:
                (length,) = struct.unpack(">H", self._read_exactly(2))
            elif length == 127:
                (length,) = struct.unpack(">Q", self._read_exactly(8))
            if second & 0x80:  # a server frame must not be masked
                raise RuntimeError("server sent a masked frame")
            body = self._read_exactly(length)
            if opcode == 0x9:  # ping
                self.sock.sendall(b"\x8a\x80" + os.urandom(4))
                continue
            if opcode == 0x8:  # close
                raise RuntimeError("server closed the connection")
            payload += body
            if fin:
                return json.loads(payload.decode())

    def close(self):
        try:
            self.sock.sendall(b"\x88\x80" + os.urandom(4))
        except OSError:
            pass
        self.sock.close()


class Obs:
    """obs-websocket 5.x, unauthenticated (the harness turns auth off)."""

    def __init__(self, host, port):
        self.ws = WebSocket(host, port)
        hello = self.ws.receive()
        if hello.get("op") != 0:
            raise RuntimeError(f"expected Hello, got {hello}")
        if "authentication" in hello.get("d", {}):
            raise RuntimeError(
                "OBS is asking for a websocket password; the harness should have "
                "turned authentication off"
            )
        self.ws.send({"op": 1, "d": {"rpcVersion": 1}})
        identified = self.ws.receive()
        if identified.get("op") != 2:
            raise RuntimeError(f"expected Identified, got {identified}")

    def request(self, kind, data=None):
        self.ws.send(
            {"op": 6, "d": {"requestType": kind, "requestId": kind, "requestData": data or {}}}
        )
        while True:
            message = self.ws.receive()
            if message.get("op") != 7:
                continue  # an event; not what we asked for
            body = message["d"]
            status = body.get("requestStatus", {})
            if not status.get("result"):
                raise RuntimeError(
                    f"{kind} failed: {status.get('code')} {status.get('comment')}"
                )
            return body.get("responseData") or {}

    def close(self):
        self.ws.close()


# --------------------------------------------------------------------
# BMP, and what should be in it
# --------------------------------------------------------------------


def decode_bmp(raw):
    """A bottom-up uncompressed BMP as (width, height, rgb-getter)."""
    if raw[:2] != b"BM":
        raise RuntimeError("not a BMP")
    (pixel_offset,) = struct.unpack("<I", raw[10:14])
    width, height = struct.unpack("<ii", raw[18:26])
    (bpp,) = struct.unpack("<H", raw[28:30])
    (compression,) = struct.unpack("<I", raw[30:34])
    if compression != 0 or bpp not in (24, 32):
        raise RuntimeError(f"unexpected BMP: {bpp} bpp, compression {compression}")

    bottom_up = height > 0
    height = abs(height)
    stride = ((width * bpp // 8) + 3) // 4 * 4

    def pixel(x, y):
        row = (height - 1 - y) if bottom_up else y
        at = pixel_offset + row * stride + x * (bpp // 8)
        blue, green, red = raw[at], raw[at + 1], raw[at + 2]
        return red, green, blue

    return width, height, pixel


#: SMPTE-order 100% bars, left to right, as approximate sRGB. The tolerance
#: below is wide on purpose: this is checking that the colour *pipeline* is
#: right — that a repack, a narrow-range label and libobs's own YCbCr->RGB
#: put red where red belongs — not that the conversion matches to a code
#: value. A swapped Cb/Cr, a full-range label or a missing `<< 2` all move a
#: bar much further than this.
BARS = [
    ("white", (255, 255, 255)),
    ("yellow", (255, 255, 0)),
    ("cyan", (0, 255, 255)),
    ("green", (0, 255, 0)),
    ("magenta", (255, 0, 255)),
    ("red", (255, 0, 0)),
    ("blue", (0, 0, 255)),
    ("black", (0, 0, 0)),
]

TOLERANCE = 48


def check_bars(width, height, pixel):
    """Each eighth of the picture is the bar it should be."""
    problems = []
    y = height // 2
    for index, (name, expected) in enumerate(BARS):
        # The middle of the bar, away from any edge softening.
        x = int((index + 0.5) * width / len(BARS))
        got = pixel(x, y)
        drift = max(abs(a - b) for a, b in zip(got, expected))
        mark = "ok " if drift <= TOLERANCE else "BAD"
        print(f"  {mark} bar {index} ({name:7}) at x={x:4} expected {expected} got {got}")
        if drift > TOLERANCE:
            problems.append(f"bar {index} ({name}): expected {expected}, got {got}")
    return problems


def check_not_blank(width, height, pixel):
    """Something other than one flat colour is on screen."""
    seen = {pixel(int(width * f), height // 2) for f in (0.1, 0.3, 0.5, 0.7, 0.9)}
    return [] if len(seen) > 1 else ["the picture is one flat colour"]


#: An entry in the interface picker looks like `en5 — 10.0.0.100 · MTU 1500
#: · up`, and one that cannot carry media is marked. Both halves matter: the
#: address is what tells an operator which network this is (N-02), and the
#: mark is what stops them choosing a NIC that will never see a packet.
IPV4 = re.compile(r"\b\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}\b")

UNUSABLE = "(not usable)"


def check_interface_picker(items):
    """The NIC list as the properties panel would draw it."""
    problems = []
    described = 0
    for item in items:
        label = item.get("itemName", "")
        value = item.get("itemValue", "")
        print(f"  {label}")
        if value == "":
            continue  # "Default (let the system choose)" — no NIC behind it
        if " — " not in label:
            problems.append(f"{value}: listed as a bare name, with nothing to choose by")
            continue
        has_address = bool(IPV4.search(label))
        says_none = "no IPv4 address" in label
        if not has_address and not says_none:
            problems.append(f"{value}: neither an address nor a reason there is none")
        if not has_address and UNUSABLE not in label:
            problems.append(f"{value}: has no address but is not marked {UNUSABLE}")
        if has_address:
            described += 1
    if described == 0:
        problems.append("no interface on this machine was listed with an address")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=4455)
    parser.add_argument("--source", required=True, help="the source's name in OBS")
    parser.add_argument(
        "--expect", choices=("bars", "picture", "alive"), default="bars",
        help="alive: only check OBS still answers, for the bad-input cases")
    parser.add_argument("--save", help="write the screenshot here as a BMP")
    parser.add_argument(
        "--settings", help="JSON to apply to the source before looking (for the SDP)"
    )
    parser.add_argument(
        "--interfaces",
        action="store_true",
        help="check the source's NIC picker instead of its picture: every "
        "interface listed with an address or a reason it has none (N-02)",
    )
    parser.add_argument(
        "--rename",
        help="rename the source to this and exit — the NMOS label must follow it "
        "(N-03), and a rename is the one thing that cannot be done by writing the "
        "scene collection before OBS starts",
    )
    args = parser.parse_args()

    obs = Obs(args.host, args.port)
    try:
        version = obs.request("GetVersion")
        print(f"OBS {version['obsVersion']}, websocket {version['obsWebSocketVersion']}")

        if args.settings:
            obs.request(
                "SetInputSettings",
                {
                    "inputName": args.source,
                    "inputSettings": json.loads(args.settings),
                    "overlay": True,
                },
            )

        if args.rename:
            obs.request("SetInputName", {"inputName": args.source,
                                         "newInputName": args.rename})
            print(f"renamed {args.source!r} to {args.rename!r}")
            return 0

        if args.interfaces:
            listed = obs.request(
                "GetInputPropertiesListPropertyItems",
                {"inputName": args.source, "propertyName": "interface"},
            )
            items = listed.get("propertyItems", [])
            print(f"the interface picker offers {len(items)} entries:")
            problems = check_interface_picker(items)
            if problems:
                print("\nFAILED:")
                for problem in problems:
                    print(f"  - {problem}")
                return 1
            print("\nOK")
            return 0

        if args.expect == "alive":
            # A bad SDP must be a message, not a crash. The proof that it
            # was not a crash is that OBS is still here to answer.
            print(f"OBS is still answering after the input under test")
            return 0

        shot = obs.request(
            "GetSourceScreenshot",
            {"sourceName": args.source, "imageFormat": "bmp"},
        )
        raw = base64.b64decode(shot["imageData"].split(",", 1)[-1])
        if args.save:
            with open(args.save, "wb") as handle:
                handle.write(raw)
            print(f"screenshot: {args.save} ({len(raw)} bytes)")

        width, height, pixel = decode_bmp(raw)
        print(f"source renders {width}x{height}")

        checks = check_bars if args.expect == "bars" else check_not_blank
        problems = checks(width, height, pixel)
        if problems:
            print("\nFAILED:")
            for problem in problems:
                print(f"  - {problem}")
            return 1
        print("\nOK")
        return 0
    finally:
        obs.close()


if __name__ == "__main__":
    sys.exit(main())
