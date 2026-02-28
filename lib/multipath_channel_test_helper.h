/*
 * Copyright 2024
 * Multipath channel generator for RAKE behavior tests: delay spread, path count,
 * power profile, Doppler. Signal = sum of delayed, scaled, phase-rotated copies of pattern.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef GR_RAKE_MULTIPATH_CHANNEL_TEST_HELPER_H
#define GR_RAKE_MULTIPATH_CHANNEL_TEST_HELPER_H

#include <gnuradio/gr_complex.h>
#include <cmath>
#include <complex>

namespace gr {
namespace rake_receiver {
namespace test {

struct PathSpec
{
    int delay_samples;
    float gain;
    float phase_rad;
    float doppler_rad_per_sample;
};

inline void generate_multipath_channel(gr_complex* out,
                                      size_t len,
                                      const gr_complex* pattern,
                                      size_t pattern_len,
                                      const PathSpec* paths,
                                      size_t num_paths)
{
    for (size_t n = 0; n < len; n++) {
        std::complex<float> s(0.0f, 0.0f);
        for (size_t p = 0; p < num_paths; p++) {
            int d = paths[p].delay_samples;
            if (d < 0 || static_cast<size_t>(d) > n)
                continue;
            size_t idx = (n - static_cast<size_t>(d)) % pattern_len;
            float phase = paths[p].phase_rad + paths[p].doppler_rad_per_sample * static_cast<float>(n);
            std::complex<float> rot(std::cos(phase), std::sin(phase));
            std::complex<float> pat(std::real(pattern[idx]), std::imag(pattern[idx]));
            s += paths[p].gain * pat * rot;
        }
        out[n] = gr_complex(s.real(), s.imag());
    }
}

inline void make_pattern_sinusoid(gr_complex* pattern, size_t len, float phase0 = 0.0f)
{
    constexpr float PI_F = 3.14159265358979323846f;
    for (size_t k = 0; k < len; k++) {
        float p = phase0 + 2.0f * PI_F * static_cast<float>(k) / static_cast<float>(len);
        pattern[k] = gr_complex(std::cos(p), std::sin(p));
    }
}

inline float output_power(const gr_complex* out, int n)
{
    float sum = 0.0f;
    for (int i = 0; i < n; i++) {
        float r = std::real(out[i]);
        float im = std::imag(out[i]);
        sum += r * r + im * im;
    }
    return (n > 0) ? (sum / static_cast<float>(n)) : 0.0f;
}

inline bool output_finite(const gr_complex* out, int n)
{
    for (int i = 0; i < n; i++) {
        float r = std::real(out[i]);
        float im = std::imag(out[i]);
        if (std::isnan(r) || std::isnan(im) || std::isinf(r) || std::isinf(im))
            return false;
    }
    return true;
}

} // namespace test
} // namespace rake_receiver
} // namespace gr

#endif
