# SGS 313 Design — Combined Voice (Music Easel Sound Source)

Build-ready design based on the Model 208c specification in the workspace guidelines (`Buchla Voices Design Spec.md`, Model 208c section) plus owner decisions locked during co-design on 2026-12-11. This is the one combined module in the set: a complete self-contained voice composed from the proven SGS 301/302/305/306/308/309/310 engines, not written from scratch. Items labelled **clone decision** are deliberate choices where sources are silent; implement as written.

## 1. Identity and packaging

- Module spoken name: **SGS 313**. Description field subtitle: "Combined Voice — complete Music Easel sound source with oscillators, pulser, envelope, sequencer, random, gates and spring reverb, in the Buchla 208c manner."
- Plugin slug: `SGS313`. Brand: Warrior Audio Labs. Test build file: `SGS313-mac-arm64.vcvplugin`.
- Package lives in `SGS Buchla-style Modules/SGS313/`. The spring engine is a frozen copy of the SGS 314 header (§12); the module needs no other SGS package at runtime.

## 2. Panel

- Size: **36HP wide (540 px) × standard Rack height (380 px)**.
- Three column zones plus a bottom strip:
  - Left zone x 0–180: Complex Oscillator, then Modulation Oscillator.
  - Centre zone x 180–360: Pulser, Envelope, Sequencer, Random, Spring Reverb.
  - Right zone x 360–540: Gate 1, Gate 2, Balanced Modulator, Envelope Follower.
  - Bottom strip: Shared Trigger/Gate Input and Main Output (tab order last, §4).
- Grid: left/right zones use two sub-columns; centre zone uses three. Row pitch 27 px starting y=40 (12 rows to y=337) is the planning grid; the implementer assigns widgets row-major within their zone in tab order and verifies with the static bounds/overlap check that every widget lies inside 540×380. Zone widget counts: Left 25 (Complex 11 + Modulation 14 in tab order), Centre 34 (Pulser 6 + Envelope 12 + Sequencer 7 + Random 5 + Spring 4), Right 21 (Gate 1: 6, Gate 2: 7, Balanced: 4, Follower: 4), plus Shared Trigger and Main in the bottom strip slots.
- Screws: standard four corners. SVG (`res/SGS313.svg`, 540×380): title "SGS 313", subtitle "Combined Voice", zone labels (Complex Oscillator, Modulation Oscillator, Pulser, Envelope, Sequencer, Random, Gate 1, Gate 2, Balanced Modulator, Envelope Follower, Spring Reverb, Main) and small control labels. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Complex oscillator (discrete core waveshape + Timbre folder, simplified SGS 301 sibling) internally modulated by the modulation oscillator (pitch/amplitude). Pulser clocks envelope/sequencer/random per source switches. Envelope is a three-segment generator reusing the SGS 302 engine. Five-stage focused sequencer and four-output sampled random section form the control section. Two SGS 310 lowpass gates (static Classic response, no menu on this module) take Envelope/Pulser/External CV sources; Gate 2 audio can switch to internal white noise. Balanced modulator and envelope follower/preamp are the SGS 309/SGS 308 engines simplified to their documented control sets. Spring reverb (SGS 314 engine) takes the dry gate sum; Main Output sums dry gates plus wet at the Mix setting.

## 4. Tab order (creation order, exact)

