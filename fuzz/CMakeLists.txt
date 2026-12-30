# SPDX-License-Identifier: LGPL-2.1-only
#
# libFuzzer comes with Clang. To look for bytes the library cannot stand, starting from the files of the tests:
#   cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo -DTAGCOMP_BUILD_FUZZER=ON
#   cmake --build build-fuzz
#   mkdir corpus && TAGCOMP_KEEP_FILES=corpus build-fuzz/tests/tagcomp-tests
#   build-fuzz/fuzz/tagcomp-fuzzer corpus tests/data
set(SANITIZERS address,undefined,float-cast-overflow)
target_compile_options(tagcomp PRIVATE -fsanitize=fuzzer-no-link,${SANITIZERS} -fno-sanitize-recover=all)
target_link_options(tagcomp PUBLIC -fsanitize=${SANITIZERS})

add_executable(tagcomp-fuzzer fuzzer.cpp)
target_include_directories(tagcomp-fuzzer PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_options(tagcomp-fuzzer PRIVATE -fsanitize=fuzzer,${SANITIZERS} -fno-sanitize-recover=all)
target_link_options(tagcomp-fuzzer PRIVATE -fsanitize=fuzzer,${SANITIZERS})
target_link_libraries(tagcomp-fuzzer PRIVATE tagcomp::tagcomp)
tagcomp_enable_warnings(tagcomp-fuzzer)
