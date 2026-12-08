# Pulseform

Pulseform is an open-source native drum synthesizer and ten-track, 64-step sequencer built with C++20 and JUCE. It runs as a standalone desktop app or as a VST3 instrument. Each instrument has a small set of controls tailored to that sound.

![Pulseform main Pattern screen with the After Hours demo, step sequencer, sound controls, automation lane, and effects](docs/images/pulseform-pattern.jpg)

## Use the Windows VST3

1. Extract the Windows x64 VST3 ZIP. Copy the entire `Pulseform.vst3` folder into `C:\Program Files\Common Files\VST3`.
2. Rescan plug-ins in your DAW and add **Pulseform** to an instrument track.
3. Press play in your DAW to hear the Pulseform pattern. With **Host Sync** on, Pulseform follows the DAW transport and tempo within its supported 40–240 BPM range. Pulseform’s **Play** button arms or disarms the pattern. Turn **Host Sync** off to use Pulseform’s own tempo and transport.
4. To program drums in your DAW’s piano roll, use MIDI notes 36–45 for Pulseform tracks 1–10. Disarm the built-in sequencer if you want to trigger hits exclusively from MIDI.

Each instance stores its pattern, effects and transport settings in the DAW project. Sound and effects controls are edited in Pulseform. Step automation is available in the built-in sequencer.

Both Windows builds require the x64 Visual C++ runtime. [Microsoft Visual C++ Redistributable downloads](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist)

## Play the first pattern

1. Open Pulseform and press **Play** to hear **After Hours**, a four-bar demo. Use **Audio** to select the output device.
2. Select a voice to edit it or use its triangular button to audition it. The scope shows the synthesized waveform for the current patch. Double-click a knob to reset it to the factory value.
3. Click pads to toggle hits. Use the bar buttons to edit steps 1–64. **Follow** keeps the displayed bar in sync with playback. Choose a loop length and its first bar in the Start Bar menu. For example, 16 steps at Bar 2 repeats Bar 2, and 32 steps at Bar 3 repeats Bars 3 and 4. The four bar buttons let you edit the entire pattern.
4. Choose a parameter in **Automation** and draw values into the lane. Shift-click a pad to select a step without toggling its hit. Hold the right button over a pad and drag vertically or press 1–8 to set ratchets. Right-click a lane cell or use **Clear step** to remove its override.
5. To capture knob movement, arm **Record**, press **Play**, then drag a **Sound** or **Mixer** knob. The Automation lane switches to that control and shows the recorded values. On playback the dials follow their step locks and return to their base values on steps without locks. Voice parameters take effect when a hit fires, so listen on the next pass to hear the full recorded movement.

The selectable instruments include kick, snare, clap, closed hi-hat, open hi-hat, crash, claves, low tom, block and sine bass. The kick has a swept sine body and a separate synthesized transient, the crash has a moving filter, and the tom has enveloped FM. Either hi-hat chokes an open hat. Every voice parameter and per-hit velocity can be locked. Mute and solo gate sequenced triggers while audition remains available.

Use **New** to start from an empty pattern or reload the demo. Pulseform restores the current pattern on launch. Use **Export** and **Import** to keep or share additional patterns as JSON files.

In the standalone app, use **Export WAV** to render the current loop as stereo 24-bit audio at 48 kHz. Choose **Loop only** for the exact loop length, or include an eight-second tail for the plate and delay. The render uses the current mix, automation and effects.

## Current Windows preview

**Drawing steps:** click and hold on an empty pad to paint hits, or start on an
active pad to erase. Drag across pads; fast strokes fill the crossed cells too.
A stroke uses its starting on/off state throughout, so revisiting a pad does not
toggle it repeatedly. Drawing while playing pauses Follow so the page stays put.
Ctrl-drag on Windows (Command-drag on macOS) erases even when starting on an
empty pad. Shift-click selects a step for automation.

**Mixer** shows all ten tracks in vertical channel strips. Each has Pan, Plate
Send and Delay Send above a Level fader and a stereo peak meter. The meters
show each track after pan and before master effects and volume. Click **Pattern**
to return to the step grid. Track selection, audition, mute, solo and step
automation are available in both views.

