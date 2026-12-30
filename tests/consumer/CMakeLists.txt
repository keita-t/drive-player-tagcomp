# SPDX-License-Identifier: LGPL-2.1-only
#
# A program that uses the library, either installed or, with TAGCOMP_SOURCE, as a part of its own build.
cmake_minimum_required(VERSION 3.16)
project(consumer LANGUAGES CXX)

if(TAGCOMP_SOURCE)
  add_subdirectory("${TAGCOMP_SOURCE}" tagcomp)
else()
  find_package(tagcomp 1.0 REQUIRED)
endif()

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE tagcomp::tagcomp)
