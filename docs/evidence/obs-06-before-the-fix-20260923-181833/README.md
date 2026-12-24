# OBS-06 — the acceptance run against the plugin *before* the fix

`scripts/obs06-acceptance.sh`, prawnstar, OBS 32.2.2, 2026-09-23 18:18.
It ran against the plugin as merged by OBS-05 (installed 2026-09-22), so
the checks that should fail do. `run.txt` is the transcript.

- **D, the resolution change, reproduces the bench bug.** After
  720p30 → 1080p60 the output logs `sending 1920x1080 @ 60/1`. Then the
  wire shows **0 video packets** and the transmission ends with
  `frames from OBS 0`. libobs did *not* print "Bad scale conversion type"
  on this run. The output was reading a freed `video_t`, which behaves
  differently from run to run, so the frame count is the reliable symptom
  and the log line is not.
- **B** fails because this build has no every-pair carve (it falls back
  to stereo 1 ms). **C** and **E** fail because this build has no
  warnings.
- **A's captured wire is all zeros.** This run also carried a harness
  bug, fixed later in OBS-06: `make_scene.py` gave the tone source
  `mixers: 0`, which puts it on no audio track. So the "silent" here says
  nothing about the plugin. See `../obs-06-audio-embed-20260923-182606/`.

*Raw logs: `lunalux-evidence`, `obs/docs/evidence/obs-06-before-the-fix-20260923-181833/`.*
