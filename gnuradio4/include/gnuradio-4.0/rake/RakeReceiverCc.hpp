// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef GNURADIO4_RAKE_RAKE_RECEIVER_CC_HPP
#define GNURADIO4_RAKE_RAKE_RECEIVER_CC_HPP

#include <gnuradio-4.0/Block.hpp>
#include <gnuradio-4.0/BlockRegistry.hpp>
#include <gnuradio-4.0/Message.hpp>
#include <gnuradio-4.0/Port.hpp>
#include <gnuradio-4.0/Value.hpp>
#include <gnuradio-4.0/annotated.hpp>
#include <gnuradio-4.0/meta/utils.hpp>
#include <gnuradio-4.0/rake/detail/GpsParser.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gnuradio4::rake {

using RakeReceiverGpsInPort =
    gr::Port<gr::Message, gr::PortType::MESSAGE, gr::PortDirection::INPUT, gr::DefaultMessageBuffer, gr::Async>;

GR_REGISTER_BLOCK(gnuradio4::rake::RakeReceiverCc)

struct RakeReceiverCc : gr::Block<RakeReceiverCc, gr::NoTagPropagation> {
    using Description = gr::Doc<"RAKE combiner: per-finger delayed correlation with a reference pattern and optional GPS-speed adaptation.">;

    gr::PortIn<std::complex<float>>  in{};
    gr::PortOut<std::complex<float>> out{};
    RakeReceiverGpsInPort            gps_in{};

    gr::Annotated<int, "num_fingers", gr::Visible, gr::Doc<"RAKE fingers (1 to 5).">> num_fingers{4};
    gr::Annotated<std::vector<int>, "delays", gr::Visible, gr::Doc<"Per-finger delay in samples.">> delays{};
    gr::Annotated<std::vector<float>, "gains", gr::Visible, gr::Doc<"Per-finger combining gain (real).">> gains{};
    gr::Annotated<int, "pattern_length", gr::Visible, gr::Doc<"Correlation pattern length.">> pattern_length{42};
    gr::Annotated<bool, "adaptive_mode", gr::Visible, gr::Doc<"Enable GPS-speed-based parameter adaptation.">> adaptive_mode{false};
    gr::Annotated<float, "gps_speed", gr::Visible, gr::Doc<"GPS speed km/h (-1 disables speed-driven adaptation input).">> gps_speed{-1.0f};
    gr::Annotated<float, "path_search_rate", gr::Visible, gr::Doc<"Multipath search rate in Hz (adapted when applicable).">> path_search_rate{20.0f};
    gr::Annotated<float, "tracking_bandwidth", gr::Visible, gr::Doc<"Tracking loop bandwidth Hz.">> tracking_bandwidth{120.0f};
    gr::Annotated<float, "path_detection_threshold", gr::Visible, gr::Doc<"Path detection fraction of peak correlation.">> path_detection_threshold{0.5f};
    gr::Annotated<float, "lock_threshold", gr::Visible, gr::Doc<"Correlation lock threshold magnitude.">> lock_threshold{0.7f};
    gr::Annotated<float, "reassignment_period", gr::Visible, gr::Doc<"Path reassignment period seconds.">> reassignment_period{1.0f};
    gr::Annotated<std::string, "gps_source", gr::Visible, gr::Doc<"none, serial, or gpsd.">> gps_source{"none"};
    gr::Annotated<std::string, "serial_device", gr::Visible> serial_device{"/dev/ttyUSB0"};
    gr::Annotated<int, "serial_baud_rate", gr::Visible> serial_baud_rate{4800};
    gr::Annotated<std::string, "gpsd_host", gr::Visible> gpsd_host{"localhost"};
    gr::Annotated<int, "gpsd_port", gr::Visible> gpsd_port{2947};

    GR_MAKE_REFLECTABLE(RakeReceiverCc, in, out, gps_in, num_fingers, delays, gains, pattern_length, adaptive_mode,
                        gps_speed, path_search_rate, tracking_bandwidth, path_detection_threshold, lock_threshold,
                        reassignment_period, gps_source, serial_device, serial_baud_rate, gpsd_host, gpsd_port);

    std::vector<std::complex<float>> _pattern{};
    std::vector<std::complex<float>> _carry{};

private:
    [[nodiscard]] static gr::property_map::key_type gpsPayloadKey()
    {
        return gr::convert_string_domain(std::string_view("gps_payload"));
    }

