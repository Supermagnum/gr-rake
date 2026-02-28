# TSan corpus for gr-rake concurrent fuzzing

Use with `fuzz_rake_adaptive_concurrent` built with `-fsanitize=thread` for data-race detection.

See **TSAN_CORPUS_SPEC.md** for the full scenario catalog: shared state targets, timing patterns, signal content during races, and GPS input timing. Each scenario documents the two threads' interleaving, shared variables at risk, lack of synchronization, and expected failure mode (torn read, use-after-resize, stale pointer, silent corruption).

Seed files in this directory encode scenario hints (reconfig type, speed values, timing). The concurrent harness interprets fuzz input to decide when to call set_gps_speed, set_delays, set_gains and how many work() calls to run between reconfigs.
