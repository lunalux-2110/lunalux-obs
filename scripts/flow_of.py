#!/usr/bin/env python3
"""Say what the flow behind one IS-04 sender is, in one line.

Part of scripts/output-acceptance.sh, and a file of its own rather than a
heredoc because the thing it prints is full of the quotes a shell would eat.
What it answers is O-04's criterion 8: the audio essence must read as
*audio* — its own format urn, media type, depth, rate and channel count —
and not as a video flow with the wrong fields filled in.

    python3 scripts/flow_of.py senders.json flows.json sources.json <sender-id>
"""

import json
import sys


def main():
    senders, flows, sources, wanted = sys.argv[1:5]
    with open(senders) as handle:
        sender = next(
            (s for s in json.load(handle) if s.get("id") == wanted),
            None,
        )
    if not sender:
        print("none")
        return 1

    with open(flows) as handle:
        flow = next(
            (f for f in json.load(handle) if f.get("id") == sender.get("flow_id")),
            None,
        )
    if not flow:
        print("no flow")
        return 1

    kind = flow.get("format", "").rsplit(":", 1)[-1]
    if kind == "audio":
        rate = flow.get("sample_rate", {})
        # The channel list lives on the *source*, which is where IS-04 puts
        # it — `source_audio` requires it and `flow_audio_raw` does not have
        # it at all.
        with open(sources) as handle:
            source = next(
                (s for s in json.load(handle) if s.get("id") == flow.get("source_id")),
                {},
            )
        channels = len(source.get("channels") or [])
        print(
            f"audio {flow.get('media_type')} {flow.get('bit_depth')}-bit "
            f"{rate.get('numerator')}/{rate.get('denominator')} Hz "
            f"{channels}ch"
        )
    else:
        print(
            f"video {flow.get('media_type')} "
            f"{flow.get('frame_width')}x{flow.get('frame_height')}"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
