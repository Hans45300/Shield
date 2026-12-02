---
name: shield-dsp
description: Design, modify, or analyze the DSP modules and Shape Processors of the Shield synthesizer.
---

# DSP and Shape Engine

## Before any modification

- Inspect existing Shape Processors, DSP interfaces, and conventions in the repository.
- Identify the signal flow, sample rate dependencies, and real-time constraints.
- Check whether the requested behavior can be achieved by reusing or composing existing components (`chowdsp_utils`, `juce::dsp`, or internal modules).

## Implementation

- Strictly enforce separation between the UI, Parameter Store, Modulation Engine, and Audio Engine.
- Forbid dynamic allocations, locks (`std::mutex`), blocking waits, disk/network I/O, or blocking logging (`spdlog`) on the audio thread.
- Use bounded-time processing and pre-allocate all buffers and state in `prepare()` / `prepareToPlay()`.
- Prevent CPU spikes from floating-point denormals (use `juce::ScopedNoDenormals` at the audio block entry).
- Smooth abrupt parameter changes (`SmoothedValue` / `chowdsp::SmoothedBufferValue`) to avoid audible zipper noise.
- Use `xsimd` only when it aligns with existing conventions and provides a measurable performance benefit.
- Maintain a clear scalar reference path whenever it improves readability, portability, or pedagogical understanding.
- Ensure identical behavior between SIMD and scalar paths regarding boundary conditions, non-finite values (`NaN`/`Inf`), and edge cases.
- Preserve processing invariants and explicitly define behavior for invalid inputs (e.g., frequencies above Nyquist, zero sample rate).

## Testing and Reporting

- Add or update `Catch2` unit tests covering nominal behavior, scalar vs. SIMD equivalence, and edge cases (silence, impulses, extreme parameter values, `NaN` protection).
- Do not run tests, builds, or compilations automatically.
- Specify the manual validations or audio/unit checks the developer should perform.
