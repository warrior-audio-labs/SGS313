# SGS 313

About SGS [Special Synthesis Group]

This is something very special for VCV rack. SGS, [special synthesis group] SGS is a collection of modules inspired by the Buchla synthesis paradigm. These modules cover synthesis itself, effects, and sequencing. They are completely 100% compatible with rack access and they should be 100% usable by those blind users with screen readers. These plugins are vibe-coded with AI, specifically open code. I am not a software developer and I do not claim to be. For a list of the plugins and what they do, please see that in the section below this one. If you are a user, feel free to enjoy these plugins and if you are a developer and feel that you can make a meaningful contribution to these plugins, then please feel free to submit that contribution for review.

Plug-in list with Descriptions.

- **SGS 300**Channel … — Wavetable complex oscillator.
- **SGS 301**Channel … — Analog complex oscillator.
- **SGS 302**Channel … — Quad function generator.
- **SGS 303**Channel … — Dual arbitrary function generator and sequencer.
- **SGS 304**Channel … — Quad sequential voltage source.
- **SGS 305**Channel … — Source of uncertainty.
- **SGS 306**Channel … — Uncertainty source and dual filter.
- **SGS 307**Channel … — Quad control voltage processor.
- **SGS 308**Channel … — Triple envelope tracker and preamplifier.
- **SGS 309**Channel … — Frequency shifter and balanced modulator.
- **SGS 310**Channel … — Quad dynamics manager (lowpass gates).
- **SGS 311**Channel … — Triple morphing filter.
- **SGS 312**Channel … — Spectral processor.
- **SGS 313**Channel … — Combined Music Easel voice.
- **SGS 314**Channel … — Standalone spring reverb.

## About this module

Combined Voice — complete Music Easel sound source with oscillators, pulser, envelope, sequencer, random, gates and spring reverb, in the Buchla 208c manner, accessible for RackAccess.

## Controls

| Control | Range | Default |
|---|---|---|
| Complex frequency | 0. to 1. | 0.2523 |
| Complex fine tune | -100. to 100. | 0. |
| Complex audio FM amount | -1. to 1. | 0. |
| Complex pitch CV attenuverter | -1. to 1. | 1. |
| Complex waveshape | 0. to 3. | 0. |
| Timbre amount | 0. to 1. | 0. |
| Timbre CV attenuverter | -1. to 1. | 1. |
| Modulation frequency | 0. to 1. | 0.5 |
| Modulation fine tune | -100. to 100. | 0. |
| Modulation range | 0. to 1. | 0. |
| Modulation waveshape | 0. to 3. | 0. |
| Modulation audio FM amount | -1. to 1. | 0. |
| Modulation pitch CV attenuverter | -1. to 1. | 1. |
| Mod pitch | 0. to 1. | 0. |
| Mod amplitude | 0. to 1. | 0. |
| Mod index amount | 0. to 1. | 0. |
| Mod index CV attenuverter | -1. to 1. | 1. |
| Sync mode | 0. to 2. | 0. |
| Pulser duration | 0. to 1. | 0.5663 |
| Pulser duration CV attenuverter | -1. to 1. | 1. |
| Pulser trigger source | 0. to 1. | 0. |
| Envelope attack time | 0. to 1. | 0.1747 |
| Envelope attack CV attenuverter | -1. to 1. | 1. |
| Envelope duration time | 0. to 1. | 0.5995 |
| Envelope duration CV attenuverter | -1. to 1. | 1. |
| Envelope decay time | 0. to 1. | 0.6747 |
| Envelope decay CV attenuverter | -1. to 1. | 1. |
| Envelope mode | 0. to 2. | 0. |
| Envelope trigger source | 0. to 2. | 0. |
| Sequencer stage selector | 0. to 4. | 0. |
| Stage CV | 0. to 1. | 0. |
| Stage pulse | 0. to 1. | 0. |
| Sequencer clock source | 0. to 2. | 0. |
| Random clock source | 0. to 2. | 0. |
| Gate 1 CV source | 0. to 2. | 0. |
| Gate 1 mode | 0. to 2. | 2. |
| Gate 1 offset | -120. to 3. | -120. |
| Gate 2 CV source | 0. to 2. | 1. |
| Gate 2 audio source | 0. to 1. | 0. |
| Gate 2 mode | 0. to 2. | 2. |
| Gate 2 offset | -120. to 3. | -120. |
| Balanced modulator amount | 0. to 1. | 0. |
| Follower gain | -20. to 60. | 0. |
| Follower release | 0. to 1. | 0.729 |
| Spring mix | 0. to 1. | 0.25 |
| Spring dwell | 0. to 1. | 0.5 |
| Spring tone | 0. to 1. | 0.5 | Channel … ## Ports

Inputs: **Complex pitch CV input, 1 volt per octave**, **Complex audio FM input**, **Timbre CV input**, **Modulation pitch CV input, 1 volt per octave**, **Modulation audio FM input**, **Mod index CV input**, **Pulser duration CV input**, **Envelope attack CV input**, **Envelope duration CV input**, **Envelope decay CV input**, **Gate 1 audio input**, **Gate 1 CV input**, **Gate 2 audio input**, **Gate 2 CV input**, **Balanced modulator signal input**, **Balanced modulator modulator input**, **External audio input**, **Sync trigger input**, **Shared trigger/gate input**.

Outputs: **Complex oscillator output**, **Modulation oscillator output**, **Pulser pulse output**, **Pulser inverted pulse output**, **Envelope CV output**, **Sequencer CV output**, **Sequencer pulse output**, **Stage advance pulse output**, **Random CV output 1**, **Random CV output 2**, **Random CV output 3**, **Random CV output 4**, **Gate 1 output**, **Gate 2 output**, **Balanced modulator output**, **Follower envelope CV output**, **Spring wet output**, **Main output**.

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/SGS313-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `vv2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json`).

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence and origins

SGS313 is free software under the **GNU General Public License v3.0 or later**Channel … (see the `LICENSE` file). It is an accessible, RackAccess-first module in the
Buchla manner, designed for keyboard and VoiceOver operation with standard
Rack widgets only. Voltage standards align completely with VCV Rack
(1 volt per octave pitch throughout). Design documentation: `docs/` in this
repository.
