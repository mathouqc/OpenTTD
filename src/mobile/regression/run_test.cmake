# mobile-ui fork: runs the mobile_actions test. Loads test.sav headless, runs
# game_start.scr, which uses the 'mobile_action' console command to run each
# action and print the state before and after, and compares the console log
# with result.txt.
#
# cmake -DOPENTTD_EXECUTABLE=... -DTEST_DIR=<this folder> -P run_test.cmake
# Run from the build folder, where the base sets are.

cmake_minimum_required(VERSION 3.17)

foreach(VAR OPENTTD_EXECUTABLE TEST_DIR)
    if(NOT ${VAR})
        message(FATAL_ERROR "Define ${VAR}")
    endif()
endforeach()

# The game looks for base sets next to its executable, so run a copy here.
get_filename_component(EXE_EXT "${OPENTTD_EXECUTABLE}" EXT)
set(EXE "${CMAKE_CURRENT_BINARY_DIR}/mobile_actions_test${EXE_EXT}")
# Remove a copy left by an interrupted run first, so a failed copy can't test an old build.
file(REMOVE "${EXE}")
execute_process(COMMAND ${CMAKE_COMMAND} -E copy "${OPENTTD_EXECUTABLE}" "${EXE}" RESULT_VARIABLE COPY_RESULT)
if(NOT COPY_RESULT EQUAL 0 OR NOT EXISTS "${EXE}")
    message(FATAL_ERROR "Could not copy ${OPENTTD_EXECUTABLE} to ${EXE}")
endif()

# Its own config folder, whose scripts/game_start.scr runs after loading.
set(WORK "${CMAKE_CURRENT_BINARY_DIR}/mobile_actions")
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/scripts")
# No dates in the log: the dedicated server build shows them by default.
file(WRITE "${WORK}/mobile_actions.cfg" "[misc]\nlanguage = english.lng\n[gui]\nautosave = off\nshow_date_in_logs = false\n")
configure_file("${TEST_DIR}/game_start.scr" "${WORK}/scripts/game_start.scr" COPYONLY)

# The console log is written to the working folder.
set(LOG "${CMAKE_CURRENT_BINARY_DIR}/mobile_actions.log")
file(REMOVE "${LOG}")

execute_process(COMMAND "${EXE}"
                        -x
                        -c "${WORK}/mobile_actions.cfg"
                        -g "${TEST_DIR}/test.sav"
                        -snull
                        -mnull
                        -vnull:ticks=1
                TIMEOUT 120
                RESULT_VARIABLE EXIT_CODE
                OUTPUT_QUIET
                ERROR_QUIET
)
file(REMOVE "${EXE}")

if(NOT EXIT_CODE EQUAL 0)
    message(FATAL_ERROR "OpenTTD exited with ${EXIT_CODE}")
endif()
if(NOT EXISTS "${LOG}")
    message(FATAL_ERROR "No console log; did game_start.scr run?")
endif()

file(STRINGS "${LOG}" RESULT)
file(STRINGS "${TEST_DIR}/result.txt" EXPECTED)

set(FAILED NO)
set(LINE 0)
foreach(GOT WANT IN ZIP_LISTS RESULT EXPECTED)
    math(EXPR LINE "${LINE} + 1")
    if(NOT GOT STREQUAL WANT)
        message("${LINE}: - ${WANT}")
        message("${LINE}: + ${GOT}")
        set(FAILED YES)
    endif()
endforeach()

if(FAILED)
    message(FATAL_ERROR "mobile_actions differs from result.txt; output in ${LOG}")
endif()
