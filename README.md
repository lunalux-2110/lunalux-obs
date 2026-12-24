# LunaLux for OBS

**SMPTE ST 2110 in OBS Studio, both ways: a source that receives a stream, and an output that sends the program.**

It is part of [LunaLux](https://github.com/lunalux-2110/lunalux-engine), an open ST 2110 engine for macOS and Ubuntu.

## What it adds to OBS

- **LunaLux 2110 Source.** Receives one ST 2110-20 video stream, or a PyroWave (ST 2110-22) one, with its audio.
  Route a stream to it from any NMOS controller, or paste an SDP.
- **LunaLux 2110 Output.** Sends the canvas and the program mix: ST 2110-20 video and ST 2110-30 audio.
  Optionally PyroWave-compressed, or with a PyroWave copy beside the raw picture.
  It can shape its audio the way an SDI converter needs it.
- **NMOS.** Both register on the machine's LunaLux node, so a controller can find them by name, route to the source, and start the output.

## Install

**Apple Silicon Mac only, today.** There is no Linux or Windows build of the plugin yet.

1. Install [LunaLux](https://github.com/lunalux-2110/lunalux-engine#install) on the Mac.
   The plugin works without it, but then has no NMOS, no PTP and no Settings.
2. Download `LunaLux-OBS-<version>-macos-arm64.pkg` from the [release page](https://github.com/lunalux-2110/lunalux-obs/releases), and open it.
   macOS blocks the first try, because the package is not notarized:
   open **System Settings → Privacy & Security**, click **Open Anyway**, and open it again.
   It installs for your account only, with no password.
3. Restart OBS.

For PyroWave, also install the [codec plugin](https://github.com/lunalux-2110/lunalux-codec-pyrowave).

To remove the plugin, delete `~/Library/Application Support/obs-studio/plugins/lunalux-obs.plugin`.

The plugin is built for one OBS major version. After a major OBS update, install the matching plugin release.

## First use

**Receive:**

1. In OBS, `+` under Sources → **LunaLux 2110 Source**.
2. Leave **Stream** on **NMOS**. The panel says when it is registered.
3. In LunaLux Settings, **NMOS → Connections**: pick a source on the left, this OBS source on the right, **Patch**.

**Send:**

1. **Tools → LunaLux 2110 Output settings…**
2. **Suggest a free group**, or type a destination such as `239.21.10.9:5004`.
3. Press **Start**. Or leave it, and let a controller start it.

The panels open with four lines: **Status**, **What**, **Where**, and **Sound** or **Pending**.
Everything else is under **Details**. **Save report…** writes the panel, the versions and the recent log to a file.

## Latency settings

On the output. **Low** latency is the default for both.

| Setting | Choices | What it costs |
|---|---|---|
| **Take** | **Lowest latency** (default) · Smoothest | Lowest latency sends the newest frame OBS has, as late as it can; now and then a slot is empty. Smoothest sends every frame in order, about one frame later |
| **Audio safety margin** | **Low, ~20 ms** (default) · Normal, ~60 ms · High, ~150 ms | Sound banked ahead of the wire, so a pause on OBS's audio thread costs nothing. The picture waits for its sound, so the margin delays both. Use Normal or High only on a machine whose audio thread pauses |

Both restart the stream when changed while sending.
The output's **Details** says how far the sound is from the picture, in milliseconds.

## What it refuses

It says what to change, rather than send or show the wrong thing.

| | Refused |
|---|---|
| Source | Interlaced streams. BT.2020 and HDR (BT.2100) colour |
| Output | A canvas in Rec. 2100 or sRGB (use Rec. 709 or 601). An odd canvas width |

A stream with no colorimetry is taken as BT.709, and the panel says so.

## What it costs

- **Sending raw 1080p60 takes about one CPU core**, almost all of it the engine's sender. The plugin's own share is about 2 %.
- **PyroWave** is much lighter on the network, 70–150 Mbit/s for 1080p60 test pictures.
  For it, set OBS's **Color Format** to I444; the panel says when it is.
- **Several sources** work side by side, each its own NMOS receiver.
  On a MacBook Air with a 10 GbE adapter, two raw 1080p60 sources are clean; more depends on the machine.

## Building

Needs an Apple Silicon Mac, Xcode command line tools, CMake, Rust, and OBS installed.
The libobs headers for your OBS version are fetched at configure time.
Clone [lunalux-engine](https://github.com/lunalux-2110/lunalux-engine) beside this repository, then:

```sh
scripts/build.sh          # build and run the unit tests
scripts/dev-install.sh    # also install for this user; restart OBS
scripts/acceptance.sh     # end to end, unattended: known bars in, checked in the canvas
```

`scripts/nmos-acceptance.sh` and `scripts/output-acceptance.sh` check the NMOS half and the output the same way.
Run all three against every new OBS major version.
[CONTRIBUTING.md](CONTRIBUTING.md) has the rest.

## Licence

**GPL-2.0-or-later** ([LICENSE](LICENSE)), because the plugin links OBS Studio.

It uses the LunaLux engine under the **MIT** arm of its MIT OR Apache-2.0 licence, since Apache-2.0 is not GPLv2-compatible.
[NOTICE](NOTICE) lists every crate linked and its licence. `scripts/license-check.sh` re-checks it, and `scripts/package.sh` will not build a package until it passes.

OBS Studio is not bundled.
