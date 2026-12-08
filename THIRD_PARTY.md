# Third-party DSP

Pulseform's master Tape stage adapts the scalar Jiles–Atherton hysteresis equations
and four-iteration Newton–Raphson integration from **CHOW Tape Model**, by
**Jatin Chowdhury**, licensed under **GPL-3.0**.

Upstream: https://github.com/jatinchowdhury18/AnalogTapeModel

Pinned revision: `604372e4ffd9690c3e283362e4598cb43edbb475`

Sources adapted:

- `Plugin/Source/Processors/Hysteresis/HysteresisOps.h`
- `Plugin/Source/Processors/Hysteresis/HysteresisProcessing.h`
- `Plugin/Source/Processors/Hysteresis/HysteresisProcessing.cpp`

The adapted code is in `src/core/ChowHysteresis.h` and `src/core/Tape.h`.
The GPL text is included in `CHOW-LICENSE.txt`. Pulseform remains AGPL-3.0-only;
the upstream portions retain their GPL-3.0 notices and license.

Changes: removed JUCE/SIMD/neural-network dependencies, retained the scalar NR4
solver, avoided reciprocal evaluation at zero, selected a fixed tape formulation,
and added Pulseform's 4x linear interpolation, two-pole decimation/tone loss,
DC removal, smoothed drive/mix and bounded soft input/output conditioning.
This is a compact adaptation, not the full CHOW Tape plugin or its full resampler,
loss, bias, wow/flutter or calibration system. The two-pole resampler reduces
ultrasonic content but is not a steep reconstruction filter; audible aliasing
at extreme drive remains an area for listening and spectral evaluation.

JUCE 8.0.12 is the desktop framework. Its license is in the pinned dependency's
`LICENSE.md` and is copied into preview packages as `JUCE-LICENSE.md`.

The VST3 build uses Steinberg's MIT-licensed VST 3 SDK from JUCE 8.0.12.
Its license is included in VST3 preview packages as `VST3-LICENSE.txt`.
