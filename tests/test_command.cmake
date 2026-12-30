# SPDX-License-Identifier: LGPL-2.1-only
#
# Runs the command and looks at what it does to files. CTest passes the program as COMMAND, what has to run it on another machine as
# EMULATOR, the samples as DATA and a folder to write to as WORK.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# Runs the command with ARGN. Its status has to be SUCCESS, "yes" or "no", and what it says about an error has to match MESSAGE.
function(expect success message)
  execute_process(COMMAND ${EMULATOR} "${COMMAND}" ${ARGN} WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
  if((status EQUAL 0 AND NOT success) OR (NOT status EQUAL 0 AND success) OR NOT errors MATCHES "${message}")
    message(SEND_ERROR "tagcomp ${ARGN}: status ${status}, errors: ${errors}")
  endif()
endfunction()

function(expect_same file expected)
  file(SHA256 "${WORK}/${file}" is)
  file(SHA256 "${DATA}/${expected}" should)
  if(NOT is STREQUAL should)
    message(SEND_ERROR "${file} is not ${expected}")
  endif()
endfunction()

foreach(sample sample.m4a sample.mka sample.wav)
  configure_file("${DATA}/${sample}" "${WORK}/${sample}" COPYONLY)
endforeach()

expect(yes "^$" --cover cover.jpg sample.m4a)
expect_same(cover.jpg cover.jpg)

# None of the files is replaced by the cover, whatever it is called.
expect(no "would replace sample.m4a" --cover sample.m4a sample.m4a)
expect(no "would replace sample.m4a" --cover ./sample.m4a sample.m4a sample.mka)
expect_same(sample.m4a sample.m4a)
file(CREATE_LINK "${WORK}/sample.m4a" "${WORK}/link.m4a" RESULT linked)
if(linked EQUAL 0)
  expect(no "would replace sample.m4a" --cover link.m4a sample.m4a)
  expect_same(sample.m4a sample.m4a)
endif()

# A file that is there stays as it is when there is no cover to write.
expect(no "no cover to write in sample.wav" --cover cover.jpg sample.wav)
expect_same(cover.jpg cover.jpg)

expect(no "cannot write" --cover "no such folder/cover.jpg" sample.m4a)
if(EXISTS /dev/full)
  expect(no "cannot write" --cover /dev/full sample.m4a)
endif()
