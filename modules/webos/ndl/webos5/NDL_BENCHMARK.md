# Profile the webOS 5 NDL video path

Configure ss4s with `-DSS4S_NDL_BENCH_STATS=ON` to diagnose slow frame
submissions or render-buffer queries during playback. The option defaults
to OFF. Only the webOS 5 NDL module includes the instrumentation.

Each `NDL_BENCH_V2` log entry covers about one second of video feeds.
Media reloads discard the partial window. The profiler times two synchronous
calls with a monotonic clock.

- `play_*` measures each `NDL_DirectVideoPlay()` submission, including failures.
- `query_*` measures each `NDL_DirectVideoGetRenderBufferLength()` call.
  After the first successful frame, the backend samples at most once every
  100 ms while video stats are enabled. Disabled stats, failed submissions,
  and skipped samples add no query calls.

For each operation, `*_calls` counts attempts, `*_failures` counts errors,
and `*_total_us` and `*_max_us` give the total and longest call durations.
Divide the total by the call count for the mean when the count is nonzero.
Use `*_calls * 1000000 / duration_us` for calls per second. Frame cadence
can keep the query rate below 10 Hz.

These times measure how long the caller waits inside NDL. They cannot
tell you when the decoder finishes or when a frame appears on screen.
Use the same stream settings and profiler configuration across runs.
Profiling adds clock reads and one log entry per window. It uses fixed-size
counters and leaves the sampling policy unchanged.

Run `ctest -R ndl_bench_stats` from a host test build to check counters,
failures, skipped queries, window boundaries, reset, and clock rollback.
Measure device timings on a TV.
