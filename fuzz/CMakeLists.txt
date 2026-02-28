# libFuzzer build for gr-rake_receiver
# Requires Clang (libFuzzer is not supported by GCC)
#
# Build with:
#   mkdir build && cd build
#   cmake -DBUILD_FUZZ_TARGETS=ON -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ..
#   make fuzz_gps_parser
#
# Run:
#   ./fuzz/fuzz_gps_parser [options] [corpus_dir]

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(
        STATUS
            "libFuzzer requires Clang. Set -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang"
    )
    return()
endif()

set(FUZZER_FLAGS "-fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -g -O2")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${FUZZER_FLAGS}")

add_executable(fuzz_gps_parser
    fuzz_gps_parser.cc
    ${CMAKE_SOURCE_DIR}/lib/gps_parser.cc
)

target_include_directories(fuzz_gps_parser
    PRIVATE
        ${CMAKE_SOURCE_DIR}/lib
)

# gps_parser.cc uses #ifdef HAVE_CONFIG_H - leave undefined so config.h is not included
