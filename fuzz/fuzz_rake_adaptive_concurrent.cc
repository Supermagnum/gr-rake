/*
 * Copyright 2024
 *
 * Concurrent harness: work() loop in one thread, set_gps_speed/set_delays/
 * set_gains in another. Targets race between processing and reconfiguration.
 *
 * Build with -fsanitize=thread (TSan) for data-race detection. With ASan
 * alone, may still catch use-after-free from races.
 */

#include <gnuradio/rake_receiver/rake_receiver_cc.h>
#include <gnuradio/sync_block.h>
#include <gnuradio/block.h>
#include <gnuradio/gr_complex.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>
#include <thread>
#include <atomic>

namespace {
constexpr float PI = 3.14159265358979323846f;

void generate_multipath(gr_complex* out, size_t len, unsigned round)
{
    float base_amp = 0.5f;
    int period = 16;
    for (size_t i = 0; i < len; i++) {
        float phase = 2.0f * PI * static_cast<float>(i + round * 50) / period;
        out[i] = gr_complex(base_amp * std::cos(phase), base_amp * std::sin(phase));
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 16) {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);

    std::vector<int> delays = {0, 8, 16};
    std::vector<float> gains = {1.0f, 0.8f, 0.6f};
    gr::rake_receiver::rake_receiver_cc::sptr rake;
    try {
        rake = gr::rake_receiver::rake_receiver_cc::make(
            3, delays, gains, 16);
    } catch (...) {
        return 0;
    }
    if (!rake) {
        return 0;
    }

    rake->set_adaptive_mode(true);
    std::vector<gr_complex> pattern(16, gr_complex(1.0f, 0.0f));
    try {
        rake->set_pattern(pattern);
    } catch (...) {
        return 0;
    }

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr size_t chunk = 64;
    size_t in_len = h + chunk;

    std::atomic<bool> stop{false};
    std::atomic<int> work_count{0};

    auto work_thread = [&]() {
        std::vector<gr_complex> in_buf(in_len);
        std::vector<gr_complex> out_buf(chunk);
        gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
        gr_vector_const_void_star input_items;
        gr_vector_void_star output_items;
        input_items.push_back(in_buf.data());
        output_items.push_back(out_buf.data());

        while (!stop.load(std::memory_order_relaxed)) {
            generate_multipath(in_buf.data(), in_len, work_count.load(std::memory_order_relaxed));
            (void)sync->work(static_cast<int>(chunk), input_items, output_items);
            work_count.fetch_add(1, std::memory_order_relaxed);
        }
    };

    std::thread worker(work_thread);

    int num_reconfigs = fdp.ConsumeIntegralInRange<int>(8, 64);
    for (int i = 0; i < num_reconfigs && fdp.remaining_bytes() >= 4; i++) {
        int action = fdp.ConsumeIntegralInRange<int>(0, 2);

        if (action == 0) {
            float speed = fdp.ConsumeFloatingPointInRange<float>(0.0f, 200.0f);
            rake->set_gps_speed(speed);
        } else if (action == 1) {
            std::vector<int> nd = {fdp.ConsumeIntegralInRange<int>(0, 32),
                                   fdp.ConsumeIntegralInRange<int>(0, 32),
                                   fdp.ConsumeIntegralInRange<int>(0, 32)};
            try {
                rake->set_delays(nd);
            } catch (...) {
            }
        } else {
            std::vector<float> ng = {fdp.ConsumeFloatingPointInRange<float>(0.0f, 2.0f),
                                    fdp.ConsumeFloatingPointInRange<float>(0.0f, 2.0f),
                                    fdp.ConsumeFloatingPointInRange<float>(0.0f, 2.0f)};
            try {
                rake->set_gains(ng);
            } catch (...) {
            }
        }
    }

    stop.store(true, std::memory_order_relaxed);
    worker.join();

    return 0;
}
