# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later

# Runs one part of a Qt Test program: of its test functions, every PARTS-th from the PART-th on,
# counted from 1. The program is asked for them, so that a new one is never left out.
#   cmake -DPROGRAM=<program> -DPART=<1 to PARTS> -DPARTS=<parts> -DLOG=<file> -P runpart.cmake

execute_process(COMMAND "${PROGRAM}" -functions OUTPUT_VARIABLE listed RESULT_VARIABLE result)
string(REGEX MATCHALL "[A-Za-z0-9_]+\\(\\)" functions "${listed}")
list(LENGTH functions count)
# Without a name the program would run them all.
if(NOT result EQUAL 0 OR count LESS PARTS)
  message(FATAL_ERROR "${PROGRAM} named ${count} test functions (${result}), too few for ${PARTS} parts")
endif()

set(chosen "")
math(EXPR first "${PART} - 1")
math(EXPR last "${count} - 1")
foreach(i RANGE ${first} ${last} ${PARTS})
  list(GET functions ${i} function)
  string(REPLACE "()" "" function "${function}")
  list(APPEND chosen "${function}")
endforeach()

execute_process(COMMAND "${PROGRAM}" ${chosen} -o "${LOG},txt" -o "-,txt" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "${PROGRAM}, part ${PART} of ${PARTS}: ${result}")
endif()
