// LunaLux OBS — read OBS's own recording back, for OBS-09's machine half.
// Copyright (C) 2026 the LunaLux 2110 project
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version. See LICENSE.
//
//   swift scripts/obs09_analyze.swift tone recording.mov
//   swift scripts/obs09_analyze.swift sync recording.mov
//
// The question OBS-09 asks is whether the sound a LunaLux source hands OBS
// ends up where it belongs *in what OBS records* — not in the source, not on
// the wire, in the file an operator keeps. So this reads the file OBS wrote:
// a QuickTime movie with PCM audio (the acceptance script sets the
// recording to 24-bit PCM, because AAC's priming delay and ringing would
// blur the millisecond this is looking for), through AVFoundation, which
// every Mac has. No ffmpeg, no packages.
//
// `tone` — the audio of a `pattern --with-tone` stream: a steady 1 kHz sine.
// It must be *there* (a level well above silence) and *unbroken*: no gap
// and no splice. A splice — a block thrown away or repeated — shows as a
// jump in the waveform far larger than a sine's own curvature allows, so
// the test is the second difference of the samples against what a 1 kHz
// sine at this level can produce.
//
// `sync` — a `pattern sync-test` stream: a circle lights on the same video
// frame its beep starts. This finds every flash in the picture and every
// beep onset in the sound, pairs them, and prints each offset (positive:
// the sound is late). One line of JSON at the end is the machine-readable
// result the script judges.

import AVFoundation
import Foundation

func fail(_ message: String) -> Never {
    FileHandle.standardError.write((message + "\n").data(using: .utf8)!)
    exit(2)
}

let args = CommandLine.arguments
guard args.count == 3, ["tone", "sync"].contains(args[1]) else {
    fail("usage: swift obs09_analyze.swift tone|sync recording.mov")
}
let mode = args[1]
let asset = AVURLAsset(url: URL(fileURLWithPath: args[2]))

// ---------------------------------------------------------------------
// The sound: mono float at 48 kHz, the first channel of OBS's mix, with
// the presentation time of the first sample.
// ---------------------------------------------------------------------

func readAudio() -> (samples: [Float], start: Double, rate: Double) {
    guard let track = asset.tracks(withMediaType: .audio).first else {
        fail("the recording has no audio track: OBS heard nothing to record")
    }
    guard let reader = try? AVAssetReader(asset: asset) else { fail("cannot read the recording") }
    let settings: [String: Any] = [
        AVFormatIDKey: kAudioFormatLinearPCM,
        AVLinearPCMIsFloatKey: true,
        AVLinearPCMBitDepthKey: 32,
        AVLinearPCMIsNonInterleaved: false,
        AVLinearPCMIsBigEndianKey: false,
        AVSampleRateKey: 48000,
    ]
    let output = AVAssetReaderTrackOutput(track: track, outputSettings: settings)
    reader.add(output)
    reader.startReading()
    var samples: [Float] = []
    var start: Double? = nil
    var channels = 1
    while let buffer = output.copyNextSampleBuffer() {
        if start == nil {
            start = CMSampleBufferGetPresentationTimeStamp(buffer).seconds
            if let format = CMSampleBufferGetFormatDescription(buffer),
               let asbd = CMAudioFormatDescriptionGetStreamBasicDescription(format)?.pointee {
                channels = Int(asbd.mChannelsPerFrame)
            }
        }
        guard let block = CMSampleBufferGetDataBuffer(buffer) else { continue }
        let length = CMBlockBufferGetDataLength(block)
        var data = [Float](repeating: 0, count: length / 4)
        _ = data.withUnsafeMutableBytes { raw in
            CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: length, destination: raw.baseAddress!)
        }
        var i = 0
        while i < data.count {
            samples.append(data[i])
            i += max(channels, 1)
        }
    }
    return (samples, start ?? 0, 48000)
}

// ---------------------------------------------------------------------
// The picture: the mean brightness of the band the sync-test's circles
// sit on (two thirds down, a circle's radius each side), per frame.
// ---------------------------------------------------------------------

func readBand() -> [(time: Double, level: Double)] {
    guard let track = asset.tracks(withMediaType: .video).first else {
        fail("the recording has no video track")
    }
    guard let reader = try? AVAssetReader(asset: asset) else { fail("cannot read the recording") }
    let output = AVAssetReaderTrackOutput(
        track: track,
        outputSettings: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA])
    reader.add(output)
    reader.startReading()
    var levels: [(Double, Double)] = []
    while let buffer = output.copyNextSampleBuffer() {
        guard let image = CMSampleBufferGetImageBuffer(buffer) else { continue }
        let time = CMSampleBufferGetPresentationTimeStamp(buffer).seconds
        CVPixelBufferLockBaseAddress(image, .readOnly)
        let width = CVPixelBufferGetWidth(image)
        let height = CVPixelBufferGetHeight(image)
        let stride = CVPixelBufferGetBytesPerRow(image)
        let base = CVPixelBufferGetBaseAddress(image)!.assumingMemoryBound(to: UInt8.self)
        let centre = height * 2 / 3
        let reach = height * 3 / 28 // the accent's radius, 1.5 x H/14
        var sum = 0.0
        var count = 0.0
        var y = max(centre - reach, 0)
        while y < min(centre + reach, height) {
            var x = 0
            while x < width {
                let p = base + y * stride + x * 4
                sum += Double(p[0]) + Double(p[1]) + Double(p[2])
                count += 3
                x += 2
            }
            y += 2
        }
        CVPixelBufferUnlockBaseAddress(image, .readOnly)
        levels.append((time, count > 0 ? sum / count : 0))
    }
    return levels
}

