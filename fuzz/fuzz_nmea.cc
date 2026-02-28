/*
 * Copyright 2024
 *
 * libFuzzer harness for NMEA0183 parser only.
 * Prepends $GPRMC, so mutations target field parsing (speed, commas, stof).
 */

#include "gps_parser.h"
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
    std::string input = "$GPRMC,";
    input.append(reinterpret_cast<const char*>(Data), Size);
    (void)gr::rake_receiver::parse_nmea0183_speed(input);

    input = "$GPVTG,054.7,T,034.4,M,005.5,N,";
    input.append(reinterpret_cast<const char*>(Data), Size);
    input += ",K*48";
    (void)gr::rake_receiver::parse_nmea0183_speed(input);

    return 0;
}