Complex Oscillator: Frequency, Fine Tune, Pitch CV Input, Audio FM Input, Audio FM Amount, Pitch CV Attenuverter, Waveshape switch, Timbre Amount, Timbre CV Input, Timbre CV Attenuverter, Complex Oscillator Output.
Modulation Oscillator: Frequency, Fine Tune, Range switch, Waveshape switch, Pitch CV Input, Audio FM Input, Audio FM Amount, Pitch CV Attenuverter, Mod Pitch switch, Mod Amplitude switch, Mod Index Amount, Mod Index CV Input, Mod Index CV Attenuverter, Modulation Oscillator Output.
Pulser: Duration, Duration CV Input, Duration CV Attenuverter, Trigger Source switch, Pulse Output, Inverted Pulse Output.
Envelope: Attack Time, Attack CV Input, Attack CV Attenuverter, Duration Time, Duration CV Input, Duration CV Attenuverter, Decay Time, Decay CV Input, Decay CV Attenuverter, Mode switch, Trigger Source switch, Envelope CV Output.
Sequencer: Stage selector, Stage CV knob, Stage Pulse switch, Clock Source switch, Sequencer CV Output, Sequencer Pulse Output, Stage Advance Pulse Output.
Random: Clock Source switch, Random CV Output 1, 2, 3, 4.
Gate 1: Audio Input, Gate CV Input, CV Source switch, Mode switch, Offset knob, Audio Output.
Gate 2: Audio Input, Gate CV Input, CV Source switch, Audio Source switch, Mode switch, Offset knob, Audio Output.
Balanced Modulator: Signal Input, Modulator Input, Modulation Amount, Balanced Modulator Output.
Envelope Follower: External Audio Input, Gain knob, Release knob, Envelope CV Output.
Spring Reverb: Mix knob, Dwell knob, Tone knob, Wet Output.
Shared/Mixer last: Shared Trigger/Gate Input, Main Output.

Totals: **47 parameters, 19 inputs, 18 outputs** (84 tab stops).

## 5. Parameters (IDs are build contract)

Tab-order parameter IDs by group:
Complex: Frequency 0, Fine Tune 1, Audio FM Amount 2, Pitch CV Attenuverter 3, Waveshape 4, Timbre Amount 5, Timbre CV Attenuverter 6.
Modulation: Frequency 7, Fine Tune 8, Range 9, Waveshape 10, Audio FM Amount 11, Pitch CV Attenuverter 12, Mod Pitch 13, Mod Amplitude 14, Mod Index Amount 15, Mod Index CV Attenuverter 16, Sync Mode 17.
Pulser: Duration 18, Duration CV Attenuverter 19, Trigger Source 20.
Envelope: Attack 21, Attack Attenuverter 22, Duration 23, Duration Attenuverter 24, Decay 25, Decay Attenuverter 26, Mode 27, Trigger Source 28.
Sequencer: Stage Selector 29, Stage CV 30, Stage Pulse 31, Clock Source 32.
Random: Clock Source 33.
Gate 1: CV Source 34, Mode 35, Offset 36.
Gate 2: CV Source 37, Audio Source 38, Mode 39, Offset 40.
Balanced: Amount 41.
Follower: Gain 42, Release 43.
Spring: Mix 44, Dwell 45, Tone 46.
`PARAMS_LEN = 47`.

