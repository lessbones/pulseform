# Pulseform

Pulseform is an open-source native drum synthesizer and 64-step sequencer. It runs as a standalone desktop application built with C++20 and JUCE. Each instrument has a small set of controls tailored to that sound.

## Play the first pattern

1. Open Pulseform and press **Play** to hear **After Hours**, a four-bar demo. Use **Audio** to select the output device.
2. Select a voice to edit it or use its triangular button to audition it. The scope shows the synthesized waveform for the current patch. Double-click a knob to reset it to the factory value.
3. Click pads to toggle hits. Use the bar buttons to edit steps 1–64. **Follow** keeps the displayed bar in sync with playback. The length menu sets a 16-, 32-, 48- or 64-step loop. Shortening the loop keeps the hidden steps and their locks.
4. Choose a parameter in **Automation** and draw values into the lane. Shift-click a pad to select a step without toggling its hit. Right-click a lane cell or use **Clear step** to remove its override.
5. To capture a performance, arm **Record**, start playback and drag a voice knob. Each touched step gets a lock. Listen on the next pass to hear the captured values. A lock applies when that step fires a hit. Steps without a lock use the base patch.

The eight synthesized voices are kick, snare, clap, closed hi-hat, open hi-hat, crash cymbal, claves and low tom. The kick has a swept sine body and a separate synthesized transient, the crash has a moving filter, and the tom has enveloped FM. Either hi-hat chokes an open hat. Every voice parameter and per-hit velocity can be locked. Mute and solo gate sequenced triggers while audition remains available.

Use **New** to start from an empty pattern or reload the demo. Pulseform restores the current pattern on launch. Use **Export** and **Import** to keep or share additional patterns as JSON files.

## Build from source

Install CMake 3.22 or newer, Git and a C++20 toolchain. CMake fetches the pinned JUCE 8.0.12 revision on a first app build. A local JUCE checkout at that revision can be supplied with `-DFETCHCONTENT_SOURCE_DIR_JUCE=/absolute/path/to/JUCE`.

### macOS

Install the Xcode command-line tools or Xcode. These commands select the current Mac's architecture.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
open build/Pulseform_artefacts/Release/Pulseform.app
```

### Windows

Install Visual Studio 2022 with the **Desktop development with C++** workload. Run these commands in a Developer PowerShell.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Pulseform_artefacts\Release\Pulseform.exe
```

### Linux

On Ubuntu or Debian, install the development packages for ALSA, JACK, X11 and fonts.

```sh
sudo apt install build-essential cmake git pkg-config libasound2-dev libjack-jackd2-dev \
    libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
    libxext-dev libxinerama-dev libxrandr-dev libxrender-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/Pulseform_artefacts/Release/Pulseform
```

The standalone app and playback were verified on Apple silicon macOS. The Windows and Linux build paths are documented for verification on those platforms.

### Core-only build

The synthesis and sequencer tests can run on a machine without JUCE, a display or an audio device.

```sh
cmake -S . -B build-core -DPULSEFORM_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

## Contributing

Start with [HANDOFF.md](HANDOFF.md) for the code map, audio-thread constraints, verification steps and the path to VST3 and CLAP.

Pulseform is licensed under [AGPL-3.0-only](LICENSE), the open-source licensing path chosen for this JUCE build. See [JUCE's pinned license](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md) for the framework terms.
