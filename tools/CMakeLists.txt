# SPDX-License-Identifier: LGPL-2.1-only
add_executable(tagcomp-command tagcomp.cpp)
set_target_properties(tagcomp-command PROPERTIES OUTPUT_NAME tagcomp CXX_EXTENSIONS OFF)
target_link_libraries(tagcomp-command PRIVATE tagcomp::tagcomp)
tagcomp_enable_warnings(tagcomp-command)
tagcomp_copy_library(tagcomp-command)
if(MINGW)
  # For wmain, which gets the arguments in Unicode.
  target_link_options(tagcomp-command PRIVATE -municode)
endif()

if(TAGCOMP_INSTALL)
  install(TARGETS tagcomp-command RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
