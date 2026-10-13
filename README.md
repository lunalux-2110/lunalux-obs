# LunaLux OBS

An OBS Studio plugin for SMPTE ST 2110, in both directions: a **source**
that receives an ST 2110-20 video stream into OBS, and an **output** that
sends what OBS is showing — and playing — as ST 2110-20 video and
ST 2110-30 audio.

To receive: add a **LunaLux 2110 Source** and route a stream to it from
LunaLux Settings' Connections page, or from any NMOS controller. Nothing to
type. Or switch the source to **SDP** and paste a stream description — the
manual path, which is the whole configuration, because a LunaLux receiver's
entire configuration *is* an SDP string.

To send: Tools → **LunaLux 2110 Output settings…**, type a destination,
and tick the box. What goes out is the canvas and the program mix — the
same picture and the same sound the Program view has.

Both halves put themselves on this machine's NMOS node, so a stream can be
routed *to* the source and the output can be started *from* a controller,
with nobody typing an address.

**arm64 macOS today.** See [Portability](#portability).

## What it does

- Receives one ST 2110-20 flow — 4:2:2 10-bit, progressive — and hands its
  frames to OBS as an async video source.
- Reads geometry, frame rate, colorimetry and scan mode off the SDP. It
  assumes none of them, and refuses by name anything it cannot label
  honestly to OBS rather than showing you the wrong colour.
- Newest-wins when your tick and the stream disagree: you get the current
  picture, never a backlog, and the count of what was collapsed.
- Blanks after two seconds without a frame, so a dead stream cannot sit
  there looking like a live one.
- Advertises itself on this machine's NMOS node (IS-04), so a controller can
  find it by its OBS name and route a stream to it (IS-05) with nobody
  typing an address.

And, the other way:

- **Sends the canvas** as one ST 2110-20 flow — 4:2:2 10-bit, progressive —
  at the resolution and frame rate set in Settings → Video. What is sent is
  the program: switching scenes changes the pictures, not the stream.
- Declares what the pixels actually are. OBS compositing in Rec. 709 or
  Rec. 601 is sent as that; Rec. 2100 and sRGB are refused by name, with
  what to change, rather than labelled as something they are not.
- Advertises itself as a **sender** on this machine's NMOS node *before* it
  sends anything, so a controller can see it in a routing grid and enable
  it — and enabling it is what starts the transmission.
- Writes the stream description it is sending to `program.sdp` beside its
  own settings, and prints it in the log, so the far end can be told what
  to receive when there is no controller in the building.
- **Sends the program audio** as an ST 2110-30 flow beside the video —
  L24, 48 kHz, up to eight channels — on its own group and port, so a
  receiver can take the sound without the picture's bandwidth and a
  controller can route the two separately. The two essences share one media
  clock, which is what makes them align; measured A/V skew on this machine
  is +1.13 ms, of which 1.00 ms is the packetization lead-in every
  conformant 2110-30 sender pays.
- **Carves the audio for an SDI converter** when asked: 16 channels at
  125 µs, the only shape a Blackmagic 2110 converter embeds. Your mix goes
  on the first pair, or on every pair. It is stamped with this machine's
  PTP clock when LunaLux's PTP service is on.
- Says so when the programme is **silent**. Ten seconds of digital silence
  is a warning in the log and the panel, not a stream that looks fine and
  carries nothing.

## Install

Download the `.pkg` from a release and open it. It installs into your own
Library folder and asks for no password. **Restart OBS**, then `+` under
Sources → **LunaLux 2110 Source**.

The current releases are unsigned, so Gatekeeper blocks the first
double-click and calls it malware. System Settings → Privacy & Security →
**Open Anyway**, then open it again. Signing and notarization are the next
piece of work here.

To remove it, delete
`~/Library/Application Support/obs-studio/plugins/lunalux-obs.plugin`.

## Using it

**Stream** is the choice at the top of the panel.

- **NMOS** (the default): a controller routes a stream here — LunaLux
  Settings' Connections page, or any NMOS controller.
- **SDP**: paste a stream description. A Blackmagic converter shows one in
  its web UI; `lunalux-pattern` prints one at startup. A source in SDP mode
  is off the node, so no controller can route over what you pasted.
  Switching back brings the same NMOS receiver back.

A source saved by an older build, with an SDP pasted in it, opens in SDP
mode and keeps playing it.

**NMOS** is the line under the choice, in NMOS mode. It says what is true:

- *Registered with this machine's node* — a controller anywhere on the
  plant can see this source by its OBS name. Rename it and the name
  follows; the identity underneath does not move, so a route survives the
  rename, a quit, and a crash.
- *Not available*, and why: LunaLux is not running; an older LunaLux is
  running, too old to host the node (it names the version — update it);
  something else is on LunaLux's port; or the node refused.

It keeps trying by itself. Start (or update) LunaLux and the source joins in
a couple of seconds, with no OBS restart. The line redraws if the panel is
open, and OBS's log gets one line per change.

**Network interface** is which interface to join on. A new source starts on
this machine's media network — the one LunaLux Settings names, or else the
network with no default route on it. The panel warns when a source would
join on no interface, or on the one holding the default route (usually the
management network). The list is editable: type a name or an IPv4 address
the list does not offer, because a manual path is the first-class one here,
not the fallback.

**Several sources** work side by side, each its own NMOS receiver, each
routed its own stream. Measured on an M2 MacBook Air on 10GBase-T with
converter 1080p60 flows (OBS-08): two are clean, a third loses about 1.6%
of frames, and a fourth needs more than a 10 Gb link carries. See
`scripts/obs08-multi-source.sh` to measure your own machine.

The panel opens with four lines: **Status** (receiving since when, or why
not), **What** (raster, rate, picture, audio), **Where** (the name a
controller routes to, and where the stream comes from) and **Sound**.
Everything else — counters, decode cost, the sound's sync — is under
**Details**. OBS's own log (Help → Log Files) carries the same plus a line
per session when the source closes — frames shown, frames collapsed,
packets lost. That line is what a support question gets answered from.

A new source can be placed in a scene before anything is routed to it: it
is the canvas's size until a stream arrives, and keeps the last stream's
size when that stream goes.

### Sending

The output is one sender for the machine, not one per scene, so it does not
live in the Sources list. It is under **Tools**:

| Tools → | |
|---|---|
| LunaLux 2110 Output settings… | whether it is sending, with **Start** and **Stop**; destination, interface, the name it is advertised by |
| Start / Stop the LunaLux 2110 Output | the same switch, one click |

The settings open with four lines:

| | |
|---|---|
| **Status** | Sending since when (green), or not sending and why (red) |
| **What** | raster and rate, the picture (uncompressed or PyroWave) and the audio |
| **Where** | the name controllers see, both destinations, and the interface |
| **Pending** | a change that waits for the next start, if there is one |

Everything else is under **Details**. **Save report…** writes the whole
panel, the versions, the stream description and the plugin's recent log
lines to a text file beside the plugin's settings, and shows it in Finder.
OBS does not let you select the panel's text; the file is how to copy it.

**Versions** is at the bottom of both panels: this plugin, the engine it
was built with, and the LunaLux it is attached to. The two should
match; if they do not, the panel says so in red — update one of them.

**Destination** is an address and a port — a multicast group like
`239.21.10.9:5004`, or a unicast address for a point-to-point link. RTCP
goes to the next port up and the stream description says so.

**Name on the network** is what a controller shows these senders as. Empty
means this machine's own name. Changing it renames them without moving
their identity, so anything already routed stays routed. A controller sees
*two* senders — `<name> — video` and `<name> — audio` — because that is how
a 2110 device offers two essences and how a plant routes them
independently.

**Audio** is on by default and is its own flow. Leave its destination empty
for two ports past the video, which is the spacing the rest of LunaLux
uses. Switching audio on or off while the stream is running restarts it,
which breaks the picture for a moment: what a transmission carries is fixed
when it starts. The panel says how far the sound is behind the picture, in
milliseconds — typically a few tens, and it is the one number nothing else
measures, because both essences are stamped as they leave.

Whether it is sending survives a restart: an OBS left transmitting comes
back transmitting. Its settings are the machine's, kept beside the plugin
rather than in a scene collection, so switching scene collections changes
nothing about where the stream goes.

An NMOS controller can start and stop it too. A transmission **you** started
is yours — a controller will not stop it — and one a controller started is
one it may stop again. That rule is deliberate: the manual path is
first-class here, not a fallback.

Details and the log both say what is going out and what it cost: frames
submitted and sent, frames dropped for want of a buffer, packets late, and
packets the kernel had no room for. Late packets are the number that matters
— see [the two costs](#the-two-costs-worth-knowing-about).

### What it will refuse, and why

Better a sentence than a wrong picture:

| The stream declares | What happens |
|---|---|
| Interlaced or segmented-frame | Refused. Progressive only, today. |
| BT.2020 | Refused. OBS has no SDR BT.2020 colorspace for an async source. |
| BT.2100 (HDR) | Refused. OBS needs to know PQ from HLG, and LunaLux does not carry the SDP's transfer characteristic yet. |
| No colorimetry at all | Accepted as BT.709 — what every HD 2110 device on a normal plant emits — and the panel and the log both say so. |

And on the way out:

| OBS is compositing in | What happens |
|---|---|
| Rec. 709 or Rec. 601 | Sent, and declared as what it is. |
| Rec. 2100 (PQ or HLG) | Refused. LunaLux does not carry the transfer characteristic in its stream description yet, and will not guess. |
| sRGB | Refused. It is not a broadcast colorimetry. |
| An odd canvas width | Refused. A 4:2:2 pixel group carries two pixels. |

Audio is not refused, it is clamped: OBS's mixer can produce samples past
full scale and a 2110-30 flow cannot carry them. Turning a loud moment into
a lost packet would be worse than turning it into a loud moment, so the
boundary clamps and **counts**, and the count is in the panel.

## Building

Needs a Mac with Apple Silicon, Xcode command line tools, CMake, and the
Rust toolchain. Everything else — the libobs headers matching your OBS, and
simde — is fetched at configure time.

```sh
git clone <this repo> lunalux-obs
git clone https://github.com/lunalux-2110/lunalux-engine   # beside it
cd lunalux-obs
scripts/dev-install.sh        # build, test, install for this user
```

Then restart OBS. A locally built bundle carries no quarantine attribute, so
it loads without Gatekeeper involvement — the dev loop stays off the `.pkg`
path entirely, which is where it belongs.

| Script | |
|---|---|
| `scripts/build.sh` | build the bundle and run the unit tests |
| `scripts/dev-install.sh` | the above, plus install for this user |
| `scripts/uninstall-dev.sh` | remove that install |
| `scripts/acceptance.sh` | the end-to-end check — see below |
| `scripts/nmos-acceptance.sh` | the same, for the NMOS half — see below |
| `scripts/output-acceptance.sh` | the same again, for the output — see below |
| `scripts/obs08-acceptance.sh` | fresh sources, NMOS first, retrying and saying why — see below |
| `scripts/obs08-multi-source.sh` | N fresh sources on the real media network, measured; `--look N` holds them for eyes-on |
| `scripts/license-check.sh` | the MIT-arm audit in [NOTICE](NOTICE) |
| `scripts/package.sh` | build the `.pkg` |

Point the build at a different OBS or engine checkout with
`-DOBS_APP=/path/to/OBS.app` or `-DLUNALUX_ENGINE=/path/to/lunalux-engine`.

### Testing it

`scripts/acceptance.sh` is the whole thing, unattended, in about a minute:
it sends known colour bars with `lunalux-pattern`, starts OBS with a scene
collection and profile of its own, asks OBS over obs-websocket what the
source actually renders, and checks the bars are the colours they should be
— then applies a deliberately broken SDP and checks OBS is still there, and
reads the session counters to confirm newest-wins collapsed what it should
have and gave every frame buffer back.

`scripts/nmos-acceptance.sh` does the same job for the NMOS half, against a
real LunaLux Bench and this machine's real node: a source created with an
empty SDP box appears in the node's IS-04 under its OBS name, a rename moves
the label and not the UUID, a controller's IS-05 patch puts pixel-verified
colour bars in the canvas with nothing typed, quitting takes the resource
off the node and relaunching brings the same one back, a `kill -9` loses it
by lease expiry rather than leaving a ghost, and with Bench stopped the
pasted-SDP path still shows the picture.

`scripts/output-acceptance.sh` is the output's, and it is a round trip: OBS
shows a known test picture and plays a known tone, the output sends both,
`lunalux-probe` receives them off the wire, every bar is checked and the two
essences are paired — so nothing of OBS's is in the picture path after the
repack. Around that it checks the rest of what the output claims: both
essences are in this machine's IS-04 before a packet has been sent and the
audio one reads as audio, a controller's IS-05 activation starts the
transmission and a deactivation stops one that had really been sending, a
controller can switch the audio off on its own, a `kill -9` clears both
senders within the lease window, and with Bench stopped the output still
sends where its settings say and reports that it has no NMOS presence.

`scripts/obs08-acceptance.sh` checks what a *fresh* source does — every
test before it used a configured one. OBS starts before Bench and the
source says Bench is not running; a v0.2.4 stand-in takes Bench's port and
the source says it is too old, by version; the current Bench replaces it
and the source registers with no OBS restart. Then a source made the way
the + button makes one defaults to NMOS on the media interface, shows the
stream a controller routes to it, a second one is its own receiver with its
own stream, both come back after Bench restarts, and a source saved with a
pasted SDP keeps playing it.

`scripts/obs08-multi-source.sh` does the same on the real media network,
with the converters' own flows: N fresh sources, N flows, per-source loss,
CPU and the NIC's inbound rate at each N. It switches the converters' video
senders on at the start and leaves them on.

Run it at a different raster to ask a *different* machine whether it can
hold the pacing — the `late` and `blocked` counters are the answer:

```sh
WIDTH=1920 HEIGHT=1080 RATE=60 scripts/output-acceptance.sh
```

All three scripts back up and restore the OBS settings they touch, and their
scene collections and profiles are new files with names nothing else uses.
The NMOS and output ones write LunaLux settings of their own too, so they
never read or change yours.

Looking at the canvas proves it once, to one person. This says *which bar*
was wrong, and it is the thing to run against a new OBS major — which is not
optional; see below.

## The two costs worth knowing about

**An OBS major release means a rebuild.** libobs has no stable ABI across
major versions, and a plugin is built against a particular libobs and
checked at load. This is permanent, not a phase — it is a CI job rather
than a redesign, but it does not go away.

**Sending costs a core.** Measured on the dev Mac (M4), a 1080p60 canvas
out of OBS: the OBS process goes from ~5% of one core idle to ~86% while
sending, and holds it — 1808 frames, 7.8 M packets, **0 late**, none refused
by the kernel, over a 30 s run. Almost all of that is the engine's own
sender, which P-01 and P-06 measured at 65–75% of a core for the same
stream; this plugin's repack is 0.34 ms/frame at 1080p, about 2% of a core
at 60 Hz. A fanless Mac will hold a stream like this for a while and then
thermal-limit — that is P-06's finding about the machine, not about this
plugin, and the `late` counter in the panel is where it shows.

**Portability.** arm64 macOS today. The receive path is the most
Darwin-specific code in LunaLux — a `/dev/bpf` link-layer tap, and
`SO_TIMESTAMP_MONOTONIC` — because on Darwin the ordinary socket path drops
about half of a 1080p60 stream. Windows and Linux are not blocked on
anything here; they are blocked on an equivalent receive path in
`lunalux-net`, which is engine work rather than plugin work. The plugin
itself is a few hundred lines of portable C against a C ABI, and would
follow the day the engine could feed it.

## Licensing

This plugin is **GPLv2-or-later** ([LICENSE](LICENSE)), because it links OBS
Studio, which is GPLv2.

It consumes the LunaLux engine crates under the **MIT arm** of their
`MIT OR Apache-2.0` offer — because Apache-2.0 is not GPLv2-compatible and
MIT is. [NOTICE](NOTICE) records the audited closure, and
`scripts/license-check.sh` re-checks it; `scripts/package.sh` will not build
a `.pkg` until it passes.

OBS Studio itself is **not** bundled with this plugin. It links the libobs
you already have installed.

See lunalux-meta ADR 0003 (amended 2026-09-13).

## Status

Private during development. It opens to the public when the first binary is
released — the GPL obligates source only on distribution, so a public binary
and this repo going public happen together, never a public binary from a
private repo.