**Sound** includes a Crush knob for every instrument. Crush at
zero bypasses the effect. Turning it up reduces the rate and bit depth together
from around 52 kHz/13 bit toward 3 kHz/4 bit. The effective rate is capped by the
audio device. Old crusher settings are retained until you adjust Crush.

**Pitch** records step locks while Record is armed and the pattern is playing.
You can also draw pitch locks in the Automation lane. Outside live recording,
turning the sound's Pitch knob sets the base pitch and transposes the programmed
contour with its existing intervals. Claves ranges from 100 Hz to 8 kHz.
Material controls its wood-to-metal tone. Block uses several resonating modes
with a Strike control and ranges from hollow wood to a ringing oil drum.
Block replaces Low Tom in new patterns. Existing Low Tom sounds still load.

**Effects / Output** groups the output meter, master volume, Master Comp,
Stereo Width, Tape, Plate and Analog Delay. Plate and Delay send knobs are
available per track in **Mixer**. Stereo Width ranges from mono at 0% through natural
stereo at 100% to 400%. Above 100%, it widens existing stereo differences and
adds decorrelated upper frequencies from centered sounds.
Stereo playback uses the first two outputs, with a downmix for mono devices.
**Bypass Effects** switches off the master and send effects together. Track Crush,
pan and output volume stay active.

**Plate** receives each track through its Plate Send after Crush.
Return controls level, Decay ranges from 0.3 to 6 seconds, and Brightness
controls high-frequency damping. It has a stereo return and rings out when
playback stops. Sends default to zero. Pan and Plate Send can be drawn per
step in the Automation lane, or captured by moving their controls with Record
armed during playback.

**Sine Bass** is available on any track through the module selector. Use Pitch
automation for a bass line. Attack and Decay set the shape, and Drive adds
harmonics. New notes fade out the preceding bass note on the same track, so
fast sequences stay clear.

**Pitch Snap:** choose **Pitch** in Automation and turn on **Snap** to see note
names and play the nearest piano pitches. The Selected Step field accepts
names such as C2 or G#2 and frequencies in Hz. Turn Snap off for direct frequency
values. Sine Bass defaults to Snap on and allows tenths of a Hz with Snap off.
Snap is a per-track setting. It preserves the stored pitch values so toggling
it off restores the free-frequency contour.

**Analog Delay** has tempo divisions from a sixteenth note to a half note,
including triplet and dotted eighth settings. Choose Free Time to set 20–2000
ms directly. Feedback sets the number of repeats. Tone filters the repeats,
Wow adds slow pitch movement, and Ping-pong alternates sides. Turn up a track's
Delay knob to hear it. Both send knobs are available as step automation lanes.

**Instability Rate** now covers **0.01-250 Hz**, from slow drift into audio-rate
modulation. The rate knob has a curved response for finer low-speed control.
Patterns from earlier previews keep their original LFO speed on import, including
rate locks. Internally version 4 stores hundredths of a hertz instead of tenths.


**Ratchets:** hold the right button on a pad and drag up or down, or press a number
from 1 to 8 while holding it. Each count spans 32 pixels of vertical drag. The
number appears on the pad as you edit. Release to apply, or press Esc to cancel.
A count above 1 enables a quiet step. Timing follows the step's swing. Older
patterns can still play counts up to 32 until the pad's count is edited.

**Tape Hiss:** Off to -24 dBFS, with a gently filtered noise character. Start at
-65 to -55 dB for subtle hiss. It follows Tape Mix and master volume, including
silence at zero master volume; it continues while transport is stopped.
Double-click returns the hiss control to Off. The displayed floor is nominal,
before Tape Mix/master gain, filtering and downstream mastering.

**Master Comp:** the Gain Reduction meter shows the deepest band reduction plus
limiter attenuation in dB. The on/off button enables a fixed five-band mastering
compressor with a soft knee, +5.5 dB makeup and a 3 ms look-ahead limiter at a
-1 dBFS sample-peak ceiling. It is an original Pulseform setting aimed at clean,
dense CD-master-style loudness, not an exact recreation of Waves' Hi Res CD Master
preset or algorithm. The gain reduction uses fixed attack/release settings;
it does not reproduce Waves ARC or PLMixer. The signal path is mix, master level,
Tape (including hiss), then Master Comp. A 3 ms delay remains in bypass to keep
switching smooth and the audio timeline aligned. It is a sample-peak limiter,
not a validated intersample true-peak limiter. No CD quantization/dither is applied.


