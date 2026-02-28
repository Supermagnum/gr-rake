/*
 * Copyright 2024
 * Deterministic concurrency test: barrier for coordinating worker and reconfig threads.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef GR_RAKE_CONCURRENCY_TEST_SYNC_BARRIER_H
#define GR_RAKE_CONCURRENCY_TEST_SYNC_BARRIER_H

#include <condition_variable>
#include <mutex>

namespace gr {
namespace rake_receiver {
namespace test {

class SyncBarrier
{
public:
    explicit SyncBarrier(unsigned count) : d_count(count), d_generation(0) {}

    void arrive_and_wait()
    {
        std::unique_lock<std::mutex> lock(d_mutex);
        unsigned gen = d_generation;
        if (++d_arrived == d_count) {
            d_arrived = 0;
            d_generation++;
            d_cv.notify_all();
        } else {
            d_cv.wait(lock, [this, gen]() { return gen != d_generation; });
        }
    }

private:
    std::mutex d_mutex;
    std::condition_variable d_cv;
    unsigned d_count;
    unsigned d_arrived = 0;
    unsigned d_generation;
};

} // namespace test
} // namespace rake_receiver
} // namespace gr

#endif
