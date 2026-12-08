# Host (PC) unit tests for hardware-independent components.
# Built with g++ in WSL, NOT with ESP-IDF. Run: tools/test.ps1
cmake_minimum_required(VERSION 3.22)
project(SuperPoweredPocketWatchHostTests CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
)
FetchContent_MakeAvailable(googletest)

set(COMPONENTS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../components)

# watch_core: the same sources the firmware uses.
add_library(watch_core
  ${COMPONENTS_DIR}/watch_core/src/clock_math.cpp
  ${COMPONENTS_DIR}/watch_core/src/gear_train.cpp
  ${COMPONENTS_DIR}/watch_core/src/build_time.cpp
  ${COMPONENTS_DIR}/watch_core/src/civil_time.cpp
  ${COMPONENTS_DIR}/watch_core/src/display_policy.cpp
  ${COMPONENTS_DIR}/watch_core/src/button_gesture.cpp
  ${COMPONENTS_DIR}/watch_core/src/screen_controller.cpp
  ${COMPONENTS_DIR}/watch_core/src/axp2101_regs.cpp
  ${COMPONENTS_DIR}/watch_core/src/audio_dsp.cpp
  ${COMPONENTS_DIR}/watch_core/src/conversation.cpp
  ${COMPONENTS_DIR}/watch_core/src/ai_visuals.cpp
  ${COMPONENTS_DIR}/watch_core/src/wifi_demand.cpp
  ${COMPONENTS_DIR}/watch_core/src/device_status.cpp
  ${COMPONENTS_DIR}/watch_core/src/deepgram_protocol.cpp
)
target_include_directories(watch_core PUBLIC ${COMPONENTS_DIR}/watch_core/include)
target_compile_options(watch_core PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_executable(watch_core_tests
  watch_core/clock_math_test.cpp
  watch_core/gear_train_test.cpp
  watch_core/build_time_test.cpp
  watch_core/civil_time_test.cpp
  watch_core/display_policy_test.cpp
  watch_core/button_gesture_test.cpp
  watch_core/screen_controller_test.cpp
  watch_core/axp2101_regs_test.cpp
  watch_core/audio_dsp_test.cpp
  watch_core/conversation_test.cpp
  watch_core/ai_visuals_test.cpp
  watch_core/wifi_demand_test.cpp
  watch_core/device_status_test.cpp
  watch_core/deepgram_protocol_test.cpp
)
target_link_libraries(watch_core_tests PRIVATE watch_core GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(watch_core_tests)