Each of the ten numbered rows is an independent track. Choose an instrument for
any row from the Sound panel. Use 1–9 to audition tracks 1–9, and 0 for track 10. Loading another module keeps the steps, mute and solo settings,
but resets that track's patch and parameter locks. Every module has Pitch;
clap pitch tunes its noise resonances and crash pitch tunes its oscillator bank.

Use **Sound** for the module controls and **Instability** for circuit-style drift.
Start with Amount around 30%, Rate 0.8 Hz and Pitch drift 12 cents. The same
free-running LFO can move pitch, filter cutoff, amplitude and saturation, with
independent depths. Cutoff is a low-pass filter available on every module; lower
it to make Filter drift more obvious. Amount 0 disables modulation. These are
base controls. Instability locks saved in earlier patterns still play.

**Master Tape** has Drive (0 to +36 dB) and Mix. Try 100% Mix and gradually raise
Drive for compression, rounding and heavier saturation. This stage adapts the
CHOW Tape magnetic hysteresis model, with 4x processing, high-frequency loss,
DC removal and smooth output protection. It is not the full CHOW Tape plugin.
Output is bounded below digital full scale using a smooth curve, including when
Tape Mix is zero; there is no final hard clipper. Drive and Mix are smoothed.
This prevents digital overload but does not guarantee inaudible aliasing at
extreme settings. See [THIRD_PARTY.md](THIRD_PARTY.md) for attribution and details.

The app reads formats 1–10 and writes format 10, which adds Crush step locks and
the effects bypass setting. Format 9 saves the loop start bar. Older patterns retain their first
eight tracks and load with two empty tracks. Format 7 added Sine Bass, Pitch
Snap and delay settings and send locks. Format 6 added Pan and Plate Send
step locks and support for stereo width above 200%. Format 5 added track pan, stereo
width, Block and pitch lock references. Format 4 added crusher and plate settings
and hundredths-of-hertz LFO rates.
Formats 1-3 keep their previous sounds and rates, with crusher and plate sends off.
Format 3 introduced ratchets, Tape Hiss and Master Comp. New saves require this
preview or newer; keep older exports if you also use earlier builds.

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

Add `-DPULSEFORM_BUILD_VST3=ON` to build the plug-in alongside the app. The bundle is at `build/PulseformPlugin_artefacts/Release/VST3/Pulseform.vst3`. Copy it to `~/Library/Audio/Plug-Ins/VST3` and rescan in your DAW. For a universal build, use `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` in a fresh build directory and test both architectures before distributing. Sign distributed builds with Developer ID and submit them to Apple for notarization. [Apple’s notarization guide](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)

### Windows

Install Visual Studio 2022 with the **Desktop development with C++** workload. Run these commands in a Developer PowerShell.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Pulseform_artefacts\Release\Pulseform.exe
```

To build and test the VST3, add `-DPULSEFORM_BUILD_VST3=ON` to the configure command. Add `-DPULSEFORM_BUILD_APP=OFF` if you only need the plug-in. The complete bundle is at `build\PulseformPlugin_artefacts\Release\VST3\Pulseform.vst3`. If building from the Windows package, you can extract the included `Source\Dependencies\juce-8.0.12.tar.gz` and point `FETCHCONTENT_SOURCE_DIR_JUCE` to the extracted JUCE folder for an offline build.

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

The original standalone app was verified on Apple silicon macOS. This preview builds on Windows x64 with Visual Studio 2022, passes core and pattern-file tests, and has been checked for playback/meter activity and the new controls. The Linux build path remains to be verified.

### Core-only build

The synthesis and sequencer tests can run on a machine without JUCE, a display or an audio device.

```sh
cmake -S . -B build-core -DPULSEFORM_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

## Contributing

Start with [HANDOFF.md](HANDOFF.md) for the code map, audio-thread constraints and verification steps.

Pulseform is licensed under [AGPL-3.0-only](LICENSE), the open-source licensing path chosen for this JUCE build. See [JUCE's pinned license](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md) for the framework terms.
