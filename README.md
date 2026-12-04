# Lyrical

An eight-voice touch drone synthesizer modelled on the published architecture of the
Soma Lyra-8. It runs as a VST3, AU (macOS) or standalone app, and is built with JUCE.

Lyrical is an independent model built from the Lyra-8 user manual. It is not
affiliated with or endorsed by Soma Laboratory, and it does not use their panel
design, artwork or name.

## What is modelled

| Section | Behaviour |
|---|---|
| **Voices** | 8 triangle-core oscillators shaped toward square by SHARP. Each voice's envelope is part of the voice: it lifts pitch slightly and rounds the waveform as the voice gets quieter. Bass range on 1–2, mid range on 3–6, an octave higher on 7–8. |
| **Sensors** | Pressure sets the envelope level and attack: a light touch gives a slow, partial attack, a firm touch a fast, full one. FAST gives a short release and makes the sensors less sensitive. |
| **HOLD / PITCH** | HOLD sets a minimum level for each group of four voices; the envelope can only push above it. FAST pairs need more HOLD before they sound. PITCH transposes a group; its normal position is close to maximum. |
| **FM matrix** | Linear FM, so lower voices react more strongly. Each pair's source can be off, the neighbouring pair, or the LFO. FM STRUCTURE switches between two locked loops (12↔34, 56↔78) and one ring (34→56, 78→12). TOTAL FB feeds the distortion output back as the LFO source. |
| **Hyper LFO** | Two square LFOs, either summed (OR) or multiplied (AND), with a smoothed gradient. LINK lets A softly frequency-modulate B. The delay gets its own triangle (A + B summed) or square (the AND formula). |
| **Mod delay** | Two lo-fi delay lines with cross-feedback. They get darker and noisier as the time grows, glide when TIME moves, self-oscillate just past the middle of FB, and can modulate their own time (SELF). |
| **Distortion** | Asymmetric drive placed after the delay, with dry/wet MIX and VOLUME. |
| **Stereo and outputs** | *Added in Lyrical; the hardware is mono.* Each voice pair has a PAN knob. With every pan centred, both sides are identical to the mono instrument. Delay line 1 returns on the left and line 2 on the right, so the delay adds width. TOTAL FB still hears the mono sum. |
| **Organism** | Slow pitch drift, eight independently detuned vibratos, a little crosstalk between voices, loudness pulling pitch down slightly, leakage from closed voices, and a noise floor. There is no final VCA, so the output is never fully silent. |

The engine runs at about 192 kHz internally (4× oversampling at 44.1 or 48 kHz) and uses
about 6% of one CPU core.

### Known gaps

- **No CV inputs.** CV VOICES, CV DELAY and HOLD GATE are not implemented. EXT IN is available
  as the plugin's optional audio input (sidechain).
- **Not calibrated.** Knob curves, envelope times and FM depth come from the manual's
  descriptions, not from measurements of a real unit. Recordings of a real Lyra-8 would
  allow calibrating them.
- **Touch.** Real skin-conductance sensing can't be reproduced. MPE pressure, poly aftertouch,
  velocity and touchscreen or pen pressure stand in for it. MPE pitch bend and slide (CC74) are
  ignored, because the instrument has no equivalent.

## Outputs

| Bus | Channels | Contents |
|---|---|---|
| Main | stereo | The full instrument: panned pairs → stereo delay → distortion → VOLUME |
| Voices 1+2, 3+4, 5+6, 7+8 | mono each | Direct outs: that pair's two voices, dry. These are taken before the delay and distortion, at a fixed level that VOLUME doesn't affect. |

The direct outs are extra copies. They are also still in the main mix, because the delay, the
distortion and TOTAL FB are shared by the whole instrument. To process pairs separately in your DAW,
turn the main output down or mute it, or turn delay MIX and distortion MIX to zero. In Logic, choose the
*Multi-Output* version of the instrument and add the aux channels with the + button on the instrument
channel strip. In Ableton, Bitwig and Reaper, route new tracks from the plugin's extra outputs.
Hosts that only use the main bus are unaffected.

## Playing

- **MIDI and MPE:** each note is a finger on a sensor. Lyrical declares MPE support, and each note's
  continuous pressure drives only its own voice's envelope, as the real sensors do. Settings in the header:
  - **Keys:** eight *white keys* from the chosen note (default C3–C4), or eight *chromatic* notes
    (good for MPE grids such as LinnStrument).
  - **Sensor 1:** the note that plays sensor 1 (C1–C4).
  - **Pressure source:**
    - *MPE pressure* (default): uses velocity only until the note's first pressure message, then
      follows pressure alone, so lightening your touch lets the voice decay.
    - *Velocity + aftertouch:* for ordinary keyboards. The note holds its velocity level and
      aftertouch pushes it higher.
    - *Velocity only:* ignores pressure.
  - **Sensitivity:** the pressure curve. Left needs a firm touch, the middle is linear, and right
    responds to the lightest touch.

  Channel pressure (MPE) and polyphonic aftertouch are both per note. If two notes land on the
  same sensor, it follows the firmer one. As on the hardware, a voice rises at a speed set by how
  firmly you press, and falls at its release rate (short with FAST). Pads show incoming pressure
  as a meter on their right edge.
- **Mouse / touch:** press a sensor pad. Lower on the pad gives more pressure. Pens and
  touchscreens that report pressure use it directly.
- **Computer keyboard:** `A S D F J K L ;` play sensors 1–8.
- **TUNE** has a long throw for fine intonation, and the readout shows Hz and the nearest note
  with cents. Double-click any knob to reset it.
- **Programs** follow the manual's learning steps: Organ, FM Loops, FM Ring Drone, LFO Pulse,
  Reverb Space, Singing Delay, Organism. Switching programs keeps your tuning.

## Building

Requires CMake 3.22+ and a C++17 compiler. JUCE 8.0.9 is fetched automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --parallel
```

Plugins end up in `build/plugin/LyricalPlugin_artefacts/Release/` (`VST3/`, `AU/`, `Standalone/`).
On Linux, first install `libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev
libxcomposite-dev libxext-dev libfontconfig1-dev libfreetype-dev libgl1-mesa-dev`.
To use an existing JUCE checkout, add `-DLYRICAL_JUCE_PATH=/path/to/JUCE` when configuring.

GitHub Actions builds macOS (Apple Silicon), Windows and Linux binaries on every push. Download
them from the run's artifacts. The macOS builds are unsigned, so after copying the plugin into
`~/Library/Audio/Plug-Ins/`, clear the quarantine flag:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Lyrical.vst3
```

### Engine only (no JUCE)

The DSP in `dsp/` has no dependencies. Tests and an offline renderer build without the plugin:

```bash
cmake -S . -B build-dsp -DLYRICAL_BUILD_PLUGIN=OFF && cmake --build build-dsp
```

```bash
./build-dsp/lyrical_tests
```

```bash
./build-dsp/lyrical_touch_tests
```

```bash
./build-dsp/lyrical_render demo.wav demo
```

The renderer plays scripted performances (`organ`, `fm`, `lfo`, `delay`, `chaos`, or `demo` for all of them in a row)
and writes a WAV file.

## Layout

```
dsp/      framework-free engine (Params.h, Engine.h/.cpp, TouchRouter.h/.cpp, DspUtil.h)
plugin/   JUCE processor, parameters, editor and widgets
tools/    offline WAV renderer
tests/    behavioural tests for the engine
```

## Licence note

JUCE 8 is dual-licensed: AGPLv3, or a commercial JUCE licence. Distributing plugin binaries
requires one of the two. The `dsp/` engine does not depend on JUCE.
