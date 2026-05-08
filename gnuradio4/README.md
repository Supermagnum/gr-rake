# gr-rake (GNU Radio 4)

Header-only GR4 sources under `gnuradio4/`. Requires GNU Radio 4 RC2+ (prefix `/opt/gnuradio4-gcc` in CI-style builds).

## Block

**`gnuradio4::rake::RakeReceiverCc`** Complex float synchronous `in` / `out`, async message `gps_in` for NMEA0183/GPS JSON speed updates. Adaptive mode interpolates tracker parameters versus GPS km/h breakpoints (same breakpoints as GR3 README).

Portable GPS string parsing lives in `include/gnuradio-4.0/rake/detail/GpsParser.hpp` (standalone, no GNURadio symbols).

## Build

```bash
cmake -S gnuradio4 -B gnuradio4/build -DCMAKE_PREFIX_PATH="/opt/gnuradio4-gcc" -DCMAKE_BUILD_TYPE=Debug
cmake --build gnuradio4/build -j"$(nproc)"
ctest --test-dir gnuradio4/build --output-on-failure
```

Install consumes `find_package(gr-rake4)`, link target `gnuradio4::gr-rake`; pkg-config `gnuradio4-gr-rake` declares `Requires: gnuradio4`.

GCC 14+ is expected; CMake prefers `g++-14` or `g++-15` if `CMAKE_CXX_COMPILER` is unset.
