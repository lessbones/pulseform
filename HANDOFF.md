# Pulseform developer handoff

## Resume here

Clone the repo, build the standalone app using [README.md](README.md), then play the included **After Hours** pattern before making a change.

```sh
git clone https://github.com/lessbones/pulseform.git
cd pulseform
cmake -S . -B build-core -DPULSEFORM_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

Pulseform is the working name. The project is an AGPL-3.0 native instrument with C++20 DSP and a JUCE desktop shell. The first version uses generated oscillators and noise. The planned extensions are sample playback and a DAW plugin. Keep the main voice editor focused on the controls needed to make a usable hit quickly.

## Code map

| Location | Responsibility |
| --- | --- |
| [src/core/Pattern.h](src/core/Pattern.h) and [Pattern.cpp](src/core/Pattern.cpp) | Voice and parameter specifications, 64-step pattern, factory groove, lock resolution, swing math |
| [src/core/Synth.cpp](src/core/Synth.cpp) | Single-hit DSP, envelopes, filters, deterministic noise per hit, and choke fade |
| [src/core/Engine.cpp](src/core/Engine.cpp) | Audio-sample clock, fixed-polyphony mixer, hit triggering, mute and solo, pattern mailbox |
| [src/app/Main.cpp](src/app/Main.cpp) | Native app and window lifetime |
| [src/app/Studio.cpp](src/app/Studio.cpp) | JUCE UI, audio device callback, audition and transport, automation capture, session management |
| [src/app/PatternFile.cpp](src/app/PatternFile.cpp) | Versioned JSON codec shared by import, export and session restore |
| [tests/CoreTests.cpp](tests/CoreTests.cpp) | Headless coverage for voice renders, FM, locks, block-independent swung timing, looping, choke and mailbox behavior |

## Editing and audio threads

- The JUCE message thread owns the editable `PatternDocument`. Publishing copies its fixed-size `Pattern` into a single-producer, single-consumer mailbox. The callback adopts the newest snapshot at the next block boundary. A full mailbox leaves the editor's change pending for retry.
- The audio thread owns `Engine`, its clock and active hits. Snapshot adoption, rendering and triggering are bounded and allocation-free. Keep filesystem I/O, JUCE component calls, and heap allocation out of the callback.
- An active `Hit` captures its patch when triggered. A step uses the track's base values plus its overrides. Editing a lock affects subsequent triggers. A lock on a quiet step stays available for when a hit is enabled there.
- The audio thread reports its current step to the editor. Live recording writes knob movement and holds to the step visible at the editor's timer rate. The just-triggered hit already has its patch. Changes are audible on subsequent triggers, including the next loop. `Engine::advance` itself uses the sample clock and does not depend on UI timing.
- The internal clock uses 16th notes. Swing offsets the odd/even pair around the straight division so a complete bar keeps its duration. Playback restarts at step 1, and stopping fades sequenced tails. The mix is currently mono and copied to the active device channels.

## Pattern compatibility

Version 1 has `version`, `name`, `tempo`, `swing`, `volume`, `length` and `tracks`. Tracks are keyed by stable identifiers such as `closedHat`. A track has 64 booleans in `steps`, base controls in `params`, step overrides in `locks`, and boolean `mute` and `solo` flags. Each lock lane is keyed by a stable parameter identifier and then a **zero-based** step index. For example, `locks.sweep["63"]` is the sweep value at the UI's step 64.

Keep those IDs stable. Import fills missing tracks and controls with defaults and clamps values to their supported ranges. Unknown versions produce an error before changing the current pattern. The app stores `current-pattern.json` and `audio-device.xml` in the platform's user application data folder under `Pulseform`. Set `PULSEFORM_DATA_DIR` to an absolute scratch directory to isolate a test run.

## Verification

Apple silicon macOS was built and exercised with a native audio device. The runtime check covered playback and meter activity, editing kick sweep at step 64, recording the tom's FM while playing, and exporting and re-importing the resulting pattern. An exported JSON file was inspected to verify the recorded values and the unchanged base patch.

For another machine, run CTest and follow this smoke test.

1. Start with an empty `PULSEFORM_DATA_DIR`. Open the app, play the demo and confirm all four bars follow and loop. Audition every voice.
2. Turn off Follow, go to Bar 4 and Shift-click the kick's last pad. Draw a Sweep lock at step 64, then play the loop and listen for the changed kick.
3. Start playback, select the tom, arm Record and drag FM. Verify the lane shows new values and the idle FM knob returns to the base value after the drag.
4. Stop, export the JSON, reload the demo through New, then import the file. Confirm the locks are restored. Quit and reopen to check session restore.
5. Try a smaller buffer and another sample rate in Audio. Check for clicks and underruns with cymbals, hats and fast retriggers.

On some macOS Command Line Tools installations the compiler may fail to find `<algorithm>` while building JUCE's helper. If the SDK has libc++ headers but the selected toolchain does not find them, this per-shell workaround was used successfully on the development Mac.

```sh
export CPLUS_INCLUDE_PATH="$(xcrun --show-sdk-path)/usr/include/c++/v1"
```

## DAW adapter work

1. Add a JUCE `AudioProcessor` target with `juce_add_plugin` and build VST3 first. Keep the current standalone target usable while the plugin adapter is being developed. Put the `Engine` and pattern state in the processor so closing an editor cannot stop playback. Keep the standalone-only audio device manager outside the plugin.
2. Extract the editor-to-engine controller from `Studio` before sharing the controls between app and plugin. Route host MIDI with sample offsets by rendering between events and calling `Engine::trigger` with a resolved patch. Define a stable default MIDI note map for the eight voices.
3. Add an external clock path for a host-controlled sequencer. Use host tempo, beat position, play state and jumps to schedule in-block events. The current `setPlaying` resets the free-running clock and is suitable for standalone playback. Test variable blocks, tempo moves, seeks, loop restarts and offline rendering.
4. Store versioned patterns in the plugin's state chunk. Assign stable host parameter IDs to base controls and define precedence between DAW automation, pattern locks and velocity. Keep processor state independent of the app's session directory.
5. Add CLAP after the VST3 adapter shares the core cleanly. Evaluate a JUCE-to-CLAP wrapper or a thin adapter to the C++ engine, then run format validation and smoke tests in actual hosts.

Sample playback is a separate voice-source extension. Load and decode off the audio thread, make the prepared buffer available at a block boundary and define missing-file behavior before extending the pattern schema. When expanding synthesis, useful candidates are band-limited squares for the cymbal bank and an optional editor for deeper modulation envelopes.

## Synthesis references

- The LXR-02 separates its body oscillator, modulation and transient stages. Pulseform applies that idea with a chirped oscillator plus noise for the kick's transient and a short phase-modulation envelope on the low tom. [LXR firmware](https://github.com/erica-synths/lxr-desktop-app) and [LXR manual](https://www.ericasynths.lv/media/LXR_manual_EM3ZTG5.pdf)
- Geonkick pairs a rendered waveform preview with enveloped oscillator and filter controls. Pulseform renders its scope from the same hit generator that drives playback and sweeps the crash filter from impact to tail. [Geonkick source](https://github.com/quamplex/geonkick) and [Geonkick guide](https://github.com/quamplex/geonkick/blob/main/doc/Geonkick_User_Guide.md)
- Elastic Drums informed live knob recording, and Tempest informed per-hit control and the drum-focused workflow. [Elastic Drums](https://elasticinstruments.com/elasticdrums/) and [Sequential Tempest](https://sequential.com/product/tempest/)

The DSP, presets, and interface in this repo are original implementations. JUCE is the build dependency.
