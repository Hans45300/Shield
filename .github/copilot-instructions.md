# Shield — Copilot Instructions

## Priority Directives

- Never trigger builds, compilations, test runs, or commands capable of compiling the project; these tasks are strictly reserved for the developer.
- After any modification, propose the relevant validations for the developer to run without executing them. Never claim a change compiles or passes tests without actual verification.
- Never update a Git submodule, its contents, or its commit pointer unless explicitly requested.
- Strictly enforce real-time safety: zero allocations, locks, blocking waits, disk/network I/O, or blocking logging on the audio thread.
- Whenever expected behavior is ambiguous, ask a clarifying question instead of making silent assumptions.

## Project Overview

Modern Virtual Analog (VA) synthesizer built around a unified **Shape Engine**.

### Technology Stack

- **Core:** C++20, JUCE, CMake, xsimd, Steinberg VST3 SDK (`external/vst3sdk`)
- **Audio & UI Modules:** `chowdsp_utils`, `melatonin_blur`, `melatonin_inspector`
- **Libraries & Tooling:** `fmt`, `spdlog`, `nlohmann/json`, `moodycamel::ConcurrentQueue`, `Catch2`, `cpptrace`

### Architecture Pipeline

    UI → Parameter Store → Modulation Engine → Audio Engine

## Development Rules

- Before any modification, inspect existing components, naming conventions, and tests.
- Keep changes focused; avoid out-of-scope refactorings and new dependencies when an existing component fits.
- Align with existing project idioms rather than inventing new APIs or conventions.
- Enforce strict UI / DSP separation and Shape Engine-oriented design. Before adding a component, verify it does not duplicate an existing Shape Processor or Generator.
- Write testable code, add or update relevant `Catch2` tests, and document public interfaces when necessary.
- Never modify tests to hide a regression, and never edit generated files unless explicitly instructed.

## Modern C++ and Robustness

- Prefer RAII and the Rule of Zero. Apply the Rule of Five when custom destruction, copy, or move semantics are required. Use `= default` or `= delete` to clarify class semantics.
- Initialize all members, prefer safe defaults, and preserve class invariants.
- Validate inputs at system boundaries and explicitly define behavior for invalid values.
- Prevent undefined behavior: verify object lifetimes, container bounds, type conversions, and numerical overflows.
- Use `const` and references (`&` / `std::span`) to express intent. Avoid owning raw pointers; use `std::shared_ptr` only when shared ownership is genuinely required.
- Prefer standard library algorithms and containers when readable and real-time safe.
- Avoid C-style casts, macros, risky implicit conversions, and exceptions as normal control flow.

## DSP, Real-Time Safety, and Concurrency

- Use `xsimd` when it brings measurable performance gains; maintain a clear scalar reference path whenever it improves readability, portability, or learning.
- Any DSP optimization must preserve expected behavior and be justified by measurement when applicable.
- Handle non-finite values (`NaN`, `Inf`), floating-point denormals (`juce::ScopedNoDenormals`), and numerical boundaries explicitly without relying on fragile evaluation order.
- Maintain strict parity between SIMD and scalar paths, especially at boundaries and edge cases.
- Smooth parameter changes (`SmoothedValue` / `chowdsp::SmoothedBufferValue`) to prevent audible zipper noise.
- Never introduce dynamic allocations, unbounded operations, or blocking calls on the audio path.
- Use existing UI/DSP communication mechanisms (`std::atomic`, `moodycamel::ConcurrentQueue` with `try_enqueue`, `chowdsp::RealtimeLatestObject`).
- For all shared cross-thread data, explicitly identify readers, writers, memory ordering, and concurrency guarantees (`is_always_lock_free`).

## Parameters and Presets

- Prioritize clean, logical, and self-documenting parameter hierarchies over legacy compatibility during pre-1.0 development, while always including `preset_version` and `schema_version` fields in JSON presets (`nlohmann::json`).
- Keep parameter definitions and UI display representations strictly decoupled from DSP processing.

## Testing and Deliverables

- Maintain a mirror directory structure under `tests/` matching `src/` for unit tests.
- Place tests in the folder corresponding to the domain of the tested code.
- Follow existing `Catch2` and `CMake` conventions in the project.
- Do not move or rename tests without checking `CMake` references and project conventions.
- Cover nominal behavior, invalid inputs, parameter boundaries, and state transitions.
- Report modified files, manual validations for the developer to run, and known limitations.
- Keep each change scoped to a single coherent objective and ensure the codebase remains buildable.

## Environment

- Development takes place on Windows; all suggested commands must be compatible with Windows PowerShell under a restricted execution policy.
- Do not assume Unix utilities (`bash`, `sed`, `awk`, `grep`) are available. Use native PowerShell cmdlets (with `-Encoding UTF8` when writing files) or project tools (`git`, `cmake`), and avoid `&&` chaining.

## Documentation

- Document public interfaces and components whose invariants or real-time constraints are non-obvious.
- Maintain key architecture diagrams in `docs/` using Mermaid syntax, kept in sync with the codebase.
- Do not generate or edit generated documentation files unless explicitly requested.
- Never run Doxygen or documentation generation commands; propose validation steps for the developer instead.
- Reserve the GitHub Wiki strictly for end-user product documentation.
- Place repository technical/architecture documentation in `docs/` and local implementation rationale inside code comments.

<!-- mermaid-ai-skills:start -->
## Mermaid Diagrams

When the user asks to create, edit, or visualize a diagram, follow the
instructions in `.github/instructions/mermaid.instructions.md`.
<!-- mermaid-ai-skills:end -->
