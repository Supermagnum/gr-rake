/*
 * Copyright 2024
 *
 * libFuzzer harness for format detection only (is_nmea0183, is_gpsd_json).
 * Feeds raw bytes to exercise detection logic, prefix handling, edge cases.
 */

#include "gps_parser.h"
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
    if (Size == 0) {
        return 0;
    }
    std::string input(reinterpret_cast<const char*>(Data), Size);
    (void)gr::rake_receiver::is_nmea0183(input);
    (void)gr::rake_receiver::is_gpsd_json(input);
    return 0;
}
