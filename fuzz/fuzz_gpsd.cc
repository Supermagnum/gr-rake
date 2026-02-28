/*
 * Copyright 2024
 *
 * libFuzzer harness for GPSD JSON parser only.
 * Wraps fuzzer input as speed value so mutations hit stof, extremes, null-like.
 */

#include "gps_parser.h"
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size)
{
    std::string input = "{\"class\":\"TPV\",\"speed\":";
    input.append(reinterpret_cast<const char*>(Data), Size);
    input += "}";
    (void)gr::rake_receiver::parse_gpsd_speed(input);

    return 0;
}
