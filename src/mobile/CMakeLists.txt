# mobile-ui fork: the fork's own code. See fork/PLAN.md.
add_files(
    mobile_action.cpp
    mobile_action.h
    mobile_action_console.cpp
    mobile_action_console.h
    mobile_selection_gui.cpp
    mobile_selection_gui.h
    mobile_text_scale.cpp
    mobile_text_input.cpp
    mobile_text_input.h
    mobile_text_scale.h
    mobile_touch.cpp
    mobile_touch.h
    mobile_touch_console.cpp
    mobile_touch_console.h
    mobile_window.cpp
    mobile_window.h
)

add_test_files(
    mobile_action_test.cpp
    mobile_touch_test.cpp
    mobile_window_test.cpp
)

# Runs each action in a real game and checks it does what its original button does.
add_test(NAME mobile_actions
        COMMAND ${CMAKE_COMMAND}
                -DOPENTTD_EXECUTABLE=$<TARGET_FILE:openttd>
                -DTEST_DIR=${CMAKE_CURRENT_SOURCE_DIR}/regression
                -P ${CMAKE_CURRENT_SOURCE_DIR}/regression/run_test.cmake
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)
