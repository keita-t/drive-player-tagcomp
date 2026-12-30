# SPDX-License-Identifier: LGPL-2.1-only
find_package(GTest QUIET)
if(NOT GTest_FOUND)
  if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
  endif()
  include(FetchContent)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  # The runtime library that the tests are built with, not a static one of its own.
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5)
  # It is a part of the test program, whatever kind of library tagcomp is.
  set(BUILD_SHARED_LIBS OFF)
  FetchContent_MakeAvailable(googletest)
endif()

add_executable(tagcomp-tests
  support/asf.h
  support/bytes.h
  support/id3.h
  support/matroska.h
  support/mp4.h
  support/ogg.h
  support/others.h
  support/promises.h
  support/riff.h
  support/samples.h
  support/testfile.h
  test_asf.cpp
  test_damaged.cpp
  test_id3v2.cpp
  test_matroska.cpp
  test_mediafile.cpp
  test_mp4.cpp
  test_ogg.cpp
  test_others.cpp
  test_riff.cpp)
set_target_properties(tagcomp-tests PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(tagcomp-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(tagcomp-tests PRIVATE
  TAGCOMP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
  $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
target_link_libraries(tagcomp-tests PRIVATE tagcomp::tagcomp GTest::gtest_main)
tagcomp_enable_warnings(tagcomp-tests)
tagcomp_copy_library(tagcomp-tests)
add_test(NAME tagcomp-tests COMMAND tagcomp-tests)

if(TARGET tagcomp-command)
  add_test(NAME tagcomp-command COMMAND ${CMAKE_COMMAND}
    "-DCOMMAND=$<TARGET_FILE:tagcomp-command>"
    "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
    "-DDATA=${CMAKE_CURRENT_SOURCE_DIR}/data"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/command"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/test_command.cmake")
endif()