| Parameter | Widget / range | Default | Randomize |
|---|---|---|---|
| Complex frequency | Log normalised→27–7040 Hz, SGS 301 quantity/display | A2 110 Hz | On |
| Fine tunes (×2) | −100…+100 cents | 0 | On |
| Audio FM amounts (×2) | −1…+1 bipolar | 0 | On |
| Pitch CV attenuators (×2) | −1…+1 | +1 | On |
| Complex waveshape | Switch: Sine, Triangle, Sawtooth, Square | Sine | **Off** |
| Timbre amount / attenuator | 0…1 / −1…+1 | 0 / +1 | On |
| Modulation frequency | Log normalised, Low 0.25–64 Hz / High 27–7040 Hz by Range | Centre (Low ≈4 Hz) | On |
| Modulation range | Switch Low/High (no Track) | Low | **Off** |
| Modulation waveshape | Switch Sine/Triangle/Sawtooth/Square | Sine | **Off** |
| Mod pitch / amplitude switches | Off/On | Off | **Off** |
| Mod index amount / attenuator | 0…1 / −1…+1 | 0 / +1 | On |
| Pulser duration / attenuator | Log 0.01–10 s normalised / −1…+1, effective display | 0.5 s / +1 | On |
| Pulser trigger source | Switch Internal Pulser / External Trigger | Internal | **Off** |
| Envelope A/Dur/Dec times (×3) | Log normalised→1 ms–10 s each, effective displays | 5 ms / 250 ms / 500 ms | On |
| Envelope CV attenuators (×3) | −1…+1 | +1 | On |
| Envelope mode | Switch Timed ASD / Sustained / Cyclic | Timed ASD | **Off** |
| Envelope trigger source | Switch External / Pulser / Off | External | **Off** |
| Stage selector | Snap 1–5 | 1 | **Off** (editor) |
| Stage CV (selected stage) | Normalised 0–1 → 0–10 V | 0 V | **Off** (stored; §11) |
| Stage pulse (selected stage) | Switch Off/On | Off | **Off** |
| Sequencer clock source | Switch Pulser/External/Off | Pulser | **Off** |
| Random clock source | Switch Pulser/External/Off | Pulser | **Off** |
| Gate modes (×2) | Switch Amplitude/Frequency/Combined | Combined | **Off** |
| Gate CV sources | G1: Envelope default; G2: Pulser default (options Envelope/Pulser/External) | as stated | **Off** |
| Gate 2 audio source | Switch Audio Input/White Noise | Audio Input | **Off** |
| Gate offsets (×2) | −120…+3 dB linear | −120 dB | On |
| Balanced amount | 0…1 | 0 | On |
| Follower gain / release | −20…+60 dB / log 1 ms–5 s | 0 dB / 0.5 s | On |
| Spring mix/dwell/tone | 0…1 each | 0.25 / 0.5 / 0.5 | On |

Names follow the exact patterns of the source modules ("Complex frequency", "Modulation waveshape", "Pulser duration", "Envelope attack time", "Sequencer stage selector", "Stage CV", "Stage pulse", "Sequencer clock source", "Random clock source", "Gate 1 CV source", "Gate 2 audio source", "Balanced modulator amount", "Follower gain", "Follower release", "Spring mix", "Spring dwell", "Spring tone"), prefixed per subsystem where a name would otherwise be ambiguous.

## 6. Ports (IDs are build contract)

Inputs in tab order: Complex Pitch CV 0, Complex Audio FM 1, Timbre CV 2, Modulation Pitch CV 3, Modulation Audio FM 4, Mod Index CV 5, Pulser Duration CV 6, Envelope Attack CV 7, Envelope Duration CV 8, Envelope Decay CV 9, Gate 1 Audio 10, Gate 1 CV 11, Gate 2 Audio 12, Gate 2 CV 13, Balanced Signal 14, Balanced Modulator 15, Follower Audio 16, Sync Trigger 17, Shared Trigger/Gate 18. `INPUTS_LEN = 19`.
Outputs in tab order: Complex 0, Modulation Oscillator 1, Pulser Pulse 2, Pulser Inverted Pulse 3, Envelope CV 4, Sequencer CV 5, Sequencer Pulse 6, Sequencer Advance Pulse 7, Random 1–4 = 8–11, Gate 1 Output 12, Gate 2 Output 13, Balanced Modulator Output 14, Follower Envelope CV 15, Spring Wet 16, Main 17. `OUTPUTS_LEN = 18`.

Names (exact patterns): "Complex pitch CV input, 1 volt per octave", "Complex audio FM input", "Timbre CV input", "Modulation pitch CV input, 1 volt per octave", "Modulation audio FM input", "Mod index CV input", "Pulser duration CV input", "Envelope attack CV input", "Envelope duration CV input", "Envelope decay CV input", "Gate 1 audio input", "Gate 1 CV input", "Gate 2 audio input", "Gate 2 CV input", "Balanced modulator signal input", "Balanced modulator modulator input", "External audio input", "Shared trigger/gate input", "Complex oscillator output", "Modulation oscillator output", "Pulser pulse output", "Pulser inverted pulse output", "Envelope CV output", "Sequencer CV output", "Sequencer pulse output", "Stage advance pulse output", "Random CV output 1"–"4", "Gate 1 output", "Gate 2 output", "Balanced modulator output", "Follower envelope CV output", "Spring wet output", "Main output".

