// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef GNURADIO4_RAKE_DETAIL_GPS_PARSER_HPP
#define GNURADIO4_RAKE_DETAIL_GPS_PARSER_HPP

#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace gnuradio4::rake::detail {

/*!
 * Stand-alone NMEA0183/GPSD string helpers ported from GNU Radio 3 gr-rake (no GNURadio symbols).
 */
struct GpsParser {
    [[nodiscard]] static bool isNmea0183(std::string_view data) noexcept
    {
        if (data.empty()) {
            return false;
        }
        return data[0] == '$' || data.find('$') != std::string_view::npos;
    }

    [[nodiscard]] static bool isGpsdJson(std::string_view data) noexcept
    {
        if (data.empty()) {
            return false;
        }
        const std::size_t start = data.find_first_not_of(" \t\n\r");
        if (start == std::string_view::npos) {
            return false;
        }
        const std::string_view trimmed = data.substr(start);
        return trimmed.front() == '{' || trimmed.find("\"class\"") != std::string_view::npos;
    }

    [[nodiscard]] static float parseNmea0183Speed(std::string_view nmeaMessage) noexcept
    {
        if (nmeaMessage.empty() || nmeaMessage.front() != '$') {
            return -1.0f;
        }
        if ((nmeaMessage.size() >= 6 && nmeaMessage.substr(0, 6) == "$GPRMC")
            || (nmeaMessage.size() >= 6 && nmeaMessage.substr(0, 6) == "$GNRMC")) {
            auto fields = splitCommaFields(nmeaMessage);
            if (fields.size() >= 8) {
                const float speedKnots = parseFloatField(fields[7]);
                if (speedKnots < 0.0f) {
                    return -1.0f;
                }
                return speedKnots * 1.852f;
            }
        }
        if ((nmeaMessage.size() >= 6 && nmeaMessage.substr(0, 6) == "$GPVTG")
            || (nmeaMessage.size() >= 6 && nmeaMessage.substr(0, 6) == "$GNVTG")) {
            auto fields = splitCommaFields(nmeaMessage);
            if (fields.size() >= 8) {
                return parseFloatField(fields[7]);
            }
        }
        return -1.0f;
    }

    [[nodiscard]] static float parseGpsdSpeed(std::string_view gpsdJson) noexcept
    {
        if (gpsdJson.empty()) {
            return -1.0f;
        }
        const std::size_t speedPos = gpsdJson.find("\"speed\"");
        if (speedPos == std::string_view::npos) {
            return -1.0f;
        }
        const std::size_t colonPos = gpsdJson.find(':', speedPos);
        if (colonPos == std::string_view::npos) {
            return -1.0f;
        }
        std::size_t valueStart = colonPos + 1U;
        while (valueStart < gpsdJson.length() && (gpsdJson[valueStart] == ' ' || gpsdJson[valueStart] == '\t')) {
            ++valueStart;
        }
        std::size_t valueEnd = valueStart;
        while (valueEnd < gpsdJson.length() && gpsdJson[valueEnd] != ',' && gpsdJson[valueEnd] != '}'
               && gpsdJson[valueEnd] != ' ' && gpsdJson[valueEnd] != '\t' && gpsdJson[valueEnd] != '\n') {
            ++valueEnd;
        }
        if (valueEnd <= valueStart) {
            return -1.0f;
        }
        const float speedMs = parseFloatSubstring(gpsdJson.substr(valueStart, valueEnd - valueStart));
        if (speedMs < 0.0f) {
            return -1.0f;
        }
        return speedMs * 3.6f;
    }

    [[nodiscard]] static float parseGpsSpeed(std::string_view gpsData) noexcept
    {
        if (gpsData.empty()) {
            return -1.0f;
        }
        if (isNmea0183(gpsData)) {
            const float speed = parseNmea0183Speed(gpsData);
            if (speed >= 0.0f) {
                return speed;
            }
        }
        if (isGpsdJson(gpsData)) {
            const float speed = parseGpsdSpeed(gpsData);
            if (speed >= 0.0f) {
                return speed;
            }
        }
        return -1.0f;
    }

private:
    [[nodiscard]] static std::vector<std::string> splitCommaFields(std::string_view line)
    {
        std::vector<std::string> fields;
        std::stringstream        ss{std::string(line)};
        std::string              field;
        while (std::getline(ss, field, ',')) {
            if (const std::size_t star = field.find('*'); star != std::string::npos) {
                field.resize(star);
            }
            fields.push_back(std::move(field));
        }
        return fields;
    }

    [[nodiscard]] static float parseFloatField(const std::string& s) noexcept
    {
        if (s.empty()) {
            return -1.0f;
        }
        try {
            return std::stof(s);
        } catch (...) {
            return -1.0f;
        }
    }

    [[nodiscard]] static float parseFloatSubstring(std::string_view s) noexcept
    {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) {
            s.remove_prefix(1U);
        }
        if (s.empty()) {
            return -1.0f;
        }
        try {
            return std::stof(std::string(s));
        } catch (...) {
            return -1.0f;
        }
    }
};

} // namespace gnuradio4::rake::detail

#endif