    [[nodiscard]] static std::optional<std::string> extractStringPayload(const gr::property_map& body)
    {
        auto tryVal = [](const gr::pmt::Value& v) -> std::optional<std::string> {
            if (const auto* ps = v.template get_if<std::pmr::string>()) {
                return std::string(ps->begin(), ps->end());
            }
            if (const auto* ten = v.template get_if<gr::Tensor<std::uint8_t>>()) {
                if (ten->size() == 0UZ) return std::nullopt;
                return std::string(reinterpret_cast<const char*>(ten->data()), ten->size());
            }
            return std::nullopt;
        };
        if (const auto it = body.find(gpsPayloadKey()); it != body.end()) {
            if (auto ext = tryVal(it->second)) return ext;
        }
        for (const auto& [k, v] : body) {
            (void)k;
            if (auto ext = tryVal(v)) return ext;
        }
        return std::nullopt;
    }

public:
    [[nodiscard]] static std::vector<int> defaultDelaysForFingers(int nf)
    {
        nf = std::max(1, nf);
        return std::vector<int>(static_cast<std::size_t>(nf), 0);
    }

    [[nodiscard]] static std::vector<float> defaultGainsForFingers(int nf)
    {
        nf = std::max(1, nf);
        return std::vector<float>(static_cast<std::size_t>(nf), 1.0f);
    }

    [[nodiscard]] bool configurationOk() const noexcept
    {
        if (num_fingers.value < 1 || num_fingers.value > 5) return false;
        if (static_cast<int>(delays.value.size()) != num_fingers.value) return false;
        if (static_cast<int>(gains.value.size()) != num_fingers.value) return false;
        if (pattern_length.value < 1 || static_cast<int>(_pattern.size()) != pattern_length.value) return false;
        return true;
    }

    void start()
    {
        initialisePatternIfNeeded();
        resizeCarryStorage();
        if (!configurationOk()) this->requestStop();
    }

    void reset()
    {
        std::ranges::fill(_carry, std::complex<float>{0.f, 0.f});
    }

    void settingsChanged(const gr::property_map&, const gr::property_map& newSettings)
    {
        if (newSettings.contains("pattern_length") || newSettings.contains("num_fingers")) {
            initialisePatternIfNeeded();
            resizeCarryStorage();
        }
        if (newSettings.contains("delays") || newSettings.contains("gains")) resizeCarryStorage();
        if (newSettings.contains("adaptive_mode") || newSettings.contains("gps_speed")) refreshAdaptiveParameters();
    }

    [[nodiscard]] bool setDelays(const std::vector<int>& v)
    {
        if (static_cast<int>(v.size()) != num_fingers.value) {
            this->requestStop();
            return false;
        }
        delays.value = v;
        resizeCarryStorage();
        return true;
    }

    [[nodiscard]] bool setGains(const std::vector<float>& v)
    {
        if (static_cast<int>(v.size()) != num_fingers.value) {
            this->requestStop();
            return false;
        }
        gains.value = v;
        return true;
    }

    [[nodiscard]] bool setPattern(const std::vector<std::complex<float>>& pat)
    {
        if (static_cast<int>(pat.size()) != pattern_length.value) {
            this->requestStop();
            return false;
        }
        _pattern = pat;
        return true;
    }

    void setGpsSpeed(float speedKmh)
    {
        gps_speed.value = speedKmh;
        refreshAdaptiveParameters();
    }

    void setAdaptiveMode(bool on)
    {
        adaptive_mode.value = on;
        refreshAdaptiveParameters();
    }

    [[nodiscard]] bool parseGpsData(std::string_view s)
    {
        const float sp = detail::GpsParser::parseGpsSpeed(s);
        if (sp < 0.f) return false;
        setGpsSpeed(sp);
        return true;
    }

    [[nodiscard]] bool parseNmea0183(std::string_view s)
    {
        const float sp = detail::GpsParser::parseNmea0183Speed(s);
        if (sp < 0.f) return false;
        setGpsSpeed(sp);
        return true;
    }

    [[nodiscard]] bool parseGpsd(std::string_view s)
    {
        const float sp = detail::GpsParser::parseGpsdSpeed(s);
        if (sp < 0.f) return false;
        setGpsSpeed(sp);
        return true;
    }

    void processMessages(RakeReceiverGpsInPort& port, std::span<const gr::Message> messages)
    {
        if (std::addressof(port) != std::addressof(gps_in)) return;
        for (const gr::Message& m : messages) {
            if (!m.data.has_value()) continue;
            const auto payload = extractStringPayload(m.data.value());
            if (!payload.has_value()) continue;
            static_cast<void>(parseGpsData(std::string_view(*payload)));
        }
    }

