# mobile-ui fork: Android entry point. OpenTTD is built as libmain.so, which
# SDL's Java activity loads and starts through SDL_main.
if(ANDROID)
    target_sources(openttd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/android_main.cpp)
    target_link_libraries(openttd log android)
endif()
