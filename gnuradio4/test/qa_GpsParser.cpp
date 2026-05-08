// SPDX-License-Identifier: GPL-3.0-or-later
#include <boost/ut.hpp>

#include <gnuradio-4.0/rake/detail/GpsParser.hpp>

#include <string>

using namespace boost::ut;

namespace {

using gnuradio4::rake::detail::GpsParser;

} // namespace

const suite GpsParserTests = [] {
    "GPRMC knots to kmh"_test = [] {
        const std::string nmea = "$GPRMC,123519,A,4807.038,N,01131.000,E,22.4,084.4,230394,003.1,W*6A";
        const float       v    = GpsParser::parseNmea0183Speed(nmea);
        expect(v > 0.f);
        expect(std::abs(v - 22.4f * 1.852f) < 0.02f);
    };

    "GPVTG kmh field"_test = [] {
        const std::string nmea = "$GPVTG,054.7,T,034.4,M,005.5,N,010.2,K*48";
        const float       v    = GpsParser::parseNmea0183Speed(nmea);
        expect(std::abs(v - 10.2f) < 0.001f);
    };

    "GPSD TPV mps to kmh"_test = [] {
        const std::string json = R"json({"class":"TPV","device":"/dev/ttyUSB0","speed":10.0})json";
        const float       v    = GpsParser::parseGpsdSpeed(json);
        expect(std::abs(v - 36.0f) < 0.001f);
    };

    "auto-detect NMEA vs JSON"_test = [] {
        const std::string nmea = "$GNRMC,123519,A,4807.038,N,01131.000,E,1.0,084.4,230394,003.1,W*00";
        const float       v1   = GpsParser::parseGpsSpeed(nmea);
        expect(v1 > 0.f);
        const std::string json = R"json({"class":"TPV","speed":2.5})json";
        const float       v2   = GpsParser::parseGpsSpeed(json);
        expect(std::abs(v2 - 9.0f) < 0.001f);
    };

    "malformed or empty does not throw"_test = [] {
        expect(GpsParser::parseGpsSpeed("") < 0.f);
        expect(GpsParser::parseGpsdSpeed("not json") < 0.f);
        expect(GpsParser::parseNmea0183Speed("hello") < 0.f);
    };
};

int main() { return boost::ut::cfg<boost::ut::override>.run(); }
