/*
 * Copyright 2024
 *
 * This file is part of gr-rake_receiver
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * libFuzzer harness for GPS parser (NMEA0183 and GPSD JSON).
 */

#include "gps_parser.h"
#include <cstdint>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
    if (Size == 0) {
        return 0;
    }

    std::string input(reinterpret_cast<const char*>(Data), Size);

    (void)gr::rake_receiver::parse_gps_speed(input);
    (void)gr::rake_receiver::parse_nmea0183_speed(input);
    (void)gr::rake_receiver::parse_gpsd_speed(input);
    (void)gr::rake_receiver::is_nmea0183(input);
    (void)gr::rake_receiver::is_gpsd_json(input);

    return 0;
}
