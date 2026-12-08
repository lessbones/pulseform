# Pulseform developer handoff

## Windows preview changes

Format 10 adds Crush step locks and stores the Effects / Output bypass state.
The Mixer tab shares the sequencer's track selection and exposes Level, Pan,
Plate Send and Delay Send for all tracks. Sound and Mixer dials display the
current step values while the underlying sliders retain the base patch for edits.

Format 9 stores the one-based loop start bar as `loopStartBar`. Playback
runs over that absolute step range and earlier patterns start at Bar 1.
The four bar buttons browse the complete pattern. The Loop Start selector
chooses the first bar to play, and its valid choices depend on loop length.

Format 8 supports ten independent track slots. The codec retains the original
eight keys and adds `track9` and `track10`. Earlier formats populate only the
original slots. Track indexes are independent of the instrument enum. New slots
default to Sine Bass and Low Tom, with empty sequences.

Format 7 adds Sine Bass, track Pitch Snap and an analog-style delay with a
per-track send. Both send controls are compact rotary knobs and use the same
automation path. The delay receives post-crusher stereo signal, with filtered
and softened feedback, tempo divisions or free time, wow and ping-pong. Its
fractional stereo delay line allocates in prepare only.

Pitch Snap resolves tuned frequencies at note start and uses semitone intervals
when transposing stored locks. Snap leaves the underlying lock values intact.
Bass uses tenths of a Hz in the patch, defaults to C2 with Snap enabled, and
releases the previous bass hit briefly when retriggered on the same track.

The mixer and grid preview writes format 6. Pan and Plate Send step locks
update smoothed track bus targets at every step, including rests. Pan locks
use 0–200 in the file, centered at 100, while the track's base pan remains
signed. The UI excludes Instability from editing and recording automation,
and the codec still round-trips previously saved Instability locks. Stereo
Width above 100% adds a high-passed all-pass side signal to centered sounds.
The gain reduction readout tracks the deepest band plus limiter attenuation.

Hold a pad's right button for ratchet entry. Drag vertically (32 px per count)
or press a digit from 1 to 8, then release to apply. Esc cancels. Left drag
paints or erases according to the starting pad. Ctrl on Windows or Command
on macOS forces erase. Older ratchets above 8 remain playable.

The stereo preview adds per-track pan after Crusher, stereo plate taps, and
mid/side width before Tape and the linked master compressor. Crusher now has
one Sound knob. The sidebar holds the output and master/plate controls plus
the selected track send. The engine retains its mono render entry point.

Format 5 stores pan, stereo width and a base-pitch reference per pitch lock.
Formats 1–4 seed that reference from the loaded base so existing notes sound
the same on load. Pitch always adjusts the base, while pitch locks are edited
in the lane. Track slots keep their original JSON keys, including `tom` for
slot 8. New patterns assign `block` to that slot. Existing `tom` modules use the
legacy tom synth. Both Block and Claves use material-dependent modal resonance.


The prior preview added `Crusher.h` (one persistent processor per track bus) and
`Plate.h` (mono, four input all-passes plus an eight-line modulated FDN). Voice
slots now store their track index so overlapping hits/ratchets reach the correct
crusher and send. Delay vectors allocate only in `Engine::prepare`; rendering
and parameter adoption remain allocation-free. Effects controls and output meter
are grouped in a right sidebar. New track FX fields are not parameter-lock lanes.

Step buttons now paint on mouse-down/drag. Their starting value determines the
whole stroke; line/rectangle intersection fills skipped cells at fast pointer
speeds. Playback Follow pauses during manual drawing. Ratchet text selects all
on focus and after dialog entry. The right-click and Shift-click roles remain.

The prior codec wrote format 4 and read 1–4. `Track` adds `crusherOn`, `crusherAge`,
`crusherBits`, `crusherRate`, `reverbSend`; `Pattern` adds `reverbReturn`,
`reverbDecay`, `reverbBrightness`. Crusher/sends default off for older files.
Instability Rate now stores centihertz 1-25000 (0.01-250 Hz), initial 80. Imports
of formats 1-3 multiply stored base/lock rate values by ten to preserve speed.
The UI shows Hz and skews the rate control for useful low-rate resolution.

