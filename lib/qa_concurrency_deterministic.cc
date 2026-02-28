/*
 * Copyright 2024
 * Deterministic concurrency test suite: barrier-coordinated worker vs reconfig.
 * Run with TSan; all scenarios must pass with zero TSan reports.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "concurrency_test_sync_barrier.h"
#include "concurrency_test_multipath.h"
#include <gnuradio/rake_receiver/rake_receiver_cc.h>
#include <gnuradio/sync_block.h>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <complex>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace gr {
namespace rake_receiver {
namespace test {

using gr::rake_receiver::rake_receiver_cc;

static constexpr int BASE_PERIOD = 16;
static constexpr float BASE_AMP = 0.5f;
static const EchoSpec ECHOES[] = {
    { 8, 0.3f, 0.0f },
    { 16, 0.2f, 1.0f },
    { 24, 0.1f, 2.0f },
};
static constexpr size_t NUM_ECHOES = 3;

static void fill_multipath(gr_complex* out, size_t len, unsigned call_index = 0)
{
    generate_multipath(out, len, BASE_AMP, BASE_PERIOD, ECHOES, NUM_ECHOES, call_index * 32);
}

static bool output_valid(const gr_complex* out, int n)
{
    for (int i = 0; i < n; i++) {
        float r = std::real(out[i]);
        float im = std::imag(out[i]);
        if (std::isnan(r) || std::isnan(im) || std::isinf(r) || std::isinf(im))
            return false;
    }
    return true;
}

static rake_receiver_cc::sptr make_block_4_fingers()
{
    std::vector<int> delays = { 0, 8, 16, 24 };
    std::vector<float> gains = { 1.0f, 0.8f, 0.6f, 0.4f };
    return rake_receiver_cc::make(4, delays, gains, 32);
}

BOOST_AUTO_TEST_CASE(scenario_one_finger_count_change_at_work_entry)
{
    const char* scenario = "one_finger_count_change_at_work_entry";
    rake_receiver_cc::sptr rake = make_block_4_fingers();
    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    int worker_result = -1;
    std::thread worker([&]() {
        barrier.arrive_and_wait();
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(16.0f);
    });
    worker.join();
    reconfig.join();

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_two_finger_count_change_mid_correlation)
{
    const char* scenario = "two_finger_count_change_mid_correlation";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(16.0f);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_three_delay_vector_replacement_during_work)
{
    const char* scenario = "three_delay_vector_replacement_during_work";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::vector<int> new_delays = { 2, 10, 18, 26 };
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_delays(new_delays);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_four_gain_vector_replacement_during_work)
{
    const char* scenario = "four_gain_vector_replacement_during_work";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::vector<float> new_gains = { 0.9f, 0.7f, 0.5f, 0.3f };
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gains(new_gains);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_five_pattern_replacement_mid_correlation)
{
    const char* scenario = "five_pattern_replacement_mid_correlation";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::vector<gr_complex> new_pattern(32);
    for (size_t i = 0; i < new_pattern.size(); i++)
        new_pattern[i] = gr_complex(std::cos(0.1f * i), std::sin(0.1f * i));

    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_pattern(new_pattern);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_six_rapid_category_boundary_toggling)
{
    const char* scenario = "six_rapid_category_boundary_toggling";
    rake_receiver_cc::sptr rake = make_block_4_fingers();
    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 64;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);

    constexpr int num_transitions = 10;
    SyncBarrier barrier(2);
    int work_count = 0;
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        for (int t = 0; t < num_transitions; t++) {
            barrier.arrive_and_wait();
            fill_multipath(in_buf.data(), in_len, static_cast<unsigned>(work_count));
            int n = sync->work(chunk, inp, out);
            if (n > 0)
                BOOST_CHECK(output_valid(out_buf.data(), n));
            work_count++;
        }
    });
    std::thread reconfig([&]() {
        for (int t = 0; t < num_transitions; t++) {
            barrier.arrive_and_wait();
            rake->set_gps_speed(14.0f);
            rake->set_gps_speed(16.0f);
        }
    });
    worker.join();
    reconfig.join();

    BOOST_REQUIRE_MESSAGE(rake->num_fingers() >= 1 && rake->num_fingers() <= 5,
                          scenario << ": finger count must remain valid");
}

BOOST_AUTO_TEST_CASE(scenario_seven_speed_update_during_reassignment)
{
    const char* scenario = "seven_speed_update_during_reassignment";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(14.0f);
        rake->set_gps_speed(16.0f);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(rake->num_fingers() >= 1 && rake->num_fingers() <= 5,
                          scenario << ": finger count must remain valid");
}

BOOST_AUTO_TEST_CASE(scenario_eight_manual_set_delays_after_set_gps_speed)
{
    const char* scenario = "eight_manual_set_delays_after_set_gps_speed";
    rake_receiver_cc::sptr rake = make_block_4_fingers();
    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    std::vector<gr_complex> out_buf(chunk);
    fill_multipath(in_buf.data(), in_len, 0);

    SyncBarrier barrier(2);
    std::vector<int> manual_delays = { 1, 9, 17, 25 };

    int worker_result = -1;
    std::thread worker([&]() {
        barrier.arrive_and_wait();
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(50.0f);
        rake->set_delays(manual_delays);
    });
    worker.join();
    reconfig.join();

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
}

BOOST_AUTO_TEST_CASE(scenario_nine_nan_inf_samples_during_reconfig)
{
    const char* scenario = "nine_nan_inf_samples_during_reconfig";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    fill_multipath(in_buf.data(), in_len, 0);
    in_buf[10] = gr_complex(std::numeric_limits<float>::quiet_NaN(), 0.0f);
    in_buf[50] = gr_complex(std::numeric_limits<float>::infinity(), 0.0f);
    in_buf[90] = gr_complex(0.0f, std::numeric_limits<float>::quiet_NaN());

    std::vector<gr_complex> out_buf(chunk);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(20.0f);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must complete without crash");
    BOOST_REQUIRE_MESSAGE(rake->num_fingers() >= 1 && rake->num_fingers() <= 5,
                          scenario << ": shared state must remain valid");
}

BOOST_AUTO_TEST_CASE(scenario_ten_loss_of_lock_transition_during_reconfig)
{
    const char* scenario = "ten_loss_of_lock_transition_during_reconfig";
    rake_receiver_cc::sptr rake = make_block_4_fingers();

    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(32, gr_complex(1.0f, 0.0f));
    rake->set_pattern(pattern);

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr int chunk = 128;
    size_t in_len = h + chunk;
    std::vector<gr_complex> in_buf(in_len);
    fill_multipath(in_buf.data(), in_len, 0);
    for (size_t i = chunk / 2; i < in_len; i++)
        in_buf[i] = gr_complex(0.0f, 0.0f);

    std::vector<gr_complex> out_buf(chunk);

    SyncBarrier barrier(2);
    rake->set_test_barrier_callback([&barrier]() { barrier.arrive_and_wait(); });

    int worker_result = -1;
    std::thread worker([&]() {
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star inp;
        gr_vector_void_star out;
        inp.push_back(in_buf.data());
        out.push_back(out_buf.data());
        worker_result = sync->work(chunk, inp, out);
    });
    std::thread reconfig([&]() {
        barrier.arrive_and_wait();
        rake->set_gps_speed(30.0f);
    });
    worker.join();
    reconfig.join();
    rake->set_test_barrier_callback(nullptr);

    BOOST_REQUIRE_MESSAGE(worker_result == chunk, scenario << ": work() must return " << chunk);
    BOOST_REQUIRE_MESSAGE(output_valid(out_buf.data(), chunk), scenario << ": output must be finite");
    BOOST_REQUIRE_MESSAGE(rake->num_fingers() >= 1 && rake->num_fingers() <= 5,
                          scenario << ": finger assignment must remain valid");
}

} // namespace test
} // namespace rake_receiver
} // namespace gr
