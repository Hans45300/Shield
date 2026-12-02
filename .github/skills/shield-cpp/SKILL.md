---
name: shield-cpp
description: Write or refactor C++20 code in the Shield repository while respecting project conventions, real-time audio constraints, and pedagogical clarity.
---

# C++20 in Shield

## Before any modification

- Read neighboring files to match local conventions and naming styles.
- Check existing types, functions, and third-party libraries (`chowdsp_utils`, `JUCE`, `xsimd`, etc.) before introducing a new abstraction.
- Keep changes focused and avoid unrelated refactorings.

## Best Practices

- Prefer RAII and the Rule of Zero.
- Apply the Rule of Five whenever a class requires custom destruction, copy, or move semantics.
- Always initialize member variables and preserve class invariants.
- Use `const` and references (`&` / `std::span`) where they accurately express intent.
- Avoid owning raw pointers; use `std::shared_ptr` only when shared ownership is genuinely required.
- Mark real-time DSP functions `noexcept` and strictly forbid dynamic memory allocations, locks (`std::mutex`), I/O, or exceptions on the audio thread.
- Verify object lifetimes, container bounds, type conversions, and potential numerical overflows (such as `NaN` or `Inf` in DSP).
- Avoid exceptions as normal control flow.
- Prefer standard algorithms and types over reinvented abstractions when readable and real-time safe.
- Use clear, self-documenting names and add concise comments explaining *why* (mathematical intent or architectural rationale) rather than *what*, to support learning.

## Output & Delivery

- Add or update relevant unit tests (`Catch2`) for non-UI logic.
- Do not trigger builds, compilations, or test executions automatically.
- Summarize the changes made, the manual validations to perform, and any known limitations.
