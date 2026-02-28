# libFuzzer Results (GPS Parser)

**Target:** `fuzz_gps_parser` – NMEA0183 and GPSD JSON parser

**Run date:** 2026-02-28

**Duration:** ~2.7 minutes (~161 seconds)

## Summary

| Metric        | Value   |
|---------------|---------|
| Coverage      | 137 edges |
| Features      | 465      |
| Corpus size   | 89 entries / 4.4 KB |
| Iterations    | ~12.5 million |
| Exec/sec      | ~78,000  |
| Crashes       | 0        |
| Leaks         | 0        |
| Timeouts      | 0        |

## Conclusion

- Coverage plateaued at 137 edges; no new paths discovered after warm-up
- No crashes, leaks, or timeouts reported
- Throughput well above 1000 exec/sec threshold
- GPS parser appears robust under fuzzing for the exercised interfaces

## Harness

The fuzzer exercises:

- `parse_gps_speed()` – auto-detect and parse
- `parse_nmea0183_speed()` – NMEA0183
- `parse_gpsd_speed()` – GPSD JSON
- `is_nmea0183()` / `is_gpsd_json()` – format detection

## Sanitizers

Build uses AddressSanitizer and UndefinedBehaviorSanitizer.