Tests cover crusher bypass/quantisation/macro endpoints, bounded decaying plate
responses at 8/44.1/96 kHz, brightness, zero sends, combined block-size invariance,
new-field round-trip/clamping and legacy LFO base/lock migration. Windows UI was
checked for reversible drag painting and focused, selected ratchet text. Current
build is `out/Pulseform-effects-preview-Windows-x64`; its launcher reuses the
preview session beside it in `out/ratchets-smoke-session`. A pre-update JSON is
kept in `out/session-backups`.


Latest additions: `Track::ratchets[64]` stores 1-32 repeats. Right-clicking a pad
opens numeric entry. `Engine::advanceRatchets` uses a fixed schedule per track,
subdivides the swung duration and carries fractional sample offsets. Stop clears
pending repeats; mute/solo and hi-hat choke are applied at each sub-trigger.

Tape Hiss is a separate deterministic filtered-noise generator after tape
magnetisation; its level follows Tape Mix/master and defaults Off (-96 sentinel).
`MasterCompressor.h` adds an original five-band soft-knee fixed preset with
3 ms look-ahead sample-peak limiting. Dry and wet share the latency. The button
is saved with the pattern. This is not Waves ARC/PLMixer or an exact factory
preset; no true-peak, CD dither or quantization claims are made.

The codec now writes version 3 and reads 1/2/3. Optional new fields are
`tracks.<slot>.ratchets`, `tapeHiss` and `masterComp`. Legacy defaults are 1,
Off and false. Core tests compare ratchets to independently scheduled triggers,
cover hiss Off/mix/master/DC and verify compressor loudness, ceiling, smooth
switching and callback-size independence. Codec tests cover version 2 migration
and version 3 round-trip and clamping.


The working checkout now has interchangeable track modules, Pitch on all modules,
a per-track Instability page and master Tape drive/mix. The original `v0.1.0` tag
and `out/Pulseform-v0.1.0-Windows-x64` build remain available.

- `Track::module` selects synthesis independently of the stable track slot key.
  `Track::setModule` keeps the sequence and mute/solo but resets patch and locks.
- `instabilitySpecs()` defines shared controls. Oscillator time is integrated for
  continuous pitch modulation; per-track LFO phase follows the sample clock.
- `Tape.h` and `ChowHysteresis.h` implement the adapted scalar CHOW model; read
  `THIRD_PARTY.md` and `CHOW-LICENSE.txt`. This compact resampler is not CHOW's
  production oversampler; spectral/listening work at maximum drive is outstanding.
- The prior preview wrote version 2; the latest codec writes 3 and accepts 1/2/3. Track keys remain the original stable
  slot names; each version 2 track has a `module` identifier. New effect controls
  and locks use stable IDs. Unknown modules/versions fail before replacing state.
- `pulseform_pattern_file` tests migration, round-trip, validation and clamping.
  Core tests cover all pitch/modulation destinations, eight kicks, hard tape
  drive at 8/44.1/48/96 kHz, DC decay and callback block independence.
- Windows build: `cmake -S . -B build-windows -G "Visual Studio 17 2022" -A x64`,
  then `cmake --build build-windows --config Release --parallel 4` and
  `ctest --test-dir build-windows -C Release --output-on-failure`.
  Use the documented local JUCE source override if the archive fetch stalls.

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
- The internal clock uses 16th notes. Swing offsets the odd/even pair around the straight division so a complete bar keeps its duration. Playback restarts at the beginning of the chosen loop, and stopping fades sequenced tails. The engine renders to stereo and downmixes for a mono output device.

## Pattern compatibility

The following describes the original version 1 format; see the preview changes above for version 2.

Version 1 has `version`, `name`, `tempo`, `swing`, `volume`, `length` and `tracks`. Tracks are keyed by stable identifiers such as `closedHat`. A track has 64 booleans in `steps`, base controls in `params`, step overrides in `locks`, and boolean `mute` and `solo` flags. Each lock lane is keyed by a stable parameter identifier and then a **zero-based** step index. For example, `locks.sweep["63"]` is the sweep value at the UI's step 64.

