/*
 * Copyright 2024
 *
 * libFuzzer harness for RAKE receiver finger/signal-processing core.
 * Exercises: constructor params, set_delays/set_gains/set_pattern, work().
 *
 * Failure modes targeted:
 * - num_fingers 0 or negative, >5: underallocation, empty loop, UB
 * - delays/gains wrong length: out-of-bounds, invalid_argument
 * - large delays: history buffer sizing
 * - pattern_length vs set_pattern() size mismatch
 * - NaN/Inf in gains or pattern
 * - set_delays/set_gains with wrong-size vectors
 * - nsamples=0 or larger than history
 */

#include <gnuradio/rake_receiver/rake_receiver_cc.h>
#include <gnuradio/sync_block.h>
#include <gnuradio/block.h>
#include <gnuradio/gr_complex.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <cstdint>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <cmath>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 4) {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);

    int num_fingers = fdp.ConsumeIntegralInRange<int>(-1, 10);
    int pattern_length = fdp.ConsumeIntegralInRange<int>(0, 512);

    /* Build delays/gains: impl clamps num_fingers to 5 and requires size match */
    int n = (num_fingers >= 1 && num_fingers <= 5) ? num_fingers : 5;
    std::vector<int> delays;
    std::vector<float> gains;
    for (int i = 0; i < n && fdp.remaining_bytes() >= sizeof(int) + sizeof(float); i++) {
        delays.push_back(fdp.ConsumeIntegral<int>());
        gains.push_back(fdp.ConsumeFloatingPoint<float>());
    }
    if (delays.size() < static_cast<size_t>(n)) {
        while (delays.size() < static_cast<size_t>(n)) {
            delays.push_back(0);
            gains.push_back(1.0f);
        }
    }

    gr::rake_receiver::rake_receiver_cc::sptr rake;
    try {
        rake = gr::rake_receiver::rake_receiver_cc::make(
            num_fingers, delays, gains, pattern_length);
    } catch (const std::invalid_argument&) {
        return 0;
    } catch (const std::length_error&) {
        return 0;
    } catch (const std::exception&) {
        return 0;
    } catch (...) {
        return 0;
    }
    if (!rake) {
        return 0;
    }

    try {
        rake->set_delays(delays);
        rake->set_gains(gains);
    } catch (const std::invalid_argument&) {
        return 0;
    }

    size_t pat_len = fdp.ConsumeIntegralInRange<size_t>(0, 256);
    std::vector<gr_complex> pattern(pat_len);
    for (size_t i = 0; i < pat_len && fdp.remaining_bytes() >= 2 * sizeof(float); i++) {
        float re = fdp.ConsumeFloatingPoint<float>();
        float im = fdp.ConsumeFloatingPoint<float>();
        pattern[i] = gr_complex(re, im);
    }
    if (pat_len > 0) {
        try {
            rake->set_pattern(pattern);
        } catch (const std::invalid_argument&) {
            /* pattern length mismatch */
        }
    }

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    int noutput_items = fdp.ConsumeIntegralInRange<int>(0, 1024);

    size_t in_size = static_cast<size_t>(h) + static_cast<size_t>(std::max(0, noutput_items));
    if (in_size > 1024 * 1024) {
        return 0;
    }

    std::vector<gr_complex> in_buf(in_size);
    for (size_t i = 0; i < in_size && fdp.remaining_bytes() >= 2 * sizeof(float); i++) {
        float re = fdp.ConsumeFloatingPoint<float>();
        float im = fdp.ConsumeFloatingPoint<float>();
        in_buf[i] = gr_complex(re, im);
    }

    std::vector<gr_complex> out_buf(std::max(0, noutput_items), gr_complex(0.0f, 0.0f));

    gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
    gr_vector_const_void_star input_items;
    gr_vector_void_star output_items;
    input_items.push_back(in_buf.data());
    output_items.push_back(out_buf.data());

    (void)sync->work(noutput_items, input_items, output_items);

    return 0;
}
