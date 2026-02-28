/*
 * Copyright 2024
 *
 * Combined harness: GPS speed updates interleaved with finger reconfiguration
 * and work(). Exercises the adaptive-mode coupling and time-varying multipath.
 *
 * Failure modes: race between work() and set_gps_speed/set_delays/set_gains,
 * d_num_fingers changed by adaptive while d_delays size unchanged, stale
 * finger params mid-correlation.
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
#include <stdexcept>

namespace {
constexpr float PI = 3.14159265358979323846f;

/* Generate multipath signal: base tone + echoes with evolving params. */
void generate_multipath(gr_complex* out,
                       size_t len,
                       unsigned history,
                       FuzzedDataProvider& fdp,
                       unsigned round)
{
    float base_amp = 0.5f + 0.5f * fdp.ConsumeProbability<float>();
    int base_period = 8 + (fdp.ConsumeIntegralInRange<int>(0, 40) % 32);
    if (base_period < 4)
        base_period = 4;

    int d1 = fdp.ConsumeIntegralInRange<int>(0, 64);
    int d2 = fdp.ConsumeIntegralInRange<int>(0, 128);
    float a1 = 0.3f * fdp.ConsumeProbability<float>();
    float a2 = 0.2f * fdp.ConsumeProbability<float>();
    float phi1 = 2.0f * PI * fdp.ConsumeProbability<float>();
    float phi2 = 2.0f * PI * fdp.ConsumeProbability<float>();

    for (size_t i = 0; i < len; i++) {
        float phase = 2.0f * PI * static_cast<float>(i + round * 100) /
                      static_cast<float>(base_period);
        std::complex<float> s(base_amp * std::cos(phase), base_amp * std::sin(phase));

        if (i >= static_cast<size_t>(d1)) {
            float p1 = 2.0f * PI * static_cast<float>(i - d1 + round * 100) /
                       static_cast<float>(base_period);
            s += std::complex<float>(a1 * std::cos(p1 + phi1), a1 * std::sin(p1 + phi1));
        }
        if (i >= static_cast<size_t>(d2)) {
            float p2 = 2.0f * PI * static_cast<float>(i - d2 + round * 100) /
                       static_cast<float>(base_period);
            s += std::complex<float>(a2 * std::cos(p2 + phi2), a2 * std::sin(p2 + phi2));
        }

        out[i] = gr_complex(s.real(), s.imag());
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 8) {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);

    int num_fingers = fdp.ConsumeIntegralInRange<int>(2, 4);
    int pattern_length = fdp.ConsumeIntegralInRange<int>(8, 64);
    std::vector<int> delays(static_cast<size_t>(num_fingers));
    std::vector<float> gains(static_cast<size_t>(num_fingers));
    for (int i = 0; i < num_fingers; i++) {
        delays[i] = fdp.ConsumeIntegralInRange<int>(0, 32);
        gains[i] = 0.2f + 0.8f * fdp.ConsumeProbability<float>();
    }

    gr::rake_receiver::rake_receiver_cc::sptr rake;
    try {
        rake = gr::rake_receiver::rake_receiver_cc::make(
            num_fingers, delays, gains, pattern_length);
    } catch (...) {
        return 0;
    }
    if (!rake) {
        return 0;
    }

    rake->set_adaptive_mode(true);
    rake->set_gps_speed(30.0f);

    std::vector<gr_complex> pattern(static_cast<size_t>(pattern_length));
    for (int i = 0; i < pattern_length; i++) {
        float re = fdp.ConsumeProbability<float>();
        float im = fdp.ConsumeProbability<float>();
        pattern[i] = gr_complex(re, im);
    }
    try {
        rake->set_pattern(pattern);
    } catch (...) {
    }

    gr::block* blk = static_cast<gr::block*>(rake.get());
    unsigned h = blk->history();
    constexpr size_t max_in = 4096;
    if (h > max_in) {
        return 0;
    }

    int num_rounds = fdp.ConsumeIntegralInRange<int>(4, 32);

    for (int r = 0; r < num_rounds && fdp.remaining_bytes() >= 2; r++) {
        int action = fdp.ConsumeIntegralInRange<int>(0, 99);

        if (action < 50) {
            int noutput = fdp.ConsumeIntegralInRange<int>(1, 256);
            size_t in_len = static_cast<size_t>(h) + static_cast<size_t>(noutput);
            if (in_len > max_in) {
                noutput = static_cast<int>(max_in) - static_cast<int>(h);
                if (noutput <= 0)
                    continue;
                in_len = static_cast<size_t>(h) + static_cast<size_t>(noutput);
            }

            std::vector<gr_complex> in_buf(in_len);
            generate_multipath(in_buf.data(), in_len, h, fdp, static_cast<unsigned>(r));

            std::vector<gr_complex> out_buf(static_cast<size_t>(noutput), gr_complex(0, 0));

            gr::sync_block* sync = static_cast<gr::sync_block*>(rake.get());
            gr_vector_const_void_star input_items;
            gr_vector_void_star output_items;
            input_items.push_back(in_buf.data());
            output_items.push_back(out_buf.data());

            (void)sync->work(noutput, input_items, output_items);

        } else if (action < 75) {
            float speed = fdp.ConsumeFloatingPointInRange<float>(-1.0f, 200.0f);
            rake->set_gps_speed(speed);

        } else if (action < 88) {
            std::vector<int> new_delays(static_cast<size_t>(num_fingers));
            for (int i = 0; i < num_fingers; i++) {
                new_delays[i] = fdp.ConsumeIntegralInRange<int>(0, 64);
            }
            try {
                rake->set_delays(new_delays);
            } catch (...) {
            }

        } else if (action < 96) {
            std::vector<float> new_gains(static_cast<size_t>(num_fingers));
            for (int i = 0; i < num_fingers; i++) {
                new_gains[i] = fdp.ConsumeFloatingPointInRange<float>(0.0f, 2.0f);
            }
            try {
                rake->set_gains(new_gains);
            } catch (...) {
            }

        } else {
            static const char* gps_samples[] = {
                "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A",
                "$GPVTG,054.7,T,034.4,M,005.5,N,010.2,K*48",
                "{\"class\":\"TPV\",\"speed\":12.5}",
            };
            size_t idx = fdp.ConsumeIntegralInRange<size_t>(0, 2);
            std::string gps = gps_samples[idx];
            if (fdp.remaining_bytes() >= 2) {
                float speed_override = fdp.ConsumeFloatingPointInRange<float>(0.0f, 150.0f);
                gps = "{\"class\":\"TPV\",\"speed\":" + std::to_string(speed_override) + "}";
            }
            (void)rake->parse_gps_data(gps);
        }
    }

    return 0;
}
