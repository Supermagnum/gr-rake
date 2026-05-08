# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)
if(NOT DEFINED CMAKE_CXX_COMPILER)
  find_program(_GR_RAKE4_CXX NAMES g++-15 g++-14 DOC "C++23 compiler compatible with gnuradio-core")
  if(_GR_RAKE4_CXX)
    set(CMAKE_CXX_COMPILER "${_GR_RAKE4_CXX}" CACHE FILEPATH "C++ compiler" FORCE)
    message(STATUS "gr-rake4: CMAKE_CXX_COMPILER set to ${_GR_RAKE4_CXX}")
  endif()
endif()
project(
  gr-rake4
  VERSION 0.1.0
  LANGUAGES CXX
  DESCRIPTION "GNU Radio 4.0 out-of-tree RAKE receiver blocks")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GR_RAKE4_BUILD_TESTS "Build Boost.UT tests" ON)

find_package(gnuradio4 REQUIRED CONFIG)

add_library(gnuradio4-gr-rake INTERFACE)
add_library(gnuradio4::gr-rake ALIAS gnuradio4-gr-rake)
target_include_directories(
  gnuradio4-gr-rake
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>)
target_link_libraries(gnuradio4-gr-rake INTERFACE gnuradio4::gnuradio-core gnuradio4::gnuradio-blocklib-core)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

install(
  TARGETS gnuradio4-gr-rake
  EXPORT gr-rake4-targets
  INCLUDES
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

install(
  EXPORT gr-rake4-targets
  FILE gr-rake4-targets.cmake
  NAMESPACE gnuradio4::
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gr-rake4")

include(CMakePackageConfigHelpers)

configure_package_config_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/gr-rake4-config.cmake.in"
                              "${CMAKE_CURRENT_BINARY_DIR}/gr-rake4-config.cmake"
                              INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gr-rake4")

write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/gr-rake4-config-version.cmake"
                                 VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMajorVersion)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/gr-rake4-config.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/gr-rake4-config-version.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gr-rake4")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/gnuradio4-gr-rake.pc.in"
               "${CMAKE_CURRENT_BINARY_DIR}/gnuradio4-gr-rake.pc" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/gnuradio4-gr-rake.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")

if(GR_RAKE4_BUILD_TESTS)
  include(FetchContent)
  set(BOOST_UT_DISABLE_MODULE ON CACHE BOOL "Disable UT Module Support" FORCE)
  FetchContent_Declare(
    ut
    GIT_REPOSITORY https://github.com/boost-ext/ut.git
    GIT_TAG 53e17f25119598c6458d30351b260193096ba67e
    EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(ut)
  enable_testing()
  add_subdirectory(test)
endif()
