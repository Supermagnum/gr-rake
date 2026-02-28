/*
 * Copyright 2024
 * Shared synthetic multipath signal for deterministic concurrency tests.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef GR_RAKE_CONCURRENCY_TEST_MULTIPATH_H
#define GR_RAKE_CONCURRENCY_TEST_MULTIPATH_H

#include <gnuradio/gr_complex.h>
#include <cmath>
#include <complex>
#include <vector>

namespace gr {
namespace rake_receiver {
namespace test {

constexpr float PI_F = 3.14159265358979323846f;

struct EchoSpec
{
    int delay_samples;
    float amplitude;
    float phase_rad;
};

inline void generate_multipath(gr_complex* out,
                               size_t len,
                               float base_amp,
                               int base_period_samples,
                               const EchoSpec* echoes,
                               size_t num_echoes,
                               unsigned time_offset = 0)
{
    for (size_t n = 0; n < len; n++) {
        float phase =
            2.0f * PI_F * static_cast<float>(n + time_offset) / static_cast<float>(base_period_samples);
        std::complex<float> s(base_amp * std::cos(phase), base_amp * std::sin(phase));
        for (size_t e = 0; e < num_echoes; e++) {
            int d = echoes[e].delay_samples;
            if (static_cast<int>(n) >= d) {
                float ep = 2.0f * PI_F *
                          static_cast<float>(n - d + time_offset) /
                          static_cast<float>(base_period_samples);
                ep += echoes[e].phase_rad;
                s += std::complex<float>(echoes[e].amplitude * std::cos(ep),
                                        echoes[e].amplitude * std::sin(ep));
            }
        }
        out[n] = gr_complex(s.real(), s.imag());
    }
}

inline void generate_multipath_evolving(gr_complex* out,
                                        size_t len,
                                        float base_amp,
                                        int base_period_samples,
                                        const EchoSpec* echoes,
                                        size_t num_echoes,
                                        unsigned call_index,
                                        float delay_shift_per_call = 0.0f,
                                        float amp_scale_per_call = 1.0f)
{
    unsigned offset = call_index * 32u;
    for (size_t n = 0; n < len; n++) {
        float phase =
            2.0f * PI_F * static_cast<float>(n + offset) / static_cast<float>(base_period_samples);
        std::complex<float> s(base_amp * std::cos(phase), base_amp * std::sin(phase));
        for (size_t e = 0; e < num_echoes; e++) {
            float d = static_cast<float>(echoes[e].delay_samples) + delay_shift_per_call * call_index;
            int di = static_cast<int>(d);
            if (di < 0)
                di = 0;
            float a = echoes[e].amplitude * std::pow(amp_scale_per_call, static_cast<float>(call_index));
            if (static_cast<int>(n) >= di) {
                float ep = 2.0f * PI_F * static_cast<float>(n - di + offset) /
                           static_cast<float>(base_period_samples);
                ep += echoes[e].phase_rad;
                s += std::complex<float>(a * std::cos(ep), a * std::sin(ep));
            }
        }
        out[n] = gr_complex(s.real(), s.imag());
    }
}

} // namespace test
} // namespace rake_receiver
} // namespace gr

#endif
