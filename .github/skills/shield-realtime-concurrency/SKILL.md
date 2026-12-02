---
name: shield-realtime-concurrency
description: Analyze or modify data sharing, memory ordering, and inter-thread communication in Shield, especially involving the real-time audio thread.
---

# Real-Time Safety and Concurrency

## Analysis

- Explicitly identify all threads involved (Audio Thread, Message/UI Thread, Background Worker), along with their readers and writers (SPSC vs. MPSC).
- Inspect existing synchronization mechanisms in the repository before introducing a new primitive.
- Verify the concurrency and lock-freedom guarantees of the types and libraries used; never assume thread-safety.

## Constraints & Patterns

- Strictly forbid locks (`std::mutex`), blocking waits, dynamic allocations, system calls, disk/network I/O, or blocking logging (`spdlog`) on the audio thread.
- Use `std::atomic<T>` (with explicit `std::memory_order_relaxed` / `acquire` / `release` and `static_assert(std::atomic<T>::is_always_lock_free)`) for single-value parameters and flags.
- Use `moodycamel::ConcurrentQueue` (with `try_enqueue` / `try_dequeue` and pre-allocated capacity, never `enqueue` on the audio thread) for event streams, telemetry, or waveform visualization data.
- Use `chowdsp::RealtimeLatestObject` (or double/triple buffering) when transferring complex state snapshots (e.g., wavetables, filter coefficients) from the Message Thread to the Audio Thread.
- Avoid unsynchronized concurrent accesses (data races) and strictly manage the lifetime of shared objects so they outlive all threads accessing them.
- Keep synchronization as simple and explicit as possible without weakening required memory-ordering guarantees.

## Testing and Reporting

- Add `Catch2` tests covering observable concurrency invariants (e.g., SPSC queue draining, lock-free assertions, state transitions), while noting that unit tests alone cannot exhaustively prove the absence of all data races.
- Do not run tests, builds, or compilations automatically.
- Document the thread boundaries analyzed, memory ordering choices made, and manual validations (such as ThreadSanitizer or stress testing) for the developer to perform.
