#!/usr/bin/env python3
"""Write an OBS scene collection holding one configured source.

By default that is a LunaLux 2110 source with an SDP in it (O-02's
acceptance). `--image` writes an OBS `image_source` showing a file instead,
which is what O-03's acceptance needs: a known picture on the canvas for the
*output* to send, with nothing of LunaLux's on the receiving side of it.

Part of scripts/acceptance.sh. Writing the collection rather than clicking
through the UI is what makes the acceptance run unattended and repeatable —
and it is also the first proof that the source's settings survive a save and
a reload, which is the thing an operator actually relies on every time they
open OBS.

The file is a new collection with a name nothing else uses; no existing
collection is read or modified.
"""

import argparse
import json
import uuid

#: The `id` the plugin registers (src/lunalux-source.c).
SOURCE_ID = "lunalux_2110_source"

#: OBS writes this into every source it saves; it is the config version the
#: collection was written by, and OBS uses it to decide what migrations to
#: run. Matching what a current OBS writes keeps it from treating the
#: collection as ancient.
PREV_VER = 537001986


def source(name, kind, settings, extra=None):
    entry = {
        "prev_ver": PREV_VER,
        "name": name,
        "uuid": str(uuid.uuid4()),
        "id": kind,
        "versioned_id": kind,
        "settings": settings,
        "mixers": 0,
        "sync": 0,
        "flags": 0,
        "volume": 1.0,
        "balance": 0.5,
        "enabled": True,
        "muted": False,
        "push-to-mute": False,
        "push-to-mute-delay": 0,
        "push-to-talk": False,
        "push-to-talk-delay": 0,
        "hotkeys": {},
        "deinterlace_mode": 0,
        "deinterlace_field_order": 0,
        "monitoring_type": 0,
        "private_settings": {},
    }
    entry.update(extra or {})
    return entry


def item(name, uuid, ident, width, height):
    """One scene item, at the origin and unscaled."""
    return {
        "name": name,
        "source_uuid": uuid,
        "visible": True,
        "locked": False,
        "rot": 0.0,
        "scale_ref": {"x": float(width), "y": float(height)},
        "pos": {"x": 0.0, "y": 0.0},
        "scale": {"x": 1.0, "y": 1.0},
        "align": 5,
        "bounds_type": 0,
        "bounds_align": 0,
        "bounds": {"x": 0.0, "y": 0.0},
        "crop_left": 0,
        "crop_top": 0,
        "crop_right": 0,
        "crop_bottom": 0,
        "id": ident,
        "group_item_backup": False,
        "scale_filter": "disable",
        "blend_method": "default",
        "blend_type": "normal",
        "show_transition": {"duration": 0},
        "hide_transition": {"duration": 0},
        "private_settings": {},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True)
    parser.add_argument("--collection", required=True)
    parser.add_argument("--sdp-file")
    parser.add_argument(
        "--image",
        help="show this image file instead of a LunaLux source — the picture the "
        "OBS output is asked to send",
    )
    parser.add_argument(
        "--audio",
        help="also add a looping media source playing this file, so the scene has "
        "sound for the OBS output to send",
    )
    parser.add_argument(
        "--hear",
        action="store_true",
        help="put the LunaLux source on every audio track (OBS-09), so what it hears "
        "reaches the mix a recording or an output reads — `mixers: 0` is on none",
    )
    parser.add_argument(
        "--nmos-source",
        metavar="NAME",
        help="also add a LunaLux source in NMOS mode with nothing routed to it (OBS-10): "
        "it registers on this machine's node, which is how a run reads what a source "
        "advertises it can decode; with no stream it draws nothing",
    )
    parser.add_argument(
        "--monitor-source",
        metavar="NAME",
        help="also add a hidden LunaLux source in SDP mode with no SDP yet (OBS-10): a run "
        "points it at this OBS's own output once that has started, to receive what the "
        "output sends. Hidden and on no audio track, so it feeds nothing back into the "
        "programme it is watching",
    )
    parser.add_argument("--interface", default="")
    parser.add_argument("--size", default="1280x720")
    parser.add_argument("--source-name", default="LunaLux Bars")
    parser.add_argument("--scene-name", default="Bars")
    args = parser.parse_args()

    if not args.image and not args.sdp_file:
        parser.error("one of --sdp-file or --image is required")

    width, height = (int(part) for part in args.size.lower().split("x"))

    if args.image:
        lunalux = source(args.source_name, "image_source", {"file": args.image})
    else:
        with open(args.sdp_file) as handle:
            sdp = handle.read()
        lunalux = source(
            args.source_name,
            SOURCE_ID,
            {"sdp": sdp, "interface": args.interface},
            extra={"mixers": 255} if args.hear else None,
        )
    sources = [lunalux]
    items = [item(args.source_name, lunalux["uuid"], 1, width, height)]

    if args.audio:
        # `ffmpeg_source` is OBS's media source. Looping, so a run longer
        # than the file still has sound, and `close_when_inactive` off so it
        # keeps playing rather than stopping between scene activations.
        tone = source(
            "Tone",
            "ffmpeg_source",
            {
                "local_file": args.audio,
                "looping": True,
                "close_when_inactive": False,
                "restart_on_activate": False,
                "is_local_file": True,
            },
            # OBS-06. On every audio track, as OBS's own UI saves a new
            # source (Advanced Audio Properties -> Tracks). `source()`'s
            # default of 0 puts it on *none*, so the tone played in the
            # scene and never reached the mix any output reads: every run
            # of this harness before OBS-06 sent digital silence, and
            # nothing checked, because the checks counted packets rather
            # than listening to them.
            extra={"mixers": 255},
        )
        sources.append(tone)
        items.append(item("Tone", tone["uuid"], 2, width, height))

    if args.monitor_source:
        monitor = source(args.monitor_source, SOURCE_ID,
                         {"mode": "sdp", "sdp": "", "interface": args.interface})
        sources.append(monitor)
        hidden = item(args.monitor_source, monitor["uuid"], len(items) + 1, width, height)
        hidden["visible"] = False
        items.append(hidden)

    if args.nmos_source:
        listening = source(args.nmos_source, SOURCE_ID, {"mode": "nmos", "interface": args.interface})
        sources.append(listening)
        items.append(item(args.nmos_source, listening["uuid"], len(items) + 1, width, height))

    scene = source(
        args.scene_name,
        "scene",
        {
            "id_counter": len(items) + 1,
            "custom_size": False,
            "items": items,
        },
        {"hotkeys": {"OBSBasic.SelectScene": []}},
    )

    collection = {
        "name": args.collection,
        "sources": sources + [scene],
        "groups": [],
        "scene_order": [{"name": args.scene_name}],
        "current_scene": args.scene_name,
        "current_program_scene": args.scene_name,
        "current_transition": "Fade",
        "transition_duration": 300,
        "transitions": [],
        "quick_transitions": [],
        "saved_projectors": [],
        "preview_locked": False,
        "scaling_enabled": False,
        "modules": {},
    }

    with open(args.out, "w") as handle:
        json.dump(collection, handle, indent=1)
    print(f"scene collection: {args.out} ({args.source_name} in scene {args.scene_name})")


if __name__ == "__main__":
    main()