// ---------------------------------------------------------------------
// tone
// ---------------------------------------------------------------------

func analyzeTone() {
    let (samples, _, rate) = readAudio()
    // The first and last half second are OBS starting and stopping the
    // recording, and the source starting: not the stream under test.
    let skip = Int(rate / 2)
    guard samples.count > 4 * skip else { fail("the recording is too short: \(samples.count) samples") }
    let body = Array(samples[skip..<(samples.count - skip)])
    let peak = body.map { abs($0) }.max() ?? 0
    // What a 1 kHz sine at this peak can do between one sample and the
    // next, twice over: its curvature at 48 kHz is peak * (2 pi f / fs)^2.
    let curvature = Double(peak) * pow(2 * Double.pi * 1000 / rate, 2)
    let limit = max(curvature * 6, 1e-3)
    var splices = 0
    var worst = 0.0
    var silentRun = 0
    var gaps = 0
    for i in 1..<(body.count - 1) {
        let second = Double(body[i + 1] - 2 * body[i] + body[i - 1])
        worst = max(worst, abs(second))
        if abs(second) > limit { splices += 1 }
        if abs(body[i]) < 1e-5 {
            silentRun += 1
            if silentRun == 48 { gaps += 1 } // a millisecond of nothing
        } else {
            silentRun = 0
        }
    }
    let seconds = Double(body.count) / rate
    print(String(format: "tone: %.2f s judged, peak %.3f (%.1f dBFS), worst second difference %.5f against a limit of %.5f",
                 seconds, peak, 20 * log10(Double(max(peak, 1e-9))), worst, limit))
    print("{\"mode\":\"tone\",\"seconds\":\(String(format: "%.2f", seconds)),\"peak\":\(peak),\"splices\":\(splices),\"gaps\":\(gaps)}")
}

// ---------------------------------------------------------------------
// sync
// ---------------------------------------------------------------------

func analyzeSync() {
    let band = readBand()
    guard band.count > 60 else { fail("the recording has only \(band.count) video frames") }
    let lo = band.map { $0.level }.min()!
    let hi = band.map { $0.level }.max()!
    guard hi - lo > 1 else { fail("no circle ever lit in the picture (band \(lo)..\(hi))") }
    let threshold = (lo + hi) / 2
    var flashes: [Double] = []
    for i in 1..<band.count where band[i].level > threshold && band[i - 1].level <= threshold {
        flashes.append(band[i].time)
    }

    let (samples, start, rate) = readAudio()
    // A beep onset: the first sample above a small threshold after at
    // least 200 ms of quiet — the blips are 60 ms, a second apart.
    let peak = samples.map { abs($0) }.max() ?? 0
    guard peak > 0.01 else { fail("the recording's sound is silence (peak \(peak))") }
    let quietNeeded = Int(rate * 0.2)
    var quiet = quietNeeded
    var onsets: [Double] = []
    for (i, s) in samples.enumerated() {
        if abs(s) > peak * 0.05 {
            if quiet >= quietNeeded { onsets.append(start + Double(i) / rate) }
            quiet = 0
        } else {
            quiet += 1
        }
    }

    // Pair each flash with the nearest onset within half a period.
    var offsets: [Double] = []
    for flash in flashes {
        if let nearest = onsets.min(by: { abs($0 - flash) < abs($1 - flash) }), abs(nearest - flash) < 0.4 {
            offsets.append(nearest - flash)
        }
    }
    guard !offsets.isEmpty else {
        fail("no flash had a beep near it: \(flashes.count) flashes, \(onsets.count) onsets")
    }
    let sorted = offsets.sorted()
    let median = sorted[sorted.count / 2]
    let worst = sorted.map { abs($0) }.max()!
    for (index, value) in offsets.enumerated() {
        print(String(format: "  blip %2d: sound %+.1f ms against its flash", index + 1, value * 1000))
    }
    print(String(format: "sync: %d flashes, %d onsets, %d paired; median %+.1f ms, worst %.1f ms",
                 flashes.count, onsets.count, offsets.count, median * 1000, worst * 1000))
    print("{\"mode\":\"sync\",\"paired\":\(offsets.count),\"median_ms\":\(String(format: "%.2f", median * 1000)),\"worst_ms\":\(String(format: "%.2f", worst * 1000))}")
}

if mode == "tone" { analyzeTone() } else { analyzeSync() }
