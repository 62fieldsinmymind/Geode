# Geode: Harmonic Resonator

![Geode UI](docs/screenshot.png)

![Spectrum and prism visualizers](docs/visualizer.gif)

Geode is a VST3 (and AU on macOS) audio effect that turns any sound into tuned, melodic texture.
It feeds your audio through up to 24 resonators tuned to a chord or scale. Drums, noise,
vocals or pads come out ringing in key.

It was inspired by chord-tuned resonator effects such as Lunacy's Bismuth. All of the code and design here are original.

## Controls

| Section | Control | What it does |
|---|---|---|
| **Chord** | Root / Chord | Root note plus one of 21 chords and scales (major, minor, 7ths, 9ths, 11ths, sus, power, pentatonics, modes, whole tone) |
| | Octave | Register of the lowest layer (3 = around C3) |
| | Layers | Stacks the chord in 1–3 octaves. Upper layers sit slightly quieter |
| | MIDI Follow | Tunes the resonators to the MIDI notes you play. The last chord stays latched until you play a new one |
| **Resonance** | Decay | How long each resonator rings (0.1–10 s, constant across pitches) |
| | Brightness | Dark and woody (low) through to glassy and metallic (high) |
| | Width | Detunes left/right slightly and spreads the voices across the stereo field |
| **Motion** | Rate / Sync / Division | Speed of the amplitude modulation, in Hz or synced to host tempo (1/16 up to 4 bars, including triplets) |
| | Strength | How deep the modulation goes |
| | Shape | Sine, Triangle, Square or Random (smoothed sample-and-hold) |
| | Shimmer | Offsets each voice's modulation phase so the chord tones pulse independently |
| **Filter** | Low Cut / High Cut | Limits the band of the input that excites the resonators |
| **Formant** | Shift | Slides the vowel shape up or down ±12 semitones without changing the chord's pitch. Down sounds bigger and darker, up sounds smaller and brighter. Double-click to reset |
| | Vowel | Morphs smoothly through A, E, I, O and U |
| | Mix | How much of the vowel shape is applied (0% = off). Output level is matched automatically, so sweeping it doesn't cause volume jumps |
| **Output** | Depth | Equal-power dry/wet mix |
| | Output | Output gain, −24 to +12 dB |

### Spectrum visualizer
The wide display across the top shows what Geode does to your sound as it plays:
- **IN (grey):** the spectrum of the incoming audio.
- **OUT (iridescent):** the spectrum after the resonators. Look for peaks rising at the chord tones.
- **Crystals:** each resonator gets a glowing column at its frequency, coloured by pitch class and labelled with its note. The column grows as that resonator rings and pulses with Motion. Sparks drift up from the loudest notes.

### Prism view
The glass prism beside the spectrum has one node per chord note (n = notes in the chord, shown top-right). It rotates slowly and turns faster as the chord rings louder.
- Each node's distance from the core and its height follow how loud that note is resonating, with all octave layers combined.
- As a result, every edge (top ring, bottom ring and the vertical edges) stretches and shrinks with the audio. The light rays from the glowing core to each node do the same.
- When you change chords, nodes glide to their new positions, appearing or fading out as n changes.
- Details: glossy faces with a moving highlight, polished edges, shiny node beads, and a reflection on a glossy floor.

The audio thread passes samples to the display through a lock-free buffer, so the visualizer never blocks audio.

A built-in peak limiter on the wet signal keeps output below 0 dBFS, even with a full-scale sine sitting exactly on a resonance.

## Getting the plugin

### Option A: let GitHub build it (no tools needed)
1. Push this folder to a GitHub repository.
2. The workflow in `.github/workflows/build.yml` builds macOS (universal VST3 + AU), Windows (VST3) and Linux (VST3).
3. Download the files from the run's **Artifacts** section.

### Option B: build locally
Requirements: CMake 3.22+, Git, and a C++17 compiler (Xcode on macOS, Visual Studio 2022 on Windows).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Geode_All
```
JUCE 8.0.4 is downloaded automatically. To use your own copy, pass `-DJUCE_DIR=/path/to/JUCE`.
The plugin ends up in `build/Geode_artefacts/Release/VST3/Geode.vst3`.
To have the build copy it into your system plugin folder, add `-DGEODE_COPY_AFTER_BUILD=ON` to the first command.

Run the DSP tests with:
```bash
cmake --build build --config Release --target geode_dsp_test && ctest --test-dir build -C Release
```

## Installing in Ableton Live

1. Copy `Geode.vst3` into the VST3 folder:
   - **macOS:** `~/Library/Audio/Plug-Ins/VST3/` (put `Geode.component` in `~/Library/Audio/Plug-Ins/Components/` if you want the AU)
   - **Windows:** `C:\Program Files\Common Files\VST3\`
2. **macOS only:** CI builds are unsigned, so clear the download quarantine flag:
   `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Geode.vst3`
3. In Live, go to **Settings → Plug-Ins**, turn on **Use VST3 Plug-In System Folders**, then click **Rescan**.
4. Geode appears under **Plug-Ins → Geode Audio**. Drop it on any audio track, return or group.

### Playing chords into Geode (MIDI Follow)
1. Turn on **MIDI Follow** in Geode.
2. Create a MIDI track. Set its **MIDI To** to the track that holds Geode, then pick **Geode** in the second dropdown.
3. Arm the MIDI track, or play a clip on it. Geode retunes to whatever chord you play.

## Sound ideas
- **Drum shimmer:** put it on a drum bus with Minor 9, Decay 1.5 s, Depth 40% and a low cut of around 300 Hz.
- **Noise to pad:** feed it white noise or vinyl crackle with Major 7, 3 layers, Decay 8 s and slow random motion.
- **Rhythmic chords:** set Motion to Square and Sync 1/8, with Strength at 100% and Shimmer at 0%.
- **Talking chords:** set Formant Mix to 80% and automate Vowel (A → O → I) in time with the track. For a pitched-up vocal-chop feel, push Shift to +7.
- **Plucked metal:** short percussive input, Brightness 100%, Decay 0.4 s.

## Project layout
```
Source/GeodeEngine.h      DSP: damped comb resonator bank, motion, formant shifter, filters, limiter (no JUCE dependency)
Source/Chords.h           Chord and scale tables
Source/PluginProcessor.*  Parameters, MIDI latch, tempo sync, state save/restore
Source/PluginEditor.*     Custom UI
Source/Visualizer.*       Spectrum visualizer (FFT in/out, resonance crystals, sparks)
Source/PrismView.*        3D glass prism: one node per chord note, edges driven by resonance loudness
tests/dsp_test.cpp        Offline tests: tuning, level safety, stress, bypass, mono, formant shift
```

## License note
Geode uses JUCE. JUCE 8 is dual-licensed: you can use it under AGPLv3 or buy a commercial JUCE licence. Before you sell or distribute closed-source builds, check https://juce.com/get-juce/.