## 7. Oscillators (locked)

Pitch/FM/display architecture is SGS 301's (§7 there) for both oscillators, with these SGS 313 specifics (all inputs/params sanitised; semitone space):

- **Complex core waveform** by Waveshape switch, phase-oscillator shapes: Sine `sin(2πp)`; Triangle `p<0.5 ? 4p−1 : 3−4p`; Sawtooth/Square via PolyBLEP correction (CC 2018 algorithm in code) to avoid discontinuity aliasing clicks.
- **Timbre:** single folder amount (no Symmetry/High Order controls, locked). Effective drive `clamp(timbreAmount + timbreAtten×clamp(timbreCv/10,−1,1), 0, 1)`; the SGS 301 five-stage parallel folder function (same thresholds/gains) applied to the core sample; drive 0 = bypass (core unchanged). Output scaled ×5 V, clamped ±10 V.
- **Modulation oscillator:** same discrete shapes (no folder), Range Low (0.25–64 Hz log) / High (27–7040 Hz log), **no Track range** (locked). Output ±5 V, normalised `modNorm` = sample/5.
- **Internal routing:** `index = clamp(indexAmount + indexAtten×clamp(indexCv/10,−1,1), 0, 1)`. Mod Pitch adds `index×modNorm×12` semitones to complex pitch; Mod Amplitude multiplies complex (post-folder) output by `(1−index) + index×modNorm` when its switch is on (balanced formula as SGS 301). No Mod Timbre destination on this module. Process order: modulation phase/waveform first, then complex phase with internal pitch applied.

## 8. Pulser, Envelope, Sequencer, Random (locked)

All segment/time knobs are logarithmic with effective-second displays (custom quantities with per-sample snapshots, suite pattern): effective normalised position = `clamp(knob + atten×clamp(cv/10,−1,1), 0, 1)` over each knob's log range.

- **Pulser:** Trigger Source Internal (default) self-cycles: timer runs continuously and emits a 1 ms pulse (Pulse Output, inverted on Inverted output for the same 1 ms window) when the timer crosses the effective duration. External: a Shared Trigger rising edge starts one timer run; the pulse emits at its end, then waits for the next edge. Duration log 0.01–10 s, default 0.5 s.
- **Envelope:** SGS 302 segment engine extended with a timed Duration phase at peak. Effective times per segment from their knobs/CVs. Trigger source (External shared gate level/edge, Pulser pulse events, Off) per §5. Modes: **Timed ASD** (default): trigger starts Attack → Duration hold at 10 V → Decay to 0; retrigger restarts Attack from current voltage. **Sustained:** Attack to peak, hold while source active (external level ≥1 V, or pulser pulse active), Decay on release; Duration knob ignored. **Cyclic:** Timed ASD repeats while the source is active (external level high or after a pulser trigger until the source next pulses… operationally: cycles repeat automatically after the first trigger while source is Pulser; with External they repeat while the level is high and finish the current cycle after it drops). Envelope CV output 0–10 V.
- **Sequencer:** five stored stages `{cvPos 0–1, pulse bool}` in JSON (§11). Editor sync/apply pattern for the selected stage. Starts unstarted at stage 1 (CV output stage 1 volts, no pulse yet). On each accepted clock event (Pulser pulse, or Shared Trigger rising edge when source=External): if not started, enter stage 1 and fire its pulse if enabled; else advance cyclically 1→5→1 firing the entered stage's pulse if enabled. Sequencer Pulse Output = assigned pulses only (1 ms); Stage Advance Pulse Output pulses on every accepted clock event. CV output = current stage volts (position×10).
- **Random:** on each accepted clock event (own source switch), each of the four outputs independently samples `u01×10` V and holds. Initial outputs 0 V before the first event. RNG is a dedicated `std::mt19937` seeded per instance at construction (`random::uniform()`); no Generator Sync menu on this module.

