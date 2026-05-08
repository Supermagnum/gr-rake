// SPDX-License-Identifier: GPL-3.0-or-later
#include <boost/ut.hpp>

#include <gnuradio-4.0/LifeCycle.hpp>
#include <gnuradio-4.0/Sequence.hpp>
#include <gnuradio-4.0/rake/RakeReceiverCc.hpp>

#include <cmath>
#include <complex>

using namespace boost::ut;

using gnuradio4::rake::RakeReceiverCc;

namespace {

constexpr bool Near(float actual, float expected, float tol = 0.005f) { return std::abs(actual - expected) <= tol; }

} // namespace

const suite RakeReceiverCcTests = [] {
    "construct valid finger counts 1 through 5"_test = [] {
        for (int nf = 1; nf <= 5; ++nf) {
            RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                   {"num_fingers", nf},
                                                   {"delays", RakeReceiverCc::defaultDelaysForFingers(nf)},
                                                   {"gains", RakeReceiverCc::defaultGainsForFingers(nf)},
                                                   {"pattern_length", 8}});
            block.init(std::make_shared<gr::Sequence>());
            block.start();
            expect(block.configurationOk()) << nf;
            expect(block.state() != gr::lifecycle::State::REQUESTED_STOP);
        }
    };

    "invalid finger count triggers requestStop"_test = [] {
        {
            RakeReceiverCc block(gr::property_map{{"name", std::string("rake0")}});
            block.num_fingers.value       = 0;
            block.delays.value.clear();
            block.gains.value.clear();
            block.pattern_length.value    = 4;
            block.init(std::make_shared<gr::Sequence>());
            block.start();
            expect(block.state() == gr::lifecycle::State::REQUESTED_STOP);
        }
        {
            RakeReceiverCc block(gr::property_map{{"name", std::string("rake6")}});
            block.num_fingers.value       = 6;
            block.delays.value            = std::vector<int>(6U, 0);
            block.gains.value             = std::vector<float>(6U, 1.f);
            block.pattern_length.value    = 4;
            block.init(std::make_shared<gr::Sequence>());
            block.start();
            expect(block.state() == gr::lifecycle::State::REQUESTED_STOP);
        }
    };

    "setDelays wrong size rejects cleanly"_test = [] {
        RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                 {"num_fingers", 2},
                                                 {"delays", std::vector<int>{0, 0}},
                                                 {"gains", std::vector<float>{1.f, 1.f}},
                                                 {"pattern_length", 4}});
        block.init(std::make_shared<gr::Sequence>());
        block.start();
        expect(block.state() != gr::lifecycle::State::REQUESTED_STOP);
        static_cast<void>(block.setDelays({1}));
        expect(block.state() == gr::lifecycle::State::REQUESTED_STOP);
    };

    "setGains wrong size rejects cleanly"_test = [] {
        RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                 {"num_fingers", 2},
                                                 {"delays", std::vector<int>{0, 0}},
                                                 {"gains", std::vector<float>{1.f, 1.f}},
                                                 {"pattern_length", 4}});
        block.init(std::make_shared<gr::Sequence>());
        block.start();
        expect(block.state() != gr::lifecycle::State::REQUESTED_STOP);
        static_cast<void>(block.setGains({2.f}));
        expect(block.state() == gr::lifecycle::State::REQUESTED_STOP);
    };

    "processBulk identity pattern single finger"_test = [] {
        RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                 {"num_fingers", 1},
                                                 {"delays", std::vector<int>{0}},
                                                 {"gains", std::vector<float>{1.f}},
                                                 {"pattern_length", 1}});
        block.init(std::make_shared<gr::Sequence>());
        block.start();
        static_cast<void>(block.setPattern({std::complex<float>{1.f, 0.f}}));

        std::vector<std::complex<float>> in(256);
        std::vector<std::complex<float>> tmp(256);
        std::vector<std::complex<float>> out(256);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = std::complex<float>{static_cast<float>(i % 31 - 15), static_cast<float>(i % 7)};
        }
        static_cast<void>(block.processBulk(std::span<const std::complex<float>>(in), std::span<std::complex<float>>(tmp)));
        static_cast<void>(block.processBulk(std::span<const std::complex<float>>(in), std::span<std::complex<float>>(out)));
        for (std::size_t i = 64; i < out.size(); ++i) {
            expect(Near(out[i].real(), in[i].real(), 2e-4f));
            expect(Near(out[i].imag(), in[i].imag(), 2e-4f));
        }
    };

    "adaptive stationary vs high-speed parameters"_test = [] {
        RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                 {"num_fingers", 2},
                                                 {"delays", std::vector<int>{0, 0}},
                                                 {"gains", std::vector<float>{1.f, 1.f}},
                                                 {"pattern_length", 4}});
        block.init(std::make_shared<gr::Sequence>());
        block.start();

        block.setAdaptiveMode(true);
        block.path_search_rate.value    = 999.f;
        block.tracking_bandwidth.value  = 999.f;
        block.reassignment_period.value = 999.f;

        block.setGpsSpeed(0.f);
        expect(Near(block.path_search_rate.value, 5.f));
        expect(Near(block.tracking_bandwidth.value, 50.f));
        expect(Near(block.reassignment_period.value, 2.f));

        block.setGpsSpeed(100.f);
        const float alpha    = (100.f - 60.f) / (120.f - 60.f);
        const float expectPsr = 20.f + alpha * (50.f - 20.f);
        const float expectBw  = 120.f + alpha * (200.f - 120.f);
        const float expectRep = 1.f + alpha * (0.5f - 1.f);
        expect(Near(block.path_search_rate.value, expectPsr));
        expect(Near(block.tracking_bandwidth.value, expectBw));
        expect(Near(block.reassignment_period.value, expectRep));
    };

    "adaptive interpolate between stationary and pedestrian at 10 kmh"_test = [] {
        RakeReceiverCc block(gr::property_map{{"name", std::string("rake")},
                                                 {"num_fingers", 2},
                                                 {"delays", std::vector<int>{0, 0}},
                                                 {"gains", std::vector<float>{1.f, 1.f}},
                                                 {"pattern_length", 4}});
        block.init(std::make_shared<gr::Sequence>());
        block.start();
        block.setAdaptiveMode(true);
        block.setGpsSpeed(10.f);
        const float alpha      = (10.f - 5.f) / (15.f - 5.f);
        const float expectPsr  = 5.f + alpha * (10.f - 5.f);
        const float expectBw   = 50.f + alpha * (100.f - 50.f);
        const float expectRepr = 2.f + alpha * (1.f - 2.f);
        expect(Near(block.path_search_rate.value, expectPsr));
        expect(Near(block.tracking_bandwidth.value, expectBw));
        expect(Near(block.reassignment_period.value, expectRepr));
    };
};

int main() { return boost::ut::cfg<boost::ut::override>.run(); }
