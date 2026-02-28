# Fuzzing Corpus Manifest

Target: GPS parser (parse_nmea0183_speed, parse_gpsd_speed, parse_gps_speed, is_nmea0183, is_gpsd_json)

## NMEA0183 (parse_nmea0183)

| File | Input | Target failure mode |
|------|-------|---------------------|
| nmea_empty | Empty string | Null dereference, empty check |
| nmea_gprmc.txt | Valid GPRMC | Baseline valid case |
| nmea_gpvtg.txt | Valid GPVTG | Baseline valid case |
| nmea_gnrmc_valid | Valid GNRMC (GLONASS) | Alternative format |
| nmea_gnvtg_valid | Valid GNVTG | Alternative format |
| nmea_gprmc_speed_nan | Speed field "NaN" | stof exception, type confusion |
| nmea_gprmc_speed_inf | Speed field "Inf" | Float overflow |
| nmea_gprmc_speed_neg1 | Speed field "-1" | Boundary value |
| nmea_gprmc_speed_huge | Speed field "99999" | Float overflow |
| nmea_gprmc_speed_empty | Speed field empty | stof on empty string |
| nmea_gprmc_speed_abc | Speed field "abc" | stof exception |
| nmea_gprmc_speed_scientific | Speed "1e10" | Scientific notation |
| nmea_gprmc_speed_negative | Speed "-999.5" | Negative value |
| nmea_gprmc_speed_with_spaces | Speed " 022.4 " | Whitespace handling |
| nmea_gprmc_garbage_speed_field | Speed "@@@@@@" | Invalid chars in numeric |
| nmea_gprmc_missing_commas | No comma separators | Field parsing, buffer |
| nmea_gprmc_too_few_fields | Incomplete GPRMC | Vector bounds |
| nmea_gprmc_truncated | Mid-field truncation | Incomplete parse |
| nmea_gprmc_no_checksum | No *XX suffix | Format variation |
| nmea_gprmc_many_commas | Excessive commas | Field index, memory |
| nmea_gpvtg_speed_* | GPVTG variants | Same as GPRMC |
| nmea_gpgga_wrong_type | $GPGGA (no speed) | Wrong sentence type |
| nmea_unknown_sentence | $UNKNOWN | Unhandled type |
| nmea_dollar_only | "$" | Minimal NMEA |
| nmea_double_dollar | "$$GPRMC..." | Format confusion |
| nmea_utf8_chars | UTF-8 in fields | Non-ASCII handling |
| nmea_null_bytes | Embedded null bytes | String termination |
| nmea_very_long | >4096 chars | Buffer, allocation |
| whitespace_nmea | Leading whitespace | is_nmea0183 (data[0]) |
| nmea_leading_space_no_dollar | " $GPRMC" | First char check |

## GPSD JSON (parse_gpsd_speed)

| File | Input | Target failure mode |
|------|-------|---------------------|
| gpsd_tpv.txt | Valid TPV | Baseline valid case |
| gpsd_empty | Empty string | Empty check |
| gpsd_invalid_json | Malformed JSON | Parser robustness |
| gpsd_missing_class | No "class" key | Key lookup |
| gpsd_missing_speed | No "speed" key | Key lookup |
| gpsd_speed_null | "speed": null | Type handling |
| gpsd_speed_string | "speed": "fast" | stof on string |
| gpsd_speed_neg1 | "speed": -1 | Boundary |
| gpsd_speed_huge | "speed": 1e308 | Float overflow |
| gpsd_speed_999999 | "speed": 999999 | Large value |
| gpsd_speed_scientific | "speed": 1e-308 | Denormal |
| gpsd_speed_abc | "speed": abc (unquoted) | Invalid JSON |
| gpsd_speed_empty | "speed": | Truncated value |
| gpsd_class_not_tpv | "class": "DEVICES" | Class filter |
| gpsd_class_watch | "class": "WATCH" | Class filter |
| gpsd_deep_nesting | Nested objects | Recursion, depth |
| gpsd_class_in_value | Nested "class" in value | Substring false match |
| gpsd_null_bytes | Null in value | String handling |
| gpsd_very_long | Large payload | Allocation |
| gpsd_trailing_quotes | Trailing " chars | Parser bounds |
| whitespace_gpsd | Leading whitespace | is_gpsd_json |

## parse_gps_data (auto-detect)

| File | Input | Target failure mode |
|------|-------|---------------------|
| mixed_nmea_then_json | NMEA + JSON concatenated | Format detection order |
| mixed_json_then_nmea | JSON + NMEA concatenated | Format detection |
| ambiguous_dollar_with_brace | "$GPRMC{"... | Ambiguous prefix |
| ambiguous_brace_malformed | "{$GPRMC..." | Malformed hybrid |

## Binary / Special

| File | Input | Target failure mode |
|------|-------|---------------------|
| single_null | Single 0x00 | Minimal input |
| all_null_bytes | 100 null bytes | Null-filled buffer |
| non_ascii_only | UTF-8 only (no $ or {) | Format detection |

## Note

Constructor, set_pattern, set_gps_speed, set_delays/set_gains, and PMT message port are not covered by this corpus because the current libFuzzer harness targets only the standalone C++ GPS parser functions. Those interfaces would require Python fuzzing (e.g. Atheris) or a GNU Radio-aware C++ harness.
