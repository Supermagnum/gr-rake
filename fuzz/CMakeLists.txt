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

function(add_fuzz_target name src)
    add_executable(${name}
        ${src}
        ${CMAKE_SOURCE_DIR}/lib/gps_parser.cc
    )
    target_include_directories(${name}
        PRIVATE
            ${CMAKE_SOURCE_DIR}/lib
    )
endfunction()

add_fuzz_target(fuzz_gps_parser fuzz_gps_parser.cc)
add_fuzz_target(fuzz_nmea fuzz_nmea.cc)
add_fuzz_target(fuzz_gpsd fuzz_gpsd.cc)
add_fuzz_target(fuzz_detect fuzz_detect.cc)

# RAKE receiver finger/signal-processing fuzzer (links against built module)
add_executable(fuzz_rake_fingers fuzz_rake_fingers.cc)
target_include_directories(fuzz_rake_fingers
    PRIVATE
        ${CMAKE_SOURCE_DIR}/lib
        ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(fuzz_rake_fingers
    gnuradio-rake_receiver
    gnuradio::gnuradio-runtime
)

# Adaptive harness: GPS updates + finger reconfig interleaved with work()
add_executable(fuzz_rake_adaptive fuzz_rake_adaptive.cc)
target_include_directories(fuzz_rake_adaptive
    PRIVATE ${CMAKE_SOURCE_DIR}/lib ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(fuzz_rake_adaptive
    gnuradio-rake_receiver
    gnuradio::gnuradio-runtime
)

# Concurrent variant: work() in one thread, set_* in another (use TSan build for race detection)
add_executable(fuzz_rake_adaptive_concurrent fuzz_rake_adaptive_concurrent.cc)
target_include_directories(fuzz_rake_adaptive_concurrent
    PRIVATE ${CMAKE_SOURCE_DIR}/lib ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(fuzz_rake_adaptive_concurrent
    gnuradio-rake_receiver
    gnuradio::gnuradio-runtime
)
