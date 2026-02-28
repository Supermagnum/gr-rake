/*
 * Copyright 2024
 * Multipath channel test suite: validates RAKE behavior across delay spread,
 * number of paths, power profile, and Doppler. Uses synthetic channel model.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "multipath_channel_test_helper.h"
#include <gnuradio/rake_receiver/rake_receiver_cc.h>
#include <gnuradio/sync_block.h>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <vector>

namespace gr {
namespace rake_receiver {
namespace test {

using gr::rake_receiver::rake_receiver_cc;

static constexpr int PATTERN_LEN = 32;

static void run_multipath_scenario(const char* name,
                                  const std::vector<int>& delays,
                                  const std::vector<float>& gains,
                                  const PathSpec* path_specs,
                                  size_t num_paths,
                                  float doppler_rad = 0.0f)
{
    BOOST_TEST_CHECKPOINT(name);
    std::vector<gr_complex> pattern(PATTERN_LEN);
    make_pattern_sinusoid(pattern.data(), PATTERN_LEN);

    auto rake = rake_receiver_cc::make(
        static_cast<int>(delays.size()), delays, gains, PATTERN_LEN);
    BOOST_REQUIRE(rake != nullptr);
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 64;
    size_t in_len = h + chunk;

    std::vector<PathSpec> specs(num_paths);
    for (size_t p = 0; p < num_paths; p++) {
        specs[p] = path_specs[p];
        specs[p].doppler_rad_per_sample = doppler_rad;
    }

    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    generate_multipath_channel(
        in_buf.data(), in_len, pattern.data(), PATTERN_LEN, specs.data(), num_paths);

    gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
    gr_vector_const_void_star inp;
    gr_vector_void_star out;
    inp.push_back(in_buf.data());
    out.push_back(out_buf.data());
    int ret = sync->work(chunk, inp, out);

    BOOST_REQUIRE_MESSAGE(ret == chunk, name << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_finite(out_buf.data(), chunk), name << ": output must be finite");
    float pwr = output_power(out_buf.data(), chunk);
    BOOST_CHECK_MESSAGE(pwr >= 0.0f && std::isfinite(pwr), name << ": power must be finite and non-negative");
}

BOOST_AUTO_TEST_CASE(multipath_delay_spread_short)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 5, 0.8f, 0.5f, 0.0f } };
    std::vector<int> delays = { 0, 5 };
    std::vector<float> gains = { 1.0f, 0.8f };
    run_multipath_scenario("delay_spread_short", delays, gains, paths, 2);
}

BOOST_AUTO_TEST_CASE(multipath_delay_spread_medium)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 10, 0.7f, 0.0f, 0.0f }, { 20, 0.5f, 1.0f, 0.0f } };
    std::vector<int> delays = { 0, 10, 20 };
    std::vector<float> gains = { 1.0f, 0.7f, 0.5f };
    run_multipath_scenario("delay_spread_medium", delays, gains, paths, 3);
}

BOOST_AUTO_TEST_CASE(multipath_delay_spread_long)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.0f },
        { 20, 0.6f, 0.2f, 0.0f },
        { 40, 0.4f, 0.5f, 0.0f },
        { 60, 0.3f, 1.0f, 0.0f },
    };
    std::vector<int> delays = { 0, 20, 40, 60 };
    std::vector<float> gains = { 1.0f, 0.6f, 0.4f, 0.3f };
    run_multipath_scenario("delay_spread_long", delays, gains, paths, 4);
}

BOOST_AUTO_TEST_CASE(multipath_two_paths)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 8, 0.8f, 0.0f, 0.0f } };
    std::vector<int> delays = { 0, 8 };
    std::vector<float> gains = { 1.0f, 0.8f };
    run_multipath_scenario("two_paths", delays, gains, paths, 2);
}

BOOST_AUTO_TEST_CASE(multipath_five_paths)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.0f },
        { 8, 0.85f, 0.1f, 0.0f },
        { 16, 0.7f, 0.2f, 0.0f },
        { 24, 0.55f, 0.3f, 0.0f },
        { 32, 0.4f, 0.4f, 0.0f },
    };
    std::vector<int> delays = { 0, 8, 16, 24, 32 };
    std::vector<float> gains = { 1.0f, 0.85f, 0.7f, 0.55f, 0.4f };
    run_multipath_scenario("five_paths", delays, gains, paths, 5);
}

BOOST_AUTO_TEST_CASE(multipath_power_profile_equal)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.0f },
        { 10, 1.0f, 0.5f, 0.0f },
        { 20, 1.0f, 1.0f, 0.0f },
    };
    std::vector<int> delays = { 0, 10, 20 };
    std::vector<float> gains = { 1.0f, 1.0f, 1.0f };
    run_multipath_scenario("power_equal", delays, gains, paths, 3);
}

BOOST_AUTO_TEST_CASE(multipath_power_profile_dominant)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.0f },
        { 8, 0.3f, 0.0f, 0.0f },
        { 16, 0.2f, 0.5f, 0.0f },
    };
    std::vector<int> delays = { 0, 8, 16 };
    std::vector<float> gains = { 1.0f, 0.3f, 0.2f };
    run_multipath_scenario("power_dominant", delays, gains, paths, 3);
}

BOOST_AUTO_TEST_CASE(multipath_power_profile_exponential_decay)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.0f },
        { 8, 0.6f, 0.0f, 0.0f },
        { 16, 0.36f, 0.0f, 0.0f },
        { 24, 0.22f, 0.0f, 0.0f },
    };
    std::vector<int> delays = { 0, 8, 16, 24 };
    std::vector<float> gains = { 1.0f, 0.6f, 0.36f, 0.22f };
    run_multipath_scenario("power_exponential_decay", delays, gains, paths, 4);
}

BOOST_AUTO_TEST_CASE(multipath_doppler_none)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 10, 0.8f, 0.0f, 0.0f } };
    std::vector<int> delays = { 0, 10 };
    std::vector<float> gains = { 1.0f, 0.8f };
    run_multipath_scenario("doppler_none", delays, gains, paths, 2, 0.0f);
}

BOOST_AUTO_TEST_CASE(multipath_doppler_slow)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 10, 0.8f, 0.0f, 0.0f } };
    std::vector<int> delays = { 0, 10 };
    std::vector<float> gains = { 1.0f, 0.8f };
    run_multipath_scenario("doppler_slow", delays, gains, paths, 2, 0.01f);
}

BOOST_AUTO_TEST_CASE(multipath_doppler_fast)
{
    PathSpec paths[] = { { 0, 1.0f, 0.0f, 0.0f }, { 10, 0.8f, 0.0f, 0.0f } };
    std::vector<int> delays = { 0, 10 };
    std::vector<float> gains = { 1.0f, 0.8f };
    run_multipath_scenario("doppler_fast", delays, gains, paths, 2, 0.05f);
}

BOOST_AUTO_TEST_CASE(multipath_combined_doppler_multi_path)
{
    PathSpec paths[] = {
        { 0, 1.0f, 0.0f, 0.02f },
        { 12, 0.6f, 0.3f, 0.02f },
        { 24, 0.35f, 0.6f, 0.02f },
    };
    std::vector<int> delays = { 0, 12, 24 };
    std::vector<float> gains = { 1.0f, 0.6f, 0.35f };
    run_multipath_scenario("combined_doppler_multipath", delays, gains, paths, 3, 0.02f);
}

} // namespace test
} // namespace rake_receiver
} // namespace gr
