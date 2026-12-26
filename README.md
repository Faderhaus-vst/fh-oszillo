# FH Oszillo

A wavetable synth (VST3 instrument, Windows and Linux) by Faderhaus.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

![FH Oszillo](docs/screenshot.png)

Part of [Faderhaus](https://github.com/Faderhaus-vst/faderhaus), the free open-source plugin suite. The easiest way to install it is the Faderhaus app.

## What it does

- **3 wavetable oscillators**, each with 2 warps (sync, bend, PWM, FM, PD, AM, RM, filter, distortion) and up to 16 unison voices, plus sub and noise
- **60 original wavetables** in 5 groups, all computed by the plugin itself
- **2 filters** with 36 types, serial or parallel
- **Modulation**: 4 envelopes, 10 drawable LFOs with chaos modes, 8 macros, matrix with 64 slots. Drag a socket onto any knob to modulate it
- **Effects**: main chain and 2 buses with 8 slots each, 15 effects
- **Playing**: poly, mono, legato, glide, per-voice random and voice sequence, scales
- **Presets**: 21 factory presets, browser with search, tags, ratings and hybrids, undo and redo
- **Your own presets and preset packs**: save sounds with category, tags and description. Drop a `.fhpack` file onto the window and its presets show up right away ([format](docs/preset-packs.md))

English by default, German can be set in the Faderhaus app.

## Coming soon

These controls are already visible, greyed out: sample, multisample, granular and spectral oscillators, wavetable editor, arpeggiator, clip sequencer, MPE, convolution, tuning files and MTS-ESP.

## Build

Requirements: Windows 10/11, Visual Studio 2022 (Desktop development with C++), CMake 3.22 or newer, Git.

```
git clone --recursive https://github.com/Faderhaus-vst/fh-oszillo.git
cd fh-oszillo
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

`PbOszilloShots.exe <folder>` renders every page as PNG, `PbOszilloHostCheck.exe "<path>\FH Oszillo.vst3"` loads the built plugin like a DAW. On Linux, JUCE needs `linux/patches/juce-9.0.5.patch` from Faderhaus-vst/faderhaus.

## License

FH Oszillo is licensed under the [GNU Affero General Public License v3.0](LICENSE).

Third-party code: [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 / commercial dual licence) as a git submodule in `libs/JUCE`; JUCE bundles the Steinberg VST3 SDK (MIT).
Fonts: Barlow Semi Condensed, Share Tech Mono and Source Sans 3 (SIL Open Font License, see `Resources/fonts` and `dsys/fonts`).