## 9. Gates, Balanced Modulator, Follower (locked)

- **Gates:** SGS 310 channel math (§6 there) with **fixed Classic response constants** (attack τ15 ms, release τ250 ms; no menu on SGS 313). Control target = `clamp(offsetNorm + sourceCv/10, 0, 1)` with **no CV attenuators** on this module (panel economy, locked): source is Envelope CV (0–10 V), Pulser pulse level (0/10 V), or the gate's own CV Input (clamped ±10 V) per CV Source switch. Gate 2 audio source: its Audio Input jack, or internal white noise (`u11×5` V per sample from the module RNG) when Audio Source = White Noise.
- **Balanced modulator:** Signal/Modulator inputs sanitised, `modNorm = clamp(modIn/5, −2, 2)`; output = `signal × ((1−a) + a×modNorm)` with `a` = Amount knob 0–1 (no CV, locked), clamped ±10 V. This single output is the variable sweep (clean → ring); there is no separate Ring jack on SGS 313.
- **Follower:** SGS 308 engine single channel: rectify, fixed sensitivity 0 dB, fast attack + exponential decay with Release time (log 1 ms–5 s, default 0.5 s), output clamp 0–10 V. No pulse output.

## 10. Spring Reverb and Mixer (locked)

Spring engine is the SGS 314 `SpringReverb.hpp` algorithm copied frozen into this package (SGS 314 design §8 is the normative DSP description). Spring input = clamped dry sum (Gate 1 + Gate 2 outputs). Wet Output jack = wet signal clamped ±10 V (pre-Mix). **Main Output** = `clamp(drySum + wet×mix, −10, 10)`. Gate Outputs are tapped pre-mix (§6). No Monitor Level control (documented omission). Oscillator outputs are pre-gate taps and are not part of Main.

## 11. Stored data, defaults, reset, randomize (locked)

- JSON: `{ "stages": [{cvPos, pulse} ×5] }` only. Type-checked/clamped on load (cvPos 0–1, pulse boolean). Editor sync/apply for the selected stage each sample.
- Defaults: Complex A2 110 Hz/Sine/Timbre 0; Modulation Low/Sine/centred (4 Hz), routing Off, Index 0; Pulser Internal 0.5 s; Envelope Timed ASD 5 ms/250 ms/500 ms, attenuators +1, source External; Sequencer stages all 0 V/pulse Off, clock Pulser; Random clock Pulser; Gates Combined, offsets −120 dB, G1 source Envelope, G2 source Pulser + Audio Input; Balanced Amount 0; Follower Gain 0 dB/Release 0.5 s; Spring Mix 25%, Dwell 50%, Tone 50%.
- `onReset`: Rack restores parameter defaults; module resets stored stages to defaults, all oscillator/filter/envelope/pulser/sequencer/random/spring states to initial, sequencer unstarted at stage 1, spring buffers cleared.
- Randomize: continuous parameters (frequencies, fine tunes, timbre/index amounts and attenuators, segment times, gate offsets, follower gain/release, spring mix/dwell/tone) randomize via Rack; all switches (waveshapes, ranges, sources, modes, routing, stage pulse editor switch, clocks) have `randomizeEnabled=false`. Stored sequencer stages beyond the selected editor stage are not randomized by Rack Randomize (editor-stage values are, via the editor params).

## 12. Factory presets (five, locked set)

Files in `presets/SGS313/*.vcvpreset` (params + stages data). Common defaults per §11 unless stated.

