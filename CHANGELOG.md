# Changelog

What changed in each release of LunaLux for OBS.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).
Each release matches the LunaLux engine release of the same number.

## [Unreleased]

Nothing yet.

## [0.4.0] — 2026-12-24

### Added

- **Take**: *Lowest latency* (the default) or *Smoothest*.
- **Audio safety margin**: Low (the default), Normal or High.
- **Also send PyroWave**: a compressed copy of the picture beside the raw one, as its own NMOS sender, four ports along.
- **Suggest a free group** for the output. A new group is checked against every sender on the network at Start, and refused with who has it, unless you use it anyway.
- **Large packets** for the output, for LunaLux receivers on a jumbo network.
- Sound alone: untick **Send video** to send only the audio.
- The panels show the plugin, engine and LunaLux versions, red when they do not match.
- A latency budget in Details, stage by stage, when the latency pattern fills the canvas.

### Changed

- The output's panel is in sections: Start and Stop on top, then Status, Video, Audio, Stream destination, Debug.
- **Save report…** writes the panel, versions and recent log lines to a file.
- The output's sound comes straight from OBS's mix, and the picture waits for its sound, so they leave together.
- The source's picture is shown as soon as it arrives, and its sound is placed on OBS's clock.
- The audio sender stays on NMOS when audio is off, so a controller can turn it back on.
- What NMOS advertises is what the wire carries, also while a change is pending.
- Senders keep their sequence numbers across a restart, so receivers count no loss.
- Every word says LunaLux and LunaLux Settings, never Bench.

## [0.3.1] — 2026-09-26

### Added

- **PyroWave** out of the output and into the source.
- The source **plays its stream's audio**, and its sound is its own NMOS receiver.
- The output's audio in the **SDI embed** shape a Blackmagic converter takes, on the machine's PTP clock.
- The output's audio is resampled onto the media clock, so it never drops blocks.

### Changed

- A new source defaults to NMOS on the machine's media network, and any number of sources work side by side.
- Quitting OBS, a crash, or a scene collection switch keeps a source's route. Deleting the source forgets it.
- The output survives a change of canvas size.

## [0.3.0] — 2026-09-19

The first release.

### Added

- **LunaLux 2110 Source**: one ST 2110-20 stream into OBS, from NMOS or a pasted SDP.
- **LunaLux 2110 Output**: the canvas as ST 2110-20 and the program audio as ST 2110-30, advertised on NMOS and startable by a controller.
- The source advertises itself on the machine's NMOS node under its OBS name. A rename keeps its identity.
