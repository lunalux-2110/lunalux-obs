#!/usr/bin/env python3
"""Put a video sender's SDP and an audio sender's SDP into one description.

    python3 scripts/sdp_combine.py video.sdp audio.sdp > both.sdp

OBS-09's source hears audio from the `m=audio` section of the description
it plays. A LunaLux pattern with `--with-tone` writes one description with
both sections. A Blackmagic converter — like every NMOS device — publishes
its picture and its sound as **two senders, each with its own SDP**. This
joins them: the session lines are the video's, then the video's media
section, then the audio's. Paste the result into the source (SDP mode).

Routed over NMOS (N-10) the source does this itself: it has a receiver for
the sound beside the one for the picture, and joins the two descriptions
the same way (`ll_sdp_combine` in `src/source-state.c`). This script is the
paste path's copy of that rule, and the two must agree.

The audio's session-level `c=`, `a=ts-refclk`, `a=mediaclk` and
`a=source-filter` lines move into its media section when the section has
none of that kind, because once the two are joined the session level
belongs to the video. Nothing else is rewritten: each section keeps its own
address, source filter, `ts-refclk` and `mediaclk`. When both declare the
same PTP reference clock (a converter locked to the plant's grandmaster
does), the source aligns the two by `mediaclk` at once.

Standard library only.
"""

import sys


def split(text):
    """(session lines, [media sections as lists of lines])"""
    lines = [line for line in text.replace("\r\n", "\n").split("\n") if line.strip()]
    session, sections = [], []
    for line in lines:
        if line.startswith("m="):
            sections.append([line])
        elif sections:
            sections[-1].append(line)
        else:
            session.append(line)
    return session, sections


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip().split("\n\n")[0], file=sys.stderr)
        return 2
    video_session, video_media = split(open(sys.argv[1]).read())
    audio_session, audio_media = split(open(sys.argv[2]).read())

    video = [s for s in video_media if s[0].startswith("m=video")]
    audio = [s for s in audio_media if s[0].startswith("m=audio")]
    if not video:
        print(f"{sys.argv[1]} has no m=video section", file=sys.stderr)
        return 1
    if not audio:
        print(f"{sys.argv[2]} has no m=audio section", file=sys.stderr)
        return 1

    # The audio's session-level transport lines belong to its section now:
    # the connection after the m= line, the attributes at the end.
    section = audio[0]
    moved = {kind: [line for line in audio_session if line.startswith(kind)]
             for kind in ("c=", "a=ts-refclk:", "a=mediaclk:", "a=source-filter:")}
    lacks = {kind: not any(line.startswith(kind) for line in section) for kind in moved}
    if lacks["c="]:
        section = [section[0]] + moved["c="] + section[1:]
    for kind in ("a=ts-refclk:", "a=mediaclk:", "a=source-filter:"):
        if lacks[kind]:
            section = section + moved[kind]

    out = video_session + video[0] + section
    sys.stdout.write("\r\n".join(out) + "\r\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