| Preset | Key settings |
|---|---|
| Initialised | All §11 defaults (blank reference state) |
| Classic Voice | Complex Sawtooth, Timbre 30%; Modulation Low Sine ≈4 Hz, Mod Pitch On Index 20%; Envelope Timed ASD 5 ms/500 ms/800 ms; Gate 1 Envelope, Gate 2 Pulser with complex output cable expected at Gate 1 Audio In; Spring Mix 25% |
| Pulsing Noise Gate | Gate 2 Audio Source = White Noise, Gate 2 CV Source = Pulser, Pulser 0.25 s; Complex Sine Timbre 0% |
| Sequenced Voice | Stages (semitones at 0.1 V each): [0,7,12,7,4] on stages 1–5 with pulses on 1 and 3; Pulser 0.25 s clocking sequencer; Envelope source External (ready for a Sequencer Pulse → Shared Trigger cable); Gate 1 Envelope |
| Ring Modulated | Balanced Amount 70%; Modulation High 440 Hz Square; Complex Sine Timbre 20% |

## 13. Package file structure and verification (build contract)

```
SGS313/
  Makefile
  plugin.json               (slug SGS313, name "SGS 313", brand Warrior Audio Labs, version 2.0.0, GPL-3.0-or-later)
  src/plugin.cpp
  src/SGS313.cpp            (module + widget per §§2–11)
  src/Waveshaper.hpp        (copied SGS 301 folder/shape helpers)
  src/SegmentEngine.hpp     (copied SGS 302 engine + duration phase)
  src/LowpassGate.hpp       (copied SGS 310 channel, Classic constants)
  src/SpringReverb.hpp      (copied SGS 314 engine, frozen)
  res/SGS313.svg            (540×380 panel per §2)
  presets/SGS313/*.vcvpreset (five files per §12)
```

Per `docs/Build-Checklist.md`, plus SGS 313-specific tests (reuse standalone harnesses from the source modules where engines are copied, plus):

1. Oscillators: complex pitch/FM/track-free ranges, discrete shapes (saw/square PolyBLEP continuity at phase wraps), Mod Pitch ±12 semitones at full index, Mod Amplitude ring nulls at index 1.
2. Pulser: Internal mode emits at duration boundaries (0.5 s ±1 sample at default); External mode emits once per trigger at its end.
3. Envelope: Timed ASD segment timing per defaults; Sustained hold/release; Cyclic repeat behaviour per §8.
4. Sequencer/Random: first clock enters stage 1 (pulse if enabled), subsequent clocks advance 1→5→1; Random outputs change only on clock events and are mutually uncorrelated over 1,000 events (pairwise correlation < 0.1).
5. Gates/Balanced/Follower: reuse SGS 310/309/308 harness expectations with SGS 313 source selections (Envelope/Pulser/External/White Noise audio).
6. Spring/Mixer: stability test from SGS 314 §11 against the copied header; Main = dry + wet×mix clamped.
7. Static: 46 params / 18 inputs / 18 outputs once each in §4 order; no duplicates; widgets inside 540×380 with zone-grid overlap check.
8. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end — this module is the integration test for the whole set.

## 14. Clone decisions and deviations summary

- Simplified complex oscillator (discrete shapes + single folder Timbre, no Symmetry/High Order) and discrete-shape modulation oscillator without Track range, per subsystem specifications (§7).
- Fixed Classic gate response with no menu; no gate CV attenuators (§9) — panel-economy clone decisions.
- Balanced modulator has Amount only, no CV, and a single variable output (§9).
- Spring engine copied frozen from SGS 314 (§10); Monitor Level omitted and documented.
- Hardware patchfield connections are replaced by the locked source switches plus explicit external ports (§§7–9); program-card storage remains out of scope (Rack presets replace it).

## 15. Acceptance criteria

Complete when implemented exactly as above, Build Checklist Gates 1–8 pass (including §13 tests), the five presets load, packaging/installation is hash-verified on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.
