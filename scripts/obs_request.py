#!/usr/bin/env python3
"""Send one obs-websocket request to a running OBS and print the answer.

    python3 scripts/obs_request.py StopOutput '{"outputName": "LunaLux 2110 Output"}'
    python3 scripts/obs_request.py SetVideoSettings '{"baseWidth": 1920, ...}'

The acceptance scripts' way of doing to OBS what an operator does with a
mouse — stop an output, change the canvas, mute a source — without a GUI.
`obs_probe.py`'s client, reused rather than copied; test equipment, never
shipped. Exits non-zero with OBS's own reason when the request is refused.
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from obs_probe import Obs  # noqa: E402


def main():
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    data = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
    port = int(os.environ.get("OBS_WEBSOCKET_PORT", "4455"))
    try:
        obs = Obs("127.0.0.1", port)
    except Exception as error:  # noqa: BLE001 — a CLI; say it and stop
        print(f"cannot reach OBS on :{port}: {error}", file=sys.stderr)
        return 1
    try:
        print(json.dumps(obs.request(sys.argv[1], data)))
        return 0
    except RuntimeError as error:
        print(error, file=sys.stderr)
        return 1
    finally:
        obs.close()


if __name__ == "__main__":
    sys.exit(main())
