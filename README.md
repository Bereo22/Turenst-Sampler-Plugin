# Turenst Sampler — Turkish Instruments VST3 Plugin

A VST3 sampler plugin for traditional Turkish instruments, built with JUCE and CMake.

---

## Instruments

| Pack | Types |
|------|-------|
| Kanun | 1 type |
| Percussion | Darbuka, Bendir, Tef and more |
| Baglama | Bozlak, Klasik |
| Oud | Clean, Traditional, Hard, Soft, Trimolo, Turk |

---

## Project Structure

```
JuceSamplerAudioPlugin/
├── sources/              # C++ source files
│   ├── PluginProcessor.cpp/h     # Audio engine, sound loading, DSP
│   ├── PluginEditor.cpp/h        # UI, layout, controls
│   └── InstrumentImageLoader.cpp/h
├── sounds/               # WAV samples (embedded as binary data)
│   ├── kanun_sounds/
│   ├── ud_sounds/
│   ├── percussion_sounds/
│   └── baglama_sounds/
├── resources/            # Instrument images (PNG, embedded as binary data)
└── CMakeLists.txt
```

---

## Building

**Windows (Visual Studio 2022):**
```
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

**macOS (Xcode):**
```
cmake -B build -G Xcode -D"CMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build --config Release
```

The built VST3 will be in `build/Sampler_artefacts/Release/VST3/`.

> After running `cmake -B build` for the first time, generated files like `JuceHeader.h` and `BinaryData*.cpp` may appear red in the IDE. They are created during the first build and will resolve automatically.

---

## Features

- **ADSR envelope** (Attack, Decay, Sustain, Release)
- **State-variable filter** with Cutoff and Resonance
- **Reverb and Delay** effects
- **Waveform visualizer** — triggered on note press, decays to silence
- **Sound pack navigation** with `<` / `>` buttons
- **Virtual MIDI keyboard** with playable note highlighting

---

## Notes on Samples

- All WAV samples are embedded directly into the plugin binary via `juce_add_binary_data`.
- One velocity layer per note.
- Filenames use `sharp` instead of `#` (e.g. `a3sharp.wav`) for CMake/JUCE compatibility.
- Adding new samples requires re-running CMake to regenerate binary data targets.
- God it was really hard to make i hate c++.
- At the beginning of the project, only God and I knew how the code worked. Now only God knows se ya.
