---
name: shield-parameters-presets
description: Define, modify, or refactor synthesizer parameters, UI bindings, modulation targets, and JSON preset serialization in Shield.
---

# Parameters and Presets

## Before any modification

- Inspect existing parameter definitions, naming conventions, ranges, skew factors, and default values.
- Trace how parameters flow between the UI, Parameter Store (`PluginState` / `APVTS`), Modulation Engine, and DSP.
- Check related unit tests and preset structures.

## Implementation

- Prioritize clean, self-documenting, and consistent parameter IDs and hierarchical grouping (e.g., `osc1.detune`, `filter1.cutoff`) over legacy compatibility while the architecture is evolving.
- Maintain strict separation between UI display formatting (e.g., Hz, dB, %) and internal normalized/DSP representations.
- Explicitly define parameter ranges, default values, and clamping/fallback behavior for out-of-range or missing JSON fields.
- Include a top-level schema version field in JSON presets (`nlohmann::json`) to keep the format clean and extensible.
- Ensure thread-safe parameter access between the Message Thread (UI/preset loading) and the Audio Thread (using `std::atomic` loads or lock-free queues, never locks or allocations on the audio thread).
- Leverage `chowdsp_parameters` / `chowdsp_plugin_state` utilities where they simplify boilerplate and improve type safety.

## Testing and Reporting

- Add or update `Catch2` unit tests covering default values, range clamping, JSON round-trip serialization/deserialization, and resilience to malformed or partial preset files.
- Do not run tests, builds, or compilations automatically.
- Specify the manual validations the developer should perform.