Keep those IDs stable. Import fills missing tracks and controls with defaults and clamps values to their supported ranges. Unknown versions produce an error before changing the current pattern. The app stores `current-pattern.json` and `audio-device.xml` in the platform's user application data folder under `Pulseform`. Set `PULSEFORM_DATA_DIR` to an absolute scratch directory to isolate a test run.

## Verification

Apple silicon macOS was built and exercised with a native audio device. The runtime check covered playback and meter activity, editing kick sweep at step 64, recording the tom's FM while playing, and exporting and re-importing the resulting pattern. An exported JSON file was inspected to verify the recorded values and the unchanged base patch.

For another machine, run CTest and follow this smoke test.

1. Start with an empty `PULSEFORM_DATA_DIR`. Open the app, play the demo and confirm all four bars follow and loop. Audition every voice.
2. Turn off Follow, go to Bar 4 and Shift-click the kick's last pad. Draw a Sweep lock at step 64, then play the loop and listen for the changed kick.
3. Start playback, select the tom, arm Record and drag FM. Verify the lane shows new values and the FM knob follows the recorded steps. Open Mixer and record a Level drag on another track to verify that only that track receives the locks.
4. Stop, export the JSON, reload the demo through New, then import the file. Confirm the locks are restored. Quit and reopen to check session restore.
5. Try a smaller buffer and another sample rate in Audio. Check for clicks and underruns with cymbals, hats and fast retriggers.

On some macOS Command Line Tools installations the compiler may fail to find `<algorithm>` while building JUCE's helper. If the SDK has libc++ headers but the selected toolchain does not find them, this per-shell workaround was used successfully on the development Mac.

```sh
export CPLUS_INCLUDE_PATH="$(xcrun --show-sdk-path)/usr/include/c++/v1"
```

## VST3 instrument

Enable `PULSEFORM_BUILD_VST3` to build `PulseformPlugin_VST3`. `PluginProcessor.cpp` owns the audio engine and `PluginSession.h` shares pattern snapshots and telemetry with the optional Studio editor. The audio callback uses a nonblocking snapshot read. The standalone device manager and session directory are used only in standalone mode. Host state uses the pattern codec and saves the host sync and sequencer arm settings alongside it.

MIDI notes 36–45 map to the ten track slots, with sample-offset triggering and note velocity. Host Sync uses the host beat position and tempo to start or reposition the sequencer, including its selected loop start, swing and ratchets. The processor reports the mastering path’s look-ahead latency. Pulseform’s editor exposes the step automation lanes. DAW automation parameters and CLAP are potential extensions.

The Windows `pulseform_vst3_smoke` CTest loads the built module through its VST3 factory. It checks editor attachment, stereo audio, MIDI timing, state round-trip and host transport with a loop starting at Bar 2.

Sample playback is a separate voice-source extension. Load and decode off the audio thread, make the prepared buffer available at a block boundary and define missing-file behavior before extending the pattern schema. When expanding synthesis, useful candidates are band-limited squares for the cymbal bank and an optional editor for deeper modulation envelopes.

## Synthesis references

- The LXR-02 separates its body oscillator, modulation and transient stages. Pulseform applies that idea with a chirped oscillator plus noise for the kick's transient and a short phase-modulation envelope on the low tom. [LXR firmware](https://github.com/erica-synths/lxr-desktop-app) and [LXR manual](https://www.ericasynths.lv/media/LXR_manual_EM3ZTG5.pdf)
- Geonkick pairs a rendered waveform preview with enveloped oscillator and filter controls. Pulseform renders its scope from the same hit generator that drives playback and sweeps the crash filter from impact to tail. [Geonkick source](https://github.com/quamplex/geonkick) and [Geonkick guide](https://github.com/quamplex/geonkick/blob/main/doc/Geonkick_User_Guide.md)
- Elastic Drums informed live knob recording, and Tempest informed per-hit control and the drum-focused workflow. [Elastic Drums](https://elasticinstruments.com/elasticdrums/) and [Sequential Tempest](https://sequential.com/product/tempest/)

The voice DSP, presets and interface are original implementations. The master tape model adapts CHOW Tape DSP; see THIRD_PARTY.md. JUCE is the desktop build dependency.
