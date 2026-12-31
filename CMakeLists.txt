# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)

project(tagcomp
  VERSION 1.2.0
  DESCRIPTION "Reads the tags, pictures and length of media files in containers from Matroska to MIDI"
  HOMEPAGE_URL "https://github.com/keita-t/drive-player-tagcomp"
  LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(TAGCOMP_IS_TOP_LEVEL ON)
else()
  set(TAGCOMP_IS_TOP_LEVEL OFF)
endif()

# BUILD_SHARED_LIBS decides between a shared and a static library, as usual.
option(TAGCOMP_BUILD_TOOLS "Build the tagcomp command" ${TAGCOMP_IS_TOP_LEVEL})
option(TAGCOMP_BUILD_TESTS "Build the tests" ${TAGCOMP_IS_TOP_LEVEL})
option(TAGCOMP_BUILD_FUZZER "Build the fuzzer, which needs Clang" OFF)
option(TAGCOMP_INSTALL "Generate the install rules" ${TAGCOMP_IS_TOP_LEVEL})
option(TAGCOMP_WARNINGS_AS_ERRORS "Treat the warnings of the compiler as errors" OFF)

include(GNUInstallDirs)

configure_file(cmake/version.h.in "${PROJECT_BINARY_DIR}/include/tagcomp/version.h" @ONLY)

set(TAGCOMP_PUBLIC_HEADERS
  include/tagcomp/export.h
  include/tagcomp/mediafile.h
  include/tagcomp/picture.h
  include/tagcomp/source.h
  include/tagcomp/tagcomp.h
  include/tagcomp/tags.h
  "${PROJECT_BINARY_DIR}/include/tagcomp/version.h")

add_library(tagcomp
  ${TAGCOMP_PUBLIC_HEADERS}
  src/core/bytes.h
  src/core/inflate.cpp
  src/core/inflate.h
  src/core/names.cpp
  src/core/names.h
  src/core/picture.cpp
  src/core/picture.h
  src/core/reader.cpp
  src/core/reader.h
  src/core/tagblock.cpp
  src/core/tagblock.h
  src/core/text.cpp
  src/core/text.h
  src/formats/asf.cpp
  src/formats/caf.cpp
  src/formats/flv.cpp
  src/formats/formatreader.cpp
  src/formats/formatreader.h
  src/formats/gym.cpp
  src/formats/matroska.cpp
  src/formats/midi.cpp
  src/formats/midi.h
  src/formats/mp4.cpp
  src/formats/ogg.cpp
  src/formats/oma.cpp
  src/formats/realmedia.cpp
  src/formats/riff.cpp
  src/formats/tak.cpp
  src/formats/vgm.cpp
  src/formats/vgm.h
  src/formats/vqf.cpp
  src/tagforms/apev2.cpp
  src/tagforms/apev2.h
  src/tagforms/id3v2.cpp
  src/tagforms/id3v2.h
  src/tagforms/vorbiscomment.cpp
  src/tagforms/vorbiscomment.h
  src/mediafile.cpp
  src/source.cpp
  src/tags.cpp)
add_library(tagcomp::tagcomp ALIAS tagcomp)

target_compile_features(tagcomp PUBLIC cxx_std_17)
target_include_directories(tagcomp PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(tagcomp PRIVATE "${PROJECT_SOURCE_DIR}/src")
set_target_properties(tagcomp PROPERTIES
  CXX_EXTENSIONS OFF
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR})

get_target_property(tagcomp_type tagcomp TYPE)
if(tagcomp_type STREQUAL "SHARED_LIBRARY")
  target_compile_definitions(tagcomp PRIVATE TAGCOMP_BUILDING)
else()
  target_compile_definitions(tagcomp PUBLIC TAGCOMP_STATIC)
  set(TAGCOMP_PC_CFLAGS " -DTAGCOMP_STATIC")
endif()

function(tagcomp_enable_warnings target)
  if(MSVC)
    # C4251: members of standard library types in exported classes. The library and its user have to be built with the same
    # standard library anyway.
    target_compile_options(${target} PRIVATE /W4 /wd4251 /utf-8 $<$<BOOL:${TAGCOMP_WARNINGS_AS_ERRORS}>:/WX>)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow $<$<BOOL:${TAGCOMP_WARNINGS_AS_ERRORS}>:-Werror>)
  endif()
endfunction()
tagcomp_enable_warnings(tagcomp)

# Windows looks for the libraries of a program next to it.
function(tagcomp_copy_library target)
  if(WIN32 AND tagcomp_type STREQUAL "SHARED_LIBRARY")
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:tagcomp> $<TARGET_FILE_DIR:${target}>)
  endif()
endfunction()

if(TAGCOMP_BUILD_TOOLS)
  add_subdirectory(tools)
endif()

if(TAGCOMP_BUILD_FUZZER)
  add_subdirectory(fuzz)
endif()

if(TAGCOMP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(TAGCOMP_INSTALL)
  include(CMakePackageConfigHelpers)
  set(TAGCOMP_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/tagcomp")

  install(TARGETS tagcomp EXPORT tagcomp-targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES ${TAGCOMP_PUBLIC_HEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tagcomp)
  install(EXPORT tagcomp-targets NAMESPACE tagcomp:: DESTINATION ${TAGCOMP_CMAKE_DIR})

  configure_package_config_file(cmake/tagcomp-config.cmake.in "${PROJECT_BINARY_DIR}/tagcomp-config.cmake"
    INSTALL_DESTINATION ${TAGCOMP_CMAKE_DIR})
  write_basic_package_version_file("${PROJECT_BINARY_DIR}/tagcomp-config-version.cmake" COMPATIBILITY SameMajorVersion)
  install(FILES
    "${PROJECT_BINARY_DIR}/tagcomp-config.cmake"
    "${PROJECT_BINARY_DIR}/tagcomp-config-version.cmake"
    DESTINATION ${TAGCOMP_CMAKE_DIR})

  # Where the headers and the library are is stated relative to this file, so that an installed tree can be moved.
  file(RELATIVE_PATH TAGCOMP_PC_PREFIX "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_PREFIX}")
  string(REGEX REPLACE "/$" "" TAGCOMP_PC_PREFIX "${TAGCOMP_PC_PREFIX}")
  foreach(directory LIBDIR INCLUDEDIR)
    set(TAGCOMP_PC_${directory} "${CMAKE_INSTALL_${directory}}")
    if(NOT IS_ABSOLUTE "${TAGCOMP_PC_${directory}}")
      string(PREPEND TAGCOMP_PC_${directory} "\${prefix}/")
    endif()
  endforeach()
  configure_file(cmake/tagcomp.pc.in "${PROJECT_BINARY_DIR}/tagcomp.pc" @ONLY)
  install(FILES "${PROJECT_BINARY_DIR}/tagcomp.pc" DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()