    [[nodiscard]] gr::work::Status processBulk(std::span<const std::complex<float>> input, std::span<std::complex<float>> output)
    {
        if (!configurationOk()) return gr::work::Status::ERROR;
        const int         nf          = num_fingers.value;
        const int         pl          = pattern_length.value;
        const int         md          = maxDelaySamples();
        const std::size_t carryTarget = static_cast<std::size_t>(md + pl + 1);
        if (_carry.size() != carryTarget) resizeCarryStorage();

        std::vector<std::complex<float>> concat(_carry.size() + input.size());
        std::copy(_carry.begin(), _carry.end(), concat.begin());
        std::copy(input.begin(), input.end(), concat.begin() + static_cast<std::ptrdiff_t>(_carry.size()));
        const std::size_t histSize       = concat.size();
        const std::size_t prefixSamples = concat.size() - input.size();

        for (std::size_t i = 0; i < output.size(); ++i) {
            std::complex<float> acc{};
            for (int f = 0; f < nf; ++f) {
                const int            d       = delays.value[static_cast<std::size_t>(f)];
                const float          g       = gains.value[static_cast<std::size_t>(f)];
                std::complex<float> fing{};
                if (prefixSamples + i + static_cast<std::size_t>(d) + static_cast<std::size_t>(pl) <= histSize) [[likely]] {
                    for (int j = 0; j < pl; ++j) {
                        const std::complex<float> sample = concat[prefixSamples + i + static_cast<std::size_t>(d + j)];
                        fing += sample * std::conj(_pattern[static_cast<std::size_t>(j)]);
                    }
                }
                acc += g * fing;
            }
            output[i] = acc;
        }
        if (histSize >= carryTarget) {
            const std::size_t st = histSize - carryTarget;
            _carry.assign(concat.begin() + static_cast<std::ptrdiff_t>(st), concat.end());
        } else {
            _carry = std::move(concat);
        }
        return gr::work::Status::OK;
    }

private:
    void initialisePatternIfNeeded()
    {
        pattern_length.value = std::max(1, pattern_length.value);
        if (static_cast<int>(_pattern.size()) != pattern_length.value)
            _pattern.assign(static_cast<std::size_t>(pattern_length.value), std::complex<float>{1.f, 0.f});
    }

    [[nodiscard]] int maxDelaySamples() const
    {
        if (delays.value.empty()) return 0;
        return *std::ranges::max_element(delays.value);
    }

    void resizeCarryStorage()
    {
        const int md   = maxDelaySamples();
        const int plmx = std::max(1, pattern_length.value);
        _carry.assign(static_cast<std::size_t>(md + plmx + 1), std::complex<float>{0.f, 0.f});
    }

    void refreshAdaptiveParameters()
    {
        if (!adaptive_mode.value || gps_speed.value < 0.f) return;
        applySpeedCategory(gps_speed.value);
    }

    void applySpeedCategory(float speed)
    {
        const float stationaryK = 5.f;
        const float pedestrianK = 15.f;
        const float lowK        = 60.f;
        const float highK       = 120.f;

        struct P {
            float psr{};
            float tbw{};
            float rper{};
        };
        const P st{5.f, 50.f, 2.f};
        const P pd{10.f, 100.f, 1.f};
        const P ls{20.f, 120.f, 1.f};
        const P hs{50.f, 200.f, 0.5f};
        const P vh{100.f, 300.f, 0.25f};

        if (speed <= stationaryK) {
            path_search_rate.value    = st.psr;
            tracking_bandwidth.value  = st.tbw;
            reassignment_period.value = st.rper;
            return;
        }
        if (speed <= pedestrianK) {
            const float alpha = (speed - stationaryK) / (pedestrianK - stationaryK);
            path_search_rate.value    = st.psr + alpha * (pd.psr - st.psr);
            tracking_bandwidth.value  = st.tbw + alpha * (pd.tbw - st.tbw);
            reassignment_period.value = st.rper + alpha * (pd.rper - st.rper);
            return;
        }
        if (speed <= lowK) {
            const float alpha = (speed - pedestrianK) / (lowK - pedestrianK);
            path_search_rate.value    = pd.psr + alpha * (ls.psr - pd.psr);
            tracking_bandwidth.value  = pd.tbw + alpha * (ls.tbw - pd.tbw);
            reassignment_period.value = pd.rper + alpha * (ls.rper - pd.rper);
            return;
        }
        if (speed <= highK) {
            const float alpha = (speed - lowK) / (highK - lowK);
            path_search_rate.value    = ls.psr + alpha * (hs.psr - ls.psr);
            tracking_bandwidth.value  = ls.tbw + alpha * (hs.tbw - ls.tbw);
            reassignment_period.value = ls.rper + alpha * (hs.rper - ls.rper);
            return;
        }
        constexpr float clampHigh = 200.f;
        const float clamped       = std::min(speed, clampHigh);
        float       alpha           = (clamped - highK) / (clampHigh - highK);
        if (alpha > 1.f) alpha = 1.f;
        path_search_rate.value    = hs.psr + alpha * (vh.psr - hs.psr);
        tracking_bandwidth.value  = hs.tbw + alpha * (vh.tbw - hs.tbw);
        reassignment_period.value = hs.rper + alpha * (vh.rper - hs.rper);
    }
};

} // namespace gnuradio4::rake

#endif
